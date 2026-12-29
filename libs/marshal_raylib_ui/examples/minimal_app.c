/*
 * minimal_app.c - Minimal hot-reloadable Marshal + marshal_raylib_ui.h starter
 *
 * From the libs-and-skills root, run make ui, then ./build/marshal_raylib_ui.
 * Edit libs/marshal_raylib_ui/examples/minimal_app.c and press F6 to reload.
 */

#include <math.h>
#include <stdio.h>

#define MARSHAL_RAYLIB_UI_IMPLEMENTATION
#include "marshal_hot_api.h"

static const Color APP_COL_VOID     = {  10,  13,  19, 255 };
static const Color APP_COL_RING_DIM = {  62,  82, 112, 175 };
static const Color APP_COL_AMBER    = { 255, 178,  64, 255 };

static float app_clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* ---------- 1. Schema & Migration ---------- */

static void ensure_config_members(MarshalHandleHeader *h)
{
    MarshalAccessReturnCode err;

    marshal_int32_root_get(h, "count", 8, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        int32 def = 8;
        int32 r[2] = { 1, 48 };
        marshal_int32_root_set_create_detailed(h, "count", def, MARSHAL_MEMBER_UNIT_NONE, "Node count", r, &def);
    }

    marshal_real32_root_get(h, "radius", 160.0f, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float def = 160.0f;
        float r[2] = { 40.0f, 340.0f };
        marshal_real32_root_set_create_detailed(h, "radius", def, MARSHAL_MEMBER_UNIT_NONE, "Ring radius", r, &def);
    }

    marshal_real32_root_get(h, "speed", 1.0f, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float def = 1.0f;
        float r[2] = { -4.0f, 4.0f };
        marshal_real32_root_set_create_detailed(h, "speed", def, MARSHAL_MEMBER_UNIT_NONE, "Orbit speed", r, &def);
    }

    float rgb[3] = { 0.28f, 0.81f, 1.0f };
    if (marshal_real32_root_vector_get(h, "color_rgb", rgb, 3) == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float r[2] = { 0.0f, 1.0f };
        marshal_real32_root_vector_set_create_detailed(h, "color_rgb", rgb, 3, MARSHAL_MEMBER_UNIT_NONE, "Node color", r, rgb);
    }

    marshal_boolean_root_get(h, "show_links", TRUE, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        boolean def = TRUE;
        marshal_boolean_root_set_create_detailed(h, "show_links", def, MARSHAL_MEMBER_UNIT_NONE, "Connect nodes", &def);
    }
}

static MarshalHandleHeader *create_default_config(void)
{
    MarshalHandleHeader *h = marshal_handle_create_root(4096, "MinimalConfig", MARSHAL_STRUCT_UNIT_NONE,
                                                        "Minimal Marshal + raylib radial UI config");
    if (h != NULL) ensure_config_members(h);
    return h;
}

/* ---------- 2. Contextual Groups & Hit-Test ---------- */

static const char *const GRP_RING[]  = { "radius", "speed", "show_links" };
static const char *const GRP_NODES[] = { "count", "color_rgb" };

static const MarshalUiContextGroup APP_GROUPS[] = {
    { "NODES", GRP_NODES, 2 },
    { "RING",  GRP_RING,  3 },
};

typedef struct {
    MarshalHandleHeader *h;
    int sw, sh;
} HitCtx;

static int app_hit_test(Vector2 mouse, void *user)
{
    HitCtx *ctx = (HitCtx *)user;
    MarshalAccessReturnCode err;
    float radius = marshal_real32_root_get(ctx->h, "radius", 160.0f, &err);
    Vector2 c = { ctx->sw * 0.5f, ctx->sh * 0.5f };
    float d = hypotf(mouse.x - c.x, mouse.y - c.y);

    if (fabsf(d - radius) < 22.0f) return 0; /* NODES */
    if (d < radius + 40.0f)        return 1; /* RING */
    return -1;
}

/* ---------- 3. Atomic Auto-Save ---------- */

static float  g_save_timer = 0.0f;
static bool   g_drag_ring  = false;

static bool autosave_config(MarshalHandleHeader *h, const MarshalUiState *ui)
{
    char cfg_path[512], tmp_path[520];
    int n1 = snprintf(cfg_path, sizeof(cfg_path), "%s%s", GetApplicationDirectory(), ui->config_filename);
    if (n1 < 0 || (size_t)n1 >= sizeof(cfg_path)) return false;
    int n2 = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", cfg_path);
    if (n2 < 0 || (size_t)n2 >= sizeof(tmp_path)) return false;
    bool ok = marshal_handle_write_to_file(h, tmp_path) ? true : false;
    if (ok && rename(tmp_path, cfg_path) == 0) return true;
    remove(tmp_path);
    return false;
}

/* ---------- 4. Hot-Reload Entrypoints ---------- */

void app_init(AppState *state)
{
    mrui_init(&state->ui, "minimal_config.marshal");
    state->config = mrui_load_or_create(&state->ui, create_default_config);
    if (state->config != NULL)
        ensure_config_members(state->config);
}

void app_frame(AppState *state)
{
    MarshalHandleHeader *h = state->config;
    if (h == NULL) return;
    MarshalAccessReturnCode err;
    int sw = GetScreenWidth();
    int sh = GetScreenHeight();
    float dt = fminf(GetFrameTime(), 0.05f);

    /* Module statics reset on dlopen. Migrate the live config once per reload. */
    static int applied_reload = 0;
    if (applied_reload != state->reload_count)
    {
        ensure_config_members(h);
        applied_reload = state->reload_count;
    }

    /* Periodic auto-save every 5s */
    g_save_timer += dt;
    if (g_save_timer >= 5.0f)
    {
        g_save_timer = 0.0f;
        autosave_config(h, &state->ui);
    }

    int32   count      = marshal_int32_root_get(h, "count", 8, &err);
    float   radius     = marshal_real32_root_get(h, "radius", 160.0f, &err);
    float   speed      = marshal_real32_root_get(h, "speed", 1.0f, &err);
    boolean show_links = marshal_boolean_root_get(h, "show_links", TRUE, &err);
    float   rgb[3]     = { 0.28f, 0.81f, 1.0f };
    marshal_real32_root_vector_get(h, "color_rgb", rgb, 3);

    state->sim_time += dt * speed;

    Vector2 center = { sw * 0.5f, sh * 0.5f };
    Vector2 mouse  = GetMousePosition();
    float   mdist  = hypotf(mouse.x - center.x, mouse.y - center.y);

    /* Direct manipulation (Bret Victor style): drag ring radius, scroll wheel for count */
    bool ui_busy = (state->ui.active_widget != -1) || (state->ui.active_text_member != -1)
                || state->ui.pie_open || state->ui.ui_visible
                || (state->ui.ctx_group_index >= 0) || mrui_is_ctrl_down();

    if (!ui_busy)
    {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && fabsf(mdist - radius) < 18.0f)
            g_drag_ring = true;
        if (g_drag_ring && IsMouseButtonDown(MOUSE_BUTTON_LEFT))
        {
            radius = app_clampf(mdist, 40.0f, 340.0f);
            marshal_real32_root_set(h, "radius", radius);
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT))
            g_drag_ring = false;

        float wheel = GetMouseWheelMove();
        if (fabsf(wheel) > 0.01f && fabsf(mdist - radius) < 28.0f)
        {
            count = (int32)app_clampf((float)count + (wheel > 0 ? 1.0f : -1.0f), 1.0f, 48.0f);
            marshal_int32_root_set(h, "count", count);
        }
    }
    else
    {
        g_drag_ring = false;
    }

    Color col = {
        (unsigned char)(app_clampf(rgb[0], 0.0f, 1.0f) * 255.0f),
        (unsigned char)(app_clampf(rgb[1], 0.0f, 1.0f) * 255.0f),
        (unsigned char)(app_clampf(rgb[2], 0.0f, 1.0f) * 255.0f),
        255
    };

    BeginDrawing();
    ClearBackground(APP_COL_VOID);

    DrawCircleLines((int)center.x, (int)center.y, radius, g_drag_ring ? APP_COL_AMBER : APP_COL_RING_DIM);

    int n = (count < 1) ? 1 : (count > 48 ? 48 : count);
    Vector2 pts[48];
    for (int i = 0; i < n; i++)
    {
        float ang = state->sim_time + ((float)i / (float)n) * 2.0f * PI;
        pts[i] = (Vector2){ center.x + cosf(ang) * radius, center.y + sinf(ang) * radius };
    }
    if (show_links && n >= 2)
    {
        Color lc = col; lc.a = 90;
        for (int i = 0; i < n; i++)
            DrawLineEx(pts[i], pts[(i + 1) % n], 1.4f, lc);
    }
    for (int i = 0; i < n; i++)
        DrawCircleV(pts[i], 10.0f, col);

    HitCtx hit_ctx = { h, sw, sh };
    MarshalHandleHeader *before = state->config;
    mrui_update_and_draw(
        &state->config, &state->ui, create_default_config,
        app_hit_test, &hit_ctx,
        APP_GROUPS, (int)(sizeof(APP_GROUPS) / sizeof(APP_GROUPS[0])),
        sw, sh
    );
    if (state->config != before && state->config != NULL)
        ensure_config_members(state->config);

    EndDrawing();
}

void app_shutdown(AppState *state)
{
    if (state->config != NULL)
    {
        autosave_config(state->config, &state->ui);
        marshal_handle_free(state->config);
        state->config = NULL;
    }
}
