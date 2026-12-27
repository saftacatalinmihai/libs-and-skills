/* sound.h - every sound is computed at the start: bells from their partials, water from noise. */
#ifndef TOLLMERE_SOUND_H
#define TOLLMERE_SOUND_H

#define SOUND_RATE   22050
#define BELL_NOTES   12
#define BELL_VOICES  4

typedef struct Sounds { Sound bell[2][BELL_NOTES], step, push, water, pad; int ready, muted; float water_left, pad_left, chime; unsigned walk, dice; } Sounds;
static Sounds sounds;

/* D dorian without its restless notes */
static float note_hertz(int n) { static const int scale[6] = { 0, 3, 5, 7, 9, 10 }; return 146.83f * powf(2.0f, (float)(n / 6) + (float)scale[n % 6] / 12.0f); }

static Sound sound_make(const float *samples, int count, float peak)
{
    Wave w; short *data = (short *)MemAlloc((unsigned)count * sizeof(short)); int i; float most = 0.0001f; Sound s;
    for (i = 0; i < count; i++) if (fabsf(samples[i]) > most) most = fabsf(samples[i]);
    for (i = 0; i < count; i++) data[i] = (short)(samples[i] / most * peak * 32000.0f);
    w.frameCount = (unsigned)count; w.sampleRate = SOUND_RATE; w.sampleSize = 16; w.channels = 1; w.data = data;
    s = LoadSoundFromWave(w); MemFree(data);
    return s;
}
static float noise_next(unsigned *s) { *s = *s * 1664525u + 1013904223u; return (float)(*s >> 8) / 8388608.0f - 1.0f; }

static void sounds_init(void)
{
    /* hum, prime, tierce, quint, nominal and above; glass has other partials and dies faster */
    static const float ratio[2][8] = { { 0.5f, 1.0f, 1.19f, 1.5f, 2.0f, 2.51f, 3.01f, 4.1f }, { 1.0f, 2.32f, 4.25f, 6.63f, 2.01f, 9.38f, 1.003f, 3.1f } };
    static const float level[2][8] = { { 0.5f, 0.8f, 0.42f, 0.22f, 0.55f, 0.22f, 0.16f, 0.10f }, { 1.0f, 0.42f, 0.20f, 0.09f, 0.20f, 0.04f, 0.5f, 0.05f } };
    static const float fall[2][8] = { { 0.7f, 1.0f, 1.5f, 1.9f, 1.8f, 3.2f, 4.0f, 5.5f }, { 1.4f, 2.8f, 4.5f, 7.0f, 2.2f, 9.0f, 1.3f, 3.5f } };
    int kind, n, i, k, count = SOUND_RATE * 7 / 2; unsigned seed = 5u; float *s = (float *)malloc(sizeof *s * SOUND_RATE * 16);
    if (s == NULL) return;
    for (kind = 0; kind < 2; kind++) for (n = 0; n < BELL_NOTES; n++)
    {
        float f = note_hertz(n) * (kind ? 2.0f : 1.0f);
        for (i = 0; i < count; i++)
        {
            float t = (float)i / SOUND_RATE, v = 0.0f;
            for (k = 0; k < 8; k++) v += level[kind][k] * sinf(2*PI * f * ratio[kind][k] * t + 0.3f*(float)k) * expf(-t * fall[kind][k]);
            s[i] = v * (1.0f - expf(-t * 900.0f)) * Clamp((3.5f - t) * 4.0f, 0, 1);
        }
        sounds.bell[kind][n] = sound_make(s, count, 0.55f);
    }
    { float low = 0.0f; for (i = 0; i < SOUND_RATE / 8; i++) { float t = (float)i / SOUND_RATE; low += (noise_next(&seed) - low) * 0.22f; s[i] = low * expf(-t * 60.0f) + 0.4f*sinf(2*PI*150.0f*t)*expf(-t*70.0f); } sounds.step = sound_make(s, SOUND_RATE / 8, 0.35f); }
    { float low = 0.0f; for (i = 0; i < SOUND_RATE / 4; i++) { float t = (float)i / SOUND_RATE; low += (noise_next(&seed) - low) * 0.10f; s[i] = low * sinf(PI * t * 4.0f) * (0.7f + 0.3f*sinf(t*170.0f)); } sounds.push = sound_make(s, SOUND_RATE / 4, 0.45f); }
    {   /* water: noise whose brightness comes and goes, faded into itself so that it loops */
        float a = 0.0f, b = 0.0f; int length = SOUND_RATE * 8, fade = SOUND_RATE;
        for (i = 0; i < length + fade; i++) { float t = (float)i / SOUND_RATE, w = 0.5f + 0.3f*sinf(t*0.785398f) + 0.2f*sinf(t*2.356194f); a += (noise_next(&seed) - a) * (0.02f + 0.06f*w); b += (a - b) * 0.25f; s[i] = b * (0.5f + 0.5f*w); }
        for (i = 0; i < fade; i++) { float f = (float)i / (float)fade; s[i] = s[i]*sqrtf(f) + s[length + i]*sqrtf(1.0f - f); }
        sounds.water = sound_make(s, length, 0.30f);
    }
    {   /* a still chord, D A D F: every part turns a whole number of times in 12 seconds */
        int length = SOUND_RATE * 12; static const float part[7] = { 73.4167f, 110.0f, 146.8333f, 174.5833f, 146.5f, 220.0833f, 293.6667f }, loud[7] = { 0.9f, 0.55f, 0.5f, 0.28f, 0.4f, 0.16f, 0.09f };
        for (i = 0; i < length; i++) { float t = (float)i / SOUND_RATE, v = 0.0f; for (k = 0; k < 7; k++) { float turns = roundf(part[k] * 12.0f), beat = 0.6f + 0.4f*sinf(2*PI*t/12.0f*(float)(1 + k % 3) + (float)k); v += loud[k] * beat * sinf(2*PI * turns * t / 12.0f); } s[i] = v; }
        sounds.pad = sound_make(s, length, 0.26f);
    }
    free(s);
    sounds.ready = 1; sounds.muted = 0; sounds.chime = 3.0f; sounds.walk = 7u; sounds.dice = 11u;
}
static void sound_bell(int glass, int note, float volume)
{
    Sound s;
    if (!sounds.ready || sounds.muted) return;
    note = note < 0 ? 0 : note % BELL_NOTES; s = sounds.bell[glass != 0][note];
    SetSoundVolume(s, volume); PlaySound(s);
}
static void sound_play(Sound s, float volume, float pitch) { if (!sounds.ready || sounds.muted) return; SetSoundVolume(s, volume); SetSoundPitch(s, pitch); PlaySound(s); }

/* The music has no score: soft bells wander over the scale. The more isles are awake, the more of them. */
static void sounds_update(float dt, float awake)
{
    if (!sounds.ready) return;
    if (sounds.muted) { StopSound(sounds.water); StopSound(sounds.pad); return; }
    if (!IsSoundPlaying(sounds.water)) { SetSoundVolume(sounds.water, 0.55f); PlaySound(sounds.water); }
    if (!IsSoundPlaying(sounds.pad)) { SetSoundVolume(sounds.pad, 0.45f); PlaySound(sounds.pad); }
    sounds.chime -= dt;
    if (sounds.chime < 0.0f)
    {
        float r = noise_next(&sounds.dice); int stride = r < -0.4f ? -2 : r < 0.0f ? -1 : r < 0.5f ? 1 : 3;
        sounds.walk = (sounds.walk + (unsigned)(BELL_NOTES + stride)) % BELL_NOTES;
        sound_bell(noise_next(&sounds.dice) > 0.2f, (int)sounds.walk, 0.10f + 0.06f*(noise_next(&sounds.dice) + 1.0f));
        sounds.chime = (noise_next(&sounds.dice) > 0.45f ? 0.42f : 1.7f) + (1.0f - awake) * 2.2f * (1.0f + noise_next(&sounds.dice));
    }
}
#endif
