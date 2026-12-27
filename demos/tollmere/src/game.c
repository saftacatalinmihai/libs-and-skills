/*
 * game.c - Tollmere, the client. Browser: online with the server that sent the page, or
 * alone with ?solo. Desktop: alone. Alone means that the same mere (mere.h) runs in here.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MARSHAL_STREAM_IMPLEMENTATION
#include "marshal_stream.h"
#define MARSHAL_RAYLIB_UI_IMPLEMENTATION
#include "marshal_hot_api.h"        /* AppState: the Marshal config and its radial UI */
#include "mere.h"
#include "look.h"
#include "place.h"
#include "render.h"
#include "sound.h"
#if defined(PLATFORM_WEB)
#include <emscripten/emscripten.h>
#endif

#define UNDO_MAX   PUZZLE_MOVES
#define STEP_TIME  0.145f

typedef struct Glide { Vector3 from, to; float start, length, hop; } Glide;
typedef struct Ghost { U32 here, seed, cell, isle, facing; float turn, rang; Glide at; } Ghost;
typedef struct Sound_Arc { Vector3 from, way; float start, length; int glass; } Sound_Arc;
enum { SCENE_MERE, SCENE_ISLE };

static struct {
    AppState app; Font title, text; float ui, time, dt; int width, height;
    Mesh keeper, ring_base, bell[2], lily, reeds, cradle, chorus, shrine, flame, bridge[4], mere_belfry_bell; Place mere, isle;
    Camera3D camera; Vector3 look_at; float look_far;
    int scene, next_scene, next_isle, leaving; float fade;

    /* the shared world, as heard */
    int joined, solo; U32 tide, slot, seed, solved, helped, keepers, woken, chorus_count, bridge_step, isle_woken[LEVEL_COUNT]; Ghost ghost[TIDE_KEEPERS]; float bridge_up[4], chorus_at; int bridges_seen;
    Mere *alone; float alone_clock;

    /* one isle */
    U32 isle_index, role, count, echo_id, echo_seed, echo_uses, echo_skip, echo_count, echo_pool; U8 moves[PUZZLE_MOVES], echo[PUZZLE_MOVES];
    Puzzle puzzle; PuzzleState start, state, undo[UNDO_MAX]; int won, was_awake; float won_at; U32 answer_turns, answer_first, answer_number; int answered;
    Glide keeper_at[2], bell_at[PUZZLE_THINGS], pad_at[PUZZLE_THINGS]; float facing[2], swing_at[PUZZLE_THINGS], swing_way[PUZZLE_THINGS], reed_bow[PUZZLE_REEDS], reed_at[PUZZLE_REEDS], reed_way[PUZZLE_REEDS]; Sound_Arc waves[24]; int wave_next;
    int look_way[2];

    /* hands */
    float key_wait; int queued, down, was_down, pressed, dragging; Vector2 finger, finger_from; int seen_title, touch; char toast[160]; float toast_until; int greeted, button_row; float button_x;
    double slow; int frames;
} G;

/* ---- names ---- */
static void name_write(U32 seed, char out[40])
{
    static const char *const first[32] = { "Alder", "Wren", "Sorrel", "Tansy", "Rowan", "Heron", "Linnet", "Bracken", "Fennel", "Marlow", "Osier", "Plover", "Quill", "Sedge", "Teasel", "Umber", "Vesper", "Willow", "Yarrow", "Aster", "Briar", "Clover", "Dunlin", "Ember", "Finch", "Gorse", "Hazel", "Iris", "Juniper", "Kestrel", "Lark", "Moss" };
    static const char *const last[32] = { "Bellweather", "Tidewell", "Marsh", "Lowwater", "Reedham", "Copperhand", "Stillwater", "Evenfall", "Lanternwick", "Fenn", "Goodring", "Harbour", "Inkpen", "Longstride", "Mereday", "Northlight", "Oarsman", "Pennywhistle", "Quayle", "Ripple", "Softstep", "Thistledown", "Undertow", "Vane", "Waterman", "Yarn", "Ashdown", "Brook", "Cloudsley", "Driftwood", "Eddy", "Foxglove" };
    U32 h = seed_mix(seed);
    if (!seed) strcpy(out, "the old keeper"); else snprintf(out, 40, "%s %s", first[h & 31u], last[h >> 5 & 31u]);
}
static Vector4 cloak_color(U32 seed)
{
    static const float c[10][3] = { { 0.80f, 0.27f, 0.25f }, { 0.20f, 0.42f, 0.62f }, { 0.90f, 0.60f, 0.22f }, { 0.42f, 0.30f, 0.56f }, { 0.24f, 0.52f, 0.46f }, { 0.86f, 0.46f, 0.50f }, { 0.35f, 0.42f, 0.28f }, { 0.74f, 0.70f, 0.66f }, { 0.55f, 0.24f, 0.36f }, { 0.28f, 0.30f, 0.44f } };
    const float *p = c[(seed_mix(seed) >> 12) % 10u]; return v4(p[0], p[1], p[2], 1.0f);
}
static void toast(const char *text) { snprintf(G.toast, sizeof G.toast, "%s", text); G.toast_until = G.time + 6.0f; }

/* ---- the line to the server ---- */
static void say(const U8 *bytes, U32 size)
{
    if (G.solo) { if (G.alone != NULL) mere_hear(G.alone, 0u, bytes, size); return; }
#if defined(PLATFORM_WEB)
    EM_ASM({ if (Module.tideSend) Module.tideSend(HEAPU8.slice($0, $0 + $1)); }, bytes, size);
#endif
}
static void say1(U32 kind) { U8 b = (U8)kind; say(&b, 1u); }

static Vector3 world_at(U32 cell) { return v3((float)(cell % WORLD_WIDTH), 0.05f, (float)(cell / WORLD_WIDTH)); }
static void glide_set(Glide *g, Vector3 to, float start, float length, float hop) { g->from = g->to; g->to = to; g->start = start; g->length = length; g->hop = hop; }
static void glide_put(Glide *g, Vector3 at) { g->from = g->to = at; g->start = 0; g->length = 0.01f; g->hop = 0; }
static Vector3 glide_now(const Glide *g)
{
    float f = Clamp((G.time - g->start) / g->length, 0, 1), s = f*f*(3 - 2*f); Vector3 p = Vector3Lerp(g->from, g->to, g->hop > 0 ? Lerp(f, s, 0.35f) : s);
    p.y += g->hop * sinf(f * PI); return p;
}
static float turn_of(U32 way) { static const float a[4] = { PI, PI/2, 0, -PI/2 }; return a[way & 3u]; }

static void ghost_step(Ghost *g, U32 way) { U32 next = world_step(g->cell, way); g->facing = way; g->cell = next; g->at.to = glide_now(&g->at); glide_set(&g->at, world_at(next), G.time, STEP_TIME * 1.15f, 0.07f); }

static void hear(const U8 *data, U32 size)
{
    Bytes b = bytes_make((U8 *)(uintptr_t)data, size); U32 kind = get_n(&b, 1u), i, n; char name[40], line[160]; static TideEvent e[TIDE_EVENTS];
    switch (kind)
    {
    case HEAR_WELCOME:
        if (get_n(&b, 4u) != WIRE_SCHEMA) return;
        G.tide = get_n(&b, 2u); G.slot = get_n(&b, 1u) & 127u; G.seed = get_n(&b, 4u); { U32 cell = get_n(&b, 2u); for (i = 0u; i < TIDE_KEEPERS; i++) G.ghost[i].here = 0u; G.solved = get_n(&b, 4u); G.helped = get_n(&b, 4u);
        for (n = get_n(&b, 1u); n && b.ok; n--)
        {
            Ghost *g = &G.ghost[get_n(&b, 1u) & 127u]; U32 bits; g->seed = get_n(&b, 4u); g->cell = get_n(&b, 2u) % WORLD_CELLS; bits = get_n(&b, 1u);
            g->isle = bits & 15u; g->facing = bits >> 4 & 3u; g->here = 1u; g->rang = -100; g->turn = turn_of(g->facing); glide_put(&g->at, world_at(g->cell));
        }
        { Ghost *g = &G.ghost[G.slot]; g->here = 1u; g->seed = G.seed; g->cell = cell % WORLD_CELLS; g->isle = 0u; g->facing = MOVE_SOUTH; g->turn = 0; g->rang = -100; glide_put(&g->at, world_at(g->cell)); } }
        if (!G.joined) { G.look_at = world_at(G.ghost[G.slot].cell); if (G.helped) { snprintf(line, sizeof line, "Your echoes have helped %u keepers so far.", G.helped); toast(line); } }
        G.joined = 1;
        if (G.scene == SCENE_ISLE) { U8 out[2]; out[0] = SAY_ENTER; out[1] = (U8)G.isle_index; say(out, 2u); }      /* back after a lost line, still at it */
        break;
    case HEAR_TICK:
        n = tick_read(data, size, e);
        for (i = 0u; i < n; i++)
        {
            Ghost *g = &G.ghost[e[i].slot]; int me = e[i].slot == G.slot;
            switch (e[i].kind)
            {
            case TIDE_JOIN: if (me) break; g->here = 1u; g->seed = e[i].seed; g->cell = e[i].value % WORLD_CELLS; g->isle = 0u; g->facing = MOVE_SOUTH; g->rang = -100; g->turn = 0; glide_put(&g->at, world_at(g->cell)); ring_add(g->at.to.x, g->at.to.z, 0.35f); break;
            case TIDE_GONE: if (!me) g->here = 0u; break;
            case TIDE_STEP: if (!me && g->here) ghost_step(g, e[i].value); break;
            case TIDE_RING: if (!me && g->here && !g->isle) { g->rang = G.time; if (G.scene == SCENE_MERE) { float d = Vector3Distance(g->at.to, G.look_at); ring_add(g->at.to.x, g->at.to.z, 0.7f); sound_bell(0, (int)(seed_mix(g->seed) % BELL_NOTES), 0.35f / (1.0f + d*0.25f)); } } break;
            case TIDE_ENTER: if (!me) g->isle = e[i].value + 1u; break;
            case TIDE_LEAVE: if (!me) g->isle = 0u; break;
            case TIDE_SOLVED: if (!me && g->here && e[i].value < LEVEL_COUNT) { if (G.scene == SCENE_MERE) ring_add(g->at.to.x, g->at.to.z, 1.0f); name_write(g->seed, name); snprintf(line, sizeof line, "%s woke %s.", name, levels[e[i].value].name); if (G.scene == SCENE_MERE) toast(line); } break;
            case TIDE_CHORUS: G.chorus_at = G.time; toast("A chorus! The whole mere wakes for a while."); { int k; for (k = 0; k < 4; k++) sound_bell(k & 1, k*2, 0.5f); } if (G.scene == SCENE_MERE) ring_add(32, 24, 2.2f); break;
            default: break;
            }
        }
        break;
    case HEAR_MERE:
        G.keepers = get_n(&b, 4u); G.woken = get_n(&b, 4u); G.chorus_count = get_n(&b, 4u); G.bridge_step = get_n(&b, 4u); get_n(&b, 2u); for (i = 0u; i < LEVEL_COUNT; i++) G.isle_woken[i] = get_n(&b, 4u);
        { int up = G.bridge_step ? (int)mere_bridges(G.woken, G.bridge_step) : 0; if (G.bridges_seen >= 0 && up > G.bridges_seen) { snprintf(line, sizeof line, "A bridge has risen to %s.", grove_names[up]); toast(line); } G.bridges_seen = up; }
        break;
    case HEAR_ECHO:
    {
        U32 isle = get_n(&b, 1u), role = get_n(&b, 1u), id = get_n(&b, 4u), seed = get_n(&b, 4u), uses = get_n(&b, 4u), pool = get_n(&b, 2u), count = get_n(&b, 2u); const U8 *moves = get_bytes(&b, count);
        if (!b.ok || G.scene != SCENE_ISLE || isle != G.isle_index || role != (G.role ^ 1u) || G.count || count > PUZZLE_MOVES) break;
        G.echo_id = id; G.echo_seed = seed; G.echo_uses = uses; G.echo_count = count; G.echo_pool = pool; memcpy(G.echo, moves, count);
        break;
    }
    case HEAR_ANSWER:
        i = get_n(&b, 1u); G.answer_turns = get_n(&b, 2u); G.answer_first = get_n(&b, 1u); G.solved = get_n(&b, 4u); G.answer_number = get_n(&b, 4u); G.answered = 1;
#if defined(PLATFORM_WEB)
        if (G.solo) EM_ASM({ try { localStorage.setItem('tollmere', $0); } catch (e) {} }, G.solved);
#endif
        break;
    case HEAR_PLACE: { Ghost *g = &G.ghost[G.slot]; g->cell = get_n(&b, 2u) % WORLD_CELLS; glide_set(&g->at, world_at(g->cell), G.time, STEP_TIME, 0); break; }
    case HEAR_THANKS: i = get_n(&b, 1u); name_write(get_n(&b, 4u), name); n = get_n(&b, 4u); snprintf(line, sizeof line, "%s just finished %s with your echo. %u in all.", name, i < LEVEL_COUNT ? levels[i].name : "a duet", n); toast(line); sound_bell(1, 7, 0.4f); break;
    default: break;
    }
}
static void mere_send(U32 seat, const U8 *bytes, U32 size) { (void)seat; hear(bytes, size); }
static void mere_account_changed(const Account *a) { (void)a; }
static void mere_echo_added(U32 isle, U32 role, const Echo *e) { (void)isle; (void)role; (void)e; }

static void alone_start(void)
{
    U64 token[2]; U32 a, solved = 0u; token[0] = 1u; token[1] = 1u;
    G.solo = 1; G.alone = (Mere *)malloc(sizeof *G.alone);
    if (G.alone == NULL || !mere_init(G.alone, 1u, 16u, 3u)) return;
#if defined(PLATFORM_WEB)
    solved = (U32)EM_ASM_INT({ try { return localStorage.getItem('tollmere') | 0; } catch (e) { return 0; } });
#endif
    a = account_add(G.alone, token, 41u); account_solve(G.alone, &G.alone->account[a], solved); mere_join(G.alone, a, mere_seat_choose(G.alone, 0u));
}

#if defined(PLATFORM_WEB)
static U8 inbox[WIRE_MESSAGE_MAX];
EMSCRIPTEN_KEEPALIVE U8 *toll_inbox(void) { return inbox; }
EMSCRIPTEN_KEEPALIVE void toll_hear(U32 size) { if (size && size <= sizeof inbox) hear(inbox, size); }
EMSCRIPTEN_KEEPALIVE void toll_lost(void) { G.joined = 0; }
/* What a test, or a curious person in the console, may look at. */
EMSCRIPTEN_KEEPALIVE const char *toll_state(void)
{
    static char s[400]; U32 i, here = 0u; for (i = 0u; i < TIDE_KEEPERS; i++) here += G.ghost[i].here;
    snprintf(s, sizeof s, "{\"joined\":%d,\"solo\":%d,\"scene\":%d,\"isle\":%u,\"cell\":%u,\"slot\":%u,\"tide\":%u,\"here\":%u,\"solved\":%u,\"won\":%d,\"answered\":%d,\"turns\":%u,\"count\":%u,\"echo\":%u,\"role\":%u,\"woken\":%u,\"keepers\":%u,\"helped\":%u,\"fade\":%.2f,\"width\":%d,\"quality\":%.2f}", G.joined, G.solo, G.scene, G.isle_index, G.ghost[G.slot].cell, G.slot, G.tide, here, G.solved, G.won, G.answered, G.answer_turns, G.count, G.echo_id, G.role, G.woken, G.keepers, G.helped, (double)G.fade, G.width, (double)R.quality);
    return s;
}
#endif

/* ---- one isle ---- */
static Vector3 isle_at(U32 cell, float y) { return v3((float)(cell % G.puzzle.width), y, (float)(cell / G.puzzle.width)); }
static float isle_floor(U32 cell) { return G.puzzle.terrain[cell] == TERRAIN_WATER ? WATER_LEVEL + 0.095f : G.puzzle.terrain[cell] == TERRAIN_CRADLE ? 0.09f : 0.05f; }
static void isle_settle(float length)
{
    U32 i; const PuzzleState *s = &G.state;
    for (i = 0u; i < G.puzzle.keepers; i++) { Vector3 to = isle_at(s->keeper[i], isle_floor(s->keeper[i])); if (Vector3Distance(to, G.keeper_at[i].to) > 0.01f) { G.keeper_at[i].to = glide_now(&G.keeper_at[i]); glide_set(&G.keeper_at[i], to, G.time, length, 0.07f); } }
    for (i = 0u; i < G.puzzle.bells; i++) { Vector3 to = isle_at(s->bell[i], isle_floor(s->bell[i])); if (Vector3Distance(to, G.bell_at[i].to) > 0.01f) { G.bell_at[i].to = glide_now(&G.bell_at[i]); glide_set(&G.bell_at[i], to, G.time, length, 0); } }
    for (i = 0u; i < G.puzzle.pads; i++) { Vector3 to = isle_at(s->pad[i], WATER_LEVEL); if (Vector3Distance(to, G.pad_at[i].to) > 0.01f) { G.pad_at[i].to = glide_now(&G.pad_at[i]); glide_set(&G.pad_at[i], to, G.time, length, 0); } }
}
static void echo_ask(void) { U8 b[5]; b[0] = SAY_ECHO; b[1] = (U8)G.isle_index; b[2] = (U8)(G.role ^ 1u); b[3] = (U8)G.echo_skip; b[4] = (U8)(G.echo_skip >> 8); say(b, 5u); }
static void isle_restart(void) { G.state = G.start; G.count = 0u; G.won = 0; G.answered = 0; G.queued = -1; isle_settle(0.25f); }

static void isle_open(U32 index)
{
    U32 i, k; Place *p = &G.isle;
    G.isle_index = index; G.role = 0u; G.echo_count = 0u; G.echo_skip = 0u; G.echo_id = 0u; G.echo_pool = 0u; G.echo_seed = 0u;
    puzzle_load(&G.puzzle, &G.start, levels[index].map); G.state = G.start; G.was_awake = (int)(G.solved >> index & 1u);
    place_free(p); p->width = (int)G.puzzle.width; p->height = (int)G.puzzle.height; p->rim = 1;
    for (i = 0u; i < G.puzzle.width * G.puzzle.height; i++) { static const char look[5] = { '~', '.', '#', '_', ',' }; p->cell[i] = look[G.puzzle.terrain[i]]; }
    place_build(p, (int)index * 13 + 5);
    G.count = 0u; G.won = 0; G.answered = 0; G.queued = -1;
    for (i = 0u; i < G.puzzle.keepers; i++) { glide_put(&G.keeper_at[i], isle_at(G.state.keeper[i], isle_floor(G.state.keeper[i]))); G.facing[i] = 0; G.look_way[i] = MOVE_SOUTH; }
    for (i = 0u; i < G.puzzle.bells; i++) { glide_put(&G.bell_at[i], isle_at(G.state.bell[i], isle_floor(G.state.bell[i]))); G.swing_at[i] = -100; }
    for (i = 0u; i < G.puzzle.pads; i++) glide_put(&G.pad_at[i], isle_at(G.state.pad[i], WATER_LEVEL));
    for (i = 0u; i < PUZZLE_REEDS; i++) { G.reed_bow[i] = G.state.reeds >> i & 1u ? 0.0f : 1.0f; G.reed_at[i] = 0; G.reed_way[i] = 1; }
    for (k = 0u; k < 24u; k++) G.waves[k].length = 0;
    for (i = 0u; i < RINGS_MAX; i++) R.rings[i].z = 100;
    if (G.puzzle.keepers == 2u) echo_ask();
}

static void isle_solved(void)
{
    static U8 out[2u*PUZZLE_MOVES + 32u]; Bytes b = bytes_make(out, sizeof out); U32 i;
    G.won = 1; G.won_at = G.time; G.answered = 0;
    put_n(&b, SAY_SOLVE, 1u); put_n(&b, G.isle_index, 1u); put_n(&b, G.role, 1u); put_n(&b, G.puzzle.keepers == 2u ? G.echo_id : 0u, 4u); put_n(&b, G.count, 2u); put_bytes(&b, G.moves, G.count);
    if (G.puzzle.keepers == 2u && G.echo_id == ECHO_OWN) { put_n(&b, G.echo_count, 2u); put_bytes(&b, G.echo, G.echo_count); }
    say(out, b.used);
    for (i = 0u; i < G.puzzle.bells; i++) { G.swing_at[i] = G.time + 0.25f + 0.13f*(float)i; G.swing_way[i] = 1; }
    for (i = 0u; i < 5u; i++) sound_bell((int)(i & 1u), (int)(i * 2u + G.isle_index) % BELL_NOTES, 0.42f);
}

static void isle_move(U32 move)
{
    PuzzleEvents e; PuzzleState before = G.state; U32 i, chain = 0u, echo_move = G.count < G.echo_count ? G.echo[G.count] : MOVE_WAIT;
    if (G.won || G.count >= PUZZLE_MOVES) return;
    if (move < 4u) G.look_way[G.role] = (int)move;
    e.count = 0u;
    if (!puzzle_turn(&G.puzzle, &G.state, G.role, move, echo_move, &e)) { sound_play(sounds.step, 0.10f, 0.7f); return; }
    G.undo[G.count] = before; G.moves[G.count++] = (U8)move;
    if (G.puzzle.keepers == 2u && echo_move < 4u) G.look_way[G.role ^ 1u] = (int)echo_move;
    sound_play(sounds.step, 0.22f, 0.92f + 0.16f*hash1((int)G.count, 3));
    isle_settle(STEP_TIME);
    for (i = 0u; i < e.count; i++)
    {
        const PuzzleEvent *v = &e.at[i]; float when = G.time + 0.055f*(float)v->delay; U32 k; Vector3 way = v3(v->direction == MOVE_EAST ? 1.0f : v->direction == MOVE_WEST ? -1.0f : 0.0f, 0, v->direction == MOVE_SOUTH ? 1.0f : v->direction == MOVE_NORTH ? -1.0f : 0.0f);
        if (v->kind == EVENT_PUSH) { sound_play(sounds.push, 0.30f, 0.9f + 0.1f*(float)(v->index & 3u)); chain = 0u; }
        if (v->kind == EVENT_RING)
        {
            Sound_Arc *w = &G.waves[G.wave_next++ % 24]; int glass = (int)(G.puzzle.glass >> v->index & 1u); w->from = isle_at(v->from, 0.42f); w->way = way; w->glass = glass; w->start = G.time + 0.055f*(float)chain; w->length = Vector3Distance(isle_at(v->from, 0), isle_at(v->to, 0));
            G.swing_at[v->index] = w->start; G.swing_way[v->index] = way.x + way.z*0.6f; ring_add(w->from.x, w->from.z, glass ? 0.6f : 0.8f); sound_bell(glass, (int)(v->index * 2u + G.isle_index) % BELL_NOTES, chain ? 0.42f : 0.62f);
            chain = v->delay;
        }
        if (v->kind == EVENT_REEDS) { G.reed_at[v->index] = when; G.reed_way[v->index] = way.x + way.z; }
        if (v->kind == EVENT_GLIDE)
        {
            float far = Vector3Distance(isle_at(v->from, 0), isle_at(v->to, 0)), length = 0.10f + 0.115f*far; if (far < 0.5f) continue;
            for (k = 0u; k < G.puzzle.pads; k++) if (G.state.pad[k] == v->to) { G.pad_at[k].from = isle_at(v->from, WATER_LEVEL); G.pad_at[k].start = when; G.pad_at[k].length = length; }
            for (k = 0u; k < G.puzzle.bells; k++) if (G.state.bell[k] == v->to) { G.bell_at[k].start = when; G.bell_at[k].length = length; }
            for (k = 0u; k < G.puzzle.keepers; k++) if (G.state.keeper[k] == v->to) { G.keeper_at[k].start = when; G.keeper_at[k].length = length; G.keeper_at[k].hop = 0; }
            ring_add((float)(v->to % G.puzzle.width), (float)(v->to / G.puzzle.width), 0.25f);
        }
    }
    if (puzzle_solved(&G.puzzle, &G.state)) isle_solved();
}
static void isle_undo(void) { if (!G.count || G.won) return; G.state = G.undo[--G.count]; G.queued = -1; isle_settle(0.10f); sound_play(sounds.step, 0.12f, 1.3f); }

/* Your moves so far become the echo, and you play the other keeper. */
static void isle_swap(void)
{
    if (G.puzzle.keepers != 2u || G.won) return;
    if (G.count) { memcpy(G.echo, G.moves, G.count); G.echo_count = G.count; G.echo_id = ECHO_OWN; G.echo_seed = G.seed; G.echo_uses = 0u; G.role ^= 1u; isle_restart(); toast("Your moves are now the echo. Play the other keeper."); }
    else { G.role ^= 1u; G.echo_skip = 0u; isle_restart(); echo_ask(); }
}

/* ---- going from place to place ---- */
static void scene_go(int scene, int isle) { if (G.leaving) return; G.leaving = 1; G.next_scene = scene; G.next_isle = isle; }
static void scene_update(void)
{
    if (G.leaving)
    {
        G.fade += G.dt * 2.2f;
        if (G.fade >= 1.0f)
        {
            G.fade = 1.0f; G.leaving = 0;
            if (G.next_scene == SCENE_ISLE) { U8 b[2]; b[0] = SAY_ENTER; b[1] = (U8)G.next_isle; G.scene = SCENE_ISLE; say(b, 2u); isle_open((U32)G.next_isle); }
            else { G.scene = SCENE_MERE; say1(SAY_LEAVE); G.look_at = G.ghost[G.slot].at.to; { int k; for (k = 0; k < RINGS_MAX; k++) R.rings[k].z = 100; } if (G.won) ring_add(G.look_at.x, G.look_at.z, 1.6f); }
            G.look_far = 0;
        }
    }
    else if (G.fade > 0.0f && G.joined) G.fade = fmaxf(0, G.fade - fminf(G.dt, 0.05f) * 1.5f);
    R.veil = G.fade;
}
static int shrine_here(void) { char c = world_map[G.ghost[G.slot].cell]; return c >= 'A' && c <= 'L' ? c - 'A' : -1; }
static void mere_move(U32 way)
{
    Ghost *g = &G.ghost[G.slot]; U32 next = world_step(g->cell, way); U8 b[2];
    g->facing = way;
    if (next == g->cell || !world_open(next, G.bridge_step ? mere_bridges(G.woken, G.bridge_step) : 0u)) return;
    ghost_step(g, way); g->at.length = STEP_TIME; sound_play(sounds.step, 0.18f, 0.9f + 0.2f*hash1((int)next, 1));
    b[0] = SAY_STEPS; b[1] = (U8)way; say(b, 2u);
}
static void mere_bell(void) { Ghost *g = &G.ghost[G.slot]; if (G.time - g->rang < 0.4f) return; g->rang = G.time; ring_add(g->at.to.x, g->at.to.z, 0.9f); sound_bell(0, (int)(seed_mix(g->seed) % BELL_NOTES), 0.5f); say1(SAY_RING); }

/* ---- hands ---- */
static void text_put(Font f, const char *text, float x, float y, float size, Color c, float align)
{
    Vector2 m = MeasureTextEx(f, text, size, 0), p; p.x = roundf(x - m.x*align); p.y = roundf(y);
    { Vector2 q = p; q.y += size*0.05f; DrawTextEx(f, text, q, size, 0, ColorAlpha(CLITERAL(Color){ 24, 14, 36, 255 }, 0.55f * (float)c.a/255.0f)); }
    DrawTextEx(f, text, p, size, 0, c);
}
/* A key pressed and let go within one frame still counts: raylib's queue remembers what its key states miss. */
static int taps[8], tap_count;
static void taps_read(void) { int k; tap_count = 0; while ((k = GetKeyPressed()) != 0) if (tap_count < 8) taps[tap_count++] = k; }
static int key_tapped(int code) { int i; for (i = 0; i < tap_count; i++) if (taps[i] == code) return 1; return 0; }
/* The same on a soft dark plate, for words that lie over the picture. */
static void text_plate(const char *text, float x, float y, float size, Color c, float align)
{
    Vector2 m = MeasureTextEx(G.text, text, size, 0); Rectangle r; r.width = m.x + size*1.1f; r.height = size*1.42f; r.x = x - m.x*align - size*0.55f; r.y = y - size*0.20f;
    DrawRectangleRounded(r, 0.6f, 8, ColorAlpha(CLITERAL(Color){ 38, 26, 52, 255 }, 0.56f * (float)c.a/255.0f)); text_put(G.text, text, x, y, size, c, align);
}
static int over_button;
/* Buttons sit in a row from the right; each shows its key, and works for a finger too. */
static int button(const char *label, const char *key, int code)
{
    float u = G.ui, h = (G.touch ? 46 : 34)*u, size = (G.touch ? 21 : 18)*u; Vector2 a = MeasureTextEx(G.text, label, size, 0), b = MeasureTextEx(G.text, key, size*0.86f, 0); Rectangle r; int hover, hit;
    r.width = a.x + (G.touch ? 0 : b.x + 16*u) + 26*u; r.height = h; r.x = G.button_x - r.width;
    if (r.x < 14*u) { r.x = (float)G.width - 20*u - r.width; G.button_row++; }
    r.y = (float)G.height - h - 20*u - (float)G.button_row*(h + 9*u); G.button_x = r.x - 9*u;
    hover = CheckCollisionPointRec(G.finger, r); if (hover) over_button = 1;
    DrawRectangleRounded(r, 0.5f, 8, ColorAlpha(CLITERAL(Color){ 38, 26, 52, 255 }, hover ? 0.82f : 0.58f));
    DrawTextEx(G.text, label, CLITERAL(Vector2){ roundf(r.x + 13*u), roundf(r.y + (h - size)*0.5f) }, size, 0, CLITERAL(Color){ 255, 243, 226, 255 });
    if (!G.touch) { Rectangle k; k.width = b.x + 11*u; k.height = h*0.62f; k.x = r.x + a.x + 19*u; k.y = r.y + (h - k.height)*0.5f; DrawRectangleRounded(k, 0.4f, 6, CLITERAL(Color){ 255, 214, 160, 44 }); DrawTextEx(G.text, key, CLITERAL(Vector2){ roundf(k.x + 5.5f*u), roundf(k.y + (k.height - size*0.86f)*0.5f) }, size*0.86f, 0, CLITERAL(Color){ 255, 214, 160, 255 }); }
    hit = (hover && G.pressed) || key_tapped(code);
    return hit;
}

static int way_wanted(int *fresh)
{
    static const int keys[4][3] = { { KEY_UP, KEY_W, KEY_KP_8 }, { KEY_RIGHT, KEY_D, KEY_KP_6 }, { KEY_DOWN, KEY_S, KEY_KP_2 }, { KEY_LEFT, KEY_A, KEY_KP_4 } }; int i, k, held = -1;
    *fresh = 0;
    for (i = 0; i < 4; i++) for (k = 0; k < 3; k++) { if (key_tapped(keys[i][k])) { *fresh = 1; return i; } if (IsKeyDown(keys[i][k])) held = i; }
    if (G.dragging)
    {
        float dx = G.finger.x - G.finger_from.x, dy = G.finger.y - G.finger_from.y, need = 26*G.ui;
        if (fabsf(dx) > need || fabsf(dy) > need) { held = fabsf(dx) > fabsf(dy) ? (dx > 0 ? 1 : 3) : (dy > 0 ? 2 : 0); if (G.dragging == 1) { G.dragging = 2; *fresh = 1; } }
    }
    return held;
}

static void hands_update(int ui_busy)
{
    int fresh, way, touches = GetTouchPointCount();
    G.was_down = G.down; G.down = touches > 0 || IsMouseButtonDown(MOUSE_BUTTON_LEFT); if (touches > 0) { G.touch = 1; G.finger = GetTouchPosition(0); } else if (!G.touch || IsMouseButtonDown(MOUSE_BUTTON_LEFT)) G.finger = GetMousePosition();
    G.pressed = G.down && !G.was_down && !ui_busy;
    if (G.pressed && !over_button) { G.dragging = 1; G.finger_from = G.finger; }
    if (!G.down) G.dragging = 0;
    over_button = 0;
    G.key_wait -= G.dt; taps_read();
    if (ui_busy || G.leaving || G.fade > 0.5f || !G.joined) return;
    if (!G.seen_title) { if (tap_count || G.pressed) { G.seen_title = 1; G.dragging = 0; tap_count = 0; } return; }
    way = way_wanted(&fresh);
    if (fresh) G.queued = way;
    if (G.key_wait > 0.0f) return;
    if (G.queued < 0 && way >= 0) G.queued = way;
    if (G.queued >= 0) { int go = G.queued; G.queued = -1; G.key_wait = fresh ? STEP_TIME*1.15f : STEP_TIME; if (G.scene == SCENE_ISLE) isle_move((U32)go); else mere_move((U32)go); }
}

/* ---- what is where, this frame ---- */
static void keeper_draw(Vector3 at, float turn, Vector4 cloak, int echo, float rang, float moving, int seated)
{
    float bob = sinf(G.time*2.1f + at.x*3.0f + at.z)*0.008f, lean = moving*0.12f; Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(1.24f, (1.24f + bob)*(seated ? 0.86f : 1.0f), 1.24f), MatrixRotateX(lean)), MatrixMultiply(MatrixRotateY(turn), MatrixTranslate(at.x, at.y, at.z)));
    Vector3 lantern = Vector3Transform(v3(0.27f, 0.74f, 0.19f), m); float glow = 1.0f + 1.6f*expf(-fmaxf(G.time - rang, 0)*3.0f);
    cloak.w = glow; item_add(G.keeper, m, cloak, echo);
    if (!echo) blot_add(v3(at.x, at.y + 0.012f, at.z), 0.36f, 0.55f);
    sprite_add(lantern, 0.42f*glow, echo ? CLITERAL(Color){ 90, 220, 255, 60 } : CLITERAL(Color){ 255, 176, 92, 70 });
}
static float angle_to(float a, float b, float f) { float d = fmodf(b - a + 3*PI, 2*PI) - PI; if (d < -PI) d += 2*PI; return a + d*f; }

static Matrix mat_at(float x, float y, float z) { return MatrixTranslate(x, y, z); }

static void mere_draw(void)
{
    static const Vector4 plain = { 1, 1, 1, 1 }; U32 i; int k; Ghost *me = &G.ghost[G.slot]; Vector3 my = glide_now(&me->at); float turn_speed = 1.0f - expf(-G.dt*16.0f), pulse = G.time - G.chorus_at, wide = pulse < 60.0f ? ease(0, 3, pulse) * ease(60, 52, pulse) : 0.0f; U32 up = G.bridge_step ? mere_bridges(G.woken, G.bridge_step) : 0u;
    R.colourful = 0.10f + 0.9f*wide*0.0f;
    place_add(&G.mere);
    item_add(G.bridge[0], MatrixIdentity(), v4(1, 1, 1, 0.8f), 0);
    for (k = 1; k < 4; k++) { float target = (U32)k <= up ? 1.0f : 0.0f; G.bridge_up[k] += Clamp(target - G.bridge_up[k], -G.dt*0.6f, G.dt*0.6f); item_add(G.bridge[k], mat_at(0, -0.62f*(1.0f - ease(0, 1, G.bridge_up[k])), 0), v4(1, 1, 1, 0.05f + 0.8f*G.bridge_up[k]), 0); }
    item_add(G.mere_belfry_bell, MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(2.3f, 2.3f, 2.3f), mat_at(0, -1.85f, 0)), MatrixRotateX(pulse < 20 ? 0.35f*expf(-pulse*0.25f)*sinf(pulse*3.2f) : 0.02f*sinf(G.time*0.7f))), mat_at(32, 2.80f, 24)), plain, 0);
    lamp_add(v3(my.x + 0.25f, my.y + 0.9f, my.z + 0.35f), 0.62f, v3(1.0f, 0.62f, 0.30f));
    wake_add(32, 24, 10.5f + 40.0f*wide); wake_add(my.x, my.z, 3.2f);
    for (i = 0u; i < WORLD_CELLS; i++)
    {
        char c = world_map[i]; Vector3 at = world_at(i);
        if (c == '*' && Vector3Distance(at, G.look_at) < 26.0f)
        {
            U32 g; float lit = 0.12f; for (g = 0u; g < TIDE_KEEPERS; g++) if (G.ghost[g].here && !G.ghost[g].isle && G.ghost[g].cell == i) lit = fmaxf(lit, 0.45f + 0.9f*expf(-fmaxf(G.time - G.ghost[g].rang, 0)*0.8f));
            item_add(G.chorus, mat_at(at.x, 0.035f, at.z), v4(1, 1, 1, lit + wide*0.5f), 0);
        }
        if (c >= 'A' && c <= 'L')
        {
            int n = c - 'A', done = (int)(G.solved >> n & 1u); float flick = 0.9f + 0.1f*sinf(G.time*9.0f + (float)n*2.0f); Vector3 f = v3(at.x, 0.60f, at.z - 0.24f); Mesh flame = G.flame; Vector4 tint = v4(1, 1, 1, flick);
            if (Vector3Distance(at, G.look_at) > 26.0f) continue;
            item_add(G.shrine, mat_at(at.x, 0.03f, at.z), plain, 0);
            if (done) wake_add(at.x, at.z, 6.0f);
            /* the flame's colour travels in its sprite; the mesh itself is white-hot */
            item_add(flame, MatrixMultiply(MatrixScale(1, flick, 1), mat_at(f.x, f.y, f.z)), tint, 0);
            sprite_add(v3(f.x, f.y + 0.14f, f.z), 1.05f, done ? CLITERAL(Color){ 255, 150, 60, 170 } : CLITERAL(Color){ 80, 170, 255, 150 });
            if (Vector3Distance(at, my) < 9.0f) lamp_add(v3(f.x, f.y + 0.35f, f.z + 0.1f), 0.55f, done ? v3(1.0f, 0.55f, 0.22f) : v3(0.30f, 0.60f, 1.0f));
        }
    }
    for (i = 0u; i < TIDE_KEEPERS; i++)
    {
        Ghost *g = &G.ghost[i]; Vector3 at; float moving; U32 j; float shift = 0;
        if (!g->here) continue;
        at = glide_now(&g->at); if (i != G.slot && Vector3Distance(at, G.look_at) > 24.0f) continue;
        /* Nobody blocks anybody. Those who share a cell stand a little apart. */
        if (i != G.slot) for (j = 0u; j < i; j++) if (G.ghost[j].here && G.ghost[j].cell == g->cell) shift += 1.0f;
        at.x += 0.26f*sinf(shift*2.4f)*(shift > 0 ? 1.0f : 0.0f); at.z += 0.22f*cosf(shift*2.4f)*(shift > 0 ? 1.0f : 0.0f);
        moving = G.time - g->at.start < g->at.length ? 1.0f : 0.0f; g->turn = angle_to(g->turn, turn_of(g->facing), turn_speed);
        keeper_draw(at, g->turn, cloak_color(g->seed), 0, g->rang, moving, g->isle != 0u);
        if (g->isle && i != G.slot) sprite_add(v3(at.x, at.y + 1.25f + 0.04f*sinf(G.time*2 + (float)i), at.z), 0.34f, CLITERAL(Color){ 110, 210, 255, 170 });
        else if (i != G.slot && R.lamp_count < LAMPS_MAX - 2) lamp_add(v3(at.x + 0.2f, at.y + 0.9f, at.z + 0.3f), 0.38f, v3(1.0f, 0.60f, 0.30f));
    }
    {   /* a wisp shows the way to the nearest isle still asleep */
        float best = 1e9f; Vector3 goal = my; U32 c; for (c = 0u; c < WORLD_CELLS; c++) { int n = world_map[c] - 'A'; if (n < 0 || n >= (int)LEVEL_COUNT || G.solved >> n & 1u) continue; if (n / 3 > (int)up) continue; { float d = Vector3Distance(world_at(c), my) + (float)n * 5.0f; if (d < best) { best = d; goal = world_at(c); } } }
        if (best < 1e8f && Vector3Distance(goal, my) > 1.4f) { Vector3 way = Vector3Normalize(Vector3Subtract(goal, my)); int q; for (q = 0; q < 5; q++) { float f = fmodf(G.time*0.55f + (float)q*0.2f, 1.0f); sprite_add(v3(my.x + way.x*(0.7f + f*1.5f), my.y + 0.35f + 0.12f*sinf(f*6 + G.time), my.z + way.z*(0.7f + f*1.5f)), 0.20f*(1 - f) + 0.05f, CLITERAL(Color){ 130, 205, 255, (unsigned char)(200*sinf(f*PI)) }); } }
    }
}

static void isle_draw(void)
{
    static const Vector4 plain = { 1, 1, 1, 1 }; U32 i; float turn_speed = 1.0f - expf(-G.dt*18.0f), since = G.time - G.won_at; const Puzzle *p = &G.puzzle; float awake = G.won ? ease(0, 2.4f, since) : 0.0f;
    R.colourful = G.was_awake ? 1.0f : 0.60f;
    if (G.won) wake_add(G.bell_at[0].to.x, G.bell_at[0].to.z, since*7.5f);
    place_add(&G.isle);
    for (i = 0u; i < p->keepers; i++)
    {
        int echo = p->keepers == 2u && i != G.role; Vector3 at = glide_now(&G.keeper_at[i]); float moving = G.time - G.keeper_at[i].start < G.keeper_at[i].length && G.keeper_at[i].hop > 0 ? 1.0f : 0.0f;
        G.facing[i] = angle_to(G.facing[i], turn_of((U32)G.look_way[i]), turn_speed);
        if (thing_find(G.state.pad, p->pads, G.state.keeper[i]) != CELL_NONE && p->terrain[G.state.keeper[i]] == TERRAIN_WATER) at.y += 0.012f*sinf(G.time*1.7f);
        keeper_draw(at, G.facing[i], echo ? v4(0.5f, 0.9f, 1.0f, 1) : cloak_color(G.seed), echo, -100, moving, 0);
        lamp_add(v3(at.x + 0.25f, at.y + 0.9f, at.z + 0.35f), echo ? 0.35f : 0.55f, echo ? v3(0.3f, 0.8f, 1.0f) : v3(1.0f, 0.62f, 0.30f));
    }
    for (i = 0u; i < p->width * p->height; i++)
    {
        Vector3 at = isle_at(i, 0);
        if (p->terrain[i] == TERRAIN_CRADLE)
        {
            int full = thing_find(G.state.bell, p->bells, i) != CELL_NONE; float glow = full ? 1.0f + 0.15f*sinf(G.time*3) : 0.22f + 0.10f*sinf(G.time*2.2f + (float)i);
            item_add(G.cradle, mat_at(at.x, 0.03f, at.z), v4(1, 1, 1, glow + awake*0.6f), 0); if (full) { lamp_add(v3(at.x, 0.75f, at.z + 0.45f), 0.5f, v3(1.0f, 0.58f, 0.24f)); wake_add(at.x, at.z, 2.6f); }
        }
        if (p->terrain[i] == TERRAIN_REEDS)
        {
            U32 r = p->reed_index[i]; float bow; if (G.time >= G.reed_at[r]) { float target = G.state.reeds >> r & 1u ? 0.0f : 1.0f; G.reed_bow[r] += (target - G.reed_bow[r]) * (1.0f - expf(-G.dt*(target > 0.5f ? 13.0f : 7.0f))); }
            bow = G.reed_bow[r]; { Matrix m = MatrixIdentity(); float s = G.reed_way[r]*bow*0.42f; m.m5 = 1.0f - 0.90f*bow; m.m4 = s*0.55f; m.m6 = s*0.35f; m.m0 = 1.0f + 0.10f*bow; m.m10 = 1.0f + 0.10f*bow; item_add(G.reeds, MatrixMultiply(m, MatrixMultiply(MatrixRotateY((float)(i*7u)), mat_at(at.x, 0.04f, at.z))), plain, 0); }
        }
    }
    for (i = 0u; i < p->pads; i++) { Vector3 at = glide_now(&G.pad_at[i]); item_add(G.lily, MatrixMultiply(MatrixRotateY((float)i*1.9f + 0.6f), mat_at(at.x, at.y + 0.028f + 0.010f*sinf(G.time*1.7f + (float)i), at.z)), plain, 0); }
    for (i = 0u; i < p->bells; i++)
    {
        int glass = (int)(p->glass >> i & 1u); Vector3 at = glide_now(&G.bell_at[i]); float t = G.time - G.swing_at[i], swing = t > 0 && t < 5 ? 0.62f*expf(-t*1.25f)*sinf(t*8.5f) : 0, drag = G.time - G.bell_at[i].start < G.bell_at[i].length ? 0.10f*sinf(G.time*30) : 0; Matrix body;
        item_add(G.ring_base, mat_at(at.x, at.y, at.z), plain, 0); body = MatrixMultiply(MatrixMultiply(MatrixRotateZ(-swing*G.swing_way[i]*0.4f), MatrixRotateX(swing*0.34f + drag*0.3f)), mat_at(at.x, at.y + 0.062f, at.z)); item_add(G.bell[glass], body, plain, 0);
        blot_add(v3(at.x, at.y + 0.008f, at.z), 0.52f, 0.6f);
        if (t > 0 && t < 1.2f) sprite_add(v3(at.x, at.y + 0.6f, at.z), 1.5f*expf(-t*2.0f) + 0.3f, glass ? CLITERAL(Color){ 110, 230, 255, 120 } : CLITERAL(Color){ 255, 170, 80, 120 });
        else if (glass) sprite_add(v3(at.x, at.y + 0.55f, at.z), 0.9f, CLITERAL(Color){ 80, 220, 230, 34 });
    }
}

/* Sound you can see: arcs that run along the row a bell rings. */
static void glow_draw(Camera3D camera)
{
    int k, a, s; (void)camera; if (G.scene != SCENE_ISLE) return;
    rlDrawRenderBatchActive(); rlSetTexture(0); rlBegin(RL_TRIANGLES);
    for (k = 0; k < 24; k++)
    {
        const Sound_Arc *w = &G.waves[k]; float t = G.time - w->start, reach = t * 13.0f; if (w->length <= 0 || t < 0 || t > 1.1f) continue;
        for (a = 0; a < 5; a++)
        {
            float d = reach - (float)a*0.34f, fade, half = 0.42f; Vector3 c, side = v3(-w->way.z, 0, w->way.x); if (d < 0.1f || d > w->length + 0.35f) continue;
            fade = (1.0f - (float)a*0.17f) * ease(1.1f, 0.35f, t) * ease(w->length + 0.35f, w->length - 0.2f, d); c = Vector3Add(w->from, Vector3Scale(w->way, d - half));
            for (s = 0; s < 14; s++)
            {
                float a0 = ((float)s/14 - 0.5f)*1.9f, a1 = ((float)(s + 1)/14 - 0.5f)*1.9f, r0 = half - 0.030f, r1 = half + 0.030f, e0 = 1.0f - powf(fabsf(a0)/0.95f, 2), e1 = 1.0f - powf(fabsf(a1)/0.95f, 2); Vector3 q[4]; float e[4]; int order[6] = { 0, 1, 2, 0, 2, 3 }, j;
                q[0] = Vector3Add(c, Vector3Add(Vector3Scale(w->way, cosf(a0)*r0), Vector3Scale(side, sinf(a0)*r0))); q[1] = Vector3Add(c, Vector3Add(Vector3Scale(w->way, cosf(a0)*r1), Vector3Scale(side, sinf(a0)*r1)));
                q[2] = Vector3Add(c, Vector3Add(Vector3Scale(w->way, cosf(a1)*r1), Vector3Scale(side, sinf(a1)*r1))); q[3] = Vector3Add(c, Vector3Add(Vector3Scale(w->way, cosf(a1)*r0), Vector3Scale(side, sinf(a1)*r0))); e[0] = e[1] = e0; e[2] = e[3] = e1;
                for (j = 0; j < 6; j++) { float v = fade * e[order[j]]; rlColor4ub(w->glass ? 120 : 255, w->glass ? 235 : 190, w->glass ? 255 : 110, (unsigned char)(230*Clamp(v, 0, 1))); rlVertex3f(q[order[j]].x, q[order[j]].y, q[order[j]].z); }
            }
        }
    }
    rlEnd(); rlDrawRenderBatchActive();
}

static void fireflies_draw(void)
{
    int k; for (k = 0; k < 46; k++)
    {
        float a = hash1(k, 1)*40.0f, w = G.scene == SCENE_ISLE ? 11.0f : 22.0f, x = G.look_at.x + (fmodf(hash1(k, 2)*w + G.time*0.10f*(hash1(k, 3) - 0.5f) - G.look_at.x + 1000*w, w) - w*0.5f), z = G.look_at.z + (fmodf(hash1(k, 4)*w - G.look_at.z + 1000*w, w) - w*0.5f), blink = 0.5f + 0.5f*sinf(G.time*(0.7f + hash1(k, 5)) + a);
        sprite_add(v3(x + 0.4f*sinf(G.time*0.5f + a), 0.35f + 0.9f*hash1(k, 6) + 0.2f*sinf(G.time*0.8f + a), z + 0.4f*cosf(G.time*0.43f + a)), 0.05f + 0.09f*blink, CLITERAL(Color){ 255, 216, 140, (unsigned char)(210*blink*blink) });
    }
}

static void camera_update(void)
{
    MarshalHandleHeader *h = G.app.config; float lens = look_get(h, "camera_lens"), pitch = look_get(h, "camera_pitch"), aspect = (float)G.width / (float)G.height, half = tanf(lens*0.5f*DEG2RAD), far, follow = 1.0f - expf(-G.dt*5.0f); Vector3 goal;
    if (G.scene == SCENE_ISLE)
    {
        float w = (float)G.puzzle.width + 1.5f, d = (float)G.puzzle.height + 1.9f; goal = v3(((float)G.puzzle.width - 1)*0.5f, 0, ((float)G.puzzle.height - 1)*0.5f + (aspect < 1 ? 0.0f : 0.05f));
        far = fmaxf((d*sinf(pitch) + 1.0f) / (2*half*0.80f), w / (2*half*aspect)) + d*0.25f; if (!G.look_far) { G.look_at = goal; G.look_far = far*1.22f; }
        if (G.won) far *= 1.06f;
    }
    else { goal = glide_now(&G.ghost[G.slot].at); goal.y = 0.2f; goal.z -= 0.35f; far = (aspect < 1 ? 26.0f : 23.0f) * 24.0f / lens; if (!G.seen_title) { far *= 1.35f; goal = v3(32, 0.8f, 25.5f); } if (!G.look_far) G.look_far = far*1.2f; }
    G.look_at = Vector3Lerp(G.look_at, goal, follow); G.look_far = Lerp(G.look_far, far, 1.0f - expf(-G.dt*2.2f));
    G.camera.fovy = lens; G.camera.projection = CAMERA_PERSPECTIVE; G.camera.up = v3(0, 1, 0); G.camera.target = G.look_at;
    { float yaw = 0.035f*sinf(G.time*0.13f); G.camera.position = Vector3Add(G.look_at, Vector3Scale(v3(sinf(yaw)*cosf(pitch), sinf(pitch), cosf(yaw)*cosf(pitch)), G.look_far)); }
}

/* ---- words on the picture ---- */
static const Color cream = { 255, 244, 228, 255 }, amber = { 255, 206, 142, 255 };
static void number_write(U32 n, char out[24]) { if (n >= 1000000u) snprintf(out, 24, "%u,%03u,%03u", n / 1000000u, n / 1000u % 1000u, n % 1000u); else if (n >= 1000u) snprintf(out, 24, "%u,%03u", n / 1000u, n % 1000u); else snprintf(out, 24, "%u", n); }
static void words_draw(void)
{
    float u = G.ui, w = (float)G.width, h = (float)G.height, narrow = w < h ? 0.80f : 1.0f; char line[200], name[40], number[24]; int shrine;
    G.button_x = w - 20*u; G.button_row = 0;
    if (!G.joined) { text_put(G.text, "Finding the mere...", w*0.5f, h*0.5f, 26*u, cream, 0.5f); return; }
    if (!G.seen_title)
    {
        float s = 104*u*narrow; DrawRectangleGradientV(0, 0, G.width, G.height/2, CLITERAL(Color){ 30, 18, 44, 120 }, BLANK); DrawRectangleGradientV(0, G.height*2/3, G.width, G.height/3 + 1, BLANK, CLITERAL(Color){ 30, 18, 44, 150 });
        text_put(G.title, "TOLLMERE", w*0.5f, h*0.13f, s, cream, 0.5f); text_plate("An isle sleeps until its bells are home.", w*0.5f, h*0.13f + s*1.05f, 25*u*narrow, amber, 0.5f);
        text_put(G.text, G.touch ? "Tap to begin" : "Press any key", w*0.5f, h*0.84f, 25*u, ColorAlpha(cream, 0.65f + 0.35f*sinf(G.time*2.5f)), 0.5f);
        name_write(G.seed, name); if (G.solo) snprintf(line, sizeof line, "You are %s. Playing alone.", name); else { number_write(G.keepers, number); snprintf(line, sizeof line, "You are %s. Keepers about: %s.", name, number); } text_put(G.text, line, w*0.5f, h*0.84f + 34*u, 20*u*narrow, ColorAlpha(cream, 0.8f), 0.5f);
        return;
    }
    if (G.time < G.toast_until) { float a = ease(0, 0.6f, G.toast_until - G.time); Vector2 m = MeasureTextEx(G.text, G.toast, 21*u*narrow, 0); Rectangle r; r.width = m.x + 36*u; r.height = 40*u; r.x = (w - r.width)*0.5f; r.y = (G.scene != SCENE_ISLE ? (w < h ? 110 : 22) : G.puzzle.keepers == 2u ? 136 : 104)*u; DrawRectangleRounded(r, 0.5f, 8, ColorAlpha(CLITERAL(Color){ 38, 26, 52, 255 }, 0.66f*a)); DrawTextEx(G.text, G.toast, CLITERAL(Vector2){ roundf(r.x + 18*u), roundf(r.y + 9*u) }, 21*u*narrow, 0, ColorAlpha(cream, a)); }
    if (G.scene == SCENE_ISLE)
    {
        const Level *l = &levels[G.isle_index]; DrawRectangleGradientV(0, 0, G.width, (int)(120*u), CLITERAL(Color){ 30, 18, 44, 130 }, BLANK);
        text_put(G.title, l->name, w*0.5f, 16*u, 42*u*narrow, cream, 0.5f);
        text_plate(l->hint, w*0.5f, 64*u, 20*u*narrow, ColorAlpha(amber, 0.95f), 0.5f);
        if (G.puzzle.keepers == 2u && G.echo_count) { name_write(G.echo_seed, name); if (G.echo_id == ECHO_OWN) snprintf(line, sizeof line, "With your own echo, %u moves long", G.echo_count); else if (G.echo_uses) snprintf(line, sizeof line, "With the echo of %s, who has helped %u others", name, G.echo_uses); else snprintf(line, sizeof line, "With the echo of %s", name); text_plate(line, w*0.5f, 98*u, 18*u*narrow, CLITERAL(Color){ 150, 226, 255, 255 }, 0.5f); }
        if (G.won && G.time - G.won_at > 1.1f)
        {
            float a = ease(1.1f, 1.8f, G.time - G.won_at); int first = G.answered && G.answer_first; DrawRectangleGradientV(0, (int)(h*0.50f), G.width, (int)(h*0.50f) + 1, BLANK, ColorAlpha(CLITERAL(Color){ 30, 18, 44, 255 }, 0.80f*a)); text_put(G.title, "The isle is awake", w*0.5f, h*0.66f, 64*u*narrow, ColorAlpha(cream, a), 0.5f); number_write(G.answer_number, number);
            if (G.answered && !G.answer_turns) snprintf(line, sizeof line, "The server did not accept this one. Please try again."); else if (G.solo && G.answered) snprintf(line, sizeof line, "%u moves", G.count); else if (first && G.answer_number == 1u) snprintf(line, sizeof line, "%u moves. You are the first keeper ever to wake it.", G.count); else if (G.answered) snprintf(line, sizeof line, "%u moves. Keepers who have woken it: %s.", G.count, number); else line[0] = 0;
            if (line[0]) text_plate(line, w*0.5f, h*0.66f + 78*u*narrow, 23*u*narrow, ColorAlpha(amber, a), 0.5f);
            if (G.puzzle.keepers == 2u && G.answered && G.answer_turns && !G.solo) text_plate("Your moves are now an echo for somebody else.", w*0.5f, h*0.66f + 116*u*narrow, 21*u*narrow, ColorAlpha(CLITERAL(Color){ 150, 226, 255, 255 }, a), 0.5f);
            if (button("Back to the mere", "Enter", KEY_ENTER)) scene_go(SCENE_MERE, 0);
            return;
        }
        if (button("Leave", "Esc", KEY_ESCAPE)) scene_go(SCENE_MERE, 0);
        if (button("Again", "R", KEY_R)) isle_restart();
        if (button("Undo", "Z", KEY_Z) || IsKeyPressedRepeat(KEY_Z)) isle_undo();
        if (G.puzzle.keepers == 2u && !G.won)
        {
            if (button("Wait", "Space", KEY_SPACE)) isle_move(MOVE_WAIT);
            if (!G.count && G.echo_pool > 1u && button("Other echo", "E", KEY_E)) { G.echo_skip++; echo_ask(); }
            if (button(G.count ? "Record" : "Trade places", "C", KEY_C)) isle_swap();
        }
        return;
    }
    shrine = shrine_here(); name_write(G.seed, name); DrawRectangleGradientV(0, 0, G.width, (int)(120*u), CLITERAL(Color){ 30, 18, 44, 120 }, BLANK);
    text_put(G.title, "Tollmere", 22*u, 14*u, 34*u*narrow, cream, 0); if (G.solo) snprintf(line, sizeof line, "%s, alone", name); else { number_write(G.keepers, number); snprintf(line, sizeof line, "%s, tide %u. Keepers about: %s", name, G.tide + 1u, number); } text_put(G.text, line, 22*u, 52*u*narrow + 2*u, 18*u*narrow, ColorAlpha(cream, 0.85f), 0);
    { U32 up = G.bridge_step ? mere_bridges(G.woken, G.bridge_step) : 0u; U32 k, mine = bits_count(G.solved); snprintf(line, sizeof line, "Isles you woke: %u of %u", mine, LEVEL_COUNT); text_put(G.text, line, w - 22*u, 18*u, 18*u*narrow, ColorAlpha(cream, 0.9f), 1); if (up < 3u && G.bridge_step) { k = (up + 1u)*G.bridge_step - G.woken; snprintf(line, sizeof line, G.solo ? "%u more raise the bridge to %s" : "%u more, by anyone, raise the bridge to %s", k, grove_names[up + 1u]); text_plate(line, w - 28*u, (narrow < 1 ? 78 : 46)*u, 17*u*narrow, ColorAlpha(amber, 0.95f), 1); } }
    if (shrine >= 0)
    {
        int done = (int)(G.solved >> shrine & 1u); DrawRectangleGradientV(0, (int)(h*0.62f), G.width, (int)(h*0.38f) + 1, BLANK, CLITERAL(Color){ 30, 18, 44, 170 });
        text_put(G.title, levels[shrine].name, w*0.5f, h*0.72f, 46*u*narrow, cream, 0.5f); number_write(G.isle_woken[shrine], number);
        if (G.solo) snprintf(line, sizeof line, done ? "Awake" : "Asleep"); else if (G.isle_woken[shrine]) snprintf(line, sizeof line, "%s. Keepers who have woken it: %s", done ? "You woke it" : "Asleep for you", number); else snprintf(line, sizeof line, "Nobody has woken it yet"); text_put(G.text, line, w*0.5f, h*0.72f + 50*u*narrow, 21*u*narrow, amber, 0.5f);
        if (button("Enter the isle", "Space", KEY_SPACE) || key_tapped(KEY_ENTER)) scene_go(SCENE_ISLE, shrine);
    }
    else
    {
        if (world_map[G.ghost[G.slot].cell] == '*') { U32 i, n = 0u, need; for (i = 0u; i < TIDE_KEEPERS; i++) n += G.ghost[i].here; need = (n + 1u)/2u; need = need < 1u ? 1u : need > CHORUS_MOST ? CHORUS_MOST : need; if (need == 1u) snprintf(line, sizeof line, "A chorus stone. Ring here."); else snprintf(line, sizeof line, "A chorus stone. %u keepers, ringing together on %u stones, wake the whole mere.", need, need); text_put(G.text, line, w*0.5f, h*0.80f, 21*u*narrow, amber, 0.5f); }
        if (button("Ring", "Space", KEY_SPACE)) mere_bell();
    }
    if (button(sounds.muted ? "Sound on" : "Mute", "M", KEY_M)) sounds.muted = !sounds.muted;
    if (!G.count && G.time < 40.0f && !G.solved) text_plate(G.touch ? "Drag to walk. Follow the blue wisps to a shrine." : "Arrow keys or WASD. Follow the blue wisps to a shrine.", 30*u, h - (G.touch ? 104 : 48)*u, 20*u*narrow, cream, 0);
}

static int look_hit(Vector2 mouse, void *user) { (void)user; return mouse.y < (float)G.height*0.33f ? 0 : mouse.x < (float)G.width*0.5f ? 1 : 2; }

static void frame(void)
{
    MarshalUiState *ui = &G.app.ui; int busy, pixels_w, pixels_h;
#if defined(PLATFORM_WEB)
    {   /* The canvas has as many pixels as the screen really shows, up to a limit. */
        int w = EM_ASM_INT({ return Math.max(64, Math.round(innerWidth * Module.density())); }), h = EM_ASM_INT({ return Math.max(64, Math.round(innerHeight * Module.density())); });
        if (w != GetScreenWidth() || h != GetScreenHeight()) SetWindowSize(w, h);
        if (!G.touch) G.touch = EM_ASM_INT({ return matchMedia('(pointer: coarse)').matches ? 1 : 0; });
    }
#endif
    G.width = GetScreenWidth(); G.height = GetScreenHeight(); G.dt = fminf(GetFrameTime(), 0.25f); G.time += G.dt;
    G.ui = fminf(fminf((float)G.width / 760.0f, (float)G.height / 640.0f), 3.0f); if (G.width < G.height) G.ui = (float)G.width / 520.0f;
    /* Too slow for this machine: fewer pixels, then no reflections, then fewer still. The words stay sharp. */
    if (G.fade <= 0.0f && G.time > 3.0f) { G.slow += GetFrameTime(); G.frames++; if (G.slow > 1.5) { if (G.slow / G.frames > 0.030) { if (R.quality > 0.7f) R.quality *= 0.72f; else if (!R.plain) R.plain = 1; else if (R.quality > 0.4f) R.quality *= 0.72f; } G.slow = 0; G.frames = 0; } }
    pixels_w = (int)((float)G.width * R.quality); pixels_h = (int)((float)G.height * R.quality); render_resize(pixels_w, pixels_h);
    if (G.alone != NULL) { G.alone_clock += G.dt; while (G.alone_clock >= 1.0f/TICKS_PER_SECOND) { G.alone_clock -= 1.0f/TICKS_PER_SECOND; mere_tick(G.alone); } }
    busy = ui->active_widget != -1 || ui->active_text_member != -1 || ui->pie_open || ui->ui_visible || ui->ctx_group_index >= 0 || mrui_is_ctrl_down();
    hands_update(busy); scene_update(); camera_update(); sounds_update(G.dt, (float)bits_count(G.solved) / (float)LEVEL_COUNT);
    render_begin(); if (G.scene == SCENE_ISLE) isle_draw(); else mere_draw(); fireflies_draw();
    BeginDrawing();
    render_frame(G.camera, G.scene == SCENE_ISLE ? &G.isle : &G.mere, G.scene == SCENE_ISLE ? 8.5f : 15.0f, G.time, G.dt, G.app.config, glow_draw);
    if (G.fade < 0.6f || !G.joined) words_draw();
    /* The tuning UI stays out of the picture until it is asked for: right click, or Ctrl. */
    if (!G.touch && (busy || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) || IsKeyPressed(KEY_TAB))) mrui_update_and_draw(&G.app.config, ui, look_create, look_hit, NULL, look_groups, 3, G.width, G.height);
    EndDrawing();
}

int main(void)
{
    U32 i; static const char letters[4] = { '=', '1', '2', '3' }; int online = 0;
    SetTraceLogLevel(LOG_WARNING);
#if !defined(PLATFORM_WEB)
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
#endif
    InitWindow(1280, 800, "Tollmere"); SetExitKey(KEY_NULL); InitAudioDevice();
    G.title = LoadFontEx("fonts/Marcellus-Regular.ttf", 96, NULL, 0); G.text = LoadFontEx("fonts/AlegreyaSans-Medium.ttf", 56, NULL, 0);
    GenTextureMipmaps(&G.title.texture); GenTextureMipmaps(&G.text.texture); SetTextureFilter(G.title.texture, TEXTURE_FILTER_TRILINEAR); SetTextureFilter(G.text.texture, TEXTURE_FILTER_TRILINEAR);
    mrui_init(&G.app.ui, "tollmere_look.marshal"); G.app.config = mrui_load_or_create(&G.app.ui, look_create); look_ensure(G.app.config);
    render_init(); sounds_init();
    G.keeper = shape_keeper(); G.ring_base = shape_ring(); G.bell[0] = shape_bell(0); G.bell[1] = shape_bell(1); G.lily = shape_lily(); G.reeds = shape_reeds(); G.cradle = shape_cradle(); G.chorus = shape_chorus(); G.shrine = shape_shrine(); G.flame = shape_flame(); G.mere_belfry_bell = shape_bell(0);
    G.mere.width = (int)WORLD_WIDTH; G.mere.height = (int)WORLD_HEIGHT; G.mere.rim = 0;
    for (i = 0u; i < WORLD_CELLS; i++) { char c = world_map[i]; G.mere.cell[i] = c >= 'A' && c <= 'L' ? 'A' : c >= '1' && c <= '3' ? '=' : c; }
    place_build(&G.mere, 3); for (i = 0u; i < 4u; i++) G.bridge[i] = bridge_mesh(letters[i]);
    G.scene = SCENE_MERE; G.fade = 1.0f; G.chorus_at = -1000; G.queued = -1; G.bridges_seen = -1; G.ghost[0].cell = 27u*WORLD_WIDTH + 29u; G.look_at = v3(32, 0, 25);
#if defined(PLATFORM_WEB)
    if (EM_ASM_INT({ return Module.light ? 1 : 0; })) { R.quality = 0.36f; R.plain = 1; }
    online = EM_ASM_INT({ return Module.online ? 1 : 0; });
    if (online) EM_ASM({ Module.tideJoin($0); }, WIRE_SCHEMA);
#endif
    if (!online) alone_start();
#if defined(PLATFORM_WEB)
    emscripten_set_main_loop(frame, 0, 1);
#else
    {   /* TOLLMERE_SHOT="isle seconds file moves": for looking at a change without a hand on the keys */
        const char *shot = getenv("TOLLMERE_SHOT"); int isle = -1; float seconds = 0, last = 0; char file[200] = "", moves[200] = ""; int at = 0, done = 0;
        if (shot != NULL) { sscanf(shot, "%d %f %199s %199s", &isle, &seconds, file, moves); if (isle > -2) G.seen_title = 1; G.fade = 0; if (isle >= 0) { G.scene = SCENE_ISLE; isle_open((U32)isle); } }
        while (!WindowShouldClose() && !done)
        {
            if (shot != NULL && moves[at] && G.time - last > 0.35f && G.time > 0.3f) { const char *m = strchr("nesw.", moves[at++]); last = G.time; if (m != NULL) { if (G.scene == SCENE_ISLE) isle_move((U32)(m - "nesw.")); else mere_move((U32)(m - "nesw.")); } }
            frame();
            if (shot != NULL && G.time >= seconds) { TakeScreenshot(file); done = 1; }
        }
    }
    CloseAudioDevice(); CloseWindow();
#endif
    return 0;
}
