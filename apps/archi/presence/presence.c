/* presence.c: the browser's side of presence.h, as a small WebAssembly module.
 *
 * JavaScript owns all I/O. It writes a packet or an input into the exported buffers, calls
 * one function, and reads the result back. */
#define MARSHAL_STREAM_IMPLEMENTATION
#define MS_API static
#if defined(__clang__)
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#include "marshal_stream.h"
#include "presence.h"

#if defined(__wasm__)
#define EXPORT(name) __attribute__((export_name(#name)))
void *memcpy(void *dst, const void *src, size_t size)  { return __builtin_memcpy(dst, src, size); }
void *memset(void *dst, int value, size_t size)        { return __builtin_memset(dst, value, size); }
int memcmp(const void *a, const void *b, size_t size)
{
    const unsigned char *x = (const unsigned char *)a;
    const unsigned char *y = (const unsigned char *)b;
    size_t i;
    for (i = 0u; i < size; i++) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}
#else
#define EXPORT(name)
#endif

#define PACKET_MAX    (1024u * 1024u)    /* a KEY of a full model fits: PEOPLE_MAX * PERSON_MAX is less */
#define JUMP_MAX      4000.0f            /* world units: further than this is a jump, not a movement */

typedef char check_packet_fits[PRESENCE_PEOPLE_MAX * PRESENCE_PERSON_MAX + 64u <= PACKET_MAX ? 1 : -1];

/* One person as JavaScript sees them, in world units. */
typedef struct Shown {
    MsU32 slot, view, flags, selection_count;
    MsU32 selection[PRESENCE_SELECTION];
    MsF32 place[PP_COUNT];
} Shown;

static MsU8          packet[PACKET_MAX];
static Shown         input;              /* me, written by JavaScript */
static Person        told;               /* me, as the server knows it */
static MsU32         told_follow;
static Person        people[PRESENCE_PEOPLE_MAX];
static MsU8          present[PRESENCE_PEOPLE_MAX];   /* 2: new, so there is nothing to move from */
static MsF32         start[PRESENCE_PEOPLE_MAX][PP_COUNT];  /* where the smooth movement began */
static MsF32         place[PRESENCE_PEOPLE_MAX][PP_COUNT];  /* what was drawn last */
static Shown         shown[PRESENCE_PEOPLE_MAX];     /* the result of client_sample() */
static MsU32         slot_end;           /* one past the last slot in use */
static MsU32         interval = PRESENCE_INTERVAL_MIN;
static MsInterpClock interp;

EXPORT(packet_buffer)   MsU8  *packet_buffer(void)   { return packet; }
EXPORT(packet_capacity) MsU32  packet_capacity(void) { return PACKET_MAX; }
EXPORT(input_buffer)    Shown *input_buffer(void)    { return &input; }
EXPORT(shown_buffer)    Shown *shown_buffer(void)    { return shown; }
EXPORT(shown_size)      MsU32  shown_size(void)      { return (MsU32)sizeof(Shown); }
EXPORT(client_interval) MsU32  client_interval(void) { return interval; }

static void people_clear(void)
{
    memset(present, 0, sizeof present);
    slot_end = 1u;
}

EXPORT(client_init) void client_init(void)
{
    people_clear();
    person_init(&told);
    told_follow = 0u;
    interval = PRESENCE_INTERVAL_MIN;
    ms_interp_clock_init(&interp, 1000.0f / (MsF32)PRESENCE_INTERVAL_MIN);
}

static int people_receive(MsU32 length)
{
    MsRangeCoder coder;
    PresenceModels models;
    MsU32 slot = 0u, i, flags;
    presence_models_init(&models);
    ms_range_decode_begin(&coder, packet + 2, length - 2u);
    for (;;) {
        MsU32 gap = ms_range_u32(&coder, &models.gap, 0u);
        if (coder.error) return 0;
        if (gap == 0u) return 1;
        if (gap >= PRESENCE_PEOPLE_MAX - slot) return 0;
        slot += gap;
        if (ms_range_bit(&coder, &models.gone[0], 0u) != 0u) {
            present[slot] = 0u;
            if (ms_range_bit(&coder, &models.again[0], 0u) == 0u) continue; /* else the slot has someone new */
        }
        if (present[slot] == 0u) { person_init(&people[slot]); present[slot] = 2u; }
        flags = people[slot].flags;
        person_code(&coder, &models, &people[slot], NULL);
        /* Someone new, or a drag that just began, has nowhere to move from. */
        for (i = 0u; i < PP_COUNT; i++) if (present[slot] == 2u || (flags != people[slot].flags && i >= PP_DRAG_X && i < PP_CAMERA_X))
            place[slot][i] = (MsF32)people[slot].place[i] / (MsF32)PRESENCE_UNITS;
        if (slot >= slot_end) slot_end = slot + 1u;
    }
}

EXPORT(client_receive) int client_receive(MsU32 length)
{
    MsU32 slot;
    if (length < 2u || length > PACKET_MAX) return 0;
    if (packet[0] != PRESENCE_KEY && packet[0] != PRESENCE_STEP) return 0;
    interval = packet[1] == 0u ? PRESENCE_INTERVAL_MIN : (MsU32)packet[1] * 10u;
    if (packet[0] == PRESENCE_KEY) people_clear();
    /* Start from what is on screen, so motion never jumps back. */
    if (!people_receive(length)) return 0;
    for (slot = 1u; slot < slot_end; slot++) {
        memcpy(start[slot], place[slot], sizeof start[slot]);
        if (present[slot] == 2u) present[slot] = 1u;
    }
    ms_interp_clock_init(&interp, 1000.0f / (MsF32)interval);
    ms_interp_clock_reset(&interp);
    return 1;
}

static MsS32 step_from_units(MsF32 value)
{
    value *= (MsF32)PRESENCE_UNITS;
    if (!(value >= -(MsF32)PRESENCE_WORLD_MAX)) value = -(MsF32)PRESENCE_WORLD_MAX; /* NaN too */
    if (value > (MsF32)PRESENCE_WORLD_MAX) value = (MsF32)PRESENCE_WORLD_MAX;
    return (MsS32)(value < 0.0f ? value - 0.5f : value + 0.5f);
}

/* Packs my own state into packet_buffer(). follow: the slot I follow, or 0. Returns 0 if nothing changed. */
EXPORT(client_update) MsU32 client_update(MsU32 follow)
{
    MsRangeCoder coder;
    PresenceModels models;
    Person now;
    MsU32 i;
    person_init(&now);
    now.view = input.view;
    now.flags = input.flags;
    now.selection_count = input.selection_count > PRESENCE_SELECTION ? PRESENCE_SELECTION : input.selection_count;
    for (i = 0u; i < now.selection_count; i++) now.selection[i] = input.selection[i];
    for (i = 0u; i < PP_COUNT; i++) now.place[i] = step_from_units(input.place[i]);
    if (follow == told_follow && person_equal(&now, &told)) return 0u;
    packet[0] = PRESENCE_UPDATE;
    presence_models_init(&models);
    ms_range_encode_begin(&coder, packet + 1, PRESENCE_UPDATE_MAX - 1u);
    if (ms_range_bit(&coder, &models.gone[0], follow != told_follow ? 1u : 0u) != 0u) ms_range_raw(&coder, follow, 16u);
    person_code(&coder, &models, &told, &now);
    told_follow = follow;
    return 1u + ms_range_encode_end(&coder);
}

/* Advances the smoothing by dt seconds and lists everyone in shown_buffer(). Returns how many,
   plus 0x10000 while anything still moves. */
EXPORT(client_sample) MsU32 client_sample(MsF32 dt)
{
    MsF32 before = interp.blend, blend = ms_interp_clock_advance(&interp, dt);
    MsU32 slot, i, count = 0u;
    for (slot = 1u; slot < slot_end; slot++) {
        const Person *person = &people[slot];
        Shown *out = &shown[count];
        if (present[slot] == 0u) continue;
        count++;
        out->slot = slot;
        out->view = person->view;
        out->flags = person->flags;
        out->selection_count = person->selection_count;
        for (i = 0u; i < PRESENCE_SELECTION; i++) out->selection[i] = person->selection[i];
        for (i = 0u; i < PP_COUNT; i++) {
            MsF32 target = (MsF32)person->place[i] / (MsF32)PRESENCE_UNITS;
            out->place[i] = place[slot][i] = ms_interp_f32(start[slot][i], target, blend, i < PP_CAMERA_X ? JUMP_MAX : 0.0f);
        }
    }
    return count | (before < 1.0f ? 0x10000u : 0u);
}
