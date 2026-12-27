/* sound.h - every sound and all the music, made from sines, triangles and noise. No files.
   The stream is filled from the main loop, never from another thread, so the code can be swapped live. */
#define RATE 44100
#define SOUND_CHUNK 2048

enum { S_CLICK, S_OPEN, S_CLOSE, S_SWING, S_HIT, S_CRIT, S_HURT, S_FIRE, S_BOLT, S_BOOM, S_ICE, S_HEAL, S_CHIME, S_SHIELD, S_LEAP, S_ROLL, S_JUMP, S_STEP, S_COIN, S_ITEM, S_RARE, S_LEVEL, S_QUEST, S_READY, S_DONE, S_DEED, S_DIE, S_KILL, S_ERROR, S_TAKE, S_CHEST, S_TIDE, S_HELD, S_LOST, S_WARN, S_BIG, S_TALK, S_PEAL, S_SPLASH, S_COUNT };

static Voice *voice_new(Audio *s, U32 wave, F32 f0, F32 f1, F32 attack, F32 life, F32 volume, F32 pan, F32 cut, F32 delay)
{
    U32 i, best = 0; F32 oldest = -1; Voice *v;
    for (i = 0; i < VOICES; i++) { if (!s->voices[i].live) { best = i; break; } if (s->voices[i].age / s->voices[i].life > oldest) { oldest = s->voices[i].age / s->voices[i].life; best = i; } }
    v = &s->voices[best]; memset(v, 0, sizeof *v); v->wave = wave; v->f0 = f0; v->f1 = f1; v->attack = maxf(attack, 0.002f); v->life = life; v->volume = volume; v->pan = clampf(pan, -1, 1); v->cut = cut; v->delay = delay; v->live = 1; return v;
}
static F32 note_hz(S32 semitone) { return 220.0f * powf(2.0f, (F32)semitone / 12.0f); }

static void sound_play(Audio *s, U32 kind, F32 volume, F32 pan)
{
    F32 r, v = volume; U32 i; if (volume < 0.02f || !s->ready) return;
    if (s->last[kind] < (kind == S_STEP ? 0.12f : 0.035f)) return; s->last[kind] = 0;
    r = 0.93f + 0.14f * hash01(++s->rng * 2654435761u);
    #define V(w, a, b, att, len, vol, cut, wait) voice_new(s, w, (a) * r, (b) * r, att, len, (vol) * v, pan, cut, wait)
    switch (kind)
    {
    case S_CLICK: V(WAVE_TRIANGLE, 900, 700, 0.002f, 0.05f, 0.18f, 1, 0); break;
    case S_OPEN: V(WAVE_NOISE, 1, 1, 0.02f, 0.16f, 0.14f, 0.25f, 0); V(WAVE_PLUCK, 392, 392, 0.002f, 0.3f, 0.14f, 1, 0.02f); break;
    case S_CLOSE: V(WAVE_NOISE, 1, 1, 0.01f, 0.13f, 0.12f, 0.18f, 0); V(WAVE_PLUCK, 294, 294, 0.002f, 0.25f, 0.12f, 1, 0); break;
    case S_SWING: V(WAVE_NOISE, 1, 1, 0.05f, 0.18f, 0.26f, 0.32f, 0); break;
    case S_HIT: V(WAVE_NOISE, 1, 1, 0.002f, 0.09f, 0.42f, 0.30f, 0); V(WAVE_SINE, 190, 70, 0.002f, 0.13f, 0.5f, 1, 0); break;
    case S_CRIT: V(WAVE_NOISE, 1, 1, 0.002f, 0.16f, 0.5f, 0.45f, 0); V(WAVE_SINE, 240, 50, 0.002f, 0.24f, 0.7f, 1, 0); V(WAVE_BELL, 1300, 1300, 0.002f, 0.4f, 0.13f, 1, 0); break;
    case S_HURT: V(WAVE_SINE, 150, 60, 0.002f, 0.2f, 0.6f, 1, 0); V(WAVE_NOISE, 1, 1, 0.002f, 0.12f, 0.3f, 0.14f, 0); break;
    case S_FIRE: V(WAVE_NOISE, 1, 1, 0.03f, 0.4f, 0.34f, 0.17f, 0); V(WAVE_SAW, 180, 420, 0.02f, 0.2f, 0.08f, 0.2f, 0); break;
    case S_BOLT: V(WAVE_SINE, 520, 900, 0.005f, 0.17f, 0.2f, 1, 0); V(WAVE_NOISE, 1, 1, 0.01f, 0.18f, 0.18f, 0.4f, 0); break;
    case S_BOOM: V(WAVE_SINE, 110, 32, 0.003f, 0.65f, 0.95f, 1, 0); V(WAVE_NOISE, 1, 1, 0.004f, 0.6f, 0.55f, 0.10f, 0); V(WAVE_NOISE, 1, 1, 0.002f, 0.1f, 0.4f, 0.5f, 0); break;
    case S_ICE: for (i = 0; i < 6u; i++) V(WAVE_BELL, 1400 + 300 * (F32)i, 1400 + 280 * (F32)i, 0.002f, 0.4f, 0.08f, 1, 0.03f * (F32)i); V(WAVE_NOISE, 1, 1, 0.01f, 0.35f, 0.2f, 0.7f, 0); break;
    case S_HEAL: V(WAVE_BELL, 523, 523, 0.005f, 0.9f, 0.16f, 1, 0); V(WAVE_BELL, 784, 784, 0.005f, 1.0f, 0.14f, 1, 0.09f); V(WAVE_BELL, 1047, 1047, 0.005f, 1.1f, 0.1f, 1, 0.18f); break;
    case S_CHIME: V(WAVE_BELL, 880, 880, 0.002f, 0.7f, 0.2f, 1, 0); break;
    case S_PEAL: V(WAVE_BELL, 330, 330, 0.002f, 2.0f, 0.4f, 1, 0); V(WAVE_BELL, 495, 495, 0.002f, 1.8f, 0.25f, 1, 0.04f); V(WAVE_BELL, 660, 660, 0.002f, 1.6f, 0.2f, 1, 0.1f); break;
    case S_SHIELD: V(WAVE_TRIANGLE, 220, 440, 0.03f, 0.4f, 0.24f, 0.6f, 0); V(WAVE_BELL, 660, 660, 0.01f, 0.8f, 0.14f, 1, 0.06f); break;
    case S_LEAP: V(WAVE_NOISE, 1, 1, 0.08f, 0.3f, 0.34f, 0.24f, 0); V(WAVE_SINE, 160, 380, 0.02f, 0.2f, 0.22f, 1, 0); break;
    case S_ROLL: V(WAVE_NOISE, 1, 1, 0.06f, 0.28f, 0.24f, 0.12f, 0); break;
    case S_JUMP: V(WAVE_NOISE, 1, 1, 0.02f, 0.12f, 0.12f, 0.12f, 0); break;
    case S_STEP: V(WAVE_NOISE, 1, 1, 0.004f, 0.07f, 0.13f, 0.09f, 0); break;
    case S_COIN: V(WAVE_BELL, 1568, 1568, 0.002f, 0.28f, 0.13f, 1, 0); V(WAVE_BELL, 2093, 2093, 0.002f, 0.35f, 0.12f, 1, 0.06f); break;
    case S_ITEM: V(WAVE_PLUCK, 440, 440, 0.002f, 0.4f, 0.2f, 1, 0); V(WAVE_PLUCK, 587, 587, 0.002f, 0.5f, 0.18f, 1, 0.07f); break;
    case S_RARE: for (i = 0; i < 5u; i++) V(WAVE_BELL, note_hz((S32[]){ 3, 7, 10, 15, 22 }[i]) * 2, note_hz((S32[]){ 3, 7, 10, 15, 22 }[i]) * 2, 0.003f, 1.4f, 0.15f, 1, 0.08f * (F32)i); break;
    case S_LEVEL: r = 1; for (i = 0; i < 4u; i++) { F32 h = note_hz((S32[]){ -7, 0, 5, 9 }[i]); V(WAVE_SAW, h, h, 0.02f, 1.3f - 0.12f * (F32)i, 0.12f, 0.13f, 0.13f * (F32)i); V(WAVE_BELL, h * 2, h * 2, 0.003f, 1.8f, 0.17f, 1, 0.13f * (F32)i); } V(WAVE_SINE, 73.4f, 73.4f, 0.01f, 1.4f, 0.4f, 1, 0.39f); break;
    case S_QUEST: r = 1; V(WAVE_PLUCK, 392, 392, 0.002f, 0.6f, 0.2f, 1, 0); V(WAVE_PLUCK, 523, 523, 0.002f, 0.8f, 0.2f, 1, 0.12f); break;
    case S_READY: r = 1; V(WAVE_BELL, 659, 659, 0.002f, 0.8f, 0.17f, 1, 0); V(WAVE_BELL, 880, 880, 0.002f, 1.0f, 0.16f, 1, 0.13f); break;
    case S_DONE: r = 1; for (i = 0; i < 5u; i++) { F32 h = note_hz((S32[]){ 3, 7, 10, 7, 15 }[i]); V(WAVE_PLUCK, h * 2, h * 2, 0.002f, 0.9f, 0.18f, 1, 0.1f * (F32)i); } V(WAVE_SAW, note_hz(-9), note_hz(-9), 0.05f, 1.0f, 0.12f, 0.12f, 0.4f); break;
    case S_DEED: r = 1; V(WAVE_BELL, 294, 294, 0.004f, 2.5f, 0.3f, 1, 0); V(WAVE_BELL, 440, 440, 0.004f, 2.2f, 0.2f, 1, 0.2f); V(WAVE_BELL, 587, 587, 0.004f, 2.0f, 0.2f, 1, 0.4f); break;
    case S_DIE: r = 1; V(WAVE_SAW, 220, 98, 0.03f, 1.5f, 0.2f, 0.1f, 0); V(WAVE_SINE, 110, 41, 0.01f, 1.7f, 0.5f, 1, 0); V(WAVE_BELL, 233, 233, 0.01f, 2.6f, 0.2f, 1, 0.3f); break;
    case S_KILL: V(WAVE_SINE, 130, 45, 0.004f, 0.35f, 0.45f, 1, 0); V(WAVE_NOISE, 1, 1, 0.01f, 0.3f, 0.25f, 0.12f, 0.05f); break;
    case S_ERROR: V(WAVE_TRIANGLE, 165, 150, 0.003f, 0.13f, 0.2f, 0.4f, 0); break;
    case S_TAKE: V(WAVE_PLUCK, 660, 660, 0.002f, 0.3f, 0.18f, 1, 0); V(WAVE_NOISE, 1, 1, 0.01f, 0.12f, 0.12f, 0.2f, 0); break;
    case S_CHEST: V(WAVE_NOISE, 1, 1, 0.02f, 0.3f, 0.3f, 0.08f, 0); V(WAVE_SAW, 90, 130, 0.05f, 0.35f, 0.12f, 0.1f, 0); for (i = 0; i < 4u; i++) V(WAVE_BELL, 784 + 196 * (F32)i, 784 + 196 * (F32)i, 0.003f, 0.8f, 0.09f, 1, 0.25f + 0.07f * (F32)i); break;
    case S_TIDE: r = 1; for (i = 0; i < 3u; i++) { V(WAVE_BELL, 98, 97, 0.005f, 4.5f, 0.5f, 1, 1.5f * (F32)i); V(WAVE_SAW, 49, 49, 0.4f, 1.8f, 0.2f, 0.06f, 1.5f * (F32)i); } break;
    case S_HELD: r = 1; for (i = 0; i < 6u; i++) { F32 h = note_hz((S32[]){ -7, -3, 0, 5, 9, 17 }[i]); V(WAVE_SAW, h, h, 0.05f, 2.2f, 0.11f, 0.14f, 0.12f * (F32)i); V(WAVE_BELL, h * 2, h * 2, 0.004f, 2.2f, 0.14f, 1, 0.12f * (F32)i); } break;
    case S_LOST: r = 1; for (i = 0; i < 4u; i++) { F32 h = note_hz((S32[]){ 5, 1, -4, -11 }[i]); V(WAVE_SAW, h, h * 0.97f, 0.05f, 1.6f, 0.13f, 0.1f, 0.3f * (F32)i); } break;
    case S_WARN: V(WAVE_TRIANGLE, 330, 300, 0.01f, 0.2f, 0.14f, 0.5f, 0); break;
    case S_BIG: r = 1; V(WAVE_BELL, 147, 147, 0.004f, 3.2f, 0.4f, 1, 0); V(WAVE_SAW, 73, 73, 0.2f, 2.0f, 0.18f, 0.08f, 0); break;
    case S_SPLASH: V(WAVE_NOISE, 1, 1, 0.01f, 0.3f, 0.3f, 0.2f, 0); V(WAVE_SINE, 420, 190, 0.004f, 0.16f, 0.2f, 1, 0.02f); V(WAVE_SINE, 300, 620, 0.004f, 0.1f, 0.12f, 1, 0.14f); break;
    case S_TALK: V(WAVE_PLUCK, 330, 330, 0.002f, 0.25f, 0.13f, 1, 0); break;
    default: break;
    }
    #undef V
}

/* ---- music ---- */
typedef struct { F32 bpm; S32 root; S32 scale[7]; S32 chords[4]; U32 lead, plucks; F32 bells, low; } Song;
static const Song TUNES[ZONE_COUNT + 2u] = {
    { 88, -7,  { 0, 2, 3, 5, 7, 9, 10 }, { 0, 5, 3, 4 }, WAVE_TRIANGLE, 0x5bu, 0.10f, 0.7f },
    { 74, -12, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 3, 5, 4 }, WAVE_BELL,     0x29u, 0.35f, 0.8f },
    { 66, -4,  { 0, 2, 4, 6, 7, 9, 11 }, { 0, 1, 4, 0 }, WAVE_SINE,     0x11u, 0.45f, 0.6f },
    { 60, -9,  { 0, 2, 3, 5, 7, 8, 10 }, { 0, 5, 2, 6 }, WAVE_BELL,     0x09u, 0.60f, 0.9f },
    { 92, -5,  { 0, 1, 3, 5, 7, 8, 10 }, { 0, 1, 0, 6 }, WAVE_SAW,      0x35u, 0.05f, 1.0f },
    { 56, -10, { 0, 1, 3, 5, 6, 8, 10 }, { 0, 0, 1, 0 }, WAVE_SINE,     0x01u, 0.30f, 1.0f },     /* below */
    { 80, -7,  { 0, 2, 3, 5, 7, 9, 10 }, { 0, 3, 6, 4 }, WAVE_TRIANGLE, 0x55u, 0.25f, 0.8f },     /* before the game */
};
static S32 tune_note(const Song *t, S32 degree) { S32 o = degree >= 0 ? degree / 7 : -((6 - degree) / 7), d = degree - o * 7; return t->root + o * 12 + t->scale[d]; }
static void music_voice(Audio *s, U32 wave, F32 hz, F32 attack, F32 life, F32 volume, F32 pan, F32 cut) { Voice *v = voice_new(s, wave, hz, hz, attack, life, volume, pan, cut, 0); v->music = 1; }
static void music_step(Audio *s)
{
    U32 which = s->menu ? ZONE_COUNT + 1u : s->inside > 0.5f ? ZONE_COUNT : s->zone; const Song *t = &TUNES[which]; U32 at = s->step & 15u, bar = s->step >> 4, phrase = (bar >> 2) & 7u, h = hash3(which, phrase % 3u, 91u), quiet = !s->menu && ((bar >> 2) % 5u) == 4u;
    S32 chord = t->chords[bar & 3u]; F32 fight = s->fight, beat = 60.0f / t->bpm, calm = 1 - 0.6f * fight;
    if (at == 0)
    {   /* a slow chord and its root */
        U32 i; for (i = 0; i < 3u; i++) { F32 hz = note_hz(tune_note(t, chord + (S32)i * 2)); music_voice(s, WAVE_SAW, hz, beat * 1.3f, beat * 4.6f, 0.05f, -0.5f + 0.5f * (F32)i, 0.045f + 0.03f * fight); music_voice(s, WAVE_SAW, hz * 1.006f, beat * 1.3f, beat * 4.6f, 0.04f, 0.5f - 0.5f * (F32)i, 0.045f); }
        music_voice(s, WAVE_SINE, note_hz(tune_note(t, chord) - 12), beat * 0.2f, beat * 4.2f, 0.20f * t->low, 0, 1);
        if (rng01(&s->rng) < t->bells * calm) music_voice(s, WAVE_BELL, note_hz(tune_note(t, chord + 4) + 12), 0.004f, 4, 0.08f, rng_range(&s->rng, -0.7f, 0.7f), 1);
    }
    if (!quiet && (t->plucks >> (at & 7u) & 1u) && s->hush < 0.6f) { static const S32 shape[8] = { 0, 4, 7, 2, 9, 4, 7, 11 }; music_voice(s, WAVE_PLUCK, note_hz(tune_note(t, chord + shape[(at + (h & 3u)) & 7u])), 0.003f, 1.3f, (at & 7u ? 0.075f : 0.10f) * calm, at & 1u ? 0.4f : -0.4f, 1); }
    if (!quiet && (at & 1u) == 0 && s->hush < 0.5f)
    {   /* a tune: its rhythm and line come from the phrase, so it returns */
        U32 k = hash3(h, (bar & 1u) * 8u + at / 2u, 5u), sings = which == ZONE_BELFRY || which == ZONE_COUNT ? 3u : 5u; int rest = (bar & 3u) == 3u && at > 8u;
        if (!rest && (k & 7u) < sings - (at & 2u ? 2u : 0u)) { S32 step = (S32)(k >> 5 & 3u) * 2 + (at & 4u ? 1 : 0), high = t->lead == WAVE_BELL ? 0 : 7; music_voice(s, t->lead, note_hz(tune_note(t, chord + step + high)), t->lead == WAVE_BELL ? 0.003f : 0.05f, beat * (k >> 9 & 1u ? 1.7f : 0.9f), (t->lead == WAVE_SAW ? 0.045f : 0.085f) * calm, 0.15f, t->lead == WAVE_SAW ? 0.09f : 0.8f); }
    }
    if (fight > 0.15f || (which == ZONE_CINDER && (at & 7u) == 0))
    {   /* drums, and a driven low string */
        F32 k = maxf(fight, 0.35f); static const U8 low[16] = { 9, 0, 0, 4, 0, 0, 7, 0, 8, 0, 0, 5, 0, 6, 0, 3 };
        if (low[at]) { Voice *v = voice_new(s, WAVE_SINE, 95, 44, 0.003f, 0.32f, 0.036f * (F32)low[at] * k, 0, 1, 0); v->music = 1; v = voice_new(s, WAVE_NOISE, 1, 1, 0.002f, 0.06f, 0.012f * (F32)low[at] * k, 0, 0.12f, 0); v->music = 1; }
        if (fight > 0.15f && (at & 1u) == 0) music_voice(s, WAVE_NOISE, 1, 0.002f, 0.05f, 0.05f * k * (at & 2u ? 1.3f : 0.7f), 0.3f, 0.8f);
        if (fight > 0.15f && at % 3u == 0) music_voice(s, WAVE_SAW, note_hz(tune_note(t, chord) - 12), 0.005f, 0.22f, 0.085f * k, -0.1f, 0.12f);
        if (fight > 0.5f && at == 12u) music_voice(s, WAVE_SAW, note_hz(tune_note(t, chord + 4)), 0.02f, 0.5f, 0.06f, 0.1f, 0.15f);
    }
    s->step++;
}

static void sound_mix(Audio *s, short *out, U32 frames)
{
    static F32 mix[SOUND_CHUNK][2], wet[SOUND_CHUNK]; U32 i, n; const F32 dt = 1.0f / RATE;
    memset(mix, 0, sizeof mix); memset(wet, 0, sizeof wet);
    for (i = 0; i < VOICES; i++)
    {
        Voice *v = &s->voices[i]; F32 l, r, gain, send; if (!v->live) continue;
        gain = v->volume * (v->music ? s->music_volume * 2.0f : s->sound_volume); l = gain * minf(1, 1 - v->pan) * 0.8f; r = gain * minf(1, 1 + v->pan) * 0.8f; send = v->music ? 0.35f : 0.22f + 0.4f * s->inside;
        for (n = 0; n < frames; n++)
        {
            F32 t, e, hz, x; if (v->delay > 0) { v->delay -= dt; continue; }
            v->age += dt; if (v->age >= v->life) { v->live = 0; break; }
            t = v->age / v->life; e = v->age < v->attack ? v->age / v->attack : (1 - t) * (1 - t); hz = v->f0 + (v->f1 - v->f0) * minf(1, t * 1.6f); v->phase += hz * dt; if (v->phase >= 1) v->phase -= 1;
            switch (v->wave)
            {
            case WAVE_SINE: x = turn_sin(v->phase * TAU_F - PI_F); break;
            case WAVE_TRIANGLE: x = 4 * fabsf(v->phase - 0.5f) - 1; x += 0.25f * turn_sin(v->phase * TAU_F * 2 - PI_F * 2); e *= 1 + 0.12f * turn_sin(angle_wrap(v->age * 32)); break;
            case WAVE_SAW: x = 2 * v->phase - 1; break;
            case WAVE_NOISE: s->bar = s->bar * 1664525u + 1013904223u; x = (F32)(s->bar >> 16) / 32768.0f - 1; break;
            case WAVE_BELL: v->phase2 += hz * 2.76f * dt; if (v->phase2 >= 1) v->phase2 -= 1; x = turn_sin(v->phase * TAU_F - PI_F) * 0.7f + turn_sin(v->phase2 * TAU_F - PI_F) * 0.4f * (1 - t) * (1 - t) * (1 - t); e = v->age < v->attack ? e : (1 - t) * (1 - t) * (1 - t); break;
            default: x = turn_sin(v->phase * TAU_F - PI_F) * 0.75f; v->phase2 += hz * 2 * dt; if (v->phase2 >= 1) v->phase2 -= 1; x += (4 * fabsf(v->phase2 - 0.5f) - 1) * 0.45f * (1 - t) * (1 - t); e = v->age < v->attack ? e : (1 - t) * (1 - t) * (1 - t) * (1 - t); break;
            }
            if (v->cut < 1) { v->low += (x - v->low) * v->cut; x = v->wave == WAVE_NOISE ? v->low * (1.2f / sqrtf(v->cut)) * 0.7f : v->low * 1.9f; }
            x *= e; mix[n][0] += x * l; mix[n][1] += x * r; wet[n] += x * (l + r) * 0.5f * send;
        }
    }
    if (s->rain > 0.01f) for (n = 0; n < frames; n++)
    {   /* rain: a soft hiss on each side with a lower patter under it */
        F32 g = 0.05f * s->rain * s->sound_volume; for (i = 0; i < 2u; i++) { F32 x; s->bar = s->bar * 1664525u + 1013904223u; x = (F32)(s->bar >> 16) / 32768.0f - 1; s->rain_low[i] += (x - s->rain_low[i]) * 0.35f; s->rain_low[i + 2u] += (x - s->rain_low[i + 2u]) * 0.03f; mix[n][i] += (s->rain_low[i] * 0.8f + s->rain_low[i + 2u] * 3.0f) * g; }
    }
    for (n = 0; n < frames; n++)
    {   /* a small hall: four taps that feed each other */
        U32 at = s->reverb_at++ % 24000u; F32 *p = s->reverb[0], *q = s->reverb[1]; F32 a = p[(at + 24000u - 7919u) % 24000u], b = q[(at + 24000u - 10427u) % 24000u], c = p[(at + 24000u - 17317u) % 24000u], d = q[(at + 24000u - 21001u) % 24000u], l, r;
        F32 back = 0.46f + 0.12f * s->inside; p[at] = wet[n] + (b * 0.7f + d * 0.3f) * back; q[at] = wet[n] * 0.8f + (a * 0.7f + c * 0.3f) * back;
        l = mix[n][0] + (a + d * 0.6f) * 0.7f; r = mix[n][1] + (b + c * 0.6f) * 0.7f; l = l / (1 + fabsf(l) * 0.35f); r = r / (1 + fabsf(r) * 0.35f);
        out[n * 2u] = (short)(clampf(l, -1, 1) * 30000); out[n * 2u + 1u] = (short)(clampf(r, -1, 1) * 30000);
    }
}

static void sound_init(Audio *s)
{
    InitAudioDevice(); if (!IsAudioDeviceReady()) return;
    SetAudioStreamBufferSizeDefault(SOUND_CHUNK); s->stream = LoadAudioStream(RATE, 16, 2); PlayAudioStream(s->stream); s->ready = 1; s->rng = 7;
}
static void sound_update(Audio *s, F32 dt)
{
    static short out[SOUND_CHUNK * 2]; U32 i, turns = 0;
    for (i = 0; i < S_COUNT; i++) s->last[i] += dt;
    if (!s->ready) return;
    while (IsAudioStreamProcessed(s->stream) && turns++ < 3u)
    {
        const Song *t = &TUNES[s->menu ? ZONE_COUNT + 1u : s->inside > 0.5f ? ZONE_COUNT : s->zone]; s->beat += (double)SOUND_CHUNK / RATE; while (s->beat > 60.0 / t->bpm / 4) { s->beat -= 60.0 / t->bpm / 4; if (s->music_volume > 0.01f) music_step(s); }
        sound_mix(s, out, SOUND_CHUNK); UpdateAudioStream(s->stream, out, SOUND_CHUNK);
    }
}
