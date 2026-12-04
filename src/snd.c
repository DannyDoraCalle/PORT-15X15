/* snd.c - ver snd.h */
#include "snd.h"
#include <SDL.h>
#include <stdlib.h>
#include <string.h>

#define SND_RATE 11025
#define NCHAN    4

static SDL_AudioDeviceID dev;
static struct { const Sound *s; int pos; } chan[NCHAN];
static int enabled = 1;

static void SDLCALL mix_cb(void *ud, Uint8 *stream, int len)
{
    Sint16 *out = (Sint16 *)stream;
    int n = len / 2, i, c;
    (void)ud;
    for (i = 0; i < n; i++) {
        int acc = 0;
        for (c = 0; c < NCHAN; c++) {
            if (chan[c].s && chan[c].pos < chan[c].s->len) {
                acc += chan[c].s->pcm[chan[c].pos++] * 192;
                if (chan[c].pos >= chan[c].s->len) chan[c].s = NULL;
            }
        }
        if (acc > 32767) acc = 32767;
        if (acc < -32768) acc = -32768;
        out[i] = (Sint16)acc;
    }
}

int snd_init(void)
{
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = SND_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 512;
    want.callback = mix_cb;
    dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (!dev) return 0;
    SDL_PauseAudioDevice(dev, 0);
    return 1;
}

void snd_quit(void)
{
    if (dev) SDL_CloseAudioDevice(dev);
    dev = 0;
}

/* Formato .SND: uint16 tamano total, 6 bytes de cabecera, muestras int8. */
int snd_from_file(Sound *s, uint8_t *data, size_t len)
{
    memset(s, 0, sizeof(*s));
    if (!data || len <= 8) { free(data); return 0; }
    s->len = (int)(len - 8);
    s->pcm = (int8_t *)malloc((size_t)s->len);
    if (!s->pcm) { free(data); return 0; }
    memcpy(s->pcm, data + 8, (size_t)s->len);
    free(data);
    return 1;
}

void snd_free(Sound *s) { free(s->pcm); memset(s, 0, sizeof(*s)); }

void snd_play(const Sound *s)
{
    int c, best = 0;
    if (!dev || !enabled || !s || !s->pcm) return;
    SDL_LockAudioDevice(dev);
    for (c = 0; c < NCHAN; c++) if (!chan[c].s) { best = c; break; }
    chan[best].s = s;
    chan[best].pos = 0;
    SDL_UnlockAudioDevice(dev);
}

void snd_stop_all(void)
{
    int c;
    if (!dev) return;
    SDL_LockAudioDevice(dev);
    for (c = 0; c < NCHAN; c++) chan[c].s = NULL;
    SDL_UnlockAudioDevice(dev);
}

void snd_set_enabled(int on) { enabled = on; if (!on) snd_stop_all(); }
int  snd_enabled(void) { return enabled; }
