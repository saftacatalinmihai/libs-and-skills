---
name: tiny-synth
description: >-
  Make sound effects, ambience and music from code with tiny_synth.h, a
  single-header C89/C++ synth that needs only the C standard library and no audio
  files. Use when adding sound to a C or C++ game, tool or demo, designing an effect
  (hit, coin, footstep, explosion, chime, rain, wind), writing generative or adaptive
  music, feeding a raylib, SDL or browser audio stream, or rendering sound to a WAV
  file.
---

# tiny_synth.h: sound from code

A sound is a table of `TsNote`. `ts_play` starts it and `ts_render_s16` or `ts_render_f32`
fills a stereo buffer that you hand to whatever plays audio. The library opens no device,
allocates nothing and has no locks.

## Get the library

One file: `libs/tiny_synth/tiny_synth.h` in https://github.com/saftacatalinmihai/libs-and-skills.
If the project does not have it, copy that file in and note the commit. Link with `-lm`.
The header's comments are the full API reference; read them before using a call not shown here.

## Workflow

### 1. Set up once

In exactly one `.c` or `.cpp` file:

```c
#define TINY_SYNTH_IMPLEMENTATION
#include "tiny_synth.h"

static TsSynth synth;                 /* about 200 KB: static or in your state, never on the stack */

ts_synth_init(&synth, 44100);         /* 8000 to 48000 Hz; returns 0 for anything else */
```

Include it without the `#define` elsewhere. If you change `TS_VOICES`, use the same value in
every file, because it changes the size of `TsSynth`.

### 2. Describe sounds as tables

Name the buses, then write each sound as data. A column that is 0 is off.

```c
enum { BUS_EFFECTS, BUS_MUSIC, BUS_WEATHER };         /* there are 4: 0 to 3 */

/*    wave      hz    hz_end attack  life   volume cutoff delay  pan */
static const TsNote SOUND_HIT[] = {
    { TS_NOISE, 0,    0,     0.002f, 0.09f, 0.42f, 2500,  0,     0 },
    { TS_SINE,  190,  70,    0.002f, 0.13f, 0.50f, 0,     0,     0 } };
```

| To get | Start from |
| :--- | :--- |
| Hit | Short noise cut near 2,500 Hz over a sine sliding from 190 to 70 Hz |
| Explosion | A sine sliding from 110 to 32 Hz, noise cut at 700 Hz, a short bright noise in front |
| Footstep, page, cloth | Noise shorter than 0.2 s, cut below 2,000 Hz |
| Coin, chime, success | Two or three `TS_BELL` a fifth or an octave apart, each delayed 0.06 to 0.15 s |
| Button | `TS_TRIANGLE` near 900 Hz for 0.05 s |
| Soft chord | Three `TS_SAW` cut near 300 Hz with an attack of about a second |
| Melody | `TS_PLUCK`, `TS_BELL` or `TS_TRIANGLE` |
| Rain, wind, engine | Held notes: `life` 0, the loudness driven by the bus volume |

Keep one note's `volume` around 0.1 to 0.5. The mix is squeezed, so louder tables get dull
rather than loud. `libs/tiny_synth/examples/sounds.h` has eight tested effects, rain and a tune:
copy the nearest one and change it.

### 3. Play

```c
/*             notes      count                               bus          volume pitch pan */
ts_play(&synth, SOUND_HIT, sizeof SOUND_HIT / sizeof *SOUND_HIT, BUS_EFFECTS, 1, pitch, pan);
```

- Vary `pitch` between about 0.94 and 1.06 each time an effect repeats.
- For a sound in a world, work out `volume` from the distance and `pan` (-1 to 1) from the side.
- Limit how often one effect may start. Twenty identical hits in a frame are only loud.
- Change `synth.bus[i].volume` whenever you like; it glides (~5.8 ms per unit). Do not restart a sound to change it.
- `ts_bus_stop(&synth, bus, seconds)` fades out a bus. It is the only way to end a held note.
- `synth.bus[i].echo` and `synth.room` (0 to 0.95) make the space: a field, a room, a cave.

### 4. Fill the audio stream

Poll the stream from the main loop. With raylib:

```c
SetAudioStreamBufferSizeDefault(2048);                /* before LoadAudioStream */
stream = LoadAudioStream(44100, 16, 2);               /* the rate given to ts_synth_init, 16 bits, stereo */
PlayAudioStream(stream);

while (IsAudioStreamProcessed(stream))                /* every frame */
{
    ts_render_s16(&synth, samples, 2048);             /* TsS16 samples[2048 * 2] */
    UpdateAudioStream(stream, samples, 2048);
}
```

The count is in frames, and one frame is two samples. If a device callback renders instead (SDL,
miniaudio, raylib's `SetAudioStreamCallback`), hold one lock around `ts_play`, `ts_bus_stop` and
the render call. In a hot-reloaded module always poll, because a reload leaves the callback
pointing at unloaded code.

### 5. Music

`TsClock` places steps on exact samples, whatever the buffer size:

```c
ts_clock_init(&clock, 44100, 88, 4);                  /* 88 beats a minute, 4 steps a beat */

while (ts_clock_next(&clock, 2048, &step, &delay))    /* the same count as the render that follows */
    my_step(&synth, step, delay);
ts_render_s16(&synth, samples, 2048);
```

In `my_step`, add `delay` to every note's `delay`. Choose pitches with
`ts_midi_hz(ts_scale_midi(scale, count, root, degree))`: any degree of a scale fits the chord
progression, so generated melodies stay in key. Decide by `step % 16` and `step / 16`, and read
game state there (danger, place, time of day) to let the music follow the game.

## Check your work

You cannot hear the result, so measure it and let the person listen:

1. Compile with `-Wall -Wextra`, and run once with `-fsanitize=address,undefined`.
2. Render each sound to a WAV with `ts_wav_header`, as [examples/minimal_wav.c](./examples/minimal_wav.c)
   does. Print its peak and length. A peak of 0 means nothing started: look at the bus, the
   volume and the wave. A peak above about 0.9 means the table is too loud.
3. Give the person the WAV and say that it was measured, not heard.

## Traps

- `ts_play` returns how many notes started. It skips notes without volume, and starts nothing on a
  bus above 3 or after a failed `ts_synth_init`.
- 72 notes sound at once (`ts_voices_live` counts active ones). After that the non-waiting voice with
  the fewest frames left (finite or fading) is replaced. Sustained held notes never are, so start
  rain once and move its bus volume.
- `hz_end` 0 means no slide. `cutoff_hz` 0 means no filter. `life` 0 means for ever.
- Calling `ts_clock_next` and rendering with different frame counts makes the tempo drift.
- `TS_SAW` and `TS_TRIANGLE` sound harsh when very high. Add a cutoff.
