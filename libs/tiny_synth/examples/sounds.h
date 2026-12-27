/* sounds.h - a few effects and one tune for tiny_synth.h, shared by both examples. Copy and change. */
#ifndef TINY_SYNTH_EXAMPLE_SOUNDS_H
#define TINY_SYNTH_EXAMPLE_SOUNDS_H

#include "tiny_synth.h"

enum { BUS_EFFECTS, BUS_MUSIC, BUS_WEATHER };

/*    wave         hz     hz_end attack  life   volume cutoff  delay  pan */
static const TsNote SOUND_CLICK[] = {
    { TS_TRIANGLE, 900,   700,   0.002f, 0.05f, 0.25f, 0,      0,     0 } };
static const TsNote SOUND_COIN[] = {
    { TS_BELL,     1568,  0,     0.002f, 0.28f, 0.20f, 0,      0,     0 },
    { TS_BELL,     2093,  0,     0.002f, 0.35f, 0.18f, 0,      0.06f, 0 } };
static const TsNote SOUND_STEP[] = {
    { TS_NOISE,    0,     0,     0.004f, 0.07f, 0.30f, 660,    0,     0 } };
static const TsNote SOUND_HIT[] = {
    { TS_NOISE,    0,     0,     0.002f, 0.09f, 0.42f, 2500,   0,     0 },
    { TS_SINE,     190,   70,    0.002f, 0.13f, 0.50f, 0,      0,     0 } };
static const TsNote SOUND_BOOM[] = {
    { TS_SINE,     110,   32,    0.003f, 0.65f, 0.95f, 0,      0,     0 },
    { TS_NOISE,    0,     0,     0.004f, 0.60f, 0.55f, 740,    0,     0 },
    { TS_NOISE,    0,     0,     0.002f, 0.10f, 0.40f, 4900,   0,     0 } };
static const TsNote SOUND_HEAL[] = {
    { TS_BELL,     523,   0,     0.005f, 0.90f, 0.26f, 0,      0,     0 },
    { TS_BELL,     784,   0,     0.005f, 1.00f, 0.22f, 0,      0.09f, 0 },
    { TS_BELL,     1047,  0,     0.005f, 1.10f, 0.16f, 0,      0.18f, 0 } };
static const TsNote SOUND_SPLASH[] = {
    { TS_NOISE,    0,     0,     0.010f, 0.30f, 0.30f, 1560,   0,     0 },
    { TS_SINE,     420,   190,   0.004f, 0.16f, 0.20f, 0,      0.02f, 0 },
    { TS_SINE,     300,   620,   0.004f, 0.10f, 0.12f, 0,      0.14f, 0 } };
static const TsNote SOUND_LEVEL[] = {
    { TS_SAW,      147,   0,     0.020f, 1.30f, 0.14f, 980,    0,     0 },
    { TS_BELL,     294,   0,     0.003f, 1.80f, 0.20f, 0,      0,     0 },
    { TS_SAW,      220,   0,     0.020f, 1.20f, 0.14f, 980,    0.13f, 0 },
    { TS_BELL,     440,   0,     0.003f, 1.80f, 0.20f, 0,      0.13f, 0 },
    { TS_SAW,      294,   0,     0.020f, 1.10f, 0.14f, 980,    0.26f, 0 },
    { TS_BELL,     587,   0,     0.003f, 1.80f, 0.20f, 0,      0.26f, 0 },
    { TS_SAW,      370,   0,     0.020f, 1.00f, 0.14f, 980,    0.39f, 0 },
    { TS_BELL,     740,   0,     0.003f, 1.80f, 0.20f, 0,      0.39f, 0 } };

/* Held: a bright hiss on each side with a low patter under it. The bus volume is how hard it rains. */
static const TsNote SOUND_RAIN[] = {
    { TS_NOISE,    0,     0,     0.5f,   0,     0.045f, 3000,  0,    -1 },
    { TS_NOISE,    0,     0,     0.5f,   0,     0.045f, 3000,  0,     1 },
    { TS_NOISE,    0,     0,     0.5f,   0,     0.035f, 210,   0,    -1 },
    { TS_NOISE,    0,     0,     0.5f,   0,     0.035f, 210,   0,     1 } };

typedef struct ExampleSound { const char *name; const TsNote *notes; TsU32 count; } ExampleSound;
#define EXAMPLE_SOUND(name, notes) { name, notes, (TsU32)(sizeof (notes) / sizeof (notes)[0]) }
static const ExampleSound EXAMPLE_SOUNDS[] = {
    EXAMPLE_SOUND("click", SOUND_CLICK), EXAMPLE_SOUND("coin", SOUND_COIN),
    EXAMPLE_SOUND("step", SOUND_STEP),   EXAMPLE_SOUND("hit", SOUND_HIT),
    EXAMPLE_SOUND("boom", SOUND_BOOM),   EXAMPLE_SOUND("heal", SOUND_HEAL),
    EXAMPLE_SOUND("splash", SOUND_SPLASH), EXAMPLE_SOUND("level", SOUND_LEVEL)
};
#define EXAMPLE_SOUND_COUNT ((TsU32)(sizeof EXAMPLE_SOUNDS / sizeof EXAMPLE_SOUNDS[0]))

/* ---- the tune: D dorian, four chords, sixteen steps to a bar ---- */

static void tune_note(TsSynth *synth, TsU32 wave, int midi, float attack, float life,
                      float volume, float cutoff_hz, float delay, float pan)
{
    TsNote n;
    n.wave = wave; n.hz = ts_midi_hz(midi); n.hz_end = 0; n.attack = attack; n.life = life;
    n.volume = volume; n.cutoff_hz = cutoff_hz; n.delay = delay; n.pan = pan;
    ts_play(synth, &n, 1, BUS_MUSIC, 1, 1, 0);
}

static void tune_step(TsSynth *synth, const TsClock *clock, TsU32 step, float delay)
{
    static const int DORIAN[7] = { 0, 2, 3, 5, 7, 9, 10 };
    static const int CHORDS[4] = { 0, 5, 3, 4 };
    static const int PLUCKS[8] = { 0, 4, -1, 2, 9, -1, 7, -1 };      /* scale steps above the chord; -1 rests */
    static const int LEAD[4][8] = {                                  /* one every other step; -99 rests */
        { 7, -99, 9, 8, 7, -99, 4, -99 },  { 9, -99, -99, 8, 9, 11, -99, -99 },
        { 10, -99, 9, 7, 6, -99, 7, -99 }, { 8, -99, 6, -99, 4, -99, -99, -99 } };
    TsU32 at = step & 15u, bar = step >> 4;
    int chord = CHORDS[bar & 3u], i, degree;
    float beat = 60.0f / clock->bpm;

    if (at == 0)
    {
        for (i = 0; i < 3; i++)
            tune_note(synth, TS_SAW, ts_scale_midi(DORIAN, 7, 50, chord + i * 2), beat * 1.3f, beat * 5.0f, 0.10f, 320, delay, -0.5f + 0.5f * (float)i);
        tune_note(synth, TS_SINE, ts_scale_midi(DORIAN, 7, 38, chord), beat * 0.1f, beat * 4.2f, 0.28f, 0, delay, 0);
    }
    degree = PLUCKS[at & 7u];
    if (degree >= 0)
        tune_note(synth, TS_PLUCK, ts_scale_midi(DORIAN, 7, 50, chord + degree), 0.003f, 1.3f, 0.16f, 0, delay, at & 1u ? 0.4f : -0.4f);
    if (bar >= 2u && (at & 1u) == 0 && LEAD[bar & 3u][at / 2u] != -99)
        tune_note(synth, bar & 4u ? TS_BELL : TS_TRIANGLE, ts_scale_midi(DORIAN, 7, 50, LEAD[bar & 3u][at / 2u]), 0.02f, beat * 1.4f, 0.17f, 0, delay, 0.15f);
}

/* Call before rendering `frames`: it starts the notes that fall inside them. */
static void tune_update(TsSynth *synth, TsClock *clock, TsU32 frames)
{
    TsU32 step;
    float delay;
    while (ts_clock_next(clock, frames, &step, &delay)) tune_step(synth, clock, step, delay);
}

#endif
