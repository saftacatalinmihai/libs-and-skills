/*
 * synth_test.c - Standalone Dependable C89 tests for tiny_synth.h, no sound card needed
 *
 * Pitch and scales, the clock landing on exact samples, every wave being audible, sine tuning,
 * smooth starts and ends, stopping, voice limits, chunk sizes, bad numbers and the WAV header.
 */
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define TINY_SYNTH_IMPLEMENTATION
#include "tiny_synth.h"

#define RATE 44100u

static TsSynth synth, other;
static float out[RATE * 8u], again[RATE * 8u];   /* up to 4 seconds */

static TsNote note_make(TsU32 wave, float hz, float attack, float life, float volume)
{
    TsNote n;
    n.wave = wave; n.hz = hz; n.hz_end = 0; n.attack = attack; n.life = life;
    n.volume = volume; n.cutoff_hz = 0; n.delay = 0; n.pan = 0;
    return n;
}
static void dry(TsSynth *s, TsU32 rate)
{
    TsU32 i;
    assert(ts_synth_init(s, rate));
    for (i = 0; i < TS_BUSES; i++) s->bus[i].echo = 0;
}
static float peak(const float *samples, TsU32 frames)
{
    TsU32 i; float most = 0;
    for (i = 0; i < frames * 2u; i++) { float x = (float)fabs((double)samples[i]); assert(x <= 1.0f); if (x > most) most = x; }
    return most;
}
static float biggest_jump(const float *samples, TsU32 frames)
{
    TsU32 i; float most = 0;
    for (i = 1; i < frames; i++) { float x = (float)fabs((double)(samples[i * 2u] - samples[i * 2u - 2u])); if (x > most) most = x; }
    return most;
}
static TsU32 first_sound(const float *samples, TsU32 frames)
{
    TsU32 i;
    for (i = 0; i < frames; i++) if (samples[i * 2u] != 0.0f) return i;
    return frames;
}

static void test_pitch(void)
{
    static const int minor[7] = { 0, 2, 3, 5, 7, 8, 10 };
    assert(fabs((double)ts_midi_hz(69) - 440.0) < 0.001);
    assert(fabs((double)ts_midi_hz(60) - 261.6256) < 0.001);
    assert(ts_scale_midi(minor, 7, 57, 0) == 57);
    assert(ts_scale_midi(minor, 7, 57, 9) == 57 + 12 + 3);
    assert(ts_scale_midi(minor, 7, 57, -1) == 57 - 2);
    assert(ts_scale_midi(minor, 7, 57, -7) == 57 - 12);
    assert(ts_scale_midi(minor, 7, 57, -8) == 57 - 12 - 2);
    assert(ts_scale_midi(minor, 0, 57, 3) == 57);
}

/* 120 bpm and 4 steps a beat is a step every 5512.5 frames, whatever size the chunks are. */
static void test_clock(void)
{
    static const TsU32 chunks[3] = { 1u, 777u, 44100u };
    TsU32 c;
    for (c = 0; c < 3u; c++)
    {
        TsClock clock; TsU32 done = 0, step, expected = 0; float delay;
        ts_clock_init(&clock, RATE, 120, 4);
        while (done < RATE * 2u)
        {
            while (ts_clock_next(&clock, chunks[c], &step, &delay))
            {
                double at = (double)done + (double)delay * RATE;
                assert(step == expected);
                assert(fabs(at - 5512.5 * (double)expected) < 0.02);
                expected += 1;
            }
            done += chunks[c];
        }
        assert(expected == 16u || (done > RATE * 2u && expected == 17u));
    }
    {
        TsClock clock; TsU32 step; float delay;
        ts_clock_init(&clock, RATE, 0, 4);
        assert(!ts_clock_next(&clock, 100, &step, &delay));
        ts_clock_init(&clock, RATE, 1e30f, 4);   /* absurd, but it still ends */
        for (step = 0; ts_clock_next(&clock, 100, &step, &delay); ) {}
        assert(step == 99u);
    }
}

/* Every wave sounds, starts and ends without a click, and frees its voice. */
static void test_waves(void)
{
    TsU32 wave, rates[3], r;
    rates[0] = 22050u; rates[1] = 44100u; rates[2] = 48000u;
    for (r = 0; r < 3u; r++) for (wave = 0; wave < TS_WAVE_COUNT; wave++)
    {
        TsNote n = note_make(wave, 220, 0.01f, 0.5f, 0.5f);
        TsU32 frames = rates[r];
        dry(&synth, rates[r]);
        assert(ts_play(&synth, &n, 1, 0, 1, 1, 0) == 1u);
        assert(ts_voices_live(&synth) == 1u);
        ts_render_f32(&synth, out, frames);
        assert(ts_voices_live(&synth) == 0);
        assert(peak(out, frames) > 0.15f);
        assert(fabs((double)out[0]) < 0.01 && fabs((double)out[rates[r] / 2u * 2u - 4u]) < 0.001);
        assert(peak(out + rates[r] / 2u * 2u + 4u, frames / 2u - 4u) == 0.0f);
        if (wave != TS_NOISE && wave != TS_SAW) assert(biggest_jump(out, frames) < 0.06f);
    }
}

/* Count the times a sine rises through zero in one second. */
static void test_tuning(void)
{
    TsU32 rates[2], r, i, rises;
    rates[0] = 22050u; rates[1] = 48000u;
    for (r = 0; r < 2u; r++)
    {
        TsNote n = note_make(TS_SINE, 220, 0.01f, 0, 0.5f);
        dry(&synth, rates[r]);
        ts_play(&synth, &n, 1, 0, 1, 2, 0);   /* pitch 2: 440 */
        ts_render_f32(&synth, out, rates[r]);
        for (i = 1, rises = 0; i < rates[r]; i++) rises += out[i * 2u - 2u] < 0.0f && out[i * 2u] >= 0.0f;
        assert(rises >= 439u && rises <= 441u);
    }
}

/* A slow attack must meet the fall at full volume, not drop to it. */
static void test_slow_attack(void)
{
    TsNote n = note_make(TS_SINE, 110, 1.0f, 3.0f, 0.5f);
    dry(&synth, RATE);
    ts_play(&synth, &n, 1, 0, 1, 1, 0);
    ts_render_f32(&synth, out, RATE * 3u);
    assert(biggest_jump(out, RATE * 3u) < 0.01f);
    assert(peak(out + RATE * 2u - 2000u, 1000u) > 0.33f && peak(out + RATE * 2u, 1000u) > 0.33f);
}

static void test_delay_and_pan(void)
{
    TsNote n = note_make(TS_BELL, 440, 0.002f, 0.2f, 0.5f);
    TsU32 i, at;
    dry(&synth, RATE);
    n.delay = 0.1f;
    n.pan = -1;
    ts_play(&synth, &n, 1, 0, 1, 1, 0);
    ts_render_f32(&synth, out, RATE / 2u);
    at = first_sound(out, RATE / 2u);
    assert(at >= 4410u && at <= 4412u);
    for (i = 0; i < RATE / 2u; i++) assert(out[i * 2u + 1u] == 0.0f);
}

static void test_cutoff(void)
{
    /* A lower cutoff makes noise smoother: smaller steps for its size. */
    TsNote n = note_make(TS_NOISE, 0, 0.01f, 1, 0.3f);
    float rough[2]; TsU32 i;
    for (i = 0; i < 2u; i++)
    {
        n.cutoff_hz = i ? 300.0f : 6000.0f;
        dry(&synth, RATE);
        ts_play(&synth, &n, 1, 0, 1, 1, 0);
        ts_render_f32(&synth, out, RATE);
        assert(peak(out, RATE) > 0.05f);
        rough[i] = biggest_jump(out, RATE) / peak(out, RATE);
    }
    assert(rough[1] < rough[0] * 0.5f);
}

static void test_held_and_stop(void)
{
    TsNote held = note_make(TS_SINE, 220, 0.01f, 0, 0.5f), waiting = held;
    waiting.delay = 1;
    dry(&synth, RATE);
    ts_play(&synth, &held, 1, 1, 1, 1, 0);
    ts_play(&synth, &waiting, 1, 1, 1, 1, 0);
    ts_play(&synth, &held, 1, 2, 1, 1, 0);
    ts_render_f32(&synth, out, RATE / 2u);
    assert(ts_voices_live(&synth) == 3u);
    ts_bus_stop(&synth, 1, 0.1f);
    assert(ts_voices_live(&synth) == 2u);         /* the waiting one is gone at once */
    ts_render_f32(&synth, out, RATE / 20u);
    ts_bus_stop(&synth, 1, 5);                    /* a slower stop doesn't lengthen it */
    ts_render_f32(&synth, out, RATE / 10u);
    assert(ts_voices_live(&synth) == 1u);
    ts_bus_stop(&synth, 2, 0);                    /* at once, but still without a click */
    ts_render_f32(&synth, out, RATE / 10u);
    assert(ts_voices_live(&synth) == 0);
    assert(biggest_jump(out, RATE / 10u) < 0.03f);
}

static void test_bus_volume(void)
{
    TsNote n = note_make(TS_SINE, 110, 0.01f, 0, 0.5f);
    TsU32 done;
    dry(&synth, RATE);
    dry(&other, RATE);
    ts_play(&synth, &n, 1, 3, 1, 1, 0);
    ts_play(&other, &n, 1, 3, 1, 1, 0);
    ts_render_f32(&synth, out, RATE / 4u);
    ts_render_f32(&other, again, RATE / 4u);
    synth.bus[3].volume = 0;
    other.bus[3].volume = 0;
    ts_render_f32(&synth, out + RATE / 4u * 2u, RATE / 4u);
    for (done = 0; done < RATE / 4u; )
    {
        TsU32 piece = (done % 2u == 0u) ? 1u : 17u;
        if (piece > RATE / 4u - done) piece = RATE / 4u - done;
        ts_render_f32(&other, again + (RATE / 4u + done) * 2u, piece);
        done += piece;
    }
    assert(memcmp(out, again, sizeof out[0] * RATE) == 0);
    assert(biggest_jump(out, RATE / 2u) < 0.03f);
    assert(peak(out + (RATE / 4u + TS_BLOCK) * 2u, RATE / 4u - TS_BLOCK) == 0.0f);
}

static void test_voice_limit(void)
{
    TsNote held = note_make(TS_SINE, 220, 0.01f, 0, 0.1f);
    TsNote long_note = note_make(TS_BELL, 330, 0.01f, 2.0f, 0.1f);
    TsNote brief = note_make(TS_BELL, 440, 0.01f, 0.2f, 0.1f);
    TsNote bad = note_make(TS_SAW, 220, 0.01f, -1.0f, 0.2f);
    TsU32 i;
    float nan = (float)(HUGE_VAL - HUGE_VAL);
    dry(&synth, RATE);
    /* Negative/NaN life and non-positive tonal hz/pitch are rejected. */
    assert(ts_play(&synth, &bad, 1, 0, 1, 1, 0) == 0);
    bad.life = nan;
    assert(ts_play(&synth, &bad, 1, 0, 1, 1, 0) == 0);
    bad.life = 0.2f; bad.hz = 0.0f;
    assert(ts_play(&synth, &bad, 1, 0, 1, 1, 0) == 0);
    bad.hz = -100.0f;
    assert(ts_play(&synth, &bad, 1, 0, 1, 1, 0) == 0);
    bad.hz = 220.0f;
    assert(ts_play(&synth, &bad, 1, 0, 1, 0, 0) == 0);

    /* Fresh (age == 0) shortest finite voice is stolen even before first render. */
    for (i = 0; i < TS_VOICES - 1u; i++) assert(ts_play(&synth, &long_note, 1, 0, 1, 1, 0) == 1u);
    assert(ts_play(&synth, &brief, 1, 1, 1, 1, 0) == 1u);
    assert(ts_play(&synth, &held, 1, 2, 1, 1, 0) == 1u);
    assert(ts_voices_live(&synth) == TS_VOICES);
    for (i = 0; i < TS_VOICES; i++) assert(synth.voices[i].bus != 1u);

    /* Non-stopping held notes are never replaced, but fading held notes can be. */
    dry(&synth, RATE);
    for (i = 0; i < TS_VOICES; i++) assert(ts_play(&synth, &held, 1, 0, 1, 1, 0) == 1u);
    assert(ts_play(&synth, &held, 1, 0, 1, 1, 0) == 0);
    ts_bus_stop(&synth, 0, 0.5f);
    assert(ts_play(&synth, &held, 1, 1, 1, 1, 0) == 1u);

    /* Tonal cutoff near Nyquist must not cause a large volume jump. */
    {
        TsNote open_n = note_make(TS_SINE, 220, 0.01f, 0.25f, 0.4f);
        TsNote high_cut = open_n;
        float p_open, p_cut;
        high_cut.cutoff_hz = 20000.0f;
        dry(&synth, RATE); ts_play(&synth, &open_n, 1, 0, 1, 1, 0); ts_render_f32(&synth, out, RATE / 4u); p_open = peak(out, RATE / 4u);
        dry(&synth, RATE); ts_play(&synth, &high_cut, 1, 0, 1, 1, 0); ts_render_f32(&synth, out, RATE / 4u); p_cut = peak(out, RATE / 4u);
        assert(p_cut <= p_open * 1.1f && p_cut >= p_open * 0.9f);
    }
}

/* The same sounds come out whether rendered in one go or in odd pieces, and on every run. */
static void test_chunks(void)
{
    TsNote notes[3]; TsU32 done = 0, piece = 1;
    notes[0] = note_make(TS_BELL, 330, 0.002f, 1.5f, 0.4f);
    notes[1] = note_make(TS_SAW, 110, 0.2f, 1.2f, 0.3f); notes[1].cutoff_hz = 900; notes[1].delay = 0.05f;
    notes[2] = note_make(TS_TRIANGLE, 660, 0.02f, 0, 0.1f);
    assert(ts_synth_init(&synth, RATE) && ts_synth_init(&other, RATE));
    ts_play(&synth, notes, 3, 0, 1, 1, 0.2f);
    ts_play(&other, notes, 3, 0, 1, 1, 0.2f);
    ts_render_f32(&synth, out, RATE * 2u);
    while (done < RATE * 2u)
    {
        if (piece > RATE * 2u - done) piece = RATE * 2u - done;
        ts_render_f32(&other, again + done * 2u, piece);
        done += piece; piece = piece * 7u % 1009u + 1u;
    }
    assert(memcmp(out, again, sizeof out[0] * RATE * 4u) == 0);
}

/* The room rings on after a note and then is truly silent. */
static void test_room(void)
{
    TsNote n = note_make(TS_NOISE, 0, 0.002f, 0.05f, 0.8f);
    TsU32 i;
    assert(ts_synth_init(&synth, RATE));
    synth.bus[0].echo = 1;
    ts_play(&synth, &n, 1, 0, 1, 1, 0);
    ts_render_f32(&synth, out, RATE);
    assert(peak(out + RATE, RATE / 2u) > 0.001f);
    for (i = 0; i < 10u; i++) ts_render_f32(&synth, out, RATE * 2u);
    assert(peak(out, RATE * 2u) == 0.0f);
    synth.room = 50;                              /* held to 0.95, so it can't run away */
    ts_play(&synth, &n, 1, 0, 1, 1, 0);
    ts_render_f32(&synth, out, RATE * 4u);
    assert(peak(out + RATE * 6u, RATE) < peak(out, RATE));
}

/* Nonsense goes in; nothing but numbers from -1 to 1 may come out, and good notes still play. */
static void test_bad_numbers(void)
{
    static const float bad[8] = { 0.0f, -1.0f, 1e30f, -1e30f, 1e-30f, 0.5f, 440.0f, 3.0f };
    TsU32 round, i, seed = 5u; TsS16 small[64]; float nan;
    TsNote n = note_make(TS_SINE, 440, 0.01f, 0.2f, 0.5f);
    nan = (float)(HUGE_VAL - HUGE_VAL);
    assert(!ts_synth_init(&synth, 0) && !ts_synth_init(&synth, 96000u));
    assert(ts_play(&synth, &n, 1, 0, 1, 1, 0) == 0);
    ts_render_f32(&synth, out, 300);
    assert(peak(out, 300) == 0.0f);

    assert(ts_synth_init(&synth, RATE));
    assert(ts_play(&synth, &n, 1, TS_BUSES, 1, 1, 0) == 0);
    n.wave = TS_WAVE_COUNT;
    assert(ts_play(&synth, &n, 1, 0, 1, 1, 0) == 0);
    for (round = 0; round < 20000u; round++)
    {
        float v[11];
        for (i = 0; i < 11u; i++) { seed = seed * 1664525u + 1013904223u; v[i] = (seed >> 28) == 7u ? nan : bad[seed >> 24 & 7u]; }
        n.wave = seed >> 16 & 7u;
        n.hz = v[0]; n.hz_end = v[1]; n.attack = v[2]; n.life = v[3]; n.volume = v[4]; n.cutoff_hz = v[5]; n.delay = v[6]; n.pan = v[7];
        ts_play(&synth, &n, 1, round & 3u, v[8], v[9], v[10]);
        synth.bus[round & 3u].volume = v[8]; synth.bus[round & 3u].echo = v[9]; synth.room = v[10];
        if (round % 50u == 0) ts_bus_stop(&synth, seed >> 8 & 3u, v[9]);
        ts_render_f32(&synth, out, 16);
        for (i = 0; i < 32u; i++) assert(out[i] >= -1.0f && out[i] <= 1.0f);
        ts_render_s16(&synth, small, 16);
    }
    for (i = 0; i < TS_BUSES; i++) { ts_bus_stop(&synth, i, 0); synth.bus[i].volume = 1; synth.bus[i].echo = 0; }
    synth.room = 0;
    for (i = 0; i < 3u; i++) ts_render_f32(&synth, out, RATE);
    assert(ts_voices_live(&synth) == 0 && peak(out, RATE) == 0.0f);
    n = note_make(TS_SINE, 440, 0.01f, 0.2f, 0.5f);
    ts_play(&synth, &n, 1, 0, 1, 1, 0);
    ts_render_f32(&synth, out, RATE);
    assert(peak(out, RATE) > 0.3f);
}

static void test_wav(void)
{
    unsigned char h[TS_WAV_HEADER_BYTES];
    ts_wav_header(h, 44100u, 1000u);
    assert(memcmp(h, "RIFF", 4) == 0 && memcmp(h + 8, "WAVEfmt ", 8) == 0 && memcmp(h + 36, "data", 4) == 0);
    assert(h[4] == (4036u & 255u) && h[5] == 4036u >> 8 && h[22] == 2u && h[34] == 16u);
    assert(h[24] == (44100u & 255u) && h[25] == 44100u >> 8 && h[40] == (4000u & 255u) && h[41] == 4000u >> 8);
}

int main(void)
{
    test_pitch();
    test_clock();
    test_waves();
    test_tuning();
    test_slow_attack();
    test_delay_and_pan();
    test_cutoff();
    test_held_and_stop();
    test_bus_volume();
    test_voice_limit();
    test_chunks();
    test_room();
    test_bad_numbers();
    test_wav();
    printf("tiny_synth: all tests passed\n");
    return 0;
}
