/* tune.c - Marshal holds the numbers, marshal_raylib_ui.h turns them. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define MARSHAL_RAYLIB_UI_IMPLEMENTATION
#include "marshal_hot_api.h"
#include "tune.h"

static const struct { const char *name, *text; size_t offset; float value, low, high; } VIEW[] = {
#define V(field, value, low, high, text) { #field, text, offsetof(View_Tune, field), value, low, high }
    V(camera_distance, 7.4f, 2.6f, 20.0f, "Metres from the hero to the eye"), V(camera_height, 1.62f, 0.5f, 3.0f, "Height the eye looks at"), V(fov, 1.02f, 0.5f, 1.6f, "Field of view, radians"),
    V(look_speed, 1.0f, 0.2f, 3.0f, "How far a drag turns"), V(shake, 1.0f, 0.0f, 2.0f, "Camera shake"),
    V(bloom, 0.75f, 0.0f, 2.0f, "Glow"), V(saturation, 1.12f, 0.0f, 2.0f, "Colour"), V(grass, 45.0f, 0.0f, 70.0f, "Metres of grass"), V(sight, 1.0f, 0.3f, 1.6f, "How far props show"), V(shadow, 55.0f, 20.0f, 120.0f, "Metres of shadow"), V(render_scale, 1.0f, 0.3f, 1.5f, "Pixels drawn per pixel shown"),
    V(lag_ticks, 4.5f, 1.0f, 12.0f, "Others are shown this many ticks late"), V(catch_up, 1.5f, 0.1f, 6.0f, "How fast that delay is corrected"), V(ui_scale, 1.0f, 0.6f, 2.0f, "Size of everything on the glass"),
#undef V
};
#define VIEW_COUNT (sizeof VIEW / sizeof VIEW[0])

static void members_ensure(MarshalHandleHeader *h)
{
    size_t i;
    for (i = 0; i < VIEW_COUNT; i++)
    {
        MarshalAccessReturnCode code; float v = VIEW[i].value, range[2];
        range[0] = VIEW[i].low; range[1] = VIEW[i].high;
        marshal_real32_root_get(h, (char *)VIEW[i].name, v, &code);
        if (code == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER) marshal_real32_root_set_create_detailed(h, (char *)VIEW[i].name, v, MARSHAL_MEMBER_UNIT_NONE, (char *)VIEW[i].text, range, &v);
    }
}
static MarshalHandleHeader *defaults_make(void)
{
    MarshalHandleHeader *h = marshal_handle_create_root(16384, "View", MARSHAL_STRUCT_UNIT_NONE, "How the island is looked at. Read again for every picture.");
    if (h) members_ensure(h);
    return h;
}
void tune_open(Tune *t, const char *path)
{
    FILE *probe = fopen(path, "rb"); MarshalHandleHeader *h = NULL; MarshalUiState *ui = calloc(1, sizeof *ui);
    mrui_init(ui, "view.marshal");     /* its SAVE writes beside the program, where tune_open looks */
    if (probe) { fclose(probe); h = marshal_handle_read_file((char *)path, 16384, MARSHAL_VL_VERIFY_SILENT); }
    if (h) members_ensure(h);
    else { h = defaults_make(); if (h) marshal_handle_write_to_file(h, (char *)path); }
    t->handle = h; t->ui = ui;
}
void tune_refresh(Tune *t) { if (t->handle) members_ensure(t->handle); }
void tune_read(const Tune *t, View_Tune *out)
{
    size_t i;
    for (i = 0; i < VIEW_COUNT; i++)
    {
        MarshalAccessReturnCode code; float v = t->handle ? marshal_real32_root_get(t->handle, (char *)VIEW[i].name, VIEW[i].value, &code) : VIEW[i].value;
        if (!(v >= VIEW[i].low && v <= VIEW[i].high)) v = VIEW[i].value;
        *(float *)((char *)out + VIEW[i].offset) = v;
    }
}

static const char *const CAMERA[] = { "camera_distance", "camera_height", "fov", "look_speed", "shake" };
static const char *const PICTURE_[] = { "bloom", "saturation", "grass", "sight", "shadow", "render_scale" };
static const char *const PACE[] = { "lag_ticks", "catch_up", "ui_scale" };
static const MarshalUiContextGroup GROUPS[] = { { "CAMERA", CAMERA, 5 }, { "PICTURE", PICTURE_, 6 }, { "PACE", PACE, 3 } };
/* the upper third is the sky, the middle the hero, the lower third the controls */
static int hit(Vector2 mouse, void *user) { int h = *(int *)user; return mouse.y < (float)h * 0.33f ? 1 : mouse.y < (float)h * 0.75f ? 0 : 2; }

int tune_draw(Tune *t, int width, int height)
{
    MarshalHandleHeader *h = t->handle; int high = height;
    if (!h) return 0;
    mrui_update_and_draw(&h, t->ui, defaults_make, hit, &high, GROUPS, 3, width, height);
    t->handle = h; return 1;
}
