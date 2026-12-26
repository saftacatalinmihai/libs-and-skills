/*
 * presence.c - live cursors, selections and drags for the ArchiMate editor.
 *
 * One freestanding WebAssembly module, used at both ends of a WebSocket:
 *   - the room (server) runs an MsSession host,
 *   - each browser runs an MsSession client.
 *
 * Presence is latest-state-wins data, which is what marshal_stream.h replicates
 * well. Model edits are not sent here: they need order and durability, so they
 * travel as numbered transactions (see public/js/model.js and server/room.js).
 *
 * JavaScript owns all I/O. It writes a packet or an input into the exported
 * buffers, calls one function, and reads the result back.
 */
#define MARSHAL_STREAM_IMPLEMENTATION
#define MS_API static
#if defined(__clang__)
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#include "marshal_stream.h"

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

#define PRESENCE_SCHEMA     0x41520001u  /* change with any layout edit below */
#define PRESENCE_SLOTS      64u          /* slot 0 is the room itself */
#define PRESENCE_SELECTION  8u
#define PRESENCE_HZ         20.0f
#define PRESENCE_TIMEOUT    30.0f
#define PRESENCE_MEMORY     (1024u * 1024u)
#define PRESENCE_WORLD_MAX  1.0e7f

/* What one person is doing right now. The same bytes are the client's input and
 * the client's entry in the replicated frame. Ids are 32-bit hashes of record ids. */
typedef struct WirePeer {
    MsU32 peer_id;                       /* set by the room, never trusted from the client */
    MsU32 view;                          /* 0 = no open view */
    MsU32 flags;                         /* PresenceFlags in presence.js */
    MsU32 selection_count;
    MsF32 x, y;                          /* pointer, world units */
    MsF32 drag_x, drag_y;                /* where selection[0] is being dragged to */
    MsF32 drag_w, drag_h;
    MsF32 camera_x, camera_y;            /* world point at the centre of the screen */
    MsF32 camera_w;                      /* world width of the screen, for following */
    MsU32 reserved;
    MsU32 selection[PRESENCE_SELECTION];
} WirePeer;

typedef struct WireFrame {
    WirePeer peers[PRESENCE_SLOTS];
} WireFrame;

typedef char check_input_fits[sizeof(WirePeer) <= MS_INPUT_MAX ? 1 : -1];
typedef char check_frame_fits[sizeof(WireFrame) <= MS_FRAME_MAX ? 1 : -1];
typedef char check_peer_size[sizeof(WirePeer) == 88u ? 1 : -1];

static MsU64      session_memory[PRESENCE_MEMORY / 8u];
static MsSession *session = NULL;
static MsU8       packet[MS_DATAGRAM];
static MsU32      packet_peer;
static WirePeer   input;
static WireFrame  frame;        /* host: being published. client: smoothed output */
static WireFrame  previous;     /* host: last published. client: smoothing start */
static WireFrame  current;      /* client: newest validated snapshot */
static MsU32      current_tick;
static MsInterpClock interp;

EXPORT(packet_buffer)   MsU8     *packet_buffer(void)   { return packet; }
EXPORT(packet_capacity) MsU32     packet_capacity(void) { return MS_DATAGRAM; }
EXPORT(packet_to)       MsU32     packet_to(void)       { return packet_peer; }
EXPORT(input_buffer)    WirePeer *input_buffer(void)    { return &input; }
EXPORT(frame_buffer)    WireFrame *frame_buffer(void)   { return &frame; }
EXPORT(slot_count)      MsU32     slot_count(void)      { return PRESENCE_SLOTS; }
EXPORT(peer_size)       MsU32     peer_size(void)       { return (MsU32)sizeof(WirePeer); }

static int presence_init(MsRole role, MsU32 seed_low, MsU32 seed_high)
{
    MsSessionConfig config;
    MsU64 need;
    ms_session_config_init(&config);
    config.role = role;
    config.schema_id = PRESENCE_SCHEMA;
    config.frame_size = (MsU32)sizeof(WireFrame);
    config.input_size = (MsU32)sizeof(WirePeer);
    config.slot_count = PRESENCE_SLOTS;
    config.random_seed = ((MsU64)seed_high << 32) | (MsU64)seed_low | 1u;
    /* A still pointer sends one heartbeat a second, so silence is normal. */
    config.input_timeout_seconds = PRESENCE_TIMEOUT;
    config.peer_timeout_seconds = PRESENCE_TIMEOUT;
    config.use_zstd = 0;
    memset(&input, 0, sizeof input);
    memset(&frame, 0, sizeof frame);
    memset(&previous, 0, sizeof previous);
    memset(&current, 0, sizeof current);
    current_tick = 0u;
    packet_peer = 0u;
    ms_interp_clock_init(&interp, PRESENCE_HZ);
    need = ms_session_memory_size(&config);
    session = NULL;
    if (need == 0u || need > (MsU64)sizeof session_memory) return 0;
    session = ms_session_init(session_memory, need, &config);
    return session != NULL;
}

static int number_ok(MsF32 value)
{
    return value >= -PRESENCE_WORLD_MAX && value <= PRESENCE_WORLD_MAX; /* false for NaN */
}

static int peer_valid(const WirePeer *p)
{
    return p->selection_count <= PRESENCE_SELECTION &&
           number_ok(p->x) && number_ok(p->y) &&
           number_ok(p->drag_x) && number_ok(p->drag_y) &&
           number_ok(p->drag_w) && number_ok(p->drag_h) &&
           number_ok(p->camera_x) && number_ok(p->camera_y) && number_ok(p->camera_w);
}

/* ---- Room side ---- */

EXPORT(host_init) int host_init(MsU32 seed_low, MsU32 seed_high)
{
    return presence_init(MS_ROLE_HOST, seed_low, seed_high);
}

EXPORT(host_receive) int host_receive(MsU32 peer_id, MsU32 length, double now)
{
    MsAddress from = ms_address_opaque_make((MsU64)peer_id);
    if (peer_id == 0u || length > MS_DATAGRAM) return 0;
    return ms_session_packet_receive(session, &from, packet, length, now);
}

/* Forget a closed socket at once instead of waiting for the timeout. */
EXPORT(host_drop) void host_drop(MsU32 peer_id)
{
    MsAddress address = ms_address_opaque_make((MsU64)peer_id);
    MsU32 slot;
    for (slot = 1u; slot < PRESENCE_SLOTS; slot++)
    {
        if (session->peers[slot].session != 0u &&
            ms_address_equal(&session->peers[slot].address, &address))
            ms_internal_peer_reset(&session->peers[slot]);
    }
}

/* Gather inputs. Publishes when something changed or `force` is set; returns 1 if it did. */
EXPORT(host_tick) int host_tick(double now, int force)
{
    MsU32 slot;
    ms_session_time_advance(session, now);
    memset(&frame, 0, sizeof frame);
    for (slot = 1u; slot < PRESENCE_SLOTS; slot++)
    {
        WirePeer peer;
        const MsAddress *address = &session->peers[slot].address;
        if (ms_session_host_input_get(session, slot, &peer) == 0u) continue;
        if (!peer_valid(&peer)) continue;
        /* The room knows who a slot belongs to, so nobody can pose as another person. */
        memcpy(&peer.peer_id, address->bytes, sizeof peer.peer_id);
        peer.reserved = 0u;
        frame.peers[slot] = peer;
    }
    if (!force && memcmp(&frame, &previous, sizeof frame) == 0) return 0;
    previous = frame;
    ms_session_host_publish(session, &frame);
    return 1;
}

/* ---- Browser side ---- */

EXPORT(client_init) int client_init(MsU32 seed_low, MsU32 seed_high)
{
    MsAddress server = ms_address_opaque_make(1u);
    if (!presence_init(MS_ROLE_CLIENT, seed_low, seed_high)) return 0;
    ms_session_client_server_set(session, &server);
    return 1;
}

EXPORT(client_receive) int client_receive(MsU32 length, double now)
{
    MsAddress from = ms_address_opaque_make(1u);
    const WireFrame *latest;
    MsStats stats;
    MsU32 slot;
    if (length > MS_DATAGRAM) return 0;
    if (!ms_session_packet_receive(session, &from, packet, length, now)) return 0;
    latest = (const WireFrame *)ms_session_client_frame_latest(session);
    stats = ms_session_stats_get(session);
    if (latest == NULL || stats.tick == current_tick) return 1;
    for (slot = 0u; slot < PRESENCE_SLOTS; slot++)
        if (!peer_valid(&latest->peers[slot])) return 0;
    current_tick = stats.tick;
    previous = frame;           /* start from what is on screen, so motion never jumps back */
    current = *latest;
    ms_interp_clock_reset(&interp);
    return 1;
}

/* Queue the input for sending. Also paces the join handshake while connecting. */
EXPORT(client_send) void client_send(double now)
{
    ms_session_time_advance(session, now);
    ms_session_client_input_queue(session, &input);
}

EXPORT(client_joined) int client_joined(void)
{
    return ms_session_stats_get(session).slot != 0u;
}

/* Advance smoothing by dt seconds into frame_buffer(). Returns 1 while anything still moves. */
EXPORT(client_sample) int client_sample(MsF32 dt)
{
    MsF32 before = interp.blend;
    MsF32 blend = ms_interp_clock_advance(&interp, dt);
    MsU32 slot;
    frame = current;
    for (slot = 1u; slot < PRESENCE_SLOTS; slot++)
    {
        const WirePeer *a = &previous.peers[slot];
        const WirePeer *b = &current.peers[slot];
        WirePeer *out = &frame.peers[slot];
        if (a->peer_id != b->peer_id || a->view != b->view) continue;
        out->x = ms_interp_f32(a->x, b->x, blend, 4000.0f);
        out->y = ms_interp_f32(a->y, b->y, blend, 4000.0f);
        out->camera_x = ms_interp_f32(a->camera_x, b->camera_x, blend, 0.0f);
        out->camera_y = ms_interp_f32(a->camera_y, b->camera_y, blend, 0.0f);
        out->camera_w = ms_interp_f32(a->camera_w, b->camera_w, blend, 0.0f);
        if (a->flags != b->flags) continue;  /* a drag that just began has no start point */
        out->drag_x = ms_interp_f32(a->drag_x, b->drag_x, blend, 4000.0f);
        out->drag_y = ms_interp_f32(a->drag_y, b->drag_y, blend, 4000.0f);
        out->drag_w = ms_interp_f32(a->drag_w, b->drag_w, blend, 4000.0f);
        out->drag_h = ms_interp_f32(a->drag_h, b->drag_h, blend, 4000.0f);
    }
    return before < 1.0f;
}

/* ---- Both sides: drain outgoing packets into packet_buffer(). Returns 0 when empty. ---- */

EXPORT(packet_pop) MsU32 packet_pop(void)
{
    MsAddress to;
    MsU32 length = 0u;
    if (!ms_session_packet_pop(session, &to, packet, MS_DATAGRAM, &length)) return 0u;
    memcpy(&packet_peer, to.bytes, sizeof packet_peer);
    ms_session_send_account(session, length, 1);
    return length;
}
