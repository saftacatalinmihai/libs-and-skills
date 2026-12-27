/* client.c - Lanternreach as one sees it: raylib for window, input and sound, our own shaders on rlgl,
   Marshal for numbers and saves, marshal_stream for the wire. One unit; solo.c, store.c and tune.c are
   the others. Runs as a program, as a library that is swapped while it runs (host.c), and in a browser. */
#include <time.h>
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include "../base.h"
#include "../data.h"
#include "../place.h"
#include "../wire.h"
#include "../link.h"
#include "../hall.h"
#include "../store.h"
#include "../bot.h"
#include "art.h"
#include "gfx.h"
#include "shapes.h"
#include "parts.h"
#include "actors.h"
#include "scene.h"
#include "app.h"
#include "fx.h"
#include "sound.h"
#include "net.h"
#include "ui.h"
#include "words.h"
#include "letters.h"
#include "play.h"
#include "hud.h"
#include "trip.h"
#include "panels.h"
#include "together.h"
#include "pad.h"
#include "watch.h"
#include "lamplings.h"
#include "title.h"

static void app_sizes(App *a)
{
    static const F32 PIXELS[3] = { 1.5e6f, 2.6e6f, 6.0e6f }; Ui *u = &a->ui; F32 w = (F32)maxu(320, (U32)GetScreenWidth()), h = (F32)maxu(200, (U32)GetScreenHeight()), scale = h / (a->touch ? 452.0f : 720.0f) * a->tune.ui_scale * a->settings.scale, part; U32 q = minu(a->settings.flags & 3u, 2);
    scale = minf(scale, w / 868); scale = minf(scale, h / 452); scale = maxf(scale, 0.3f); u->scale = scale; u->w = w / scale; u->h = h / scale; ui_fonts(u);
    part = a->tune.render_scale; if (w * h * part * part > PIXELS[q]) part = sqrtf(PIXELS[q] / (w * h)); part *= 1 - a->ease; gfx_quality(&a->gfx, q); gfx_targets(&a->gfx, (U32)(w * part), (U32)(h * part)); gfx_shadow_size(&a->gfx, q == 0 ? 1024u : 2048u);
}

static void app_begin(App *a)
{
    Prop *scratch = malloc(sizeof(Prop) * PROP_MAX); U32 i;
    a->socket = -1; a->bag_pick = -1; if (store_settings_read(save_path("settings.marshal"), &a->settings) != 1) { memset(&a->settings, 0, sizeof a->settings); a->settings.sound = 0.7f; a->settings.music = 0.5f; a->settings.turn = 0.5f; a->settings.scale = 1; a->settings.flags = 1; a->unchosen = 1; }
    if (a->settings.scale < 0.5f) a->settings.scale = 1;
#if defined(PLATFORM_WEB)
    /* a page that a server handed out knows its server */
    if (!a->settings.server[0] || !strcmp(a->settings.server, "localhost")) EM_ASM({ if (Module.server) stringToUTF8(Module.server, $0, $1); }, a->settings.server, (int)sizeof a->settings.server);
#endif
#if defined(PLATFORM_WEB)
    tune_open(&a->tuner, "/save/view.marshal");
#else
    { char path[600]; snprintf(path, sizeof path, "%sview.marshal", GetApplicationDirectory()); tune_open(&a->tuner, path); }
#endif
    tune_read(&a->tuner, &a->tune); a->island = malloc(sizeof *a->island); island_build(a->island, scratch); free(scratch);
#if defined(PLATFORM_WEB)
    if (a->unchosen && EM_ASM_INT({ return matchMedia('(pointer: coarse)').matches ? 1 : 0; })) a->settings.flags &= ~3u;     /* a phone starts with the light picture */
#endif
    a->gfx.quality = minu(a->settings.flags & 3u, 2); gfx_init(&a->gfx); app_sizes(a); a->stage.art = &a->gfx.art; scene_init(&a->scene, a->island, &a->gfx.art); fx_buffers(a); icons_paint(&a->ui); map_paint(&a->ui, a->island); items_photograph(a); sound_init(&a->sound);
#if defined(PLATFORM_WEB)
    a->touch = EM_ASM_INT({ return matchMedia('(pointer: coarse)').matches ? 1 : 0; });       /* a phone, before the first finger lands */
#endif
    a->cam_dist = a->tune.camera_distance; a->cam_now = a->cam_dist; a->day = 0.27f; a->fade = 1; for (i = 0; i < CHARACTER_MAX; i++) if (a->settings.characters[i].name[0]) { a->slot = i; break; } for (i = 0; i < ZONE_COUNT; i++) a->zone_flames[i] = 1; if (!characters_count(a)) { a->mode = MODE_CREATE; a->create_look[0] = 1; a->create_look[1] = 9; a->create_look[2] = 2; a->create_look[3] = 0; name_invent(a); }
}

/* The fingers on the glass. raylib forgets to let go of a finger when two leave at once or when the
   phone takes the touch away, and then a hero runs on alone, so the page is asked who is really there. */
#if defined(PLATFORM_WEB)
EM_JS(int, web_finger_here, (int id), { return !Module.fingers || Module.fingers.indexOf(id) >= 0 ? 1 : 0; });
EM_JS(int, web_mouse_used, (void), { var m = Module.mouse ? 1 : 0; Module.mouse = false; return m; });        /* a real mouse, not one the browser makes out of a finger */
#endif
static void app_touches(App *a)
{
    int i, n = GetTouchPointCount(); a->touches = 0;
    for (i = 0; i < n && a->touches < 8; i++)
    {
#if defined(PLATFORM_WEB)
        if (!web_finger_here(GetTouchPointId(i))) continue;
#endif
        a->touch_id[a->touches] = GetTouchPointId(i); a->touch_at[a->touches++] = GetTouchPosition(i);
    }
    if (a->touches) a->touch = 1;
#if defined(PLATFORM_WEB)
    if (web_mouse_used()) a->touch = 0;
#endif
    if (a->mode == MODE_PLAY && a->has_frame) return;
    /* a finger that was down before the game began is nobody's thumb */
    memset(a->fingers, 0, sizeof a->fingers);
    for (i = 0; i < a->touches; i++) { a->fingers[i].live = 1; a->fingers[i].id = a->touch_id[i]; a->fingers[i].role = 9; }
}
/* Which finger presses buttons: the last to land that is not busy walking or holding an ability. */
static int app_finger(const App *a)
{
    int i; U32 k;
    for (i = a->touches - 1; i >= 0; i--)
    {
        for (k = 0; k < 8u; k++) if (a->fingers[k].live && a->fingers[k].id == a->touch_id[i] && (a->fingers[k].role == 1 || a->fingers[k].role >= 10)) break;
        if (k == 8u) return i;
    }
    return -1;
}
static void app_pointer(App *a)
{
    Ui *u = &a->ui; int finger; Vector2 m; app_touches(a); finger = app_finger(a); m = finger >= 0 ? a->touch_at[finger] : GetMousePosition(); u->mx = m.x / u->scale; u->my = m.y / u->scale; u->down = a->touch ? finger >= 0 : IsMouseButtonDown(MOUSE_BUTTON_LEFT); u->pressed = IsMouseButtonPressed(MOUSE_BUTTON_LEFT); u->right_pressed = IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
    if (a->touch) { int id = finger >= 0 ? a->touch_id[finger] + 1 : 0; u->pressed = id && id != a->pointer_id; a->pointer_id = id; if (!u->down && !u->pressed) u->mx = u->my = -1000; } u->taken_last = u->taken; u->taken = 0; u->tip_on = 0; if (a->touch && u->down && u->pressed) u->taken_last = 0;
}

/* One moment of the game without drawing it. */
static void app_time(App *a, F32 dt)
{
    U32 i; a->dt = dt; a->time += dt; a->net_time += dt; a->title_time += dt; a->hurt = maxf(0, a->hurt - dt * 1.6f); a->fade = maxf(0, a->fade - dt * 1.5f); a->big_time = maxf(0, a->big_time - dt); a->level_flash = maxf(0, a->level_flash - dt); a->chat_wake = maxf(0, a->chat_wake - dt); a->own_action = maxf(0, a->own_action - dt); a->act_wait = maxf(0, a->act_wait - dt); a->wait_shown = maxf(0, a->wait_shown - dt); a->turned = maxf(0, a->turned - dt); a->result.age += dt;
    for (i = 0; i < ABILITY_SLOTS; i++) a->cooldown_shown[i] = maxf(0, a->cooldown_shown[i] - dt); for (i = 0; i < COUNT_OF(a->notes); i++) a->notes[i].age += dt; for (i = 0; i < COUNT_OF(a->loot); i++) a->loot[i].age += dt; for (i = 0; i < COUNT_OF(a->chat); i++) a->chat[i].age += dt;
    if (a->mode != MODE_PLAY) return;
    net_receive(a, a->net_time); if (link_update(&a->link, a->net_time) && a->link.frame) play_frame(a, a->link.frame);
    a->step_time += dt; i = 0;
    while (a->step_time >= TICK_DT && i++ < 6u) { a->step_time -= TICK_DT; play_step(a, a->net_time); if (a->net == NET_SOLO && link_update(&a->link, a->net_time) && a->link.frame) play_frame(a, a->link.frame); } if (a->step_time > TICK_DT) a->step_time = 0;
    a->silence += dt; if (a->has_frame) { F32 behind = (F32)(a->sequence - a->frame.move_ack) * TICK_DT; a->lag = mixf(a->lag, clampf(behind, 0, 1), 0.05f); }
    if (a->has_frame) { play_actors(a, dt, clampf((F32)(a->step_time / TICK_DT), 0, 1)); play_near(a); play_camera(a, dt); { F32 want = (F32)a->frame.day / 65536, d = want - a->day; if (d > 0.5f) d -= 1; if (d < -0.5f) d += 1; a->day += fabsf(d) > 0.05f ? d : d * clampf(dt * 2, 0, 1); if (a->day >= 1) a->day -= 1; if (a->day < 0) a->day += 1; } for (i = 0; i < ZONE_COUNT; i++) a->zone_flames[i] = mixf(a->zone_flames[i], a->frame.tide == TIDE_HIGH ? (F32)a->frame.beacon_life[i] / 1000 : a->frame.flames[i] ? 1.0f : 0.0f, clampf(dt * 1.5f, 0, 1)); { Character *c = &a->settings.characters[a->slot]; if (a->frame.level && (c->level != a->frame.level || memcmp(c->look, a->frame.look, 4))) { c->level = a->frame.level; memcpy(c->look, a->frame.look, 4); a->save_settings = 1; } } }
    if (!a->has_frame && a->link.frame && a->link.frame->denied) { static const char *const WHY[] = { "", "Please wait", "That name will not do here", "Somebody has that name already", "The island is full" }; text_copy(a->net_text, sizeof a->net_text, WHY[minu(a->link.frame->denied, 4)]); if (a->link.frame->denied > DENIED_WAIT) { net_close(a); a->mode = MODE_TITLE; return; } }
    if (a->silence > 7 || (a->net == NET_WEB && web_failed(a))) { net_close(a); text_copy(a->net_text, sizeof a->net_text, a->has_frame ? "The connection was lost" : "Nobody answered at that address"); a->mode = MODE_TITLE; a->has_frame = 0; }
    a->save_due += dt; if (a->save_due > 25) { a->save_due = 0; net_save(a); }
}

static void app_picture(App *a, F32 dt)
{
    Gfx *g = &a->gfx; Scene *s = &a->scene; F32 w = (F32)GetScreenWidth(), h = (F32)GetScreenHeight(), fade[4] = { 0.04f, 0.03f, 0.07f, 0 }, cx, cz, sight = a->tune.sight * ((a->settings.flags & 3u) == 0 ? 0.7f : 1), reach = a->tune.shadow, hush = 0; U32 i; int play = a->mode == MODE_PLAY && a->has_frame;
    g->v.time = a->time; g->draws = g->triangles = 0; s->near_count = 0; s->light_count = 0; s->inside = play && a->space != 0; s->see_through = play; for (i = 0; i < ZONE_COUNT; i++) s->zone_flames[i] = a->zone_flames[i];
    if (play) { cx = a->px; cz = a->pz; hush = a->frame.tide == TIDE_HIGH && !a->space ? 1.0f : a->frame.tide == TIDE_WARNING ? 0.25f : 0; } else { F32 sx, sz, turn = 0.35f + 0.1f * sinf(a->title_time * 0.11f), back = a->mode == MODE_CREATE ? 4.2f : 6.0f, side = a->mode == MODE_CREATE ? 0.12f : 0.75f; Vector3 at; title_stage(a, &sx, &sz); cx = sx; cz = sz; at = v3(sx, island_height(a->island, sx, sz) + 1.25f, sz); a->eye = v3(at.x - sinf(turn) * back, at.y + 0.45f, at.z - cosf(turn) * back); a->eye.y = maxf(a->eye.y, island_height(a->island, a->eye.x, a->eye.z) + 0.6f); at.x += cosf(turn) * side; at.z -= sinf(turn) * side; at.y += 0.15f; a->look_at = at; a->day = 0.292f + 0.01f * sinf(a->title_time * 0.05f); a->px = cx; a->py = at.y - 1.4f; a->pz = cz; }
    scene_light(s, &g->v, cx, cz, a->day, hush, play ? (F32)a->frame.rain / 255.0f : 0, a->frame_count < 3u ? 100 : dt); scene_camera(&g->v, a->eye, a->look_at, a->tune.fov * (play && a->frame.self_state & ES_RIDE ? 1.08f : 1), w / h, reach, g->shadow_size);
    fx_step(a, dt); if (play) play_stage(a, dt); fx_places(a, dt); fx_rain(a, dt); stage_sort(&a->stage);
    scene_collect(s, &g->v, cx, cz, sight); scene_sort(s); if (!s->inside) scene_grass(s, cx, cz, a->tune.grass * ((a->settings.flags & 3u) == 0 ? 0.55f : 1)); else s->grass_count = 0; scene_lamps_choose(s, &g->v, cx, cz);
    BeginDrawing(); ClearBackground(BLACK);
    /* the shadows are drawn anew for every second picture, for every one on the finest setting; nobody can tell */
    if (g->shadow_turn++ % (g->quality > 1u ? 1u : 2u) == 0 || distance(cx, cz, g->shadow_x, g->shadow_z) > 4) { scene_draw_shadows(s, g, &a->stage, cx, cz, reach + 5); g->shadow_seen = g->v.shadow_matrix; g->shadow_x = cx; g->shadow_z = cz; } else g->v.shadow_matrix = g->shadow_seen;
    BeginTextureMode(g->scene); { U8 q[3]; develop(g->v.fog_color, q); rlClearColor(q[0], q[1], q[2], 0); } rlEnableDepthMask(); /* or the depth of the picture before stays */ rlClearScreenBuffers(); scene_draw(s, g, &a->stage, a->px, a->py, a->pz); fx_draw(a); EndTextureMode();
    { F32 low = play && a->frame.health_max ? clampf((0.35f - (F32)a->frame.health / (F32)a->frame.health_max) * 2, 0, 0.6f) : 0; fade[3] = smooth01(a->fade); scene_finish(g, (U32)w, (U32)h, a->tune.bloom, a->tune.saturation * (play && !a->frame.health ? 0.35f : 1), maxf(a->hurt * 0.7f, low * (0.8f + 0.2f * sinf(a->time * 5))), s->hush, fade, s->inside); }
}

static void app_glass(App *a)
{
    Ui *u = &a->ui;
    if (a->mode == MODE_PLAY && a->has_frame) 
    {   /* what lies under an open board does not hear the pointer */
        F32 mx = u->mx, my = u->my; int under = a->panel && inside(u, u->cover[0], u->cover[1], u->cover[2], u->cover[3]);
        if (under) u->mx = u->my = -1000;
        if (!a->hide) hud_draw(a);
        u->mx = mx; u->my = my; memset(u->cover, 0, sizeof u->cover); panels_draw(a);
    }
    else if (a->mode == MODE_PLAY) { text_mid(u, FONT_TITLE, u->w / 2, u->h / 2 - 20, EMBER, a->net == NET_SOLO ? "Lighting the lamps" : "Looking for the island"); if (a->net != NET_SOLO && button(u, u->w / 2 - 60, u->h / 2 + 30, 120, 34, "Give up", 1)) { net_close(a); a->mode = MODE_TITLE; } }
    else if (title_world(a), a->mode == MODE_CREATE) title_create(a); else title_pick(a);
    tip_draw(u); pad_draw(a); if (a->touch && u->h > u->w * 1.05f) { box(u, 0, 0, u->w, u->h, rgba(20, 16, 28, 0.9f)); text_mid(u, FONT_HUGE, u->w / 2, u->h / 2 - 30, EMBER, "Turn your phone sideways"); }
    if (a->status[0]) text_shadow(u, FONT_SMALL, 6, u->h - 16, FAINT, a->status);
}

static void app_listen(App *a, F32 dt)
{
    Audio *s = &a->sound; F32 best = 0; U32 i, zone = 0; int play = a->mode == MODE_PLAY && a->has_frame; s->sound_volume = a->settings.sound; s->music_volume = a->settings.music; s->menu = !play; s->inside = mixf(s->inside, play && a->space ? 1.0f : 0.0f, clampf(dt, 0, 1)); s->fight = mixf(s->fight, play && a->frame.self_state & ES_FIGHT ? 1.0f : 0.0f, clampf(dt * (a->frame.self_state & ES_FIGHT ? 1.5f : 0.3f), 0, 1)); s->hush = a->scene.hush; s->rain = play && !a->space ? a->scene.rain * (1 - a->scene.hush) : 0; s->night = a->gfx.v.night;
    for (i = 0; i < ZONE_COUNT; i++) if (a->scene.mood[i] > best) { best = a->scene.mood[i]; zone = i; } s->zone = zone; sound_update(s, dt);
}

/* A slow machine gets a coarser picture before it gets a slower game: the 3D is drawn smaller, the letters stay sharp.
   Every step is a trial. A smaller picture that is not faster was not what held things up (a phone that saves its
   battery shows 30 a second whatever is drawn), so it goes back to sharp; a larger one that is slower is taken back too,
   and the next try waits longer. */
static void app_ease(App *a, F32 dt)
{
    F32 ms = a->frame_ms, was = a->ease_ms; int slow = ms > 22 && ms > a->ease_floor * 1.25f, coarse = a->unchosen && a->settings.flags & 3u;
    a->ease_wait -= dt; if (a->ease_wait > 0 || a->frame_count < 90u) return;
    a->ease_wait = 2; a->ease_ms = 0; if (ms < a->ease_floor * 0.8f) a->ease_floor = 0;
    if (was > 0 && a->ease > a->ease_from && ms > was * 0.93f)      /* no faster */
    {
        if (a->ease < 0.45f) { a->ease = 0.45f; a->ease_ms = was; return; }      /* a screen that waits for its beat only shows a large step */
        if (ms > 36 && coarse) { a->settings.flags &= ~3u; a->ease = 0; a->unchosen = 0; a->ease_wait = 4; return; }
        a->ease = a->ease_from; a->ease_floor = ms; return;
    }
    if (was > 0 && a->ease < a->ease_from && slow) { a->ease = a->ease_from; a->ease_rest = minf(240, a->ease_rest * 2); a->ease_calm = 0; return; }
    a->ease_from = a->ease;
    if (slow && a->ease < 0.45f) { a->ease = minf(0.45f, a->ease + (ms > 40 ? 0.2f : 0.1f)); a->ease_ms = ms; a->ease_rest = maxf(a->ease_rest, 12); a->ease_calm = 0; }
    else if (slow && coarse) { a->settings.flags &= ~3u; a->ease = 0; a->unchosen = 0; }      /* smaller was not enough: the light picture */
    else if (!slow && a->ease > 0) { a->ease_calm += 2; if (a->ease_calm >= a->ease_rest) { a->ease = maxf(0, a->ease - 0.1f); a->ease_ms = ms; a->ease_calm = 0; } }
}

/* Words that a phone's own keyboard wrote */
static void app_words(App *a)
{
    char t[64]; U32 what = words_take(a, t, sizeof t);
    if (what == WORDS_NAME) { text_copy(a->create_name, sizeof a->create_name, t); name_clean(a->create_name); }
    if (what == WORDS_SERVER) text_copy(a->settings.server, sizeof a->settings.server, t);
    if (a->mode != MODE_PLAY || !a->has_frame) return;
    if (what == WORDS_LODGE) link_say(&a->link, SAY_FOUND, t);
    if (what == WORDS_WHISPER) link_say(&a->link, SAY_WHISPER, TextFormat("%s %s", a->whisper_to, t));
    if (what == WORDS_CHAT) { text_copy(a->chat_text, sizeof a->chat_text, t); chat_send(a); }
}

static void app_step(App *a)
{
    F32 dt = clampf(GetFrameTime(), 0.0005f, 0.1f); a->frame_count++; a->frame_ms = mixf(a->frame_ms, dt * 1000, 0.05f); app_ease(a, dt);
    tune_read(&a->tuner, &a->tune); app_sizes(a); app_pointer(a); pad_pointer(a, dt);
    if (IsKeyPressed(KEY_F10)) a->tuning = !a->tuning; if (IsKeyPressed(KEY_F11)) ToggleBorderlessWindowed();
    if (a->mode == MODE_PLAY && a->has_frame) { play_fingers(a); play_keys(a); pad_play(a, dt); }
    app_words(a);
    app_time(a, dt); app_picture(a, dt); app_glass(a); if (a->mode == MODE_PLAY && a->has_frame && !a->tuning) play_pointer(a, dt);
    if (a->tuning) tune_draw(&a->tuner, GetScreenWidth(), GetScreenHeight());
    if (a->shot) { rlDrawRenderBatchActive(); { Image im; im.width = GetScreenWidth(); im.height = GetScreenHeight(); im.data = rlReadScreenPixels(im.width, im.height); im.mipmaps = 1; im.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8; ExportImage(im, a->shot_name); UnloadImage(im); } a->shot = 0; }
    EndDrawing(); app_listen(a, dt); if (a->save_settings && !IsMouseButtonDown(MOUSE_BUTTON_LEFT)) settings_save(a);
    if (a->quit && a->mode == MODE_PLAY) { a->quit = 0; net_close(a); save_flush(); a->mode = MODE_TITLE; a->fade = 1; a->panel = PANEL_NONE; sound_play(&a->sound, S_CLOSE, 0.6f, 0); }
}
static void app_end(App *a) { net_close(a); settings_save(a); }

/* ---- for host.c ---- */
size_t app_size(void) { return sizeof(App); }
void app_open(void *state) { app_begin(state); }
void app_frame(void *state, U32 reloads, const char *status) { App *a = state; if (reloads != a->reloads) { a->reloads = reloads; tune_refresh(&a->tuner); gfx_shades(&a->gfx); a->ui.built_scale = 0; } if (status) text_copy(a->status, sizeof a->status, status); app_step(a); }
void app_close(void *state) { app_end(state); }

#if !defined(LR_LIBRARY)
#include "script.h"
static App *app;
#if defined(PLATFORM_WEB)
static int ready;
EMSCRIPTEN_KEEPALIVE void web_ready(void) { ready = 1; }
EMSCRIPTEN_KEEPALIVE void web_leaving(void) { if (app) net_save(app); }
static void web_size(void) { static int w, h; int nw = EM_ASM_INT({ return Math.round(window.innerWidth * Math.min(window.devicePixelRatio || 1, 3)); }), nh = EM_ASM_INT({ return Math.round(window.innerHeight * Math.min(window.devicePixelRatio || 1, 3)); }); if (nw != w || nh != h) { w = nw; h = nh; SetWindowSize(w, h); EM_ASM({ var c = document.getElementById("canvas"); c.style.width = window.innerWidth + "px"; c.style.height = window.innerHeight + "px"; }); } }
static void web_frame(void) { if (!ready) return; web_size(); if (!app) { app = calloc(1, sizeof *app); app_begin(app); EM_ASM({ if (Module.shown) Module.shown(); }); } app_step(app); }
#endif
int main(int count, char **words)
{
    SetTraceLogLevel(LOG_WARNING); SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT); InitWindow(1280, 720, "Lanternreach"); SetExitKey(KEY_NULL);
#if defined(PLATFORM_WEB)
    (void)count; (void)words; EM_ASM({ if (Module.openSaves) Module.openSaves(); else { try { FS.mkdir("/save"); } catch (e) { } _web_ready(); } }); emscripten_set_main_loop(web_frame, 0, 1);
#else
    app = calloc(1, sizeof *app); if (!app) return 1; if (count > 1) { int r = script_run(app, count, words); CloseWindow(); return r; }
    SetTargetFPS(120); app_begin(app); while (!WindowShouldClose()) app_step(app); app_end(app); CloseWindow();
#endif
    return 0;
}
#endif
