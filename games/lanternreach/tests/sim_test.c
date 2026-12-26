/* Plays the game without a window. build/sim_test [players] [minutes] [seed]
   Prints how fast bots level, what kills them, and what a tick costs. */
#include "../src/sim.c"
#include "bot.h"
#include <time.h>
static World world;
static double now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1e3 + (double)t.tv_nsec * 1e-6; }
int main(int argc, char **argv)
{
    U32 n = argc > 1 ? (U32)atoi(argv[1]) : 8, minutes = argc > 2 ? (U32)atoi(argv[2]) : 20, seed = argc > 3 ? (U32)atoi(argv[3]) : 1, i, t;
    Player *players = malloc(n * sizeof *players);
    Bot *bots = malloc(n * sizeof *bots);
    static WireFrame frame; double start, worst = 0, spent = 0; U32 *reached = calloc(n * 21u, sizeof *reached);
    world_init(&world, players, n, seed);
    printf("%u spawns, %u props\n", world.spawn_count, world.island.prop_count);
    { U32 z, k; for (z = 0; z < ZONE_COUNT; z++) { U32 c[MOB_COUNT] = {0}; printf("%s:", ZONES[z].name); for (i = 0; i < world.spawn_count; i++) if (world.spawns[i].zone == z && world.spawns[i].kind == KIND_MOB) c[world.spawns[i].type]++; for (k = 0; k < MOB_COUNT; k++) if (c[k]) printf(" %s %u", MOBS[k].name, c[k]); printf("\n"); } }
    for (i = 0; i < n; i++)
    {
        Hero h; U8 look[4] = { 1, 2, 3, 4 }; char name[16];
        snprintf(name, sizeof name, "Bot%c%c", 'a' + (int)(i / 26u % 26u), 'a' + (int)(i % 26u));
        hero_init(&h, name, i % CLASS_COUNT, look); if (!hero_check(&h)) return 1;
        world_join(&world, i, i + 1u, &h); bot_init(&bots[i], seed * 100 + i);
    }
    for (t = 0; t < minutes * 60u * TICK_HZ; t++)
    {
        for (i = 0; i < n; i++) { if (t % 2u == i % 2u) { world_frame(&world, i, &frame); players[i].frame = frame; } bot_think(&bots[i], &players[i].frame); world_input(&world, i, &bots[i].in); }
        if (getenv("TRACE") && t % 45u == 0) { U32 b=(U32)atoi(getenv("TRACE")); const WireFrame *f=&players[b].frame; printf("%4u at %.1f %.1f spd %.1f buttons %u target %x cast %u state %x stuck %u hp %u ch %u q %u\n", t/30u, f->motion.x, f->motion.z, f->speed, bots[b].in.moves[7].buttons, bots[b].in.target, f->cast_left, f->self_state, bots[b].stuck, f->health, f->charges, bots[b].queue_count); }
        start = now_ms(); world_tick(&world); start = now_ms() - start; spent += start; if (start > worst) worst = start;
        for (i = 0; i < n; i++) if (!reached[i * 21u + players[i].hero.level]) reached[i * 21u + players[i].hero.level] = t / TICK_HZ + 1u;
    }
    printf("tick %.3f ms mean, %.2f ms worst; %u entities live, %u refused\n", spent / t, worst, world.live_count, world.dropped_entities);
    for (i = 0; i < n && i < 16u; i++)
    {
        const Hero *h = &players[i].hero; U32 k, q = 0;
        for (k = 0; k < QUEST_COUNT; k++) q += (U32)quest_done(&players[i], k);
        printf("%-6s %-11s level %2u xp %5u gold %5u quests %2u kills %4u deaths %2u might %3.0f life %4.0f crit %.2f at %4.0f %4.0f  | minutes to level:", h->name, CLASSES[h->class_id].name, h->level, h->xp, h->gold, q, h->kills, h->deaths, (double)players[i].stat[0], (double)players[i].stat[1], (double)players[i].stat[2], (double)h->x, (double)h->z);
        for (k = 2; k <= h->level; k++) printf(" %.0f", reached[i * 21u + k] / 60.0);
        printf(" | doing:"); for (k = 0; k < QUEST_SLOTS; k++) if (h->quests[k].id) printf(" %s %u/%u", QUESTS[h->quests[k].id - 1u].name, h->quests[k].count, QUESTS[h->quests[k].id - 1u].count);
        printf("\n");
    }
    return 0;
}
