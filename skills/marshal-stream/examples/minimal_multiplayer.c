/*
 * minimal_multiplayer.c - Zero-dependency Dependable C89 example of marshal_stream.h
 *
 * Demonstrates Layers 2 + 3 without sockets, Zstd, or raylib:
 *   - Caller-owned memory sized via ms_session_memory_size()
 *   - Pull-based packet routing with simulated packet loss & >32-tick outage recovery
 *   - Slot-to-entity lifecycle tracking (MsSlotTable)
 *   - Unreliable edge-event latching for jumps (MsEdgeStamp)
 *   - Client-side movement prediction + reconciliation replay (MsInputRing)
 *   - Remote entity smoothing (MsInterpClock + ms_interp_f32)
 *
 * Build & run (strict C89, libc only):
 *   gcc -std=c89 -pedantic -Wall -Wextra -Wsign-compare -Wsign-conversion \
 *       -I../../../libs/marshal_stream minimal_multiplayer.c -o minimal_multiplayer -lm
 *   ./minimal_multiplayer
 */

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MARSHAL_STREAM_IMPLEMENTATION
#include "marshal_stream.h"

#define DEMO_SCHEMA   0x44454d01u
#define DEMO_SLOTS    4u
#define DEMO_DT       (1.0f / 60.0f)
#define DEMO_HISTORY  64u

typedef struct DemoInput {
    MsU32 sequence;
    MsU32 jump_sequence;
    MsS32 move_x;       /* -1, 0, +1 */
    MsU32 reserved;
} DemoInput;

typedef struct DemoPlayer {
    MsF32 x, y, vx, vy;
    MsU32 entity_id;
    MsU32 processed;
} DemoPlayer;

typedef struct DemoFrame {
    MsU32      tick;
    DemoPlayer players[DEMO_SLOTS];
} DemoFrame;

typedef char check_demo_input[sizeof(DemoInput) <= MS_INPUT_MAX ? 1 : -1];
typedef char check_demo_frame[sizeof(DemoFrame) <= MS_FRAME_MAX ? 1 : -1];

static void player_step(DemoPlayer *p, const DemoInput *cmd, MsU32 processed)
{
    p->vx = (MsF32)cmd->move_x * 6.0f;
    if (ms_edge_stamp_is_fresh(cmd->jump_sequence, processed, cmd->sequence) && p->y <= 0.001f)
        p->vy = 10.0f;
    p->vy -= 30.0f * DEMO_DT;
    p->x += p->vx * DEMO_DT;
    p->y += p->vy * DEMO_DT;
    if (p->y < 0.0f)
    {
        p->y = 0.0f;
        p->vy = 0.0f;
    }
}

static int demo_frame_valid(const DemoFrame *f)
{
    MsU32 i;
    for (i = 0u; i < DEMO_SLOTS; i++)
    {
        const DemoPlayer *p = &f->players[i];
        if (p->entity_id == 0u) continue;
        if (!(p->x > -10000.0f && p->x < 10000.0f && p->y >= 0.0f && p->y < 1000.0f)) return 0;
    }
    return 1;
}

static void route_packets(MsSession *src, const MsAddress *src_addr,
                          MsSession *dst, const MsAddress *dst_addr,
                          double now, int drop)
{
    MsAddress to;
    MsU8 pkt[MS_DATAGRAM];
    MsU32 len = 0u;
    while (ms_session_packet_pop(src, &to, pkt, (MsU32)sizeof pkt, &len))
    {
        ms_session_send_account(src, len, 1);
        if (!drop && ms_address_equal(&to, dst_addr))
            (void)ms_session_packet_receive(dst, src_addr, pkt, len, now);
    }
}

int main(void)
{
    MsSessionConfig host_cfg, client_cfg;
    MsU64 host_bytes, client_bytes;
    void *host_mem, *client_mem;
    MsSession *host, *client;
    MsAddress host_addr   = ms_address_opaque_make(1u);
    MsAddress client_addr = ms_address_opaque_make(2u);

    DemoFrame host_world;
    MsSlotTable slot_table;
    MsU32 transport_sessions[DEMO_SLOTS], entity_ids[DEMO_SLOTS];

    /* Client prediction & smoothing state */
    DemoPlayer predicted_self;
    DemoInput input_storage[DEMO_HISTORY];
    MsInputRing input_ring;
    MsEdgeStamp jump_stamp;
    MsInterpClock interp;
    MsU32 last_applied_tick = 0u;
    MsU32 t;

    ms_session_config_init(&host_cfg);
    host_cfg.role = MS_ROLE_HOST;
    host_cfg.schema_id = DEMO_SCHEMA;
    host_cfg.frame_size = (MsU32)sizeof(DemoFrame);
    host_cfg.input_size = (MsU32)sizeof(DemoInput);
    host_cfg.slot_count = DEMO_SLOTS;
    host_cfg.random_seed = 1001u;

    client_cfg = host_cfg;
    client_cfg.role = MS_ROLE_CLIENT;
    client_cfg.random_seed = 2002u;

    host_bytes = ms_session_memory_size(&host_cfg);
    client_bytes = ms_session_memory_size(&client_cfg);
    host_mem = malloc((size_t)host_bytes);
    client_mem = malloc((size_t)client_bytes);
    assert(host_mem != NULL && client_mem != NULL);

    host = ms_session_init(host_mem, host_bytes, &host_cfg);
    client = ms_session_init(client_mem, client_bytes, &client_cfg);
    assert(host != NULL && client != NULL);
    ms_session_client_server_set(client, &host_addr);

    memset(&host_world, 0, sizeof host_world);
    memset(&predicted_self, 0, sizeof predicted_self);
    ms_slot_table_init(&slot_table, transport_sessions, entity_ids, DEMO_SLOTS, 2u);
    ms_input_ring_init(&input_ring, input_storage, DEMO_HISTORY, (MsU32)sizeof(DemoInput));
    ms_edge_stamp_init(&jump_stamp);
    ms_interp_clock_init(&interp, 60.0f);

    for (t = 1u; t <= 120u; t++)
    {
        double now = (double)t * (double)DEMO_DT;
        DemoInput cmd;
        int drop_downlink = (t >= 40u && t < 78u); /* > 32-tick outage forces keyframe resync */
        MsU32 slot;

        /* ---- Client tick: sample input, queue & predict locally ---- */
        ms_session_time_advance(client, now);
        if (t == 15u) ms_edge_stamp_trigger(&jump_stamp);
        cmd.sequence = input_ring.latest_sequence + 1u;
        cmd.jump_sequence = ms_edge_stamp_commit(&jump_stamp, cmd.sequence);
        cmd.move_x = 1;
        cmd.reserved = 0u;
        if (ms_session_stats_get(client).slot != 0u)
        {
            (void)ms_input_ring_push(&input_ring, &cmd);
            player_step(&predicted_self, &cmd, cmd.sequence - 1u);
        }
        ms_session_client_input_queue(client, &cmd);
        route_packets(client, &client_addr, host, &host_addr, now, 0);

        /* ---- Host tick: read inputs, sync slots, simulate, publish ---- */
        ms_session_time_advance(host, now);
        route_packets(host, &host_addr, client, &client_addr, now, 0); /* WELCOME replies */

        for (slot = 1u; slot < DEMO_SLOTS; slot++)
        {
            DemoInput peer_cmd;
            MsU32 conn_id = ms_session_host_input_get(host, slot, &peer_cmd);
            MsU32 eid = 0u;
            MsSlotEvent ev = ms_slot_table_sync(&slot_table, slot, conn_id, &eid);
            DemoPlayer *p = &host_world.players[slot];
            if (ev == MS_SLOT_JOINED || ev == MS_SLOT_REPLACED)
            {
                memset(p, 0, sizeof *p);
                p->entity_id = eid;
            }
            else if (ev == MS_SLOT_LEFT)
            {
                memset(p, 0, sizeof *p);
                continue;
            }
            if (conn_id == 0u) continue;
            player_step(p, &peer_cmd, p->processed);
            if (peer_cmd.sequence > p->processed) p->processed = peer_cmd.sequence;
        }
        host_world.tick = t;
        ms_session_host_publish(host, &host_world);
        route_packets(host, &host_addr, client, &client_addr, now, drop_downlink);

        /* ---- Client receive + reconciliation replay ---- */
        {
            MsStats st = ms_session_stats_get(client);
            const DemoFrame *latest = (const DemoFrame *)ms_session_client_frame_latest(client);
            if (latest != NULL && st.slot != 0u && st.tick != last_applied_tick && demo_frame_valid(latest))
            {
                MsU32 first, end, seq;
                last_applied_tick = st.tick;
                ms_interp_clock_reset(&interp);
                predicted_self = latest->players[st.slot];
                if (ms_input_ring_replay_range(&input_ring, predicted_self.processed, &first, &end))
                {
                    for (seq = first; seq < end; seq++)
                    {
                        const DemoInput *past = (const DemoInput *)ms_input_ring_get(&input_ring, seq);
                        player_step(&predicted_self, past, seq - 1u);
                    }
                }
            }
            (void)ms_interp_clock_advance(&interp, DEMO_DT);
        }
    }

    assert(last_applied_tick == 120u);
    assert(fabs((double)(predicted_self.x - host_world.players[1].x)) < 0.001);
    assert(fabs((double)(predicted_self.y - host_world.players[1].y)) < 0.001);
    printf("minimal_multiplayer passed (host_mem=%lu B, client_mem=%lu B, final_x=%.2f)\n",
           (unsigned long)host_bytes, (unsigned long)client_bytes, (double)predicted_self.x);

    ms_session_destroy(client);
    ms_session_destroy(host);
    free(client_mem);
    free(host_mem);
    return 0;
}
