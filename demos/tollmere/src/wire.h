/*
 * wire.h - what travels between a keeper's browser and the server. Little endian.
 *
 * Everybody in one tide (at most 128 keepers who can see each other) gets the same
 * bytes ten times a second: only what happened, range coded with Marshal Stream's
 * layer 0, encoded once. A step costs about one byte. Nothing is sent while nothing
 * happens, apart from a sign of life.
 */
#ifndef TOLLMERE_WIRE_H
#define TOLLMERE_WIRE_H

#include "rules.h"
#include "marshal_stream.h"

#define WIRE_SCHEMA       0x544c0001u     /* change it with every change below, or to rules.h, levels.h, world_map.h */
#define WIRE_MESSAGE_MAX  4096u
#define TIDE_KEEPERS      128u
#define TIDE_EVENTS       512u
#define TICKS_PER_SECOND  10u
#define ECHO_OWN          0xffffffffu     /* a solution that brings both halves itself */

enum { SAY_STEPS = 1, SAY_RING, SAY_ENTER, SAY_LEAVE, SAY_SOLVE, SAY_ECHO };                       /* browser to server */
enum { HEAR_WELCOME = 1, HEAR_TICK, HEAR_MERE, HEAR_ECHO, HEAR_ANSWER, HEAR_PLACE, HEAR_THANKS };  /* server to browser */

enum { TIDE_STEP, TIDE_RING, TIDE_ENTER, TIDE_LEAVE, TIDE_SOLVED, TIDE_JOIN, TIDE_GONE, TIDE_CHORUS };
typedef struct TideEvent { U8 slot, kind; U16 value; U32 seed; } TideEvent;    /* value: direction, isle or cell */

/* A bounds-checked cursor. Reading past the end gives zeros and clears ok. */
typedef struct Bytes { U8 *at; U32 used, size, ok; } Bytes;

static Bytes bytes_make(void *at, U32 size) { Bytes b; b.at = (U8 *)at; b.used = 0u; b.size = size; b.ok = 1u; return b; }
static void put_n(Bytes *b, U32 value, U32 n)
{
    U32 i;
    if (b->size - b->used < n) { b->ok = 0u; return; }
    for (i = 0u; i < n; i++) b->at[b->used++] = (U8)(value >> (8u * i));
}
static U32 get_n(Bytes *b, U32 n)
{
    U32 i, value = 0u;
    if (b->size - b->used < n) { b->ok = 0u; b->used = b->size; return 0u; }
    for (i = 0u; i < n; i++) value |= (U32)b->at[b->used++] << (8u * i);
    return value;
}
static void put_bytes(Bytes *b, const U8 *from, U32 n)
{
    if (b->size - b->used < n) { b->ok = 0u; return; }
    if (n) memcpy(b->at + b->used, from, n);
    b->used += n;
}
static const U8 *get_bytes(Bytes *b, U32 n)
{
    const U8 *at = b->at + b->used;
    if (b->size - b->used < n) { b->ok = 0u; return NULL; }
    b->used += n;
    return at;
}

/* One code path writes and reads, so the two cannot drift apart. */
typedef struct TickModels { MsRangeNumber count, gap; MsRangeModel kind[8], direction[4], isle[16]; } TickModels;

static void tick_models_reset(TickModels *m)
{
    ms_range_models_reset((MsRangeModel *)&m->count, (MsU32)(sizeof m->count / sizeof(MsRangeModel)));
    ms_range_models_reset((MsRangeModel *)&m->gap, (MsU32)(sizeof m->gap / sizeof(MsRangeModel)));
    ms_range_models_reset(m->kind, 8u);
    ms_range_models_reset(m->direction, 4u);
    ms_range_models_reset(m->isle, 16u);
}

/* Events must be sorted by slot; those of one slot keep their order. */
static void tick_code(MsRangeCoder *c, TideEvent *events, U32 *count)
{
    TickModels m;
    U32 i, slot = 0u;
    tick_models_reset(&m);
    *count = ms_range_u32(c, &m.count, *count);
    if (*count > TIDE_EVENTS) { *count = 0u; return; }
    for (i = 0u; i < *count; i++)
    {
        TideEvent *e = &events[i];
        slot += ms_range_u32(c, &m.gap, (U32)e->slot - slot);
        e->slot = (U8)(slot & 127u);
        e->kind = (U8)ms_range_symbol(c, m.kind, e->kind, 3u);
        switch (e->kind)
        {
        case TIDE_STEP: e->value = (U16)ms_range_symbol(c, m.direction, e->value, 2u); break;
        case TIDE_ENTER: case TIDE_SOLVED: e->value = (U16)ms_range_symbol(c, m.isle, e->value, 4u); break;
        case TIDE_JOIN:
            e->value = (U16)ms_range_raw(c, e->value, 12u);
            e->seed = ms_range_raw(c, e->seed & 0xffffu, 16u) | ms_range_raw(c, e->seed >> 16, 16u) << 16;
            break;
        default: break;
        }
    }
}

static U32 tick_write(U8 *out, U32 capacity, TideEvent *events, U32 count)
{
    MsRangeCoder c;
    out[0] = HEAR_TICK;
    ms_range_encode_begin(&c, out + 1, capacity - 1u);
    tick_code(&c, events, &count);
    return 1u + ms_range_encode_end(&c);
}

static U32 tick_read(const U8 *in, U32 length, TideEvent *events)
{
    MsRangeCoder c;
    U32 count = 0u, i;
    for (i = 0u; i < TIDE_EVENTS; i++) { events[i].slot = 0u; events[i].kind = 0u; events[i].value = 0u; events[i].seed = 0u; }
    ms_range_decode_begin(&c, in + 1, length - 1u);
    tick_code(&c, events, &count);
    return count;
}

#endif
