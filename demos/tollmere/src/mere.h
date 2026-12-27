/*
 * mere.h - the shared world, without sockets or files: the server, the tests and a
 * keeper playing alone in one browser all run this.
 *
 * A mere holds many TIDES: copies of the same place, each with at most 128 keepers
 * who see each other. Everything that lasts is shared by all tides and only ever
 * grows: who woke which isle, how often an echo helped, the echoes themselves. Sums
 * and unions come out the same in any order, which is what lets many servers add up
 * their parts later without locking each other.
 *
 * Whoever includes this defines, before it is used:
 *   void mere_send(U32 seat, const U8 *bytes, U32 size);     to one keeper
 *   void mere_account_changed(const Account *a);             write it down
 *   void mere_echo_added(U32 isle, U32 role, const Echo *e);
 */
#ifndef TOLLMERE_MERE_H
#define TOLLMERE_MERE_H

#include <stdlib.h>
#include "wire.h"
#include "levels.h"
#include "world_map.h"

#define WORLD_CELLS      (WORLD_WIDTH * WORLD_HEIGHT)
#define ECHO_POOL        64u        /* for each isle and role; a new one replaces the oldest */
#define SEAT_NONE        0xffffffffu
#define CHORUS_TICKS     30u        /* rings this close together count as one chord */
#define CHORUS_MOST      8u         /* a crowd never needs more voices than there are stones */
#define STEP_BURST       10.0f
#define STEPS_PER_SECOND 9.0f

typedef struct Account { U64 token[2]; U32 seed, solved, helped, seat; U16 cell, reserved[3]; } Account;
typedef struct Echo { U32 id, seed, account, uses, count; U8 moves[PUZZLE_MOVES]; } Echo;

typedef struct Keeper {             /* a seat: tide * TIDE_KEEPERS + slot */
    U32 account;                    /* SEAT_NONE: empty */
    U32 rang;                       /* tick of the last ring on a chorus stone, 0 for never */
    U16 cell;
    U8  isle;                       /* 0: walking the mere, otherwise isle + 1 */
    U8  facing;
    float steps;                    /* token bucket */
} Keeper;

typedef struct Tide { U32 count, event_count, quiet, chorus_until; TideEvent events[TIDE_EVENTS]; } Tide;

typedef struct Mere {
    U32 tick, tides, keepers, woken, chorus, echo_next, bridge_step, changed, account_count, account_slots;
    U32 isle_woken[LEVEL_COUNT];
    U32 solves_checked, solves_refused;
    Tide *tide;
    Keeper *keeper;
    Account *account;               /* open addressing by token, never deleted */
    Puzzle puzzle[LEVEL_COUNT];
    PuzzleState start[LEVEL_COUNT];
    U32 echo_count[LEVEL_COUNT][2]; /* ever added; the pool holds the newest ECHO_POOL */
    Echo echo[LEVEL_COUNT][2][ECHO_POOL];
} Mere;

static void mere_send(U32 seat, const U8 *bytes, U32 size);
static void mere_account_changed(const Account *a);
static void mere_echo_added(U32 isle, U32 role, const Echo *e);

/* ---- the place ---- */

/* bridge_step: how many isles must be woken, by anyone, for each further bridge */
static U32 mere_bridges(U32 woken, U32 bridge_step) { U32 n = woken / bridge_step; return n > 3u ? 3u : n; }

static int world_open(U32 cell, U32 bridges)
{
    char c = world_map[cell];
    if (c == '~' || c == '#' || c == 'r' || c == '!') return 0;
    if (c >= '1' && c <= '3') return (U32)(c - '0') <= bridges;
    return 1;
}
static U32 world_step(U32 cell, U32 direction)
{
    U32 x = cell % WORLD_WIDTH, y = cell / WORLD_WIDTH;
    switch (direction)
    {
    case MOVE_NORTH: return y > 0u ? cell - WORLD_WIDTH : cell;
    case MOVE_EAST:  return x + 1u < WORLD_WIDTH ? cell + 1u : cell;
    case MOVE_SOUTH: return y + 1u < WORLD_HEIGHT ? cell + WORLD_WIDTH : cell;
    case MOVE_WEST:  return x > 0u ? cell - 1u : cell;
    default:         return cell;
    }
}
static U32 bits_count(U32 v) { U32 n = 0u; for (; v; v &= v - 1u) n++; return n; }
static U32 seed_mix(U32 v) { v ^= v >> 16; v *= 0x7feb352du; v ^= v >> 15; v *= 0x846ca68bu; return v ^ v >> 16; }

/* ---- accounts ---- */

static U32 account_find(const Mere *m, const U64 token[2])
{
    U32 i;
    for (i = seed_mix((U32)token[0] ^ (U32)(token[1] >> 32));; i++)
    {
        const Account *a = &m->account[i & (m->account_slots - 1u)];
        if (a->token[0] == token[0] && a->token[1] == token[1]) return i & (m->account_slots - 1u);
        if (!a->token[0] && !a->token[1]) return SEAT_NONE;
    }
}
/* SEAT_NONE when the table is three quarters full. */
static U32 account_add(Mere *m, const U64 token[2], U32 seed)
{
    U32 i; Account *a;
    if ((!token[0] && !token[1]) || m->account_count >= m->account_slots / 4u * 3u) return SEAT_NONE;
    for (i = seed_mix((U32)token[0] ^ (U32)(token[1] >> 32));; i++)
        if (!m->account[i & (m->account_slots - 1u)].token[0] && !m->account[i & (m->account_slots - 1u)].token[1]) break;
    i &= m->account_slots - 1u;
    a = &m->account[i];
    a->token[0] = token[0]; a->token[1] = token[1];
    a->seed = seed; a->solved = 0u; a->helped = 0u; a->seat = SEAT_NONE;
    a->cell = 0u;
    m->account_count++;
    return i;
}
/* Totals are never stored: they follow from the accounts. */
static void account_solve(Mere *m, Account *a, U32 solved)
{
    U32 i, fresh = solved & ~a->solved & ((1u << LEVEL_COUNT) - 1u);
    a->solved |= fresh;
    for (i = 0u; i < LEVEL_COUNT; i++) if (fresh >> i & 1u) { m->isle_woken[i]++; m->woken++; m->changed = 1u; }
}

/* ---- echoes ---- */

static int echo_known(const Mere *m, U32 isle, U32 role, const U8 *moves, U32 count)
{
    U32 i, held = m->echo_count[isle][role] < ECHO_POOL ? m->echo_count[isle][role] : ECHO_POOL;
    for (i = 0u; i < held; i++)
        if (m->echo[isle][role][i].count == count && !memcmp(m->echo[isle][role][i].moves, moves, count)) return 1;
    return 0;
}
static const Echo *echo_add(Mere *m, U32 isle, U32 role, U32 id, U32 seed, U32 account, U32 uses, const U8 *moves, U32 count)
{
    Echo *e;
    if (isle >= LEVEL_COUNT || role > 1u || count > PUZZLE_MOVES || echo_known(m, isle, role, moves, count)) return NULL;
    e = &m->echo[isle][role][m->echo_count[isle][role]++ % ECHO_POOL];
    e->id = id; e->seed = seed; e->account = account; e->uses = uses; e->count = count;
    memcpy(e->moves, moves, count);
    if (id >= m->echo_next) m->echo_next = id + 1u;
    return e;
}
static Echo *echo_find(Mere *m, U32 isle, U32 role, U32 id)
{
    U32 i, held = m->echo_count[isle][role] < ECHO_POOL ? m->echo_count[isle][role] : ECHO_POOL;
    for (i = 0u; i < held; i++) if (m->echo[isle][role][i].id == id) return &m->echo[isle][role][i];
    return NULL;
}

static int mere_init(Mere *m, U32 tides, U32 account_slots, U32 bridge_step)
{
    U32 i, r, k;
    memset(m, 0, sizeof *m);
    m->tides = tides; m->account_slots = account_slots; m->bridge_step = bridge_step; m->tick = 1000u; m->changed = 1u;
    m->tide = (Tide *)calloc(tides, sizeof *m->tide);
    m->keeper = (Keeper *)calloc((size_t)tides * TIDE_KEEPERS, sizeof *m->keeper);
    m->account = (Account *)calloc(account_slots, sizeof *m->account);
    if (m->tide == NULL || m->keeper == NULL || m->account == NULL) return 0;
    for (i = 0u; i < tides * TIDE_KEEPERS; i++) m->keeper[i].account = SEAT_NONE;
    for (i = 0u; i < LEVEL_COUNT; i++)
    {
        if (!puzzle_load(&m->puzzle[i], &m->start[i], levels[i].map)) return 0;
        for (r = 0u; r < 2u && levels[i].guide[r] != NULL; r++)
        {
            U8 moves[PUZZLE_MOVES];
            for (k = 0u; levels[i].guide[r][k]; k++) moves[k] = (U8)(strchr("nesw.", levels[i].guide[r][k]) - "nesw.");
            echo_add(m, i, r, i * 2u + r, 0u, SEAT_NONE, 0u, moves, k);        /* seed 0: the old keeper, who wrote the guides */
        }
    }
    if (m->echo_next < 2u * LEVEL_COUNT) m->echo_next = 2u * LEVEL_COUNT;
    return 1;
}

/* ---- tides ---- */

/* If a tide is so busy that the list is nearly full, steps and rings are refused (the
   keeper is put back and tries again) to keep room for joins and goodbyes. */
static int tide_event(Mere *m, U32 seat, U32 kind, U32 value, U32 seed)
{
    Tide *t = &m->tide[seat / TIDE_KEEPERS];
    TideEvent *e;
    U32 reserve = kind == TIDE_JOIN || kind == TIDE_GONE || kind == TIDE_LEAVE || kind == TIDE_ENTER ? 0u : 160u;
    if (t->event_count + reserve >= TIDE_EVENTS) return 0;
    e = &t->events[t->event_count++];
    e->slot = (U8)(seat % TIDE_KEEPERS); e->kind = (U8)kind; e->value = (U16)value; e->seed = seed;
    return 1;
}

static U32 mere_state_write(const Mere *m, U8 *out, U32 size)
{
    Bytes b = bytes_make(out, size); U32 i;
    put_n(&b, HEAR_MERE, 1u);
    put_n(&b, m->keepers, 4u); put_n(&b, m->woken, 4u); put_n(&b, m->chorus, 4u); put_n(&b, m->bridge_step, 4u);
    put_n(&b, (m->keepers + 95u) / 96u, 2u);
    for (i = 0u; i < LEVEL_COUNT; i++) put_n(&b, m->isle_woken[i], 4u);
    return b.used;
}

static void echo_send(Mere *m, U32 seat, U32 isle, U32 role, U32 skip)
{
    U8 out[PUZZLE_MOVES + 32u]; Bytes b = bytes_make(out, sizeof out);
    U32 held = m->echo_count[isle][role] < ECHO_POOL ? m->echo_count[isle][role] : ECHO_POOL;
    const Echo *e;
    if (!held) return;
    e = &m->echo[isle][role][(m->echo_count[isle][role] - 1u - skip % held) % ECHO_POOL];      /* newest first */
    put_n(&b, HEAR_ECHO, 1u); put_n(&b, isle, 1u); put_n(&b, role, 1u);
    put_n(&b, e->id, 4u); put_n(&b, e->seed, 4u); put_n(&b, e->uses, 4u); put_n(&b, held, 2u); put_n(&b, e->count, 2u);
    put_bytes(&b, e->moves, e->count);
    mere_send(seat, out, b.used);
}

static void tide_flush(Mere *m, U32 tide)
{
    Tide *t = &m->tide[tide];
    U8 out[WIRE_MESSAGE_MAX]; U32 i, k, size;
    static TideEvent sorted[TIDE_EVENTS]; static U32 first[TIDE_KEEPERS + 1u];
    if (!t->event_count && ++t->quiet < 2u * TICKS_PER_SECOND) return;
    if (!t->count) { t->event_count = 0u; return; }
    t->quiet = 0u;
    for (i = 0u; i <= TIDE_KEEPERS; i++) first[i] = 0u;                 /* counting sort: stable */
    for (i = 0u; i < t->event_count; i++) first[t->events[i].slot + 1u]++;
    for (i = 0u; i < TIDE_KEEPERS; i++) first[i + 1u] += first[i];
    for (i = 0u; i < t->event_count; i++) sorted[first[t->events[i].slot]++] = t->events[i];
    size = tick_write(out, sizeof out, sorted, t->event_count);
    t->event_count = 0u;
    for (i = tide * TIDE_KEEPERS, k = t->count; k && i < (tide + 1u) * TIDE_KEEPERS; i++)
        if (m->keeper[i].account != SEAT_NONE) { mere_send(i, out, size); k--; }
}

/* The fullest tide with room for a comfortable crowd, so that nobody walks an empty mere
   while others are about. Friends ask for a tide by number and may fill it to the brim. */
static U32 mere_seat_choose(const Mere *m, U32 wanted)
{
    U32 i, tide = SEAT_NONE, seat;
    if (wanted < m->tides && m->tide[wanted].count < TIDE_KEEPERS) tide = wanted;
    if (tide == SEAT_NONE)
        for (i = 0u; i < m->tides; i++)
            if (m->tide[i].count < 96u && (tide == SEAT_NONE || m->tide[i].count > m->tide[tide].count)) tide = i;
    if (tide == SEAT_NONE)
        for (i = 0u; i < m->tides; i++)
            if (m->tide[i].count < TIDE_KEEPERS && (tide == SEAT_NONE || m->tide[i].count < m->tide[tide].count)) tide = i;
    if (tide == SEAT_NONE) return SEAT_NONE;
    for (seat = tide * TIDE_KEEPERS; m->keeper[seat].account != SEAT_NONE; seat++) {}
    return seat;
}

static void mere_join(Mere *m, U32 account, U32 seat)
{
    U8 out[WIRE_MESSAGE_MAX]; Bytes b;
    U32 i, tide = seat / TIDE_KEEPERS, others = 0u, at;
    Account *a = &m->account[account];
    /* The roster below already holds the steps of this tick: the newcomer must not hear them again. */
    if (m->tide[tide].event_count) tide_flush(m, tide);
    if (a->cell >= WORLD_CELLS || !world_open(a->cell, mere_bridges(m->woken, m->bridge_step)))
        a->cell = (U16)(27u * WORLD_WIDTH + 29u + (seat & 3u));
    b = bytes_make(out, sizeof out);
    put_n(&b, HEAR_WELCOME, 1u); put_n(&b, WIRE_SCHEMA, 4u); put_n(&b, tide, 2u); put_n(&b, seat % TIDE_KEEPERS, 1u);
    put_n(&b, a->seed, 4u); put_n(&b, a->cell, 2u); put_n(&b, a->solved, 4u); put_n(&b, a->helped, 4u);
    at = b.used;
    put_n(&b, 0u, 1u);
    for (i = tide * TIDE_KEEPERS; i < (tide + 1u) * TIDE_KEEPERS; i++)
    {
        const Keeper *k = &m->keeper[i];
        if (k->account == SEAT_NONE) continue;
        put_n(&b, i % TIDE_KEEPERS, 1u); put_n(&b, m->account[k->account].seed, 4u); put_n(&b, k->cell, 2u);
        put_n(&b, (U32)k->isle | (U32)k->facing << 4, 1u);
        others++;
    }
    out[at] = (U8)others;
    m->keeper[seat].account = account; m->keeper[seat].cell = a->cell; m->keeper[seat].isle = 0u; m->keeper[seat].facing = MOVE_SOUTH;
    m->keeper[seat].rang = 0u; m->keeper[seat].steps = STEP_BURST;
    a->seat = seat;
    m->tide[tide].count++; m->keepers++; m->changed = 1u;
    mere_send(seat, out, b.used);
    mere_send(seat, out, mere_state_write(m, out, sizeof out));
    tide_event(m, seat, TIDE_JOIN, a->cell, a->seed);
}

static void mere_leave(Mere *m, U32 seat)
{
    Keeper *k = &m->keeper[seat]; Account *a = &m->account[k->account];
    a->cell = k->cell;
    if (a->seat == seat) a->seat = SEAT_NONE;
    if (a->solved || a->helped) mere_account_changed(a);
    k->account = SEAT_NONE;
    m->tide[seat / TIDE_KEEPERS].count--; m->keepers--; m->changed = 1u;
    tide_event(m, seat, TIDE_GONE, 0u, 0u);
}

/* How many voices the chorus needs here: half of those about, never more than eight. */
static U32 tide_voices(const Mere *m, U32 tide)
{
    U32 n = (m->tide[tide].count + 1u) / 2u;
    return n < 1u ? 1u : n > CHORUS_MOST ? CHORUS_MOST : n;
}

static void mere_ring(Mere *m, U32 seat)
{
    U32 tide = seat / TIDE_KEEPERS, i, k, voices = 0u; U16 stones[CHORUS_MOST];
    Keeper *me = &m->keeper[seat];
    if (me->isle || !tide_event(m, seat, TIDE_RING, 0u, 0u) || world_map[me->cell] != '*') return;
    me->rang = m->tick;
    if (m->tick < m->tide[tide].chorus_until) return;
    for (i = tide * TIDE_KEEPERS; i < (tide + 1u) * TIDE_KEEPERS; i++)
    {
        const Keeper *o = &m->keeper[i];
        if (o->account == SEAT_NONE || !o->rang || m->tick - o->rang > CHORUS_TICKS || world_map[o->cell] != '*') continue;
        for (k = 0u; k < voices && stones[k] != o->cell; k++) {}       /* one voice for each stone */
        if (k == voices && voices < CHORUS_MOST) stones[voices++] = o->cell;
    }
    if (voices < tide_voices(m, tide)) return;
    m->tide[tide].chorus_until = m->tick + 60u * TICKS_PER_SECOND;
    m->chorus++; m->changed = 1u;
    tide_event(m, seat, TIDE_CHORUS, 0u, 0u);
}

static void mere_solve(Mere *m, U32 seat, Bytes *b)
{
    U32 isle = get_n(b, 1u), role = get_n(b, 1u), id = get_n(b, 4u), count = get_n(b, 2u), other = 0u, turns, first;
    const U8 *moves = get_bytes(b, count), *theirs = NULL;
    Echo *echo = NULL; Keeper *k = &m->keeper[seat]; Account *a = &m->account[k->account];
    U8 out[32]; Bytes o = bytes_make(out, sizeof out);
    if (id == ECHO_OWN) { other = get_n(b, 2u); theirs = get_bytes(b, other); }
    if (!b->ok || b->used != b->size || isle >= LEVEL_COUNT || k->isle != isle + 1u || role >= m->puzzle[isle].keepers) { m->solves_refused++; return; }
    if (m->puzzle[isle].keepers == 1u) { other = 0u; theirs = NULL; }
    else if (id != ECHO_OWN)
    {
        echo = echo_find(m, isle, role ^ 1u, id);
        /* A pool turns over: somebody may finish with an echo that has just been replaced.
           The browser then sends both halves instead. */
        if (echo != NULL) { theirs = echo->moves; other = echo->count; }
    }
    m->solves_checked++;
    turns = m->puzzle[isle].keepers == 1u || theirs != NULL
          ? puzzle_replay(&m->puzzle[isle], &m->start[isle], role, moves, count, theirs, other) : 0u;
    first = turns && !(a->solved >> isle & 1u);
    if (turns)
    {
        if (echo != NULL)
        {
            echo->uses++;
            if (echo->account != SEAT_NONE && echo->account != k->account && first)
            {
                Account *author = &m->account[echo->account];
                author->helped++;
                mere_account_changed(author);
                if (author->seat != SEAT_NONE)
                {
                    U8 thanks[16]; Bytes t = bytes_make(thanks, sizeof thanks);
                    put_n(&t, HEAR_THANKS, 1u); put_n(&t, isle, 1u); put_n(&t, a->seed, 4u); put_n(&t, author->helped, 4u);
                    mere_send(author->seat, thanks, t.used);
                }
            }
        }
        if (m->puzzle[isle].keepers == 2u)
        {
            const Echo *e = echo_add(m, isle, role, m->echo_next, a->seed, k->account, 0u, moves, turns);
            if (e != NULL) mere_echo_added(isle, role, e);
            if (id == ECHO_OWN)
            {
                e = echo_add(m, isle, role ^ 1u, m->echo_next, a->seed, k->account, 0u, theirs, other);
                if (e != NULL) mere_echo_added(isle, role ^ 1u, e);
            }
        }
        if (first)
        {
            account_solve(m, a, 1u << isle);
            a->cell = k->cell;
            mere_account_changed(a);
        }
        tide_event(m, seat, TIDE_SOLVED, isle, 0u);
    }
    else m->solves_refused++;
    put_n(&o, HEAR_ANSWER, 1u); put_n(&o, isle, 1u); put_n(&o, turns, 2u); put_n(&o, first, 1u); put_n(&o, a->solved, 4u); put_n(&o, m->isle_woken[isle], 4u);
    mere_send(seat, out, o.used);
}

/* One message from a browser. Returns 0 if no honest browser would have sent it. */
static int mere_hear(Mere *m, U32 seat, const U8 *data, U32 size)
{
    Keeper *k = &m->keeper[seat];
    Bytes b = bytes_make((U8 *)(uintptr_t)data, size);       /* only read */
    U32 kind = get_n(&b, 1u), i;
    if (!b.ok) return 0;
    switch (kind)
    {
    case SAY_STEPS:
    {
        U32 bridges = mere_bridges(m->woken, m->bridge_step), wrong = 0u;
        if (size > 1u + (U32)STEP_BURST) return 0;
        for (i = 1u; i < size; i++)
        {
            U32 next;
            if (data[i] > MOVE_WEST) return 0;
            next = world_step(k->cell, data[i]);
            if (k->isle || k->steps < 1.0f || !world_open(next, bridges) || !tide_event(m, seat, TIDE_STEP, data[i], 0u)) { wrong = 1u; break; }
            k->steps -= 1.0f;
            k->cell = (U16)next;
            k->facing = data[i];
        }
        if (wrong)
        {
            U8 out[3]; Bytes o = bytes_make(out, sizeof out);
            put_n(&o, HEAR_PLACE, 1u); put_n(&o, k->cell, 2u);
            mere_send(seat, out, o.used);
        }
        return 1;
    }
    case SAY_RING: if (size != 1u) return 0; mere_ring(m, seat); return 1;
    case SAY_ENTER:
    {
        U32 isle = get_n(&b, 1u);
        if (!b.ok || isle >= LEVEL_COUNT) return 0;
        if (k->isle || world_map[k->cell] != (char)('A' + isle)) return 1;
        k->isle = (U8)(isle + 1u);
        tide_event(m, seat, TIDE_ENTER, isle, 0u);
        return 1;
    }
    case SAY_LEAVE: if (k->isle) { k->isle = 0u; tide_event(m, seat, TIDE_LEAVE, 0u, 0u); } return 1;
    case SAY_SOLVE: mere_solve(m, seat, &b); return 1;
    case SAY_ECHO:
    {
        U32 isle = get_n(&b, 1u), role = get_n(&b, 1u), skip = get_n(&b, 2u);
        if (!b.ok || isle >= LEVEL_COUNT || role > 1u) return 0;
        echo_send(m, seat, isle, role, skip);
        return 1;
    }
    default: return 0;
    }
}

/* Ten times a second. */
static void mere_tick(Mere *m)
{
    U32 i;
    m->tick++;
    for (i = 0u; i < m->tides * TIDE_KEEPERS; i++)
    {
        Keeper *k = &m->keeper[i];
        if (k->account == SEAT_NONE) continue;
        k->steps += STEPS_PER_SECOND / (float)TICKS_PER_SECOND;
        if (k->steps > STEP_BURST) k->steps = STEP_BURST;
    }
    for (i = 0u; i < m->tides; i++) tide_flush(m, i);
    if (m->changed && m->tick % TICKS_PER_SECOND == 0u)
    {
        U8 out[128]; U32 size = mere_state_write(m, out, sizeof out);
        m->changed = 0u;
        for (i = 0u; i < m->tides * TIDE_KEEPERS; i++) if (m->keeper[i].account != SEAT_NONE) mere_send(i, out, size);
    }
}

#endif
