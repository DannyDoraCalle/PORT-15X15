/*
 * nlarc.h - Lector de archivos contenedores "NL" de NIKITA Ltd. (puzlib, puzN.dat)
 *
 * Formato (obtenido por ingenieria inversa de PUZZLE.EXE, Borland C++ 1991):
 *   +0  "NL"            firma
 *   +2  uint16 count    numero de entradas
 *   +4  count * 26 bytes directorio CIFRADO (rutina en 0x0A9A3 del ejecutable)
 *       cada entrada:  char  name[12]   (8.3, terminado en 0)
 *                      uint32 fecha/hora DOS
 *                      uint16 tamano descomprimido en parrafos (x16)
 *                      uint32 desplazamiento en el archivo
 *                      uint32 tamano comprimido
 *   datos: LZSS (Okumura, ventana 4096, r=0xFEE) con cada byte negado (NOT)
 *          (rutina en 0x0B926 del ejecutable)
 */
#ifndef NLARC_H
#define NLARC_H
#include <stddef.h>
#include <stdint.h>

typedef struct {
    char     name[13];
    uint16_t paras;
    uint32_t offset;
    uint32_t packed;
} NLEntry;

typedef struct {
    const uint8_t *data;
    size_t         size;
    int            count;
    NLEntry       *entries;
} NLArchive;

int      nl_open(NLArchive *a, const uint8_t *data, size_t size);
void     nl_close(NLArchive *a);
/* Devuelve un bufer (malloc) con el recurso descomprimido, o NULL. */
uint8_t *nl_load(const NLArchive *a, const char *name, size_t *out_len);

#endif
