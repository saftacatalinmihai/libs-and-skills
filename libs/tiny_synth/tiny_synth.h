/*
 * tiny_synth.h - Single-header Dependable C sound synth: effects and music from code
 *
 * Single-header Dependable C sound synth: effects and music from code. No audio files,
 * no allocations, no audio device: it fills a buffer with stereo samples and you hand them
 * to whatever plays sound. Compiles cleanly as C89 (-std=c89 -pedantic), later C, and C++.
 *
 * Usage:
 *   In ONE C/C++ translation unit:
 *       #define TINY_SYNTH_IMPLEMENTATION
 *       #include "tiny_synth.h"
 *
 *   Optional, before including:
 *       #define TS_API static     - Make all functions static (unity builds)
 *       #define TS_VOICES 128     - Notes that can sound at once (default 72).
 *                                   Changes TsSynth: use one value everywhere.
 *
 *   Depends only on the C standard library (link with -lm).
 *
 * Architecture:
 *   Layer 0: Pitch and timing helpers (ts_midi_hz, ts_scale_midi, TsClock).
 *   Layer 1: The synth (TsSynth). A sound is a table of TsNote. ts_play starts it,
 *            ts_render_f32 / ts_render_s16 mix every live note and a small echoing room.
 *   Layer 2: ts_wav_header, for writing what you rendered to a file.
 *
 * Threads: none and no locks. Call every function for one TsSynth from one thread, or
 * hold your own lock around ts_play, ts_bus_stop, ts_voices_live, bus/room writes, and
 * ts_render_f32 / ts_render_s16 when a device callback renders.
 */

#ifndef TINY_SYNTH_H
#define TINY_SYNTH_H

#ifndef TS_API
#define TS_API
#endif

#if (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L) || \
    (defined(__cplusplus) && __cplusplus >= 201103L)
#include <stdint.h>
typedef uint32_t TsU32;
typedef int16_t  TsS16;
#else
typedef unsigned int TsU32;
typedef short        TsS16;
#endif

typedef char ts_check_u32[sizeof(TsU32) == 4 ? 1 : -1];
typedef char ts_check_s16[sizeof(TsS16) == 2 ? 1 : -1];

#ifdef __cplusplus
extern "C" {
#endif

#ifndef TS_VOICES
#define TS_VOICES      72u
#endif
#define TS_BUSES       4u
#define TS_RATE_MIN    8000u
#define TS_RATE_MAX    48000u
#define TS_BLOCK       256u      /* frames mixed at a time; bus volumes glide at ~5.8 ms per unit */
#define TS_ROOM_FRAMES 24576u    /* longer than the longest echo at TS_RATE_MAX */
#define TS_WAV_HEADER_BYTES 44u

/* ============================================================================
 * LAYER 0: Pitch and timing
 * ============================================================================ */

/* 69 is A at 440 Hz, 60 is middle C, 12 is an octave. */
TS_API float ts_midi_hz(int midi);

/* Step `degree` of a scale as a MIDI number. `scale` holds semitones above `root` within one
   octave. Degrees below zero or past the end continue into the neighbouring octaves. */
TS_API int ts_scale_midi(const int *scale, int scale_count, int root, int degree);

/* Turns rendered frames into musical steps. Change bpm at any time. */
typedef struct TsClock {
    float  bpm;
    TsU32  steps_per_beat;
    TsU32  rate;
    TsU32  step;           /* number of the next step */
    double frames_until;   /* frames from now to the next step */
} TsClock;

TS_API void ts_clock_init(TsClock *clock, TsU32 rate, float bpm, TsU32 steps_per_beat);

/* Call in a loop before rendering `frames`. Returns 1 for each step that falls inside them, with
   its number and how many seconds in it falls: add that to TsNote.delay and the step lands on its
   exact sample. Returns 0 once, when the clock has moved past `frames`. */
TS_API int ts_clock_next(TsClock *clock, TsU32 frames, TsU32 *step_out, float *delay_out);

/* ============================================================================
 * LAYER 1: Notes, buses and rendering
 * ============================================================================ */

typedef enum TsWave {
    TS_SINE = 0,
    TS_TRIANGLE = 1,       /* soft and flute-like, with a slow tremble */
    TS_SAW = 2,            /* bright; give it a cutoff for strings and pads */
    TS_NOISE = 3,          /* hiss; the cutoff makes it wind, steps or thunder. hz is ignored */
    TS_BELL = 4,
    TS_PLUCK = 5,
    TS_WAVE_COUNT = 6
} TsWave;

/* One note. A sound effect is a table of these, a chord is three of them. Times are seconds. */
typedef struct TsNote {
    TsU32 wave;            /* TsWave */
    float hz;
    float hz_end;          /* pitch slides here on finite notes (life > 0); 0 stays at hz */
    float attack;          /* time to full volume; raised to 2 ms, capped at life / 2 on finite notes */
    float life;            /* whole length; 0 holds the note until ts_bus_stop */
    float volume;
    float cutoff_hz;       /* low-pass: smaller is duller; 0 leaves it open */
    float delay;           /* silence before it starts */
    float pan;             /* -1 left, 1 right */
} TsNote;

/* Write volume and echo whenever you like. */
typedef struct TsBus {
    float volume;          /* 1 by default */
    float echo;            /* how much goes to the room, 0.25 by default */
    float volume_now;      /* internal: what the last frame ended on */
} TsBus;

/* Internal: a note that is sounding. */
typedef struct TsVoice {
    TsU32 live, wave, bus;
    TsU32 delay, age, attack, life;     /* frames; life 0 is held */
    TsU32 fade, fade_left;              /* frames; fade 0 is not stopping */
    float phase, phase2;                /* turns, 0 to 1 */
    float turn, turn_end;               /* turns per frame */
    float left, right;
    float smooth, makeup, low;          /* low-pass: amount, loudness it gives back, state */
} TsVoice;

/* About 200 KB, owned by you. Best static or inside your own state, not on the stack. */
typedef struct TsSynth {
    TsBus   bus[TS_BUSES]; /* yours to name: effects, music, weather */
    float   room;          /* how long echoes last, 0 to 0.95. 0.46 is a small hall, by default */
    TsU32   rate;
    TsU32   noise;
    TsU32   room_at;
    TsU32   room_tap[4];
    TsVoice voices[TS_VOICES];
    float   mix[TS_BLOCK][2];
    float   send[TS_BLOCK];
    float   echo[2][TS_ROOM_FRAMES];
} TsSynth;

/* Sets every field. Returns 0, and leaves the synth unusable, if rate is out of range. */
TS_API int ts_synth_init(TsSynth *synth, TsU32 rate);

/* Starts a sound. volume, pitch and pan apply to all its notes: pitch 2 is an octave up, pan is
   added to each note's own. When every voice is busy the non-waiting voice with the least time
   left is replaced; non-stopping held notes and waiting delayed notes never are.
   Returns how many notes started. */
TS_API TsU32 ts_play(TsSynth *synth, const TsNote *notes, TsU32 count, TsU32 bus,
                     float volume, float pitch, float pan);

/* Fades out everything on a bus, held notes too, and drops notes still waiting to start. */
TS_API void ts_bus_stop(TsSynth *synth, TsU32 bus, float fade_seconds);

TS_API TsU32 ts_voices_live(const TsSynth *synth);

/* Interleaved left and right, so `out` holds frames * 2 samples. Any number of frames. Loud mixes
   are squeezed, then held inside -1 to 1. */
TS_API void ts_render_f32(TsSynth *synth, float *out, TsU32 frames);
TS_API void ts_render_s16(TsSynth *synth, TsS16 *out, TsU32 frames);

/* ============================================================================
 * LAYER 2: WAV
 * ============================================================================ */

/* Header for `frames` of ts_render_s16 output, which follows it as little-endian samples. */
TS_API void ts_wav_header(unsigned char header[TS_WAV_HEADER_BYTES], TsU32 rate, TsU32 frames);

#ifdef __cplusplus
}
#endif

#endif /* TINY_SYNTH_H */

/* ============================================================================
 * IMPLEMENTATION
 * ============================================================================ */

#ifdef TINY_SYNTH_IMPLEMENTATION
#ifndef TINY_SYNTH_IMPLEMENTATION_GUARD
#define TINY_SYNTH_IMPLEMENTATION_GUARD

#include <math.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Also turns NaN into lo, so a bad number can't get into the room and echo there for ever. */
static float ts__clamp(float x, float lo, float hi)
{
    return x > lo ? (x < hi ? x : hi) : lo;
}

static TsU32 ts__frames(const TsSynth *synth, float seconds)
{
    return (TsU32)(ts__clamp(seconds, 0.0f, 3600.0f) * (float)synth->rate + 0.5f);
}

/* Sine of a phase in turns, 0 to 1. Two parabolas and a correction: within 0.0011 of the real one. */
static float ts__sin(float turns)
{
    float x = 2.0f * turns - 1.0f;
    float y = 4.0f * x * (1.0f - (x < 0.0f ? -x : x));
    y = 0.775f * y + 0.225f * y * (y < 0.0f ? -y : y);
    return -y;
}

/* ---- Layer 0 ---- */

TS_API float ts_midi_hz(int midi)
{
    return (float)(440.0 * pow(2.0, ((double)midi - 69.0) / 12.0));
}

TS_API int ts_scale_midi(const int *scale, int scale_count, int root, int degree)
{
    int octave, step;
    if (scale == NULL || scale_count <= 0) return root;
    octave = degree / scale_count;
    step = degree % scale_count;
    if (step < 0) { step += scale_count; octave -= 1; }
    return root + octave * 12 + scale[step];
}

TS_API void ts_clock_init(TsClock *clock, TsU32 rate, float bpm, TsU32 steps_per_beat)
{
    if (clock == NULL) return;
    clock->bpm = bpm;
    clock->steps_per_beat = steps_per_beat;
    clock->rate = rate;
    clock->step = 0;
    clock->frames_until = 0.0;
}

TS_API int ts_clock_next(TsClock *clock, TsU32 frames, TsU32 *step_out, float *delay_out)
{
    double step_frames;
    if (clock == NULL || step_out == NULL || delay_out == NULL) return 0;
    if (!(clock->bpm >= 1e-6f) || clock->steps_per_beat == 0 || clock->rate == 0) return 0;
    if (clock->frames_until >= (double)frames)
    {
        clock->frames_until -= (double)frames;
        return 0;
    }
    step_frames = 60.0 * (double)clock->rate / ((double)clock->bpm * (double)clock->steps_per_beat);
    if (step_frames < 1.0) step_frames = 1.0;
    *step_out = clock->step;
    *delay_out = (float)(clock->frames_until / (double)clock->rate);
    clock->step += 1;
    clock->frames_until += step_frames;
    return 1;
}

/* ---- Layer 1 ---- */

TS_API int ts_synth_init(TsSynth *synth, TsU32 rate)
{
    static const TsU32 taps[4] = { 7919u, 10427u, 17317u, 21001u };   /* at 44100, spread so echoes do not line up */
    TsU32 i;
    int ok;
    if (synth == NULL) return 0;
    ok = rate >= TS_RATE_MIN && rate <= TS_RATE_MAX;

    synth->rate = ok ? rate : 0;
    synth->room = 0.46f;
    synth->noise = 1u;
    synth->room_at = 0;
    for (i = 0; i < TS_BUSES; i++)
    {
        synth->bus[i].volume = 1.0f;
        synth->bus[i].echo = 0.25f;
        synth->bus[i].volume_now = -1.0f;
    }
    for (i = 0; i < 4u; i++) synth->room_tap[i] = (TsU32)((double)taps[i] * (double)synth->rate / 44100.0);
    for (i = 0; i < TS_VOICES; i++)
    {
        TsVoice *v = &synth->voices[i];
        v->live = 0; v->wave = TS_SINE; v->bus = 0;
        v->delay = 0; v->age = 0; v->attack = 1; v->life = 0;
        v->fade = 0; v->fade_left = 0;
        v->phase = 0.0f; v->phase2 = 0.0f; v->turn = 0.0f; v->turn_end = 0.0f;
        v->left = 0.0f; v->right = 0.0f;
        v->smooth = 1.0f; v->makeup = 1.0f; v->low = 0.0f;
    }
    for (i = 0; i < TS_BLOCK; i++) { synth->mix[i][0] = 0.0f; synth->mix[i][1] = 0.0f; synth->send[i] = 0.0f; }
    for (i = 0; i < TS_ROOM_FRAMES; i++) { synth->echo[0][i] = 0.0f; synth->echo[1][i] = 0.0f; }
    return ok;
}

/* A free voice, else the non-waiting voice with the least time left (finite or fading),
   else NULL when every voice is held (not stopping) or waiting to start. */
static TsVoice *ts__voice_find(TsSynth *synth)
{
    TsVoice *best = NULL;
    TsU32 least = 0u, i;
    for (i = 0; i < TS_VOICES; i++)
    {
        TsVoice *v = &synth->voices[i];
        TsU32 left;
        if (!v->live) return v;
        if (v->delay) continue;
        if (!v->life && !v->fade) continue;
        if (v->life)
        {
            left = v->life > v->age ? v->life - v->age : 0u;
            if (v->fade && v->fade_left < left) left = v->fade_left;
        }
        else
        {
            left = v->fade_left;
        }
        if (best == NULL || left < least) { least = left; best = v; }
    }
    return best;
}

TS_API TsU32 ts_play(TsSynth *synth, const TsNote *notes, TsU32 count, TsU32 bus,
                     float volume, float pitch, float pan)
{
    TsU32 i, started = 0;
    if (synth == NULL || notes == NULL || synth->rate == 0 || bus >= TS_BUSES) return 0;
    for (i = 0; i < count; i++)
    {
        const TsNote *n = &notes[i];
        float rate = (float)synth->rate;
        float gain = ts__clamp(volume, 0.0f, 16.0f) * ts__clamp(n->volume, 0.0f, 16.0f) * 0.8f;
        float side = ts__clamp(n->pan + pan, -1.0f, 1.0f);
        TsVoice *v;

        if (n->wave >= TS_WAVE_COUNT || !(gain > 0.0f) || !(n->life >= 0.0f)) continue;
        if (n->wave != TS_NOISE && !(n->hz > 0.0f && pitch > 0.0f)) continue;
        v = ts__voice_find(synth);
        if (v == NULL) break;

        v->live = 1;
        v->wave = n->wave;
        v->bus = bus;
        v->delay = ts__frames(synth, n->delay);
        v->age = 0;
        v->life = n->life > 0.0f ? ts__frames(synth, n->life) : 0;
        if (n->life > 0.0f && v->life < 2u) v->life = 2u;
        v->attack = ts__frames(synth, n->attack > 0.002f ? n->attack : 0.002f);
        if (v->life && v->attack > v->life / 2u) v->attack = v->life / 2u;
        v->fade = 0;
        v->fade_left = 0;
        v->phase = 0.0f;
        v->phase2 = 0.0f;
        v->turn = n->wave == TS_NOISE ? 0.0f : ts__clamp(n->hz * pitch / rate, 0.0f, 0.5f);
        v->turn_end = (n->wave != TS_NOISE && n->hz_end > 0.0f) ? ts__clamp(n->hz_end * pitch / rate, 0.0f, 0.5f) : v->turn;
        v->left = gain * ts__clamp(1.0f - side, 0.0f, 1.0f);
        v->right = gain * ts__clamp(1.0f + side, 0.0f, 1.0f);
        v->low = 0.0f;
        v->smooth = 1.0f;
        v->makeup = 1.0f;
        if (n->cutoff_hz > 0.0f)
        {
            float cutoff = ts__clamp(n->cutoff_hz, 1.0f, rate * 0.5f);
            v->smooth = (float)(1.0 - exp(-6.283185307179586 * (double)cutoff / (double)rate));
            /* dull sounds are quiet ones: give some of it back without jumping near Nyquist */
            v->makeup = n->wave == TS_NOISE ? (float)(0.84 / sqrt((double)v->smooth)) : (1.0f + 0.9f * (1.0f - v->smooth));
        }
        started += 1;
    }
    return started;
}

TS_API void ts_bus_stop(TsSynth *synth, TsU32 bus, float fade_seconds)
{
    TsU32 i, fade;
    if (synth == NULL || bus >= TS_BUSES || synth->rate == 0) return;
    fade = ts__frames(synth, fade_seconds > 0.005f ? fade_seconds : 0.005f);
    if (fade == 0) fade = 1;
    for (i = 0; i < TS_VOICES; i++)
    {
        TsVoice *v = &synth->voices[i];
        if (!v->live || v->bus != bus) continue;
        if (v->delay) { v->live = 0; continue; }
        if (v->fade && v->fade_left <= fade) continue;   /* already going sooner */
        v->fade_left = v->fade ? (TsU32)((double)v->fade_left / (double)v->fade * (double)fade) : fade;
        v->fade = fade;
    }
}

TS_API TsU32 ts_voices_live(const TsSynth *synth)
{
    TsU32 i, live = 0;
    if (synth == NULL) return 0;
    for (i = 0; i < TS_VOICES; i++) live += synth->voices[i].live;
    return live;
}

static void ts__voice_mix(TsSynth *synth, TsVoice *v, TsU32 frames, const float *bus_vol, float echo)
{
    TsU32 n;
    float life_inv = v->life ? 1.0f / (float)v->life : 0.0f;
    float attack_inv = 1.0f / (float)v->attack;
    float fall_inv = v->life ? 1.0f / (float)(v->life - v->attack) : 0.0f;

    for (n = 0; n < frames; n++)
    {
        float t, fall, level, turn, x, gain;
        if (v->delay) { v->delay -= 1; continue; }
        if (v->life && v->age >= v->life) { v->live = 0; break; }
        if (v->fade && v->fade_left == 0) { v->live = 0; break; }

        t = (float)v->age * life_inv * 1.6f;                      /* the slide ends before the note does */
        turn = v->turn + (v->turn_end - v->turn) * (t < 1.0f ? t : 1.0f);
        fall = 1.0f;                                              /* 1 at the end of the attack, 0 at the end */
        level = 1.0f;
        if (v->age < v->attack) level = (float)v->age * attack_inv;
        else if (v->life) fall = 1.0f - (float)(v->age - v->attack) * fall_inv;
        if (v->life || v->age < v->attack) v->age += 1;           /* a held note stops counting */

        v->phase += turn;
        if (v->phase >= 1.0f) v->phase -= 1.0f;
        switch (v->wave)
        {
        case TS_SINE:
            x = ts__sin(v->phase);
            level *= fall * fall;
            break;
        case TS_TRIANGLE:
        {
            float twice = v->phase * 2.0f;
            if (twice >= 1.0f) twice -= 1.0f;
            x = 4.0f * (v->phase < 0.5f ? 0.5f - v->phase : v->phase - 0.5f) - 1.0f + 0.25f * ts__sin(twice);
            v->phase2 += 5.0f / (float)synth->rate;               /* the tremble */
            if (v->phase2 >= 1.0f) v->phase2 -= 1.0f;
            level *= fall * fall * (1.0f + 0.12f * ts__sin(v->phase2));
            break;
        }
        case TS_SAW:
            x = 2.0f * v->phase - 1.0f;
            level *= fall * fall;
            break;
        case TS_NOISE:
            synth->noise = synth->noise * 1664525u + 1013904223u;
            x = (float)(synth->noise >> 16) / 32768.0f - 1.0f;
            level *= fall * fall;
            break;
        case TS_BELL:
        {   /* a second partial, out of tune like a real bell's, that dies away sooner */
            float high = turn * 2.76f;
            x = ts__sin(v->phase) * 0.7f;
            if (high < 0.5f)
            {
                v->phase2 += high;
                if (v->phase2 >= 1.0f) v->phase2 -= 1.0f;
                x += ts__sin(v->phase2) * 0.4f * fall * fall * fall;
            }
            level *= fall * fall * fall;
            break;
        }
        default:
        {   /* pluck: a sine under a triangle an octave up that dies away sooner */
            float high = turn * 2.0f;
            x = ts__sin(v->phase) * 0.75f;
            if (high < 0.5f)
            {
                v->phase2 += high;
                if (v->phase2 >= 1.0f) v->phase2 -= 1.0f;
                x -= (4.0f * (v->phase2 < 0.5f ? 0.5f - v->phase2 : v->phase2 - 0.5f) - 1.0f) * 0.45f * fall * fall;
            }
            level *= fall * fall * fall * fall;
            break;
        }
        }

        if (v->smooth < 1.0f)
        {
            v->low += (x - v->low) * v->smooth;
            if (!(v->low > 1e-12f || v->low < -1e-12f)) v->low = 0.0f;
            x = v->low * v->makeup;
        }
        if (v->fade) { level *= (float)v->fade_left / (float)v->fade; v->fade_left -= 1; }
        gain = x * level * bus_vol[n];
        synth->mix[n][0] += gain * v->left;
        synth->mix[n][1] += gain * v->right;
        synth->send[n] += gain * (v->left + v->right) * 0.5f * echo;
    }
}

/* Mixes up to TS_BLOCK frames into synth->mix. */
static void ts__block(TsSynth *synth, TsU32 frames)
{
    float bus_vol[TS_BUSES][TS_BLOCK], echo[TS_BUSES];
    float back = ts__clamp(synth->room, 0.0f, 0.95f);
    TsU32 glide, i, n;
    float step;

    for (n = 0; n < frames; n++) { synth->mix[n][0] = 0.0f; synth->mix[n][1] = 0.0f; synth->send[n] = 0.0f; }
    if (synth->rate == 0) return;

    glide = ts__frames(synth, 256.0f / 44100.0f);
    if (glide == 0u) glide = 1u;
    step = 1.0f / (float)glide;
    for (i = 0; i < TS_BUSES; i++)
    {
        TsBus *b = &synth->bus[i];
        float target = ts__clamp(b->volume, 0.0f, 16.0f);
        float cur = b->volume_now < 0.0f ? target : b->volume_now;
        for (n = 0; n < frames; n++)
        {
            float diff = target - cur;
            cur = diff > step ? cur + step : (diff < -step ? cur - step : target);
            bus_vol[i][n] = cur;
        }
        b->volume_now = cur;
        echo[i] = ts__clamp(b->echo, 0.0f, 4.0f);
    }
    for (i = 0; i < TS_VOICES; i++)
    {
        TsVoice *v = &synth->voices[i];
        if (v->live) ts__voice_mix(synth, v, frames, bus_vol[v->bus], echo[v->bus]);
    }

    /* the room: two echo lines, read in four places, that feed each other */
    for (n = 0; n < frames; n++)
    {
        TsU32 at = synth->room_at, k, from[4];
        float a, b, c, d, p, q, l, r;
        for (k = 0; k < 4u; k++) from[k] = at >= synth->room_tap[k] ? at - synth->room_tap[k] : at + TS_ROOM_FRAMES - synth->room_tap[k];
        a = synth->echo[0][from[0]]; b = synth->echo[1][from[1]];
        c = synth->echo[0][from[2]]; d = synth->echo[1][from[3]];
        p = ts__clamp(synth->send[n] + (b * 0.7f + d * 0.3f) * back, -1e6f, 1e6f);
        q = ts__clamp(synth->send[n] * 0.8f + (a * 0.7f + c * 0.3f) * back, -1e6f, 1e6f);
        /* end the tail before it shrinks to denormal numbers, which are very slow to add */
        synth->echo[0][at] = p > 1e-9f || p < -1e-9f ? p : 0.0f;
        synth->echo[1][at] = q > 1e-9f || q < -1e-9f ? q : 0.0f;
        synth->room_at = at + 1u < TS_ROOM_FRAMES ? at + 1u : 0;

        l = synth->mix[n][0] + (a + d * 0.6f) * 0.7f;
        r = synth->mix[n][1] + (b + c * 0.6f) * 0.7f;
        l = l / (1.0f + (l < 0.0f ? -l : l) * 0.35f);
        r = r / (1.0f + (r < 0.0f ? -r : r) * 0.35f);
        synth->mix[n][0] = ts__clamp(l, -1.0f, 1.0f);
        synth->mix[n][1] = ts__clamp(r, -1.0f, 1.0f);
    }
}

TS_API void ts_render_f32(TsSynth *synth, float *out, TsU32 frames)
{
    if (synth == NULL || out == NULL) return;
    while (frames)
    {
        TsU32 n, count = frames < TS_BLOCK ? frames : TS_BLOCK;
        ts__block(synth, count);
        for (n = 0; n < count; n++) { *out++ = synth->mix[n][0]; *out++ = synth->mix[n][1]; }
        frames -= count;
    }
}

TS_API void ts_render_s16(TsSynth *synth, TsS16 *out, TsU32 frames)
{
    if (synth == NULL || out == NULL) return;
    while (frames)
    {
        TsU32 n, count = frames < TS_BLOCK ? frames : TS_BLOCK;
        ts__block(synth, count);
        for (n = 0; n < count; n++)
        {
            *out++ = (TsS16)(synth->mix[n][0] * 32767.0f);
            *out++ = (TsS16)(synth->mix[n][1] * 32767.0f);
        }
        frames -= count;
    }
}

/* ---- Layer 2 ---- */

TS_API void ts_wav_header(unsigned char header[TS_WAV_HEADER_BYTES], TsU32 rate, TsU32 frames)
{
    TsU32 words[11], i;
    if (header == NULL) return;
    if (frames > 0x3ffffff6u) frames = 0x3ffffff6u;
    if (rate > 0x3fffffffu) rate = 0x3fffffffu;
    words[0] = 0x46464952u;             /* RIFF */
    words[1] = 36u + frames * 4u;
    words[2] = 0x45564157u;             /* WAVE */
    words[3] = 0x20746d66u;             /* fmt  */
    words[4] = 16u;
    words[5] = 0x00020001u;             /* PCM, 2 channels */
    words[6] = rate;
    words[7] = rate * 4u;
    words[8] = 0x00100004u;             /* 4 bytes a frame, 16 bits a sample */
    words[9] = 0x61746164u;             /* data */
    words[10] = frames * 4u;
    for (i = 0; i < 11u; i++)
    {
        header[i * 4u] = (unsigned char)(words[i] & 255u);
        header[i * 4u + 1u] = (unsigned char)(words[i] >> 8 & 255u);
        header[i * 4u + 2u] = (unsigned char)(words[i] >> 16 & 255u);
        header[i * 4u + 3u] = (unsigned char)(words[i] >> 24 & 255u);
    }
}

#ifdef __cplusplus
}
#endif

#endif /* TINY_SYNTH_IMPLEMENTATION_GUARD */
#endif /* TINY_SYNTH_IMPLEMENTATION */
