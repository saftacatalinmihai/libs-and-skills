/* render_wav.c - writes a tour of tiny_synth.h to a WAV file: every effect, then the tune, then the
   tune in the rain. Needs no sound card.   render_wav out.wav */
#include <stdio.h>

#define TINY_SYNTH_IMPLEMENTATION
#include "tiny_synth.h"
#include "sounds.h"

#define RATE  44100u
#define CHUNK 1024u

static TsSynth synth;

static void render(FILE *file, TsClock *clock, float seconds)
{
    static TsS16 samples[CHUNK * 2u];
    static unsigned char bytes[CHUNK * 4u];
    TsU32 left = (TsU32)(seconds * (float)RATE), i;
    while (left)
    {
        TsU32 frames = left < CHUNK ? left : CHUNK;
        if (clock) tune_update(&synth, clock, frames);
        ts_render_s16(&synth, samples, frames);
        for (i = 0; i < frames * 2u; i++)
        {   /* WAV is little-endian whatever this machine is */
            unsigned int s = (unsigned int)samples[i] & 65535u;
            bytes[i * 2u] = (unsigned char)(s & 255u);
            bytes[i * 2u + 1u] = (unsigned char)(s >> 8);
        }
        fwrite(bytes, 4, frames, file);
        left -= frames;
    }
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "tiny_synth.wav";
    unsigned char header[TS_WAV_HEADER_BYTES];
    TsClock clock;
    TsU32 i, frames;
    long size;
    int failed;
    FILE *file = fopen(path, "wb");
    if (!file) { fprintf(stderr, "can't write %s\n", path); return 1; }

    ts_synth_init(&synth, RATE);
    synth.bus[BUS_MUSIC].echo = 0.35f;
    ts_wav_header(header, RATE, 0);
    fwrite(header, 1, sizeof header, file);

    for (i = 0; i < EXAMPLE_SOUND_COUNT; i++)
    {
        ts_play(&synth, EXAMPLE_SOUNDS[i].notes, EXAMPLE_SOUNDS[i].count, BUS_EFFECTS, 1, 1, 0);
        render(file, NULL, i + 1u == EXAMPLE_SOUND_COUNT ? 2.6f : 1.3f);
    }
    ts_clock_init(&clock, RATE, 88, 4);
    render(file, &clock, 22);
    ts_play(&synth, SOUND_RAIN, 4, BUS_WEATHER, 1, 1, 0);
    render(file, &clock, 9);
    ts_bus_stop(&synth, BUS_WEATHER, 3);
    ts_bus_stop(&synth, BUS_MUSIC, 3);
    render(file, NULL, 4);

    /* the length is known now, so write the header again */
    size = ftell(file);
    frames = size > (long)sizeof header ? (TsU32)((size - (long)sizeof header) / 4) : 0;
    ts_wav_header(header, RATE, frames);
    rewind(file);
    fwrite(header, 1, sizeof header, file);
    failed = ferror(file) != 0;
    failed |= fclose(file) != 0;
    if (failed) { fprintf(stderr, "writing %s failed\n", path); return 1; }
    printf("%s: %.1f seconds\n", path, (double)frames / RATE);
    return 0;
}
