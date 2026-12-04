/*
 * snd.h - Efectos de sonido .SND (PCM de 8 bits con signo, ~11 kHz).
 * El original los enviaba a Sound Blaster / Covox / PC Speaker; aqui se
 * mezclan por software y se reproducen con SDL2.
 */
#ifndef SND_H
#define SND_H
#include <stdint.h>
#include <stddef.h>

typedef struct { int8_t *pcm; int len; } Sound;

int  snd_init(void);
void snd_quit(void);
int  snd_from_file(Sound *s, uint8_t *data, size_t len);  /* toma posesion */
void snd_free(Sound *s);
void snd_play(const Sound *s);
void snd_stop_all(void);
void snd_set_enabled(int on);
int  snd_enabled(void);

#endif
