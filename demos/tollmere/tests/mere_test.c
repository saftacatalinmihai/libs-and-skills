/* The shared world without sockets: joining, walking, rosters staying equal, duets by strangers, the chorus, hostile bytes. */
#include <stdio.h>
#include <assert.h>
#define MARSHAL_STREAM_IMPLEMENTATION
#include "marshal_stream.h"
#include "../src/mere.h"

#define SEATS (4u * TIDE_KEEPERS)
typedef struct Ghost { U32 here, seed, cell, isle; } Ghost;
typedef struct View { U32 joined, slot, solved, helped, thanks, voided; U32 answer_turns, answer_first; Ghost ghost[TIDE_KEEPERS]; Echo echo; } View;
static View views[SEATS];
static U32 changed, added; static U64 sent;

static void mere_account_changed(const Account *a) { (void)a; changed++; }
static void mere_echo_added(U32 isle, U32 role, const Echo *e) { (void)isle; (void)role; (void)e; added++; }

static void mere_send(U32 seat, const U8 *bytes, U32 size)
{
    View *v = &views[seat]; Bytes b = bytes_make((U8 *)(uintptr_t)bytes, size); U32 kind = get_n(&b, 1u), i, n;
    static TideEvent e[TIDE_EVENTS];
    sent += size;
    if (kind == HEAR_WELCOME)
    {
        memset(v, 0, sizeof *v);
        assert(get_n(&b, 4u) == WIRE_SCHEMA); get_n(&b, 2u); v->slot = get_n(&b, 1u); get_n(&b, 4u); get_n(&b, 2u);
        v->solved = get_n(&b, 4u); v->helped = get_n(&b, 4u); v->joined = 1u;
        for (n = get_n(&b, 1u); n; n--) { U32 s = get_n(&b, 1u), look; v->ghost[s].here = 1u; v->ghost[s].seed = get_n(&b, 4u); v->ghost[s].cell = get_n(&b, 2u); look = get_n(&b, 1u); v->ghost[s].isle = look & 15u; }
        assert(b.ok && b.used == size);
    }
    if (kind == HEAR_TICK)
    {
        n = tick_read(bytes, size, e);
        for (i = 0u; i < n; i++)
        {
            Ghost *g = &v->ghost[e[i].slot];
            if (e[i].kind == TIDE_JOIN) { g->here = 1u; g->seed = e[i].seed; g->cell = e[i].value; g->isle = 0u; }
            if (e[i].kind == TIDE_GONE) g->here = 0u;
            if (e[i].kind == TIDE_STEP) g->cell = world_step(g->cell, e[i].value);
            if (e[i].kind == TIDE_ENTER) g->isle = e[i].value + 1u;
            if (e[i].kind == TIDE_LEAVE) g->isle = 0u;
        }
    }
    if (kind == HEAR_ANSWER) { get_n(&b, 1u); v->answer_turns = get_n(&b, 2u); v->answer_first = get_n(&b, 1u); v->solved = get_n(&b, 4u); }
    if (kind == HEAR_THANKS) v->thanks++;
    if (kind == HEAR_ECHO) { get_n(&b, 2u); v->echo.id = get_n(&b, 4u); v->echo.seed = get_n(&b, 4u); get_n(&b, 4u); get_n(&b, 2u); v->echo.count = get_n(&b, 2u); memcpy(v->echo.moves, get_bytes(&b, v->echo.count), v->echo.count); }
}

static U32 random_state = 1u;
static U32 roll(U32 n) { random_state = random_state * 1664525u + 1013904223u; return (random_state >> 12) % n; }
static U32 newcomer(Mere *m, U32 wanted) { U64 t[2]; U32 a; t[0] = 1u + m->account_count; t[1] = 77u; a = account_add(m, t, seed_mix(m->account_count + 9u)); assert(a != SEAT_NONE); wanted = mere_seat_choose(m, wanted); if (wanted != SEAT_NONE) mere_join(m, a, wanted); return wanted; }

static void views_check(const Mere *m)
{
    U32 i, k;
    for (i = 0u; i < m->tides * TIDE_KEEPERS; i++)
    {
        if (m->keeper[i].account == SEAT_NONE) continue;
        for (k = 0u; k < TIDE_KEEPERS; k++)
        {
            const Keeper *o = &m->keeper[i / TIDE_KEEPERS * TIDE_KEEPERS + k]; const Ghost *g = &views[i].ghost[k];
            assert(g->here == (o->account != SEAT_NONE));
            if (g->here) assert(g->cell == o->cell && g->isle == o->isle && g->seed == m->account[o->account].seed);
        }
    }
}
static U32 say_solve(U8 *out, U32 isle, U32 role, U32 id, const char *moves, const U8 *other, U32 other_count)
{
    Bytes b = bytes_make(out, 2048u); U32 i, n = (U32)strlen(moves);
    put_n(&b, SAY_SOLVE, 1u); put_n(&b, isle, 1u); put_n(&b, role, 1u); put_n(&b, id, 4u); put_n(&b, n, 2u);
    for (i = 0u; i < n; i++) put_n(&b, (U32)(strchr("nesw.", moves[i]) - "nesw."), 1u);
    if (id == ECHO_OWN) { put_n(&b, other_count, 2u); put_bytes(&b, other, other_count); }
    return b.used;
}

int main(void)
{
    static Mere m; U32 i, r, a, b, c; U8 out[2048]; U32 n; Ghost *g;
    assert(mere_init(&m, 4u, 4096u, 3u));

    /* Keepers come, walk at random, ring, and go. Everybody's picture stays the server's. */
    for (r = 0u; r < 3000u; r++)
    {
        U32 seat = roll(SEATS);
        if (m.keeper[seat].account == SEAT_NONE) { if (roll(3u) == 0u) newcomer(&m, roll(9u)); }
        else if (roll(60u) == 0u) mere_leave(&m, seat);
        for (i = 0u; i < SEATS; i++)
        {
            if (m.keeper[i].account == SEAT_NONE) continue;
            if (roll(4u) == 0u) { out[0] = SAY_STEPS; out[1] = (U8)roll(4u); out[2] = (U8)roll(4u); assert(mere_hear(&m, i, out, 2u + roll(2u))); }
            if (roll(40u) == 0u) { out[0] = SAY_RING; assert(mere_hear(&m, i, out, 1u)); }
        }
        mere_tick(&m);
        views_check(&m);
    }
    assert(m.keepers > 100u);
    printf("3000 ticks, %u keepers at the end, every roster equal, %.0f bytes per keeper and second\n", m.keepers, (double)sent / 300.0 / m.keepers);

    /* Two strangers finish a duet without ever meeting. */
    for (i = 0u; i < SEATS; i++) if (m.keeper[i].account != SEAT_NONE) mere_leave(&m, i);
    a = newcomer(&m, 0u); b = newcomer(&m, 1u); c = newcomer(&m, 2u);
    n = say_solve(out, 11u, 0u, ECHO_OWN, levels[11].guide[0], NULL, 0u);
    assert(mere_hear(&m, a, out, n) && !views[a].answer_turns);                    /* not standing at the shrine */
    for (i = 0u; i < WORLD_CELLS; i++) if (world_map[i] == 'L') m.keeper[a].cell = m.keeper[b].cell = m.keeper[c].cell = (U16)i;
    out[0] = SAY_ENTER; out[1] = 11u;
    mere_hear(&m, a, out, 2u); mere_hear(&m, b, out, 2u); mere_hear(&m, c, out, 2u);
    n = say_solve(out, 11u, 0u, ECHO_OWN, levels[11].guide[0], NULL, 0u);
    mere_hear(&m, a, out, n); assert(!views[a].answer_turns);                      /* the echo asleep: no */
    { char mine[64]; U8 other[64]; const char *theirs = levels[11].guide[1];
      strcpy(mine, levels[11].guide[0]); for (i = 0u; theirs[i]; i++) other[i] = (U8)(strchr("nesw.", theirs[i]) - "nesw.");
      /* a bump against a stone at the end makes it a different recording */
      memmove(other + 1, other, i); other[0] = MOVE_WAIT; memmove(mine + 1, mine, strlen(mine) + 1u); mine[0] = '.';
      n = say_solve(out, 11u, 0u, ECHO_OWN, mine, other, i + 1u); }
    mere_hear(&m, a, out, n); assert(views[a].answer_turns && views[a].answer_first && added == 2u);
    out[0] = SAY_ECHO; out[1] = 11u; out[2] = 0u; out[3] = out[4] = 0u;
    mere_hear(&m, b, out, 5u);                                                     /* b plays the other half, with a's echo */
    { char mine[64] = "."; strcat(mine, levels[11].guide[1]);
      n = say_solve(out, 11u, 1u, views[b].echo.id, mine, NULL, 0u); }
    mere_hear(&m, b, out, n);
    assert(views[b].answer_turns && views[b].solved == 1u << 11 && views[a].thanks == 1u);
    mere_hear(&m, b, out, n); assert(!views[b].answer_first && views[a].thanks == 1u);   /* twice counts once */
    assert(m.isle_woken[11] == 2u);
    puts("two strangers finished a duet, the first was thanked");

    /* The chorus needs half of those about, on different stones. */
    for (i = 0u; i < 5u; i++) assert(newcomer(&m, 3u) != SEAT_NONE);
    { U32 stone[8], k = 0u, before = m.chorus; for (i = 0u; i < WORLD_CELLS; i++) if (world_map[i] == '*') stone[k++] = i;
      assert(k == 8u && tide_voices(&m, 3u) == 3u);
      m.tide[3].chorus_until = 0u;
      for (i = 0u; i < 3u; i++) m.keeper[3u * TIDE_KEEPERS + i].cell = (U16)stone[0];
      out[0] = SAY_RING; for (i = 0u; i < 3u; i++) mere_hear(&m, 3u * TIDE_KEEPERS + i, out, 1u);
      assert(m.chorus == before);
      m.keeper[3u * TIDE_KEEPERS + 1u].cell = (U16)stone[1]; m.keeper[3u * TIDE_KEEPERS + 2u].cell = (U16)stone[2];
      for (i = 0u; i < 3u; i++) mere_hear(&m, 3u * TIDE_KEEPERS + i, out, 1u);
      assert(m.chorus == before + 1u); }

    /* Bytes no browser of ours would send. */
    for (r = 0u; r < 400000u; r++)
    {
        n = roll(40u); for (i = 0u; i < n; i++) out[i] = (U8)roll(256u);
        if (n) out[0] = (U8)roll(8u);
        if (n > 8u && roll(2u)) { out[1] = (U8)roll(13u); out[2] = (U8)roll(3u); out[7] = (U8)(n - 9u); out[8] = 0u; }
        mere_hear(&m, a, out, n);
        if (r % 50u == 0u) mere_tick(&m);
    }
    { static TideEvent e[TIDE_EVENTS]; for (r = 0u; r < 200000u; r++) { n = 1u + roll(64u); for (i = 0u; i < n; i++) out[i] = (U8)roll(256u); tick_read(out, n, e); } }
    g = &views[a].ghost[0]; (void)g;
    puts("600000 hostile messages, nothing broke");
    free(m.tide); free(m.keeper); free(m.account);
    return 0;
}
