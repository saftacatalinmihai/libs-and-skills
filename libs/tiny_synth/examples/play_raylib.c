/* play_raylib.c - tiny_synth.h through raylib's audio stream: keys 1 to 8 play effects, M is the
   music, R is the rain. The stream is filled from the main loop, so there are no threads to mind. */
#include "raylib.h"

#define TINY_SYNTH_IMPLEMENTATION
#include "tiny_synth.h"
#include "sounds.h"

#define RATE  44100
#define CHUNK 2048

static TsSynth synth;

int main(void)
{
    static TsS16 samples[CHUNK * 2];
    TsClock clock;
    AudioStream stream;
    int music = 1, rain = 0, i, y;

    InitWindow(520, 400, "tiny_synth.h");
    SetTargetFPS(60);
    InitAudioDevice();
    SetAudioStreamBufferSizeDefault(CHUNK);
    stream = LoadAudioStream(RATE, 16, 2);
    PlayAudioStream(stream);

    ts_synth_init(&synth, RATE);
    ts_clock_init(&clock, RATE, 88, 4);
    synth.bus[BUS_MUSIC].echo = 0.35f;
    synth.bus[BUS_WEATHER].volume = 0;
    ts_play(&synth, SOUND_RAIN, 4, BUS_WEATHER, 1, 1, 0);

    while (!WindowShouldClose())
    {
        for (i = 0; i < (int)EXAMPLE_SOUND_COUNT && i < 9; i++)
            if (IsKeyPressed(KEY_ONE + i))   /* a little off pitch each time, so repeats sound alive */
                ts_play(&synth, EXAMPLE_SOUNDS[i].notes, EXAMPLE_SOUNDS[i].count, BUS_EFFECTS, 1, (float)GetRandomValue(94, 106) / 100.0f, 0);
        if (IsKeyPressed(KEY_M)) { music = !music; if (!music) ts_bus_stop(&synth, BUS_MUSIC, 1); }
        if (IsKeyPressed(KEY_R)) rain = !rain;
        {
            float step = GetFrameTime() * 1.8f;
            if (step > 1.0f) step = 1.0f;
            synth.bus[BUS_WEATHER].volume += ((float)rain - synth.bus[BUS_WEATHER].volume) * step;
        }

        while (IsAudioStreamProcessed(stream))
        {
            if (music) tune_update(&synth, &clock, CHUNK);
            ts_render_s16(&synth, samples, CHUNK);
            UpdateAudioStream(stream, samples, CHUNK);
        }

        BeginDrawing();
        ClearBackground((Color){ 24, 20, 32, 255 });
        for (i = 0, y = 30; i < (int)EXAMPLE_SOUND_COUNT; i++, y += 30)
            DrawText(TextFormat("%d  %s", i + 1, EXAMPLE_SOUNDS[i].name), 30, y, 20, RAYWHITE);
        DrawText(TextFormat("M  music %s", music ? "on" : "off"), 30, y + 10, 20, music ? GOLD : GRAY);
        DrawText(TextFormat("R  rain %s", rain ? "on" : "off"), 30, y + 40, 20, rain ? SKYBLUE : GRAY);
        DrawText(TextFormat("%u notes sounding", ts_voices_live(&synth)), 300, 30, 20, GRAY);
        EndDrawing();
    }
    UnloadAudioStream(stream);
    CloseAudioDevice();
    CloseWindow();
    return 0;
}
