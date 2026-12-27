/*
 * look.h - the light, the water and the camera as a live Marshal config.
 *
 * Marshal holds the only copy: the renderer reads it every frame, and the radial
 * UI of marshal_raylib_ui.h writes it. Ctrl + right click on the water, the land or
 * a keeper opens what belongs to it; right click opens the command pie; Tab-free,
 * because the game wants Tab.
 */
#ifndef TOLLMERE_LOOK_H
#define TOLLMERE_LOOK_H

typedef struct LookNumber { const char *name, *text; float value, low, high; } LookNumber;
static const LookNumber look_numbers[] = {
    { "sun_height",    "Sun height",              0.62f, 0.15f, 1.5f },
    { "sun_side",      "Where the sun stands",   -2.45f, -3.14f, 3.14f },
    { "sun_strength",  "Sun strength",            2.35f, 0.0f, 6.0f },
    { "mist",          "Mist",                    0.013f, 0.0f, 0.08f },
    { "exposure",      "Exposure",                0.68f, 0.2f, 2.5f },
    { "bloom",         "Glow",                    0.75f, 0.0f, 2.5f },
    { "tilt_shift",    "Miniature blur",          0.80f, 0.0f, 1.0f },
    { "saturation",    "Saturation",              1.06f, 0.0f, 2.0f },
    { "vignette",      "Dark corners",            0.34f, 0.0f, 1.0f },
    { "camera_pitch",  "Camera pitch",            0.86f, 0.35f, 1.45f },
    { "camera_lens",   "Lens angle",             24.0f, 10.0f, 70.0f },
};
#define LOOK_COUNT (sizeof look_numbers / sizeof *look_numbers)

static void look_ensure(MarshalHandleHeader *h)
{
    size_t i; MarshalAccessReturnCode err;
    for (i = 0u; i < LOOK_COUNT; i++)
    {
        const LookNumber *n = &look_numbers[i];
        marshal_real32_root_get(h, (char *)n->name, n->value, &err);
        if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
        {
            float value = n->value, range[2]; range[0] = n->low; range[1] = n->high;
            marshal_real32_root_set_create_detailed(h, (char *)n->name, value, MARSHAL_MEMBER_UNIT_NONE, (char *)n->text, range, &value);
        }
    }
}
static MarshalHandleHeader *look_create(void)
{
    MarshalHandleHeader *h = marshal_handle_create_root(4096, "TollmereLook", MARSHAL_STRUCT_UNIT_NONE, "The light over Tollmere");
    look_ensure(h);
    return h;
}
static float look_get(MarshalHandleHeader *h, const char *name)
{
    MarshalAccessReturnCode err; size_t i; float fallback = 0.0f;
    for (i = 0u; i < LOOK_COUNT; i++) if (!strcmp(name, look_numbers[i].name)) fallback = look_numbers[i].value;
    return marshal_real32_root_get(h, (char *)name, fallback, &err);
}
static const char *const look_sun[] = { "sun_height", "sun_side", "sun_strength", "exposure" };
static const char *const look_air[] = { "mist", "bloom", "saturation", "vignette" };
static const char *const look_camera[] = { "camera_pitch", "camera_lens", "tilt_shift" };
static const MarshalUiContextGroup look_groups[] = { { "SUN", look_sun, 4 }, { "AIR", look_air, 4 }, { "CAMERA", look_camera, 3 } };
#endif
