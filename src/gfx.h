/*
 * gfx.h - Emulacion del modo VGA 13h (320x200, 256 colores) y de los
 *         formatos graficos de NIKITA: NGB (imagenes RLE), NGF (fuentes), PAL.
 */
#ifndef GFX_H
#define GFX_H
#include <stdint.h>
#include <stddef.h>

#define SCR_W 320
#define SCR_H 200

extern uint8_t g_fb[SCR_W * SCR_H];   /* "memoria de video" A000:0000 */
extern uint8_t g_pal[768];            /* paleta actual, RGB de 8 bits */

/* Imagen NGB decodificada. mask[i]=1 si el pixel esta definido. */
typedef struct {
    int x, y, w, h;          /* x,y = posicion guardada en la cabecera */
    uint8_t *px;
    uint8_t *mask;
} Image;

typedef struct {
    int xoff, top, w, h, adv;
    const uint8_t *rows;     /* 1 bit por pixel, MSB primero */
} Glyph;

typedef struct {
    uint8_t *data;
    Glyph    g[256];
    int      height;
} Font;

int  ngb_decode(const uint8_t *data, size_t len, Image *img);
void img_free(Image *img);
void img_blit(const Image *img, int dx, int dy);
void img_blit_part(const Image *img, int sx, int sy, int w, int h, int dx, int dy);
/* Escala 1/k tomando el pixel central de cada bloque (miniaturas). */
void img_blit_scaled_down(const Image *img, int k, int dx, int dy);

int  ngf_load(Font *f, uint8_t *data, size_t len);   /* toma posesion de data */
void font_free(Font *f);
int  text_width(const Font *f, const char *s);
void text_draw(const Font *f, int x, int y, const char *s, uint8_t color);
void text_draw_center(const Font *f, int cx, int y, const char *s, uint8_t color);

void pal_from_vga(const uint8_t *pal6);     /* paleta de 6 bits (archivo .PAL) */
void pal_copy(uint8_t *dst, const uint8_t *src);
int  pal_nearest(const uint8_t *pal, int r, int g, int b);

void fb_clear(uint8_t c);
void fb_fill(int x, int y, int w, int h, uint8_t c);
void fb_rect(int x, int y, int w, int h, uint8_t c);
void fb_hline(int x, int y, int w, uint8_t c);

#endif
