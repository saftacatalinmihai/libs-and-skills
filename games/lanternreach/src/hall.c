/* hall.c - see hall.h. Included by a unit that already has sim.c and the marshal_stream implementation. */
#include "hall.h"
#include <stdlib.h>
#include <stdio.h>
#include <time.h>

static U64 hall_random(Hall *h)
{
    U64 z = (h->random += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull; z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}

static U32 token_slot(const Hall *h, const U8 token[16])
{   /* the slot that holds this token, or the free one where it belongs */
    U32 at, k, x[4];
    memcpy(x, token, 16);
    at = hash_u32(x[0] ^ hash_u32(x[1] ^ hash_u32(x[2] ^ x[3])));
    for (k = 0; k < h->hero_index_size; k++, at++)
    {
        U32 v = h->hero_index[at % h->hero_index_size];
        if (!v || !memcmp(h->heroes[v - 1u].token, token, 16)) break;
    }
    return at % h->hero_index_size;
}

int hall_init(Hall *h, U32 players, U32 heroes, U64 random, const char *save_path)
{
    U32 i;
    memset(h, 0, sizeof *h);
    h->player_limit = minu(players, PLAYER_MAX); h->guest_limit = h->player_limit + h->player_limit / 4u + 2u;
    h->hero_limit = heroes; h->hero_index_size = heroes * 2u + 1u; h->random = random;
    h->world = malloc(sizeof *h->world);
    h->players = malloc(sizeof *h->players * h->player_limit);
    h->guests = calloc(h->guest_limit, sizeof *h->guests);
    h->heroes = calloc(heroes, sizeof *h->heroes);
    h->hero_index = calloc(h->hero_index_size, sizeof *h->hero_index);
    h->player_hero = calloc(h->player_limit, sizeof *h->player_hero);
    if (!h->world || !h->players || !h->guests || !h->heroes || !h->hero_index || !h->player_hero) return 0;
    world_init(h->world, h->players, h->player_limit, (U32)hall_random(h));
    if (save_path)
    {
        S32 n = store_read(save_path, h->heroes, heroes, &h->save);
        h->unread = n < 0;
        if (n > 0) h->hero_count = (U32)n;
        if (n >= 0) { market_restore(h->world, h->save.market); memcpy(h->world->lodges, h->save.lodges, sizeof h->save.lodges); h->world->daily_day = h->save.daily_day; memcpy(h->world->daily_records, h->save.daily_records, sizeof h->save.daily_records); memcpy(h->world->hold_records, h->save.hold_records, sizeof h->save.hold_records); memcpy(h->world->records, h->save.records, sizeof h->save.records); for (i = 0; i < ZONE_COUNT; i++) h->world->flames[i] = (U8)minu(h->save.flames[i], 3); }
        for (i = 0; i < h->hero_count; i++) h->hero_index[token_slot(h, h->heroes[i].token)] = i + 1u;
    }
    ms_session_config_init(&h->config);
    h->config.role = MS_ROLE_HOST; h->config.schema_id = LR_SCHEMA; h->config.frame_size = sizeof(WireFrame); h->config.input_size = sizeof(WireInput);
    h->config.slot_count = 2; h->config.history_count = HALL_HISTORY; h->config.use_zstd = 0; h->config.peer_timeout_seconds = 8;
    h->config.random_seed = 1;
    h->session_size = ms_session_memory_size(&h->config);
    return h->session_size != 0;
}

S32 hall_open(Hall *h, double now)
{
    U32 i;
    Guest *g;
    for (i = 0; i < h->guest_limit; i++) if (!h->guests[i].memory) break;
    if (i == h->guest_limit) return -1;
    g = &h->guests[i];
    memset(g, 0, sizeof *g);
    g->memory = malloc(h->session_size);
    if (!g->memory) return -1;
    h->config.random_seed = hall_random(h) | 1u;
    g->session = ms_session_init(g->memory, h->session_size, &h->config);
    if (!g->session) { free(g->memory); g->memory = NULL; return -1; }
    g->opened = now;
    h->guest_count++;
    return (S32)i;
}

static void hall_keep(Hall *h, U32 player)
{   /* what the world knows about this character goes back to the list */
    if (!h->players[player].entity) return;
    h->heroes[h->player_hero[player]] = h->players[player].hero;
    h->changed = 1;
}
static void hall_leave(Hall *h, Guest *g)
{
    U32 player = g->player - 1u;
    if (!g->player) return;
    world_leave(h->world, player);
    h->heroes[h->player_hero[player]] = h->players[player].hero;      /* after leaving: it knows where a descent began */
    h->changed = 1;
    g->player = 0;
}
void hall_close(Hall *h, U32 guest)
{
    Guest *g = &h->guests[guest];
    if (!g->memory) return;
    hall_leave(h, g);
    free(g->memory); g->memory = NULL; g->session = NULL;
    h->guest_count--;
}

static int name_equal(const char *a, const char *b)
{
    U32 i;
    for (i = 0; a[i] && b[i]; i++) if ((a[i] | 32) != (b[i] | 32)) return 0;
    return a[i] == b[i];
}

static void hall_join(Hall *h, U32 guest, const WireInput *in)
{
    Guest *g = &h->guests[guest];
    JoinText join;
    U32 i, slot, at, player, zero = 0;
    memcpy(&join, in->say, sizeof join);
    join.name[NAME_MAX_LR - 1u] = 0;
    for (i = 0; i < 16u; i++) zero |= join.token[i];
    if (!zero) { g->denied = DENIED_NAME; return; }
    slot = token_slot(h, join.token);
    if (!h->hero_index[slot])
    {   /* never seen: a new character, if the name is free and proper */
        Hero hero;
        hero_init(&hero, join.name, join.class_id, join.look);
        memcpy(hero.token, join.token, 16);
        if (!hero_check(&hero)) { g->denied = DENIED_NAME; return; }
        for (i = 0; i < h->hero_count; i++) if (name_equal(h->heroes[i].name, hero.name)) break;
        if (i < h->hero_count)
        {   /* in one's own world, somebody who was forgotten makes room for a namesake */
            for (player = 0; player < h->player_limit; player++) if (h->players[player].entity && h->player_hero[player] == i) break;
            if (!h->own || player < h->player_limit) { g->denied = DENIED_TAKEN; return; }
        }
        else if (h->hero_count == h->hero_limit) { g->denied = DENIED_FULL; return; }
        else h->hero_count++;
        h->heroes[i] = hero;
        h->hero_index[slot] = i + 1u;
    }
    at = h->hero_index[slot] - 1u;
    /* the same character from another window: this one takes over */
    for (i = 0; i < h->guest_limit; i++) if (h->guests[i].player && h->player_hero[h->guests[i].player - 1u] == at) hall_leave(h, &h->guests[i]);
    for (player = 0; player < h->player_limit; player++) if (!h->players[player].entity) break;
    if (player == h->player_limit) { g->denied = DENIED_FULL; return; }
    if (!world_join(h->world, player, guest + 1u, &h->heroes[at])) { g->denied = DENIED_FULL; return; }
    h->player_hero[player] = at;
    h->players[player].move_seen = h->players[player].move_done = in->move_sequence;
    h->players[player].say_done = in->say_sequence;
    g->player = player + 1u; g->denied = 0;
}

void hall_receive(Hall *h, U32 guest, const U8 *bytes, U32 length, double now)
{
    Guest *g = &h->guests[guest];
    MsAddress from = ms_address_opaque_make(1);
    WireInput in;
    if (!g->memory || !ms_session_packet_receive(g->session, &from, bytes, length, now)) return;
    if (!ms_session_host_input_get(g->session, 1, &in) || !in.move_sequence || in.move_sequence == g->input_seen) return;
    g->input_seen = in.move_sequence;
    if (in.say_kind == SAY_JOIN)
    {
        if (!g->player && in.say_sequence != g->say_seen) { g->say_seen = in.say_sequence; hall_join(h, guest, &in); }
        return;
    }
    if (g->player) world_input(h->world, g->player - 1u, &in);
}

U32 hall_pop(Hall *h, U32 guest, U8 *bytes, U32 capacity)
{
    Guest *g = &h->guests[guest];
    MsAddress to;
    MsU32 length = 0;
    if (!g->memory || !ms_session_packet_pop(g->session, &to, bytes, capacity, &length)) return 0;
    return length;
}

int hall_is_over(Hall *h, U32 guest, double now)
{
    Guest *g = &h->guests[guest];
    if (!g->memory) return 1;
    if (now - g->opened < 5) return 0;
    if (ms_session_stats_get(g->session).count < 2u) return 1;          /* silent for eight seconds, or said goodbye */
    return !g->player && now - g->opened > 120;
}

void hall_tick(Hall *h, double now)
{
    static WireFrame frame;
    U32 i;
    if (h->world->tick % (10u * TICK_HZ) == 0) { time_t t = time(NULL); h->world->minute = (U32)(t / 60); world_today(h->world, (U32)(t / 86400)); h->world->daily_minutes = (U16)((86400 - t % 86400) / 60); }
    world_tick(h->world);
    /* half of the guests hear from us in each tick, so the work is even */
    for (i = h->world->tick % PUBLISH_EVERY; i < h->guest_limit; i += PUBLISH_EVERY)
    {
        Guest *g = &h->guests[i];
        if (!g->memory) continue;
        ms_session_time_advance(g->session, now);
        if (g->player && !h->players[g->player - 1u].entity) g->player = 0;
        if (g->player) world_frame(h->world, g->player - 1u, &frame);
        else { memset(&frame, 0, sizeof frame); frame.tick = h->world->tick; frame.online = (U16)h->world->online; frame.denied = (U16)g->denied; memcpy(frame.records, h->world->records, sizeof frame.records); }
        ms_session_host_publish(g->session, &frame);
    }
}

void hall_collect(Hall *h)
{
    U32 i;
    for (i = 0; i < h->player_limit; i++) hall_keep(h, i);
    memcpy(h->save.records, h->world->records, sizeof h->save.records);
    memcpy(h->save.flames, h->world->flames, sizeof h->save.flames);
    memcpy(h->save.market, h->world->market, sizeof h->save.market); memcpy(h->save.lodges, h->world->lodges, sizeof h->save.lodges); memcpy(h->save.daily_records, h->world->daily_records, sizeof h->save.daily_records); memcpy(h->save.hold_records, h->world->hold_records, sizeof h->save.hold_records); h->save.daily_day = h->world->daily_day;
    h->changed = 0;
}
