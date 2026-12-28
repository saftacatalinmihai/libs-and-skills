/* Renders every tune and every effect without a loudspeaker and measures them; with a folder name it also writes wav files. */
#include <stdio.h>
#include <stdlib.h>
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include "../src/base.h"
#include "../src/data.h"
#include "../src/place.h"
#include "../src/wire.h"
#include "../src/link.h"
#include "../src/hall.h"
#include "../src/store.h"
#include "../src/bot.h"
#include "../src/client/gfx.h"
#include "../src/client/shapes.h"
#include "../src/client/parts.h"
#include "../src/client/actors.h"
#include "../src/client/scene.h"
#include "../src/client/app.h"
#include "../src/client/fx.h"
#include "../src/client/sound.h"

static int measure(const char *what, const short *b, U32 frames, const char *folder, U32 n)
{
    U32 i, peak = 0, full = 0, k; double sum = 0;
    for (i = 0; i < frames * 2u; i++) { k = (U32)abs(b[i]); if (k > peak) peak = k; full += k >= 32700; sum += (double)b[i] * b[i]; }
    printf("%-10s peak %5.1f dB  loudness %6.1f dB  clipped %u\n", what, 20 * log10((peak + 0.01) / 32768.0), 10 * log10(sum / (frames * 2.0) / (32768.0 * 32768.0) + 1e-12), full);
    if (folder) { char path[300]; FILE *f; U32 h[11] = { 0x46464952u, 36 + frames * 4, 0x45564157u, 0x20746d66u, 16, 0x20001, RATE, RATE * 4, 0x100004, 0x61746164u, frames * 4 }; snprintf(path, sizeof path, "%s/%s%02u.wav", folder, what, n); f = fopen(path, "wb"); if (f) { fwrite(h, 1, 44, f); fwrite(b, 4, frames, f); fclose(f); } }
    return peak > 200 && full < frames / 1000u + 1u;
}
int main(int argc, char **argv)
{
    static Audio s; U32 z, k, i, frames = RATE * 24u, bad = 0; short *b = malloc(frames * 4u + SOUND_CHUNK * 4u); const char *folder = argc > 1 ? argv[1] : NULL;
    for (z = 0; z < ZONE_COUNT + 2u; z++)
    {
        const Song *t = &TUNES[z]; memset(&s, 0, sizeof s); s.sound_volume = 0.7f; s.music_volume = 0.5f; s.zone = z; s.menu = z == ZONE_COUNT + 1u; s.inside = z == ZONE_COUNT;
        for (k = 0; k + SOUND_CHUNK <= frames; k += SOUND_CHUNK) { s.beat += (double)SOUND_CHUNK / RATE; while (s.beat > 60.0 / t->bpm / 4) { s.beat -= 60.0 / t->bpm / 4; music_step(&s); } sound_mix(&s, b + k * 2u, SOUND_CHUNK); }
        bad += !measure("tune", b, k, folder, z);
    }
    for (i = 0; i < S_COUNT; i++)
    {
        memset(&s, 0, sizeof s); s.sound_volume = 0.7f; s.ready = 1; for (k = 0; k < S_COUNT; k++) s.last[k] = 9; sound_play(&s, i, 1, 0);
        for (k = 0; k + SOUND_CHUNK <= RATE * 2u; k += SOUND_CHUNK) sound_mix(&s, b + k * 2u, SOUND_CHUNK);
        bad += !measure(TextFormat("effect %02u", i), b, k, folder, i);
    }
    printf(bad ? "sound: %u of them are silent or clip\n" : "sound: all fine\n", bad); return bad != 0;
}
