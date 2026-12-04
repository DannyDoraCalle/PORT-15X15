/* nlarc.c - ver nlarc.h */
#include "nlarc.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Reimplementacion de la rutina de descifrado del directorio (PUZZLE.EXE 0x0A9A3):
 *   al = in;  bh = ah;  al -= dh;  bh ^= cl;  al -= bh;  ah = al;  dh += 0x0F
 * donde ah empieza en 0x11, dh en 0 y cl es el byte bajo del contador restante. */
static void nl_decrypt(const uint8_t *in, uint8_t *out, uint32_t len)
{
    uint16_t cx = (uint16_t)(len & 0xFFFF);
    int      hi = (int)(len >> 16);
    uint8_t  ah = 0x11, dh = 0;
    uint32_t i = 0;
    if (len == 0) return;
    for (;;) {
        uint8_t al = in[i];
        uint8_t bh = (uint8_t)(ah ^ (uint8_t)(cx & 0xFF));
        al = (uint8_t)(al - dh - bh);
        ah = al;
        dh = (uint8_t)(dh + 0x0F);
        out[i++] = al;
        cx--;
        if (cx == 0) {
            if (--hi < 0) break;
        }
    }
}

int nl_open(NLArchive *a, const uint8_t *data, size_t size)
{
    int i;
    uint32_t dirlen;
    uint8_t *dir;
    memset(a, 0, sizeof(*a));
    if (!data || size < 4 || data[0] != 'N' || data[1] != 'L') return 0;
    a->data  = data;
    a->size  = size;
    a->count = data[2] | (data[3] << 8);
    dirlen   = (uint32_t)a->count * 26u;
    if (4 + dirlen > size) return 0;
    dir = (uint8_t *)malloc(dirlen);
    a->entries = (NLEntry *)calloc((size_t)a->count, sizeof(NLEntry));
    if (!dir || !a->entries) { free(dir); free(a->entries); return 0; }
    nl_decrypt(data + 4, dir, dirlen);
    for (i = 0; i < a->count; i++) {
        const uint8_t *e = dir + i * 26;
        NLEntry *n = &a->entries[i];
        int k;
        for (k = 0; k < 12 && e[k]; k++) n->name[k] = (char)e[k];
        n->name[k] = 0;
        n->paras  = (uint16_t)(e[16] | (e[17] << 8));
        n->offset = (uint32_t)e[18] | ((uint32_t)e[19] << 8) | ((uint32_t)e[20] << 16) | ((uint32_t)e[21] << 24);
        n->packed = (uint32_t)e[22] | ((uint32_t)e[23] << 8) | ((uint32_t)e[24] << 16) | ((uint32_t)e[25] << 24);
    }
    free(dir);
    return 1;
}

void nl_close(NLArchive *a)
{
    free(a->entries);
    memset(a, 0, sizeof(*a));
}

static int name_eq(const char *a, const char *b)
{
    while (*a && *b) {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == *b;
}

/* LZSS (Haruhiko Okumura) tal como lo implementa PUZZLE.EXE en 0x0B926:
 * ventana circular de 4096 bytes inicializada a 0, posicion inicial 0xFEE,
 * byte de banderas leido LSB primero (1 = literal, 0 = referencia de 2 bytes:
 * pos = b1 | (b2 & 0xF0) << 4, largo = (b2 & 0x0F) + 3).
 * El flujo de entrada esta negado bit a bit (lodsw / not ax). */
static size_t lzss_decode(const uint8_t *src, size_t n, uint8_t *out, size_t outmax)
{
    uint8_t  ring[4096];
    unsigned r = 0xFEE, flags = 0;
    size_t   i = 0, o = 0;
    memset(ring, 0, sizeof(ring));
#define GETB() ((uint8_t)~src[i++])
    while (i < n && o < outmax) {
        flags >>= 1;
        if (!(flags & 0x100)) {
            flags = GETB() | 0xFF00u;
            if (i >= n) break;
        }
        if (flags & 1) {
            uint8_t c = GETB();
            out[o++] = c;
            ring[r] = c; r = (r + 1) & 0xFFF;
        } else {
            unsigned b1, b2, pos, len, k;
            if (i + 1 >= n) break;
            b1 = GETB(); b2 = GETB();
            pos = b1 | ((b2 & 0xF0u) << 4);
            len = (b2 & 0x0Fu) + 3;
            for (k = 0; k < len && o < outmax; k++) {
                uint8_t c = ring[(pos + k) & 0xFFF];
                out[o++] = c;
                ring[r] = c; r = (r + 1) & 0xFFF;
            }
        }
    }
#undef GETB
    return o;
}

uint8_t *nl_load(const NLArchive *a, const char *name, size_t *out_len)
{
    int i;
    for (i = a->count - 1; i >= 0; i--) {   /* el original busca desde el final */
        const NLEntry *e = &a->entries[i];
        if (name_eq(e->name, name)) {
            size_t max = (size_t)e->paras * 16u;
            uint8_t *buf;
            if ((size_t)e->offset + e->packed > a->size) return NULL;
            buf = (uint8_t *)malloc(max ? max : 1);
            if (!buf) return NULL;
            max = lzss_decode(a->data + e->offset, e->packed, buf, max);
            if (out_len) *out_len = max;
            return buf;
        }
    }
    return NULL;
}
