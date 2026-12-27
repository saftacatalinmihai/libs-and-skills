/* The last lamp: every class with three hired companions, and once all alone, for as long as they last.
   build/hold_test [level] [rarity] [alone] [seed]   Prints how far each came; fails when the rules break. */
#include "../src/sim.c"
#include "bot.h"
static World world;
#define EXPECT(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); failed = 1; } } while (0)
int main(int argc, char **argv)
{
    U32 level = argc > 1 ? (U32)atoi(argv[1]) : 8, rarity = argc > 2 ? (U32)atoi(argv[2]) : RARE_BRIGHT, i, t, c, left = CLASS_COUNT; int alone = argc > 3 && atoi(argv[3]), failed = 0;
    Player *players = malloc(CLASS_COUNT * sizeof *players);
    Bot bots[CLASS_COUNT];
    U32 over[CLASS_COUNT] = { 0 }, wave[CLASS_COUNT] = { 0 };
    WireFrame *frame = malloc(sizeof *frame);
    world_init(&world, players, CLASS_COUNT, argc > 4 ? (U32)atoi(argv[4]) : 5);
    for (c = 0; c < CLASS_COUNT; c++)
    {
        Hero h; U8 look[4] = { 0 }; char name[16]; const PersonInfo *who = NULL;
        snprintf(name, sizeof name, "Keeper%c", 'a' + (int)c);
        hero_init(&h, name, c, look); h.level = (U8)level;
        for (i = 0; i < SLOT_COUNT; i++) h.worn[i] = item_make(&world, i, level, rarity);
        for (i = 0; i < TALENT_ROWS; i++) if (level >= TALENT_LEVEL[i]) h.talents[i] = 1;
        for (i = 0; i < PERSON_COUNT; i++) if ((PEOPLE[i].flags & NF_DESCENT)) { who = &PEOPLE[i]; break; }
        h.x = PLACES[who->place].x + who->dx + 2; h.z = PLACES[who->place].z + who->dz + 2;
        world_join(&world, c, c + 1u, &h); bot_init(&bots[c], c + 11);
        if (!alone) for (i = 0; i < CLASS_COUNT; i++) if (i != c) bot_order(&bots[c], ACT_HIRE, i, 0);
        bot_order(&bots[c], ACT_HOLD, 0, 0);
    }
    for (t = 0; t < 40u; t++) world_tick(&world);
    for (t = 0; t < 40u * 60u * TICK_HZ && left; t++)
    {
        for (c = 0; c < CLASS_COUNT; c++)
        {
            Entity *e = entity_at(&world, players[c].entity), *lamp, *best = NULL; Place *p; F32 d = 1e9f; Space s;
            if (over[c]) continue;
            world_frame(&world, c, frame); bots[c].has_goal = 0;
            if (e->space)
            {
                p = &world.places[e->space]; lamp = entity_at(&world, p->end_boss); s = space_of(&world, e->space);
                EXPECT(p->hold && lamp && lamp->kind == KIND_BEACON && frame->depth == DIG_HOLD && frame->leaders_left == p->wave);
                EXPECT(p->wave == wave[c] || p->wave == wave[c] + 1u); wave[c] = p->wave;
                /* whoever is nearest to the lamp first */
                for (i = 0; i < world.live_count; i++) { Entity *m = &world.entities[world.live[i]]; F32 far; if (!m->id || m->kind != KIND_MOB || !m->alive || m->space != e->space) continue; far = dist2(m->x, m->z, lamp->x, lamp->z); if (far < d && far < 34 * 34) { d = far; best = m; } }
                if (best) { bots[c].target = best->id; if (!space_sees(&s, e->x, e->z, best->x, best->z) || dist2(e->x, e->z, best->x, best->z) > 12 * 12) bots[c].has_goal = dig_step_toward(&p->dig, e->x, e->z, best->x, best->z, &bots[c].goal_x, &bots[c].goal_z); }
                else if (dist2(e->x, e->z, lamp->x, lamp->z) > 8 * 8) { bots[c].has_goal = 1; bots[c].goal_x = lamp->x + 3; bots[c].goal_z = lamp->z + 3; }
                if (p->done)
                {
                    U32 mobs = 0, chests = 0;
                    for (i = 0; i < world.live_count; i++) { Entity *m = &world.entities[world.live[i]]; if (m->id && m->space == e->space) { mobs += m->kind == KIND_MOB; chests += m->kind == KIND_CHEST; } }
                    over[c] = 1; left--; EXPECT(!mobs && !lamp->alive && e->alive && chests == (p->wave > 1u) && players[c].hero.best_hold == p->wave - 1u);
                    printf("%-11s stood %2u waves in %4.0f s, %u deaths\n", CLASSES[c].name, p->wave - 1u, (double)p->seconds, players[c].hero.deaths);
                }
            }
            else EXPECT(t < 300u);
            bot_think(&bots[c], frame); world_input(&world, c, &bots[c].in);
        }
        world_tick(&world);
    }
    for (c = 0; c < CLASS_COUNT; c++) if (!over[c]) { printf("%-11s still stands at wave %u\n", CLASSES[c].name, wave[c]); }
    /* the table: best first, each name once; and out by the stair */
    for (i = 1; i < RECORDS_MAX; i++) EXPECT(world.hold_records[i - 1u].depth >= world.hold_records[i].depth);
    EXPECT(left == CLASS_COUNT || world.hold_records[0].name[0]);
    for (c = 0; c < CLASS_COUNT; c++) { Entity *e = entity_at(&world, players[c].entity); descend_leave(&world, &players[c], e); EXPECT(!e->space); }
    for (t = 0; t < 60u; t++) world_tick(&world);
    for (i = 1; i < SPACE_MAX; i++) EXPECT(!world.places[i].used);
    return failed;
}
