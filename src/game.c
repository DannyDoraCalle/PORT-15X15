/*
 * 15 x 15  -  Port a Windows / Linux (32 y 64 bits) del juego DOS de
 *             NIKITA Ltd. & IFTECH Software AB (1996).
 *
 * Reimplementacion en C99 + SDL2 a partir de la ingenieria inversa de
 * PUZZLE.EXE (Borland C++ 1991, modo real 16 bits).  Usa los archivos de
 * datos ORIGINALES (puzlib, puz1.dat, puz2.dat, puz3.dat), que se incrustan
 * en el ejecutable (o se leen de la carpeta del programa si existen).
 *
 * Flujo del juego (igual que el original):
 *   1. "SELECT PUZZLE DIMENSION"  ->  3 x 3  o  4 x 4
 *   2. Logos (Young Genius, "15 X 15", copyright)
 *   3. Pantalla principal:
 *        selector superior  = volumen (libros 1..3 = puz1..puz3.dat)
 *        selector inferior  = pagina 00 (portada) .. 05 (rompecabezas)
 *        boton 1 = barajar / empezar     boton 2 = TOP TEN
 *        boton 3 = creditos              flecha = volver a elegir dimension
 *        altavoz = sonido on/off         STOP   = salir
 *   La puntuacion empieza en 499 (3x3) o 999 (4x4) y baja 1 por movimiento
 *   y 1 por segundo.  Si el jugador se queda quieto ~13.5 s, el sabio sale del
 *   retrato, empuja una ficha y se queda en el hueco cambiando de pose.
 */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "nlarc.h"
#include "gfx.h"
#include "snd.h"

#define GAME_TITLE "15 x 15  (port Win/Linux)"

/* ------------------------------------------------------------------ */
/* Datos incrustados (generados por tools/bin2c en assets_data.c)      */
extern const unsigned char asset_puzlib[];   extern const size_t asset_puzlib_size;
extern const unsigned char asset_puz1[];     extern const size_t asset_puz1_size;
extern const unsigned char asset_puz2[];     extern const size_t asset_puz2_size;
extern const unsigned char asset_puz3[];     extern const size_t asset_puz3_size;

/* ------------------------------------------------------------------ */
/* Plataforma                                                          */
static SDL_Window   *win;
static SDL_Renderer *ren;
static SDL_Texture  *tex;
static uint32_t      argb[SCR_W * SCR_H];
static int           g_fade = 256;          /* 0..256, brillo de la paleta */
static int           g_quit;
static int           mouse_x = 160, mouse_y = 100;
static int           cursor_on = 1;

typedef struct {
    int click, cx, cy;
    int key;
    char text[32];
} Input;

/* ------------------------------------------------------------------ */
/* Recursos                                                             */
static NLArchive lib, vols[3];
static uint8_t  *file_bufs[4];
static uint8_t   pal_new[768], pal_label[768], pal_young[768], pal_dos[768];
static Image     im_fon, im_book, im_dig[10], im_key[7], im_cursor, im_hands,
                 im_a[11], im_young, im_l1, im_l3, im_copy, im_page[3][6];
static Font      font;
static Sound     sn_key, sn_din, sn_think, sn_arfa, sn_l;

/* colores de interfaz (indices en NEW.PAL, se calculan al arrancar) */
static uint8_t c_black, c_white, c_blue, c_lblue, c_yellow, c_lcd, c_line;

/* ------------------------------------------------------------------ */
/* Estado de juego                                                     */
enum { M_COVER, M_PREVIEW, M_PLAY, M_SOLVED };
static int dim = 3, vol, page, mode = M_COVER;
static int board[16], empty_pos, score;
static Uint32 t_score, t_action;
static int sage_out;
static int sage_pose = 6;      /* pose actual del sabio fuera del retrato (A1..A10) */
static Uint32 sage_next;      /* cuando cambia de pose */
static int press_btn = -1;  static Uint32 press_until;
static int slide_tile = -1, slide_from, slide_to; static Uint32 slide_t0;
static Uint32 solved_t;

#define PIC_X 12
#define PIC_Y 10
#define PIC_W 216
#define PIC_H 180

typedef struct { char name[28]; int32_t score; } Rec;
static Rec records[2][10];
static char rec_path[1024];

/* ================================================================== */
static void present(void)
{
    int i;
    uint32_t lut[256];
    for (i = 0; i < 256; i++) {
        uint32_t r = (uint32_t)(g_pal[i * 3] * g_fade) >> 8;
        uint32_t g = (uint32_t)(g_pal[i * 3 + 1] * g_fade) >> 8;
        uint32_t b = (uint32_t)(g_pal[i * 3 + 2] * g_fade) >> 8;
        lut[i] = 0xFF000000u | (r << 16) | (g << 8) | b;
    }
    for (i = 0; i < SCR_W * SCR_H; i++) argb[i] = lut[g_fb[i]];
    /* cursor del raton (ARROW.NGB, punto caliente en el centro del rombo) */
    if (cursor_on && im_cursor.px) {
        int x, y;
        for (y = 0; y < im_cursor.h; y++)
            for (x = 0; x < im_cursor.w; x++) {
                int o = y * im_cursor.w + x, tx = mouse_x - 6 + x, ty = mouse_y - 5 + y;
                if (!im_cursor.mask[o] || tx < 0 || ty < 0 || tx >= SCR_W || ty >= SCR_H) continue;
                argb[ty * SCR_W + tx] = lut[im_cursor.px[o]];
            }
    }
    SDL_UpdateTexture(tex, NULL, argb, SCR_W * 4);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, NULL, NULL);
    SDL_RenderPresent(ren);
}

static void toggle_fullscreen(void)
{
    Uint32 f = SDL_GetWindowFlags(win);
    SDL_SetWindowFullscreen(win, (f & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
}

/* Procesa eventos de un cuadro.  Devuelve 0 si hay que salir. */
static int pump(Input *in)
{
    SDL_Event e;
    memset(in, 0, sizeof(*in));
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_QUIT: g_quit = 1; break;
        case SDL_MOUSEMOTION:
            mouse_x = e.motion.x; mouse_y = e.motion.y * SCR_H / 240;
            break;
        case SDL_MOUSEBUTTONDOWN:
            if (e.button.button == SDL_BUTTON_LEFT || e.button.button == SDL_BUTTON_RIGHT) {
                mouse_x = e.button.x; mouse_y = e.button.y * SCR_H / 240;
                in->click = e.button.button == SDL_BUTTON_LEFT ? 1 : 2;
                in->cx = mouse_x; in->cy = mouse_y;
            }
            break;
        case SDL_KEYDOWN:
            if ((e.key.keysym.sym == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT)) ||
                e.key.keysym.sym == SDLK_F11) { toggle_fullscreen(); break; }
            in->key = e.key.keysym.sym;
            break;
        case SDL_TEXTINPUT:
            snprintf(in->text, sizeof(in->text), "%s", e.text.text);
            break;
        }
    }
    if (mouse_x < 0) mouse_x = 0;
    if (mouse_x >= SCR_W) mouse_x = SCR_W - 1;
    if (mouse_y < 0) mouse_y = 0;
    if (mouse_y >= SCR_H) mouse_y = SCR_H - 1;
    return !g_quit;
}

/* Fundido de paleta (como los fundidos por puertos 3C8h/3C9h del original). */
static void fade_to(int target, int ms)
{
    Uint32 t0 = SDL_GetTicks();
    int from = g_fade;
    Input in;
    for (;;) {
        Uint32 t = SDL_GetTicks() - t0;
        if (!pump(&in)) return;
        if ((int)t >= ms) { g_fade = target; present(); return; }
        g_fade = from + (target - from) * (int)t / ms;
        present();
        SDL_Delay(10);
    }
}

/* Espera ms milisegundos o hasta clic/tecla. */
static void wait_or_click(int ms)
{
    Uint32 t0 = SDL_GetTicks();
    Input in;
    while (SDL_GetTicks() - t0 < (Uint32)ms) {
        if (!pump(&in)) return;
        if (in.click || in.key) return;
        present();
        SDL_Delay(10);
    }
}

/* ================================================================== */
/* Carga de recursos                                                   */
static uint8_t *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    uint8_t *b;
    long n;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n <= 0) { fclose(f); return NULL; }
    b = (uint8_t *)malloc((size_t)n);
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    if (b && len) *len = (size_t)n;
    return b;
}

/* Si junto al ejecutable hay archivos originales, se usan; si no, los incrustados. */
static int open_arc(NLArchive *a, int slot, const char *fname, const unsigned char *emb, size_t embsz)
{
    char path[1024];
    char *base = SDL_GetBasePath();
    size_t n = 0;
    uint8_t *buf = NULL;
    if (base) {
        snprintf(path, sizeof(path), "%s%s", base, fname);
        buf = read_file(path, &n);
        SDL_free(base);
    }
    if (buf && nl_open(a, buf, n)) { file_bufs[slot] = buf; return 1; }
    free(buf);
    return nl_open(a, emb, embsz);
}

static void fatal(const char *msg)
{
    fprintf(stderr, "15x15: %s\n", msg);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "15 x 15", msg, win);
    exit(1);
}

static void load_img(const NLArchive *a, const char *name, Image *img)
{
    size_t n;
    uint8_t *d = nl_load(a, name, &n);
    char msg[128];
    if (!d || !ngb_decode(d, n, img)) {
        snprintf(msg, sizeof(msg), "No se pudo cargar %s", name);
        free(d);
        fatal(msg);
    }
    free(d);
}

static void load_pal(const char *name, uint8_t *out)
{
    size_t n;
    uint8_t *d = nl_load(&lib, name, &n);
    int i;
    if (!d || n < 768) fatal("No se pudo cargar la paleta");
    for (i = 0; i < 768; i++) { int c = d[i] & 63; out[i] = (uint8_t)((c << 2) | (c >> 4)); }
    free(d);
}

static void load_snd(const char *name, Sound *s)
{
    size_t n;
    uint8_t *d = nl_load(&lib, name, &n);
    snd_from_file(s, d, n);
}

static void load_all(void)
{
    char nm[16];
    int i, v;
    size_t n;
    uint8_t *d;

    if (!open_arc(&lib, 0, "puzlib", asset_puzlib, asset_puzlib_size)) fatal("puzlib invalido");
    if (!open_arc(&vols[0], 1, "puz1.dat", asset_puz1, asset_puz1_size)) fatal("puz1.dat invalido");
    if (!open_arc(&vols[1], 2, "puz2.dat", asset_puz2, asset_puz2_size)) fatal("puz2.dat invalido");
    if (!open_arc(&vols[2], 3, "puz3.dat", asset_puz3, asset_puz3_size)) fatal("puz3.dat invalido");

    load_pal("NEW.PAL", pal_new);
    load_pal("LABEL.PAL", pal_label);
    load_pal("Y.PAL", pal_young);

    load_img(&lib, "FON.NGB", &im_fon);
    load_img(&lib, "BOOK.NGB", &im_book);
    load_img(&lib, "ARROW.NGB", &im_cursor);
    load_img(&lib, "HANDS.NGB", &im_hands);
    load_img(&lib, "YOUNG.NGB", &im_young);
    load_img(&lib, "L1.NGB", &im_l1);
    load_img(&lib, "L3.NGB", &im_l3);
    load_img(&lib, "COPYRIGH.NGB", &im_copy);
    for (i = 0; i < 10; i++) { snprintf(nm, sizeof nm, "N%d.NGB", i); load_img(&lib, nm, &im_dig[i]); }
    for (i = 1; i <= 6; i++) { snprintf(nm, sizeof nm, "KEY%d.NGB", i); load_img(&lib, nm, &im_key[i]); }
    for (i = 1; i <= 10; i++) { snprintf(nm, sizeof nm, "A%d.NGB", i); load_img(&lib, nm, &im_a[i]); }
    for (v = 0; v < 3; v++)
        for (i = 0; i < 6; i++) { snprintf(nm, sizeof nm, "PAGE%d.NGB", i); load_img(&vols[v], nm, &im_page[v][i]); }

    d = nl_load(&lib, "I14X11.NGF", &n);
    if (!d) fatal("No se pudo cargar la fuente");
    ngf_load(&font, d, n);

    load_snd("KEY.SND", &sn_key);
    load_snd("DIN.SND", &sn_din);
    load_snd("THINK.SND", &sn_think);
    load_snd("ARFA.SND", &sn_arfa);
    load_snd("L.SND", &sn_l);

    c_black  = (uint8_t)pal_nearest(pal_new, 0, 0, 0);
    c_white  = (uint8_t)pal_nearest(pal_new, 255, 255, 255);
    c_blue   = (uint8_t)pal_nearest(pal_new, 24, 32, 150);
    c_lblue  = (uint8_t)pal_nearest(pal_new, 150, 180, 255);
    c_yellow = (uint8_t)pal_nearest(pal_new, 255, 230, 80);
    c_lcd    = (uint8_t)pal_nearest(pal_new, 30, 70, 30);
    c_line   = 26;

    /* paleta de 16 colores del modo texto para la pantalla de dimension */
    {
        static const uint8_t ega[16][3] = {
            {0,0,0},{0,0,170},{0,170,0},{0,170,170},{170,0,0},{170,0,170},{170,85,0},{170,170,170},
            {85,85,85},{85,85,255},{85,255,85},{85,255,255},{255,85,85},{255,85,255},{255,255,85},{255,255,255}};
        memcpy(pal_dos, pal_new, sizeof(pal_dos));   /* el cursor usa colores de NEW.PAL */
        for (i = 0; i < 16; i++) memcpy(pal_dos + i * 3, ega[i], 3);
    }
}

/* ================================================================== */
/* Tabla de records  (PUZZLE.RES: 2 tablas x 10 x {char[28], int32})    */
static void rec_load(void)
{
    char *pref = SDL_GetPrefPath("NIKITA", "15x15");
    FILE *f;
    int t, i;
    memset(records, 0, sizeof(records));
    if (pref) { snprintf(rec_path, sizeof(rec_path), "%sPUZZLE.RES", pref); SDL_free(pref); }
    else snprintf(rec_path, sizeof(rec_path), "PUZZLE.RES");
    f = fopen(rec_path, "rb");
    if (!f) return;
    for (t = 0; t < 2; t++)
        for (i = 0; i < 10; i++) {
            uint8_t b[32];
            if (fread(b, 1, 32, f) != 32) { fclose(f); return; }
            memcpy(records[t][i].name, b, 28);
            records[t][i].name[27] = 0;
            records[t][i].score = (int32_t)(b[28] | (b[29] << 8) | (b[30] << 16) | ((uint32_t)b[31] << 24));
        }
    fclose(f);
}

static void rec_save(void)
{
    FILE *f = fopen(rec_path, "wb");
    int t, i;
    if (!f) return;
    for (t = 0; t < 2; t++)
        for (i = 0; i < 10; i++) {
            uint8_t b[32];
            uint32_t s = (uint32_t)records[t][i].score;
            memset(b, 0, sizeof b);
            memcpy(b, records[t][i].name, 27);
            b[28] = (uint8_t)s; b[29] = (uint8_t)(s >> 8); b[30] = (uint8_t)(s >> 16); b[31] = (uint8_t)(s >> 24);
            fwrite(b, 1, 32, f);
        }
    fclose(f);
}

/* ================================================================== */
/* Pantallas modales                                                   */
static void draw_box(int x, int y, int w, int h)
{
    fb_fill(x, y, w, h, c_blue);
    fb_rect(x + 1, y + 1, w - 2, h - 2, c_lblue);
}

static void show_credits(void)
{
    Input in;
    fb_clear(c_black);
    draw_box(50, 34, 220, 82);
    text_draw(&font, 56, 40, "Programming.........V. Mourogov", c_lblue);
    text_draw(&font, 56, 51, "                      A. Okrug", c_lblue);
    text_draw(&font, 56, 62, "                   N. Skripkin", c_lblue);
    text_draw(&font, 56, 75, "Graphics...............O. Kostin", c_lblue);
    text_draw(&font, 56, 86, "                   V. Mourogov", c_lblue);
    text_draw(&font, 56, 99, "Music...................O. Madox", c_lblue);
    draw_box(50, 150, 220, 16);
    text_draw_center(&font, 160, 152, "NIKITA Ltd. & IFTECH Software AB", c_lblue);
    draw_box(50, 124, 220, 16);
    text_draw_center(&font, 160, 126, "Port Win/Linux: C + SDL2 (2026)", c_yellow);
    while (pump(&in)) {
        if (in.click || in.key) break;
        present(); SDL_Delay(10);
    }
}

static void show_topten(int highlight)
{
    Input in;
    int i, t = dim == 4;
    char buf[64];
    fb_clear(c_black);
    draw_box(40, 6, 240, 22);
    text_draw_center(&font, 160, 9, dim == 3 ? "TOP   TEN    3 x 3" : "TOP   TEN    4 x 4", c_yellow);
    draw_box(40, 32, 240, 160);
    text_draw(&font, 52, 36, "Name", c_yellow);
    text_draw(&font, 230, 36, "Score", c_yellow);
    fb_hline(48, 49, 224, c_lblue);
    for (i = 0; i < 10; i++) {
        uint8_t col = (i == highlight) ? c_white : c_lblue;
        int y = 54 + i * 13;
        if (!records[t][i].name[0]) continue;
        snprintf(buf, sizeof buf, "%2d. %s", i + 1, records[t][i].name);
        text_draw(&font, 52, y, buf, col);
        snprintf(buf, sizeof buf, "%3d", (int)records[t][i].score);
        text_draw(&font, 268 - text_width(&font, buf), y, buf, col);
    }
    while (pump(&in)) {
        if (in.click || in.key) break;
        present(); SDL_Delay(10);
    }
}

/* Devuelve la posicion en la tabla, o -1 */
static int enter_record(int sc)
{
    int t = dim == 4, pos = -1, i, len = 0;
    char name[28] = "";
    Input in;
    Uint32 t0 = SDL_GetTicks();
    if (sc <= 0) return -1;
    for (i = 0; i < 10; i++)
        if (!records[t][i].name[0] || sc > records[t][i].score) { pos = i; break; }
    if (pos < 0) return -1;
    SDL_StartTextInput();
    for (;;) {
        if (!pump(&in)) { SDL_StopTextInput(); return -1; }
        if (in.text[0]) {
            const char *p;
            for (p = in.text; *p; p++)
                if ((unsigned char)*p >= 32 && (unsigned char)*p < 127 && len < 20) { name[len++] = *p; name[len] = 0; }
        }
        if (in.key == SDLK_BACKSPACE && len > 0) name[--len] = 0;
        if ((in.key == SDLK_RETURN || in.key == SDLK_KP_ENTER) && len > 0) break;
        if (in.key == SDLK_ESCAPE) { SDL_StopTextInput(); return -1; }
        fb_fill(40, 70, 240, 56, c_black);
        draw_box(40, 70, 240, 56);
        text_draw_center(&font, 160, 76, "ENTER  YOUR  NAME:", c_yellow);
        fb_fill(56, 96, 208, 16, c_black);
        fb_rect(56, 96, 208, 16, c_lblue);
        text_draw(&font, 60, 98, name, c_white);
        if (((SDL_GetTicks() - t0) / 300) & 1)
            fb_fill(60 + text_width(&font, name), 107, 5, 2, c_white);
        present(); SDL_Delay(10);
    }
    SDL_StopTextInput();
    for (i = 9; i > pos; i--) records[t][i] = records[t][i - 1];
    memset(&records[t][pos], 0, sizeof(Rec));
    snprintf(records[t][pos].name, sizeof(records[t][pos].name), "%s", name);
    records[t][pos].score = sc;
    rec_save();
    return pos;
}

/* ================================================================== */
/* Pantalla de seleccion de dimension (modo texto en el original)      */
static int select_dimension(void)
{
    Input in;
    int sel = dim == 4 ? 1 : 0;
    pal_copy(g_pal, pal_dos);
    g_fade = 256;
    while (pump(&in)) {
        int i;
        if (in.key == SDLK_UP || in.key == SDLK_LEFT) sel = 0;
        if (in.key == SDLK_DOWN || in.key == SDLK_RIGHT) sel = 1;
        if (in.key == SDLK_3 || in.key == SDLK_KP_3) { dim = 3; return 1; }
        if (in.key == SDLK_4 || in.key == SDLK_KP_4) { dim = 4; return 1; }
        if (in.key == SDLK_RETURN || in.key == SDLK_KP_ENTER || in.key == SDLK_SPACE) { dim = sel ? 4 : 3; return 1; }
        if (in.key == SDLK_ESCAPE) return 0;
        if (in.click == 1) {
            for (i = 0; i < 2; i++)
                if (in.cx >= 134 && in.cx < 186 && in.cy >= 84 + i * 13 && in.cy < 97 + i * 13) {
                    dim = i ? 4 : 3; return 1;
                }
        }
        if (mouse_x >= 134 && mouse_x < 186 && mouse_y >= 84 && mouse_y < 110) sel = mouse_y >= 97;
        fb_clear(0);
        fb_fill(128, 76, 64, 42, 1);
        fb_rect(131, 79, 58, 36, 11);
        fb_rect(133, 81, 54, 32, 11);
        for (i = 0; i < 2; i++) {
            if (i == sel) fb_fill(135, 84 + i * 13, 50, 12, 7);
            text_draw_center(&font, 160, 84 + i * 13, i ? "4 x 4" : "3 x 3", i == sel ? 14 : 11);
        }
        fb_fill(0, 170, 320, 12, 3);
        text_draw_center(&font, 160, 171, "SELECT PUZZLE DIMENSION", 14);
        present(); SDL_Delay(10);
    }
    return 0;
}

static void intro(void)
{
    /* Young Genius */
    fb_clear(0);
    pal_copy(g_pal, pal_young);
    img_blit(&im_young, 0, 0);
    g_fade = 0; fade_to(256, 400); wait_or_click(1800); fade_to(0, 400);
    if (g_quit) return;
    /* "15 X 15" + copyright */
    fb_clear(0);
    pal_copy(g_pal, pal_label);
    img_blit(&im_l1, 40, 80);
    img_blit(&im_l3, 40, 100);
    img_blit(&im_copy, 30, 178);
    snd_play(&sn_l);
    fade_to(256, 500); wait_or_click(2600); fade_to(0, 500);
}

/* ================================================================== */
/* Logica del rompecabezas                                             */
static int ntiles(void) { return dim * dim; }

static void shuffle(void)
{
    int n = dim, i, last = -1, moves = 40 * n * n, solved;
    for (i = 0; i < n * n; i++) board[i] = i;
    empty_pos = n * n - 1;
    do {
        for (i = 0; i < moves; i++) {
            int cand[4], nc = 0, ex = empty_pos % n, ey = empty_pos / n, p;
            if (ex > 0) cand[nc++] = empty_pos - 1;
            if (ex < n - 1) cand[nc++] = empty_pos + 1;
            if (ey > 0) cand[nc++] = empty_pos - n;
            if (ey < n - 1) cand[nc++] = empty_pos + n;
            do p = cand[rand() % nc]; while (p == last && nc > 1);
            board[empty_pos] = board[p];
            board[p] = n * n - 1;
            last = empty_pos;
            empty_pos = p;
        }
        solved = 1;
        for (i = 0; i < n * n; i++) if (board[i] != i) solved = 0;
    } while (solved);
}

static int is_solved(void)
{
    int i;
    for (i = 0; i < ntiles(); i++) if (board[i] != i) return 0;
    return 1;
}

static void start_game(void)
{
    shuffle();
    score = dim == 3 ? 499 : 999;
    mode = M_PLAY;
    t_score = t_action = SDL_GetTicks();
    sage_out = 0;
    slide_tile = -1;
}

/* mover la ficha de la posicion p a la casilla vacia (si es vecina) */
static int try_move(int p)
{
    int n = dim, ex = empty_pos % n, ey = empty_pos / n, px = p % n, py = p / n;
    if (p < 0 || p >= n * n || p == empty_pos) return 0;
    if (abs(ex - px) + abs(ey - py) != 1) return 0;
    board[empty_pos] = board[p];
    board[p] = n * n - 1;
    slide_tile = board[empty_pos];
    slide_from = p;
    slide_to = empty_pos;
    slide_t0 = SDL_GetTicks();
    empty_pos = p;
    if (score > 0) score--;
    snd_play(&sn_key);
    if (is_solved()) {
        mode = M_SOLVED;
        solved_t = SDL_GetTicks();
        slide_tile = -1;
        snd_play(&sn_din);
    }
    return 1;
}

/* En el original, tras ~13.5 s sin actividad el sabio sale del retrato,
 * empuja una ficha vecina hacia el hueco y se queda parado en el nuevo
 * hueco cambiando de pose hasta que el jugador vuelve a mover el raton. */
static void sage_comes_out(Uint32 now)
{
    int n = dim, ex = empty_pos % n, ey = empty_pos / n, cand[4], nc = 0, p;
    if (ex > 0) cand[nc++] = empty_pos - 1;
    if (ex < n - 1) cand[nc++] = empty_pos + 1;
    if (ey > 0) cand[nc++] = empty_pos - n;
    if (ey < n - 1) cand[nc++] = empty_pos + n;
    p = cand[rand() % nc];
    board[empty_pos] = board[p];
    board[p] = n * n - 1;
    if (is_solved()) {          /* nunca resolverle el rompecabezas al jugador */
        board[p] = board[empty_pos];
        board[empty_pos] = n * n - 1;
    } else {
        empty_pos = p;
        snd_play(&sn_key);
    }
    sage_out = 1;
    sage_pose = 6;
    sage_next = now + 1500 + (Uint32)(rand() % 1000);
}

/* ================================================================== */
/* Dibujo de la pantalla principal                                    */
static void draw_digits2(int x, int y, int v)
{
    img_blit(&im_dig[(v / 10) % 10], x, y);
    img_blit(&im_dig[v % 10], x + 8, y);
}

static void draw_score_box(int cx, int cy)
{
    int w = 3 * 8 + 5, h = 15, x = cx - w / 2, y = cy - h / 2;
    fb_fill(x, y, w, h, c_lcd);
    fb_rect(x, y, w, h, c_line);
    img_blit(&im_dig[(score / 100) % 10], x + 3, y + 2);
    img_blit(&im_dig[(score / 10) % 10], x + 11, y + 2);
    img_blit(&im_dig[score % 10], x + 19, y + 2);
}

static void cell_xy(int pos, int *x, int *y)
{
    int tw = PIC_W / dim, th = PIC_H / dim;
    *x = PIC_X + (pos % dim) * tw;
    *y = PIC_Y + (pos / dim) * th;
}

static void draw_tile(int tile, int x, int y)
{
    int tw = PIC_W / dim, th = PIC_H / dim;
    img_blit_part(&im_page[vol][page], (tile % dim) * tw, (tile / dim) * th, tw, th, x, y);
}

/* Poses del sabio fuera del retrato, medidas en el original (DOSBox):
 * usa A1, A2, A6, A8 y A9 al azar, cambiando cada 0.4-2.5 s; empieza con A6. */
static void sage_update(Uint32 now)
{
    static const int poses[] = { 1, 2, 6, 8, 9 };
    if (now < sage_next) return;
    {
        int p;
        do p = poses[rand() % 5]; while (p == sage_pose);
        sage_pose = p;
    }
    sage_next = now + 400 + (Uint32)(rand() % 2100);
}

static const Image *sage_frame(Uint32 now, int cheering)
{
    static const int cheer_seq[] = { 4, 9, 4, 8 };
    if (cheering) return &im_a[cheer_seq[(now / 300) % 4]];
    return &im_a[sage_pose];
}

static void draw_portrait(Uint32 now)
{
    fb_fill(254, 59, 54, 65, c_black);
    if (mode == M_COVER) {
        img_blit(&im_a[2], 260, 60);
        return;
    }
    if (mode == M_SOLVED && now - solved_t < 4000) {
        const Image *f = sage_frame(now, 1);
        img_blit(f, 254 + (54 - f->w) / 2, 124 - f->h);
        return;
    }
    if (!sage_out) {
        img_blit_part(&im_a[2], 0, 0, im_a[2].w, 14, 260, 60);
        img_blit(&im_hands, 257, 72);
    }
    fb_hline(254, 78, 54, c_line);
    img_blit_scaled_down(&im_page[vol][page], 4, 254, 79);
}

static void draw_board(Uint32 now)
{
    int i, x, y, tw = PIC_W / dim, th = PIC_H / dim;
    if (mode == M_COVER) { img_blit(&im_page[vol][0], PIC_X, PIC_Y); return; }
    if (mode == M_PREVIEW) { fb_fill(PIC_X, PIC_Y, PIC_W, PIC_H, c_black); return; }
    if (mode == M_SOLVED) { img_blit(&im_page[vol][page], PIC_X, PIC_Y); return; }
    for (i = 0; i < ntiles(); i++) {
        cell_xy(i, &x, &y);
        if (i == empty_pos || (slide_tile >= 0 && i == slide_to)) {
            fb_fill(x, y, tw, th, c_black);
            continue;
        }
        draw_tile(board[i], x, y);
    }
    cell_xy(empty_pos, &x, &y);
    if (sage_out) {
        const Image *f = sage_frame(now, 0);
        int sh = f->h > th ? th : f->h;
        int ox = (f == &im_a[8]) ? -6 : 0;   /* A8 tiene el brazo extendido a la izquierda */
        img_blit_part(f, 0, f->h - sh, f->w, sh, x + (tw - f->w) / 2 + ox, y + th - sh);
    } else {
        draw_score_box(x + tw / 2, y + th / 2);
    }
    if (slide_tile >= 0) {
        int fx, fy, tx, ty, k = (int)(now - slide_t0);
        if (k >= 90) { slide_tile = -1; cell_xy(slide_to, &tx, &ty); draw_tile(board[slide_to], tx, ty); }
        else {
            cell_xy(slide_from, &fx, &fy); cell_xy(slide_to, &tx, &ty);
            draw_tile(slide_tile, fx + (tx - fx) * k / 90, fy + (ty - fy) * k / 90);
        }
    }
}

/* Botones: 0 vol-, 1 vol+, 2 pag-, 3 pag+, 4 b1, 5 b2, 6 b3, 7 volver, 8 sonido, 9 stop */
static const SDL_Rect btn[10] = {
    {251, 42, 20, 12}, {291, 42, 20, 12}, {251, 130, 20, 12}, {291, 130, 20, 12},
    {256, 148, 20, 12}, {256, 162, 20, 12}, {256, 176, 20, 12},
    {281, 147, 26, 12}, {281, 161, 26, 12}, {281, 175, 26, 15}
};

static void draw_main(Uint32 now)
{
    int i;
    img_blit(&im_fon, 0, 0);
    for (i = 1; i < 3; i++) img_blit(&im_book, 263 + 5 * i, 18);   /* libros 2 y 3 */
    draw_digits2(272, 42, vol + 1);
    draw_digits2(272, 130, page);
    draw_portrait(now);
    draw_board(now);
    if (press_btn >= 0 && now < press_until) {
        const SDL_Rect *r = &btn[press_btn];
        if (press_btn == 0 || press_btn == 2) img_blit(&im_key[4], r->x, r->y);
        else if (press_btn == 1 || press_btn == 3) img_blit(&im_key[5], r->x, r->y);
        else if (press_btn <= 6) img_blit(&im_key[6], r->x, r->y);
        else fb_rect(r->x, r->y, r->w, r->h, c_line);
    }
    if (!snd_enabled()) {   /* altavoz tachado */
        int k;
        for (k = 0; k < 9; k++) {
            g_fb[(163 + k) * SCR_W + 289 + k] = c_line;
            g_fb[(171 - k) * SCR_W + 289 + k] = c_line;
        }
    }
}

static void enter_main(void)
{
    pal_copy(g_pal, pal_new);
    draw_main(SDL_GetTicks());
    g_fade = 0;
    fade_to(256, 400);
}

static void set_selection(int nvol, int npage)
{
    if (nvol < 0) nvol = 2;
    if (nvol > 2) nvol = 0;
    if (npage < 0) npage = 5;
    if (npage > 5) npage = 0;
    vol = nvol; page = npage;
    mode = page == 0 ? M_COVER : M_PREVIEW;
    sage_out = 0;
    slide_tile = -1;
}

static void on_button(int b)
{
    press_btn = b;
    press_until = SDL_GetTicks() + 150;
    switch (b) {
    case 0: set_selection(vol - 1, 0); break;
    case 1: set_selection(vol + 1, 0); break;
    case 2: set_selection(vol, page - 1); break;
    case 3: set_selection(vol, page + 1); break;
    case 4: if (page > 0) start_game(); break;
    case 5: show_topten(-1); break;
    case 6: show_credits(); break;
    case 9: g_quit = 1; break;
    case 8: snd_set_enabled(!snd_enabled()); break;
    }
    if (b != 8) snd_play(&sn_key);
}

/* Devuelve 1 = salir del programa, 0 = volver a elegir dimension */
static int main_loop(void)
{
    Input in;
    int recorded = 0;
    enter_main();
    while (pump(&in)) {
        Uint32 now = SDL_GetTicks();
        int i;
        if (in.click == 1 || in.key) { t_action = now; sage_out = 0; }
        if (in.click == 1) {
            int hit = -1;
            for (i = 0; i < 10; i++)
                if (in.cx >= btn[i].x && in.cx < btn[i].x + btn[i].w &&
                    in.cy >= btn[i].y && in.cy < btn[i].y + btn[i].h) hit = i;
            if (hit == 7) { snd_play(&sn_key); fade_to(0, 300); return 0; }
            if (hit >= 0) { on_button(hit); if (hit == 4) recorded = 0; }
            else if (mode == M_PLAY && in.cx >= PIC_X && in.cx < PIC_X + PIC_W &&
                     in.cy >= PIC_Y && in.cy < PIC_Y + PIC_H) {
                int cx = (in.cx - PIC_X) / (PIC_W / dim), cy = (in.cy - PIC_Y) / (PIC_H / dim);
                try_move(cy * dim + cx);
            }
        }
        switch (in.key) {
        case SDLK_ESCAPE: g_quit = 1; break;
        case SDLK_F2: case SDLK_n: if (page > 0) { start_game(); recorded = 0; } break;
        case SDLK_m: snd_set_enabled(!snd_enabled()); break;
        case SDLK_t: show_topten(-1); break;
        case SDLK_F9:   /* modo demostracion: deja el rompecabezas a un movimiento de resolverse */
            if (mode == M_PLAY) {
                int k;
                for (k = 0; k < ntiles(); k++) board[k] = k;
                board[ntiles() - 1] = ntiles() - 2;
                board[ntiles() - 2] = ntiles() - 1;
                empty_pos = ntiles() - 2;
            }
            break;
        case SDLK_PAGEUP: set_selection(vol, page - 1); break;
        case SDLK_PAGEDOWN: set_selection(vol, page + 1); break;
        case SDLK_HOME: set_selection(vol - 1, 0); break;
        case SDLK_END: set_selection(vol + 1, 0); break;
        }
        if (mode == M_PLAY) {   /* las flechas empujan una ficha hacia el hueco */
            int ex = empty_pos % dim, ey = empty_pos / dim;
            if (in.key == SDLK_UP && ey < dim - 1) try_move(empty_pos + dim);
            if (in.key == SDLK_DOWN && ey > 0) try_move(empty_pos - dim);
            if (in.key == SDLK_LEFT && ex < dim - 1) try_move(empty_pos + 1);
            if (in.key == SDLK_RIGHT && ex > 0) try_move(empty_pos - 1);
        }
        if (mode == M_PLAY) {
            while (now - t_score >= 1000) { t_score += 1000; if (score > 0) score--; }
            if (!sage_out && now - t_action > 13500) sage_comes_out(now);
            if (sage_out) sage_update(now);
        }
        if (mode == M_SOLVED && !recorded && now - solved_t > 2500) {
            int pos;
            recorded = 1;
            snd_play(&sn_arfa);
            pos = enter_record(score);
            if (pos >= 0) show_topten(pos);
            pal_copy(g_pal, pal_new);
        }
        draw_main(now);
        present();
        SDL_Delay(10);
    }
    return 1;
}

/* ================================================================== */
int main(int argc, char **argv)
{
    int i, window_scale = 3, fullscreen = 0;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--fullscreen") || !strcmp(argv[i], "-f")) fullscreen = 1;
        else if (!strncmp(argv[i], "--scale=", 8)) window_scale = atoi(argv[i] + 8);
        else if (!strcmp(argv[i], "--nosound")) snd_set_enabled(0);
        else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            printf("15 x 15 (port Win/Linux)\n  -f, --fullscreen   pantalla completa\n"
                   "  --scale=N          tamano de ventana (N x 320x240)\n  --nosound          sin sonido\n");
            return 0;
        }
    }
    if (window_scale < 1 || window_scale > 8) window_scale = 3;
    srand((unsigned)time(NULL));

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER) != 0) {
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
            fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
            return 1;
        }
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    win = SDL_CreateWindow(GAME_TITLE, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                           320 * window_scale, 240 * window_scale,
                           SDL_WINDOW_RESIZABLE | (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    if (!win) { fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError()); return 1; }
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) { fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError()); return 1; }
    /* VGA 320x200 con pixeles no cuadrados -> se muestra en proporcion 4:3 */
    SDL_RenderSetLogicalSize(ren, 320, 240);
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SCR_W, SCR_H);
    SDL_ShowCursor(SDL_DISABLE);
    {
        int on = snd_enabled();
        snd_init();
        snd_set_enabled(on);
    }

    load_all();
    rec_load();

    while (!g_quit) {
        if (!select_dimension()) break;
        intro();
        if (g_quit) break;
        set_selection(vol, page);
        if (main_loop()) break;
    }
    if (!g_quit || 1) { /* fundido final */
        g_quit = 0;
        fade_to(0, 300);
    }

    snd_quit();
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
