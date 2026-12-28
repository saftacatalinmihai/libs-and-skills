/* link.h - the player's end of the connection: joining, predicting, resending.
   Used by the client and by the load test, so both speak exactly the same way. */
#ifndef LR_LINK_H
#define LR_LINK_H
#include "wire.h"
#include "marshal_stream.h"

typedef struct {
    void *memory; MsSession *session;
    JoinText me;
    WireInput in;
    WireAction queue[24]; U32 queue_first, queue_count, action_next;
    U32 say_next, self, join_wait;
    const WireFrame *frame;         /* the newest, or NULL */
    U32 frame_tick;
} Link;

static int link_init(Link *l, U64 random)
{
    MsSessionConfig c;
    MsAddress server = ms_address_opaque_make(1);
    U64 size;
    memset(l, 0, sizeof *l);
    ms_session_config_init(&c);
    c.role = MS_ROLE_CLIENT; c.schema_id = LR_SCHEMA; c.frame_size = sizeof(WireFrame); c.input_size = sizeof(WireInput);
    c.slot_count = 2; c.history_count = 16; c.random_seed = random | 1u; c.use_zstd = 0; c.peer_timeout_seconds = 6;
    size = ms_session_memory_size(&c);
    l->memory = malloc(size);
    l->session = l->memory ? ms_session_init(l->memory, size, &c) : NULL;
    if (!l->session) return 0;
    ms_session_client_server_set(l->session, &server);
    l->in.move_sequence = 100; l->action_next = 1;
    return 1;
}
static void link_free(Link *l) { free(l->memory); memset(l, 0, sizeof *l); }

static void link_order(Link *l, U32 type, U32 a, U32 b)
{
    WireAction *q;
    if (l->queue_count == COUNT_OF(l->queue)) return;
    q = &l->queue[(l->queue_first + l->queue_count++) % COUNT_OF(l->queue)];
    q->sequence = l->action_next++; q->type = (U16)type; q->a = (U16)a; q->b = b;
}
static void link_say(Link *l, U32 kind, const char *text)
{
    if (l->in.say_kind == SAY_JOIN) return;
    l->in.say_kind = (U8)kind; l->in.say_sequence = ++l->say_next;
    memset(l->in.say, 0, sizeof l->in.say); text_copy(l->in.say, sizeof l->in.say, text);
}
static void link_receive(Link *l, const U8 *bytes, U32 length, double now)
{
    MsAddress from = ms_address_opaque_make(1);
    ms_session_packet_receive(l->session, &from, bytes, length, now);
}
/* After packets came in. Returns 1 when there is a newer frame. */
static int link_update(Link *l, double now)
{
    const WireFrame *f;
    ms_session_time_advance(l->session, now);
    f = ms_session_client_frame_latest(l->session);
    if (!f) { if (l->frame) { l->frame = NULL; l->self = 0; l->frame_tick = 0; } return 0; }
    if (f->tick == l->frame_tick && f == l->frame) return 0;
    l->frame = f; l->frame_tick = f->tick;
    if (f->self != l->self)
    {   /* somebody new, or nobody any more: orders start again */
        l->self = f->self; l->queue_first = l->queue_count = 0; l->action_next = 1; l->join_wait = 0;
        if (f->self) { l->in.say_kind = SAY_NONE; }
    }
    while (l->queue_count && l->queue[l->queue_first % COUNT_OF(l->queue)].sequence <= f->action_ack) { l->queue_first++; l->queue_count--; }
    return 1;
}
/* One thirtieth of a second: records the step and queues a packet. */
static void link_step(Link *l, MoveInput move, U32 target)
{
    U32 i;
    for (i = 0; i + 1u < INPUT_MOVES; i++) l->in.moves[i] = l->in.moves[i + 1u];
    l->in.moves[INPUT_MOVES - 1u] = move; l->in.move_sequence++; l->in.target = target;
    for (i = 0; i < 2u; i++)
    {
        if (i < l->queue_count) l->in.actions[i] = l->queue[(l->queue_first + i) % COUNT_OF(l->queue)];
        else memset(&l->in.actions[i], 0, sizeof l->in.actions[i]);
    }
    if (!l->self && l->me.name[0] && l->join_wait-- == 0)
    {   /* say who we are, again every two seconds until somebody agrees */
        l->join_wait = 60;
        l->in.say_kind = SAY_JOIN; l->in.say_sequence = ++l->say_next;
        memset(l->in.say, 0, sizeof l->in.say); memcpy(l->in.say, &l->me, sizeof l->me);
    }
    ms_session_client_input_queue(l->session, &l->in);
}
static U32 link_pop(Link *l, U8 *bytes, U32 capacity)
{
    MsAddress to; MsU32 length = 0;
    return ms_session_packet_pop(l->session, &to, bytes, capacity, &length) ? length : 0;
}
#endif
