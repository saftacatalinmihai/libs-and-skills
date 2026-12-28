/* Players who send nonsense: random orders with random numbers, moves from nowhere, broken
   packets, names full of bytes. Nothing may crash (sanitizers watch), nobody may become more
   than the rules allow, and an honest player beside them must still be able to play.
   build/fuzz_test [seconds] [seed] */
#define MARSHAL_STREAM_IMPLEMENTATION
#include "../src/sim.c"
#include "../src/hall.c"
#include "link.h"
#include "bot.h"
#include <unistd.h>
#define EXPECT(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); return 1; } } while (0)
#define N 16u
int main(int argc, char **argv)
{
    static World world; static Player players[N]; static WireFrame frame; static Bot honest; static Hall h; static Link links[4];
    U32 seconds = argc > 1 ? (U32)atoi(argv[1]) : 120, state = argc > 2 ? (U32)atoi(argv[2]) : 7, i, k, t, orders = 0;
    world_init(&world, players, N, state);
    for (i = 0; i < N; i++)
    {
        Hero hero; U8 look[4] = { 9, 200, 255, 1 }; char name[16]; snprintf(name, sizeof name, "Fool%c", 'a' + (int)i);
        hero_init(&hero, name, i % CLASS_COUNT, look); hero.level = (U8)(i % 3u ? 1u + rng_below(&state, LEVEL_MAX) : 1u); hero.gold = 5000; for (k = 0; k < 20u; k++) hero.bag[k] = item_make(&world, k % SLOT_COUNT, 5, k % RARE_COUNT);
        world_join(&world, i, i + 1u, &hero);
    }
    bot_init(&honest, 3);
    for (t = 0; t < seconds * TICK_HZ; t++)
    {
        for (i = 1; i < N; i++)
        {
            WireInput in; Entity *e = entity_at(&world, players[i].entity); memset(&in, 0, sizeof in);
            EXPECT(e != NULL);
            in.move_sequence = rng_below(&state, 40) ? t + 1u : rng_u32(&state); in.target = rng_below(&state, 3) ? world.entities[world.live[rng_below(&state, world.live_count)]].id : rng_u32(&state);
            for (k = 0; k < INPUT_MOVES; k++) { in.moves[k].move_yaw = (U16)rng_u32(&state); in.moves[k].buttons = (U8)rng_u32(&state); in.moves[k].face = (U8)rng_u32(&state); }
            for (k = 0; k < 2u; k++)
            {
                U32 r = rng_below(&state, 4); in.actions[k].sequence = rng_below(&state, 60) ? t * 2u + k + 1u : rng_u32(&state); in.actions[k].type = (U16)(rng_below(&state, 50) ? rng_below(&state, ACT_COUNT) : rng_u32(&state));
                in.actions[k].a = (U16)(r ? rng_below(&state, 40) : rng_u32(&state));
                in.actions[k].b = rng_below(&state, 3) ? world.entities[world.live[rng_below(&state, world.live_count)]].id : r == 1u ? players[rng_below(&state, N)].entity : r == 2u ? wire_point(e->x + 3, e->z) : rng_u32(&state); orders++;
            }
            in.say_sequence = t / 7u; in.say_kind = (U8)rng_below(&state, 8); for (k = 0; k < sizeof in.say; k++) in.say[k] = (char)rng_u32(&state);
            world_input(&world, i, &in);
            /* now and then beside a person or a stair, where orders do something */
            if (rng_below(&state, 200) == 0 && !e->space) { const PersonInfo *p = &PEOPLE[rng_below(&state, PERSON_COUNT)]; hero_place(&world, &players[i], 0, PLACES[p->place].x + p->dx + 1, PLACES[p->place].z + p->dz + 1); }
        }
        world_frame(&world, 0, &frame); bot_think(&honest, &frame); world_input(&world, 0, &honest.in);
        world_tick(&world);
        if (t % 90u == 0) { i = 1u + t / 90u % (N - 1u); world_frame(&world, i, &frame); }
    }
    for (i = 0; i < N; i++)
    {
        const Entity *e = entity_at(&world, players[i].entity); Hero copy = players[i].hero;
        EXPECT(hero_check(&copy)); EXPECT(!memcmp(copy.bag, players[i].hero.bag, sizeof copy.bag) && !memcmp(copy.worn, players[i].hero.worn, sizeof copy.worn)); EXPECT(players[i].hero.gold < 9999999u);
        EXPECT(e->x == e->x && e->z == e->z && e->health == e->health && e->health <= e->health_max + 1);
        EXPECT(e->x > -1 && e->x < ISLAND_SIZE + 1 && e->z > -1 && e->z < ISLAND_SIZE + 1);
    }
    printf("%u orders of nonsense in %u seconds; the honest one reached level %u with %u kills\n", orders, seconds, players[0].hero.level, players[0].hero.kills);
    EXPECT(players[0].hero.kills > 0);

    /* and below that: bytes that are no packets at all, and good packets with a byte changed */
    { double now = 1; S32 g[4]; U8 b[MS_DATAGRAM]; U32 n;
      EXPECT(hall_init(&h, 8, 100, 5, ""));
      for (i = 0; i < 4u; i++) { EXPECT(link_init(&links[i], 50 + i)); g[i] = hall_open(&h, now); EXPECT(g[i] >= 0); links[i].me.token[0] = (U8)(i + 1u); for (k = 0; k < NAME_MAX_LR; k++) links[i].me.name[k] = i == 1u ? (char)rng_u32(&state) : 0; if (i != 1u) snprintf(links[i].me.name, NAME_MAX_LR, "Fine%c", 'a' + (int)i); links[i].me.class_id = i == 2u ? 200 : 0; }
      for (t = 0; t < 900u; t++, now += 1.0 / 30)
      {
          for (i = 0; i < 4u; i++)
          {
              MoveInput none = { 0, 0, 0 }; link_update(&links[i], now); link_step(&links[i], none, 0);
              while ((n = link_pop(&links[i], b, sizeof b)) != 0) { if (i == 3u) b[rng_below(&state, n)] ^= (U8)rng_u32(&state); hall_receive(&h, (U32)g[i], b, i == 3u && rng_below(&state, 4) == 0 ? rng_below(&state, n + 1u) : n, now); }
              if (i == 3u) { n = rng_below(&state, sizeof b); for (k = 0; k < n; k++) b[k] = (U8)rng_u32(&state); hall_receive(&h, (U32)g[i], b, n, now); }
              while ((n = hall_pop(&h, (U32)g[i], b, sizeof b)) != 0) { if (i == 3u && rng_below(&state, 3) == 0) b[rng_below(&state, n)] ^= 0x55; link_receive(&links[i], b, n, now); }
          }
          hall_tick(&h, now);
      }
      EXPECT(links[0].self); EXPECT(!links[1].self); EXPECT(links[0].frame && links[0].frame->health > 0);
      printf("fuzz: all fine; the garbled one %s, the nameless one was told %u\n", links[3].self ? "got in" : "did not get in", links[1].frame ? links[1].frame->denied : 0); }
    return 0;
}
