# tiny_synth.h

A single-header C library that makes sound effects and music from code. There are
no audio files: a sound is a small table of numbers. It came out of the sound code
of the game Lanternreach.

It needs only the C standard library, allocates nothing and never touches an audio
device. You ask for samples and pass them to raylib, SDL, a WAV file or anything else.
It compiles as strict C89, later C, and C++.

## Hear it

From the repository root:

```sh
make synth-demo   # writes every effect and the tune to build/tiny_synth.wav
make run-synth    # plays them from the keyboard, needs raylib
```

## Quick start

In **one** C or C++ file:

```c
#define TINY_SYNTH_IMPLEMENTATION
#include "tiny_synth.h"

static TsSynth synth;    /* about 200 KB, so not on the stack */

/*   wave     hz    hz_end attack  life   volume cutoff delay  pan */
static const TsNote COIN[] = {
    { TS_BELL, 1568, 0,    0.002f, 0.28f, 0.20f, 0,     0,     0 },
    { TS_BELL, 2093, 0,    0.002f, 0.35f, 0.18f, 0,     0.06f, 0 },
};

ts_synth_init(&synth, 44100);
ts_play(&synth, COIN, 2, 0, 1, 1, 0);            /* bus, volume, pitch, pan */
ts_render_s16(&synth, samples, 2048);            /* 2048 stereo frames */
```

Include it anywhere else for declarations only. Link with `-lm`.

## Making sounds

Pick a wave: `TS_SINE`, `TS_TRIANGLE`, `TS_SAW`, `TS_NOISE`, `TS_BELL` or `TS_PLUCK`.
Then shape it.

| To get | Try |
| :--- | :--- |
| A thump or an explosion | A sine sliding from about 110 Hz to 32, with noise cut at 700 Hz on top |
| A footstep or a page turning | Noise, under 0.2 seconds, cut below 2,000 Hz |
| A soft chord | Three saws cut near 300 Hz with an attack of a second or more |
| A chime | Two or three bells a fifth or an octave apart, each delayed a little |
| Rain or wind | Noise with `life` 0, which holds until you stop its bus |

Vary `pitch` by a few percent each time an effect repeats, so it sounds less mechanical.
[examples/sounds.h](examples/sounds.h) has eight effects, rain and a tune to copy.

## Buses

There are four, for example effects, music and weather. Write `synth.bus[i].volume` and
`synth.bus[i].echo` at any time; volume changes glide, so they don't click.
`ts_bus_stop` fades out everything on one bus. `synth.room` sets how long echoes last,
which turns a small room into a cave.

## Music

`TsClock` turns rendered frames into steps, and each step lands on its exact sample
whatever size your buffer is:

```c
ts_clock_init(&clock, 44100, 88, 4);             /* 88 beats a minute, 4 steps a beat */

while (ts_clock_next(&clock, 2048, &step, &delay))
    my_tune(&synth, step, delay);                /* put delay in each note's delay */
ts_render_s16(&synth, samples, 2048);
```

`ts_scale_midi` picks notes from a scale and `ts_midi_hz` turns them into a pitch. The
tune itself is your code, so it can follow what is happening in your game.

## Good to know

- There are no locks. Fill the stream from your main loop, as
  [examples/play_raylib.c](examples/play_raylib.c) does, or hold a lock around `ts_play`
  and `ts_render` if a device callback renders.
- 72 notes can sound at once. After that a new note replaces the one nearest its end.
  Define `TS_VOICES` for another number, the same in every file.
- Rates from 8,000 to 48,000 Hz work. `ts_synth_init` returns 0 for others.
- The saw and triangle are plain ones, so very high notes can sound harsh. A cutoff helps.
- With every voice busy it took about 4% of one core on a cloud machine built with `-O2`.

## Moving the Lanternreach sounds over

The game still has its own copy. Its numbers carry across, with these differences:

- The game's `cut` was a filter amount from 0 to 1. `cutoff_hz` is
  `-log(1 - cut) * 44100 / 6.2832`, so 0.1 is 740 Hz and 0.3 is 2,500 Hz.
- In the game a note with a slow attack drops suddenly at the end of the attack. Here it
  falls smoothly from full volume, so those notes are 2 to 3 dB louder. Short attacks
  sound the same.
- Rain is four held noise notes, being indoors is `room` and `echo`, and tunes, zones and
  the limit on repeated effects stay in the game.

## For AI agents

[skills/tiny-synth](../../skills/tiny-synth/SKILL.md) teaches an agent to use this library.

## Tests

`make synth-test` runs the tests as C89 and C++ with address and undefined-behaviour checks.
