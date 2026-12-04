/* gfx.c - ver gfx.h */
#include "gfx.h"
#include <stdlib.h>
#include <string.h>

uint8_t g_fb[SCR_W * SCR_H];
uint8_t g_pal[768];

static int rd16(const uint8_t *p) { return p[0] | (p[1] << 8); }

/*
 * NGB:  uint16 x1, y1, x2, y2, 0, modo(0x13)   + firma AB CD EF 01
 *       uint32 (contador interno del compresor, no se usa)
 *       por cada linea: pares (cuenta, color); el par 00 00 termina la linea.
 */
int ngb_decode(const uint8_t *data, size_t len, Image *img)
{
    size_t i;
    int x = 0, y = 0;
    memset(img, 0, sizeof(*img));
    if (len < 20) return 0;
    if (data[12] != 0xAB || data[13] != 0xCD || data[14] != 0xEF || data[15] != 0x01) return 0;
    img->x = rd16(data);
    img->y = rd16(data + 2);
    img->w = rd16(data + 4) - img->x + 1;
    img->h = rd16(data + 6) - img->y + 1;
    if (img->w <= 0 || img->h <= 0 || img->w > 1024 || img->h > 1024) return 0;
    img->px   = (uint8_t *)calloc((size_t)img->w * img->h, 1);
    img->mask = (uint8_t *)calloc((size_t)img->w * img->h, 1);
    if (!img->px || !img->mask) { img_free(img); return 0; }
    for (i = 20; i + 1 < len && y < img->h; i += 2) {
        int c = data[i], v = data[i + 1], k;
        if (c == 0 && v == 0) { y++; x = 0; continue; }
        for (k = 0; k < c; k++, x++) {
            if (x < img->w) {
                img->px[y * img->w + x] = (uint8_t)v;
                img->mask[y * img->w + x] = 1;
            }
        }
    }
    return 1;
}

void img_free(Image *img)
{
    free(img->px); free(img->mask);
    memset(img, 0, sizeof(*img));
}

void img_blit_part(const Image *img, int sx, int sy, int w, int h, int dx, int dy)
{
    int x, y;
    if (!img->px) return;
    for (y = 0; y < h; y++) {
        int ty = dy + y, iy = sy + y;
        if (ty < 0 || ty >= SCR_H || iy < 0 || iy >= img->h) continue;
        for (x = 0; x < w; x++) {
            int tx = dx + x, ix = sx + x, o;
            if (tx < 0 || tx >= SCR_W || ix < 0 || ix >= img->w) continue;
            o = iy * img->w + ix;
            if (img->mask[o]) g_fb[ty * SCR_W + tx] = img->px[o];
        }
    }
}

void img_blit(const Image *img, int dx, int dy)
{
    img_blit_part(img, 0, 0, img->w, img->h, dx, dy);
}

void img_blit_scaled_down(const Image *img, int k, int dx, int dy)
{
    int x, y, w = img->w / k, h = img->h / k;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            int ix = x * k + k / 2, iy = y * k + k / 2, tx = dx + x, ty = dy + y;
            if (tx < 0 || ty < 0 || tx >= SCR_W || ty >= SCR_H) continue;
            g_fb[ty * SCR_W + tx] = img->px[iy * img->w + ix];
        }
}

/*
 * NGF (fuentes):  tabla de desplazamientos uint16 en 0x0E + 2*c
 *   glifo: uint16 ?, xoff, alto_sobre_base, ancho, alto, avance; luego filas de bits.
 *   La fila superior del glifo queda en (11 - alto_sobre_base).
 */
int ngf_load(Font *f, uint8_t *data, size_t len)
{
    int c;
    memset(f, 0, sizeof(*f));
    f->data = data;
    f->height = 11;
    for (c = 33; c < 256; c++) {
        size_t o;
        if ((size_t)(0x10 + 2 * c) > len) break;
        o = (size_t)rd16(data + 0x0E + 2 * c);
        if (o == 0 || o + 12 > len) continue;
        f->g[c].xoff = rd16(data + o + 2);
        f->g[c].top  = 11 - rd16(data + o + 4);
        f->g[c].w    = rd16(data + o + 6);
        f->g[c].h    = rd16(data + o + 8);
        f->g[c].adv  = rd16(data + o + 10);
        f->g[c].rows = data + o + 12;
        if (o + 12 + (size_t)((f->g[c].w + 7) / 8) * f->g[c].h > len || f->g[c].w > 32 || f->g[c].h > 64)
            memset(&f->g[c], 0, sizeof(Glyph));
    }
    f->g[' '].adv = 6;
    return 1;
}

void font_free(Font *f) { free(f->data); memset(f, 0, sizeof(*f)); }

int text_width(const Font *f, const char *s)
{
    int w = 0;
    for (; *s; s++) {
        const Glyph *g = &f->g[(unsigned char)*s];
        w += g->adv ? g->adv : 6;
    }
    return w;
}

void text_draw(const Font *f, int x, int y, const char *s, uint8_t color)
{
    for (; *s; s++) {
        const Glyph *g = &f->g[(unsigned char)*s];
        int r, k, bpr = (g->w + 7) / 8;
        if (g->rows)
            for (r = 0; r < g->h; r++)
                for (k = 0; k < g->w; k++)
                    if (g->rows[r * bpr + k / 8] & (0x80 >> (k % 8))) {
                        int tx = x + g->xoff + k, ty = y + g->top + r;
                        if (tx >= 0 && ty >= 0 && tx < SCR_W && ty < SCR_H)
                            g_fb[ty * SCR_W + tx] = color;
                    }
        x += g->adv ? g->adv : 6;
    }
}

void text_draw_center(const Font *f, int cx, int y, const char *s, uint8_t color)
{
    text_draw(f, cx - text_width(f, s) / 2, y, s, color);
}

void pal_from_vga(const uint8_t *pal6)
{
    int i;
    for (i = 0; i < 768; i++) {
        int c = pal6[i] & 63;
        g_pal[i] = (uint8_t)((c << 2) | (c >> 4));
    }
}

void pal_copy(uint8_t *dst, const uint8_t *src) { memcpy(dst, src, 768); }

int pal_nearest(const uint8_t *pal, int r, int g, int b)
{
    int i, best = 0, bd = 1 << 30;
    for (i = 0; i < 256; i++) {
        int dr = pal[i * 3] - r, dg = pal[i * 3 + 1] - g, db = pal[i * 3 + 2] - b;
        int d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

void fb_clear(uint8_t c) { memset(g_fb, c, sizeof(g_fb)); }

void fb_fill(int x, int y, int w, int h, uint8_t c)
{
    int i, j;
    for (j = y; j < y + h; j++)
        for (i = x; i < x + w; i++)
            if (i >= 0 && j >= 0 && i < SCR_W && j < SCR_H) g_fb[j * SCR_W + i] = c;
}

void fb_hline(int x, int y, int w, uint8_t c) { fb_fill(x, y, w, 1, c); }

void fb_rect(int x, int y, int w, int h, uint8_t c)
{
    fb_fill(x, y, w, 1, c);
    fb_fill(x, y + h - 1, w, 1, c);
    fb_fill(x, y, 1, h, c);
    fb_fill(x + w - 1, y, 1, h, c);
}
