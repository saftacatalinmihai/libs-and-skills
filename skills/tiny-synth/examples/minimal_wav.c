/* minimal_wav.c - one effect and a bar of music from tiny_synth.h, written to a WAV and measured.
   cc -std=c89 -I<folder of tiny_synth.h> minimal_wav.c -lm && ./a.out out.wav */
#include <stdio.h>

#define TINY_SYNTH_IMPLEMENTATION
#include "tiny_synth.h"

#define RATE   44100u
#define CHUNK  2048u
#define CHUNKS 80u

enum { BUS_EFFECTS, BUS_MUSIC };

/*    wave      hz    hz_end attack  life   volume cutoff delay  pan */
static const TsNote COIN[] = {
    { TS_BELL,  1568, 0,     0.002f, 0.28f, 0.20f, 0,     0,     0 },
    { TS_BELL,  2093, 0,     0.002f, 0.35f, 0.18f, 0,     0.06f, 0 } };

static TsSynth synth;                   /* too large for the stack */
static TsS16 samples[CHUNK * 2u];       /* left, right, left, right */

static void music_step(TsU32 step, float delay)
{
    static const int MINOR[7] = { 0, 2, 3, 5, 7, 8, 10 };
    static const int DEGREES[8] = { 0, 2, 4, 7, 4, 2, 5, 4 };
    TsNote n = { TS_PLUCK, 0, 0, 0.003f, 1.0f, 0.2f, 0, 0, 0 };
    n.hz = ts_midi_hz(ts_scale_midi(MINOR, 7, 57, DEGREES[step % 8u]));
    n.delay = delay;                    /* this puts the step on its exact sample */
    ts_play(&synth, &n, 1, BUS_MUSIC, 1, 1, 0);
}

int main(int argc, char **argv)
{
    unsigned char header[TS_WAV_HEADER_BYTES];
    TsClock clock;
    TsU32 chunk, i;
    int peak = 0;
    FILE *out = fopen(argc > 1 ? argv[1] : "minimal.wav", "wb");
    if (out == NULL) { perror("wav"); return 1; }

    if (!ts_synth_init(&synth, RATE)) return 1;
    ts_clock_init(&clock, RATE, 100, 2);
    ts_wav_header(header, RATE, CHUNK * CHUNKS);
    fwrite(header, 1, sizeof header, out);

    if (ts_play(&synth, COIN, sizeof COIN / sizeof *COIN, BUS_EFFECTS, 1, 1, 0) != 2u) return 1;
    for (chunk = 0; chunk < CHUNKS; chunk++)
    {
        TsU32 step;
        float delay;
        while (ts_clock_next(&clock, CHUNK, &step, &delay)) music_step(step, delay);
        ts_render_s16(&synth, samples, CHUNK);
        for (i = 0; i < CHUNK * 2u; i++)
        {
            int size = samples[i] < 0 ? -samples[i] : samples[i];
            if (size > peak) peak = size;
        }
        fwrite(samples, sizeof samples[0], CHUNK * 2u, out);        /* a WAV is little-endian, as this machine should be */
    }
    if (fclose(out) != 0) { perror("wav"); return 1; }
    printf("minimal_wav: %.1f seconds, peak %.2f\n", (double)CHUNK * CHUNKS / RATE, peak / 32767.0);
    return peak == 0;
}
