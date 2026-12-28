/* Sends one bot with three hired companions down the stairs, for every class.
   build/descent_test [descent] [depth] [level] [rarity] [alone] [depth_health] [depth_damage] [talent 1 to 3]
   Rarity 9 wears what a hero who got this deep would wear. */
#include "../src/sim.c"
#include "bot.h"
static World world;
static int dig_sees(const World *w, const Entity *a, const Entity *b) { Space s = space_of((World *)w, a->space); return space_sees(&s, a->x, a->z, b->x, b->z); }
int main(int argc, char **argv)
{
    U32 descent = argc > 1 ? (U32)atoi(argv[1]) : 0, depth = argc > 2 ? (U32)atoi(argv[2]) : 1, level = argc > 3 ? (U32)atoi(argv[3]) : DESCENTS[descent].level, rarity = argc > 4 ? (U32)atoi(argv[4]) : RARE_BRIGHT, i, t, c;
    U32 talent = argc > 8 ? (U32)atoi(argv[8]) : 1; int alone = argc > 5 && atoi(argv[5]), usual = rarity == 9u, failed = 0;
    Player *players = malloc(CLASS_COUNT * sizeof *players);
    Bot bots[CLASS_COUNT];
    U32 done_at[CLASS_COUNT] = { 0 }, inside[CLASS_COUNT] = { 0 };
    WireFrame *frame = malloc(sizeof *frame);
    world_init(&world, players, CLASS_COUNT, 5);
    if (argc > 6) world.rules.depth_health = (F32)atof(argv[6]);
    if (argc > 7) world.rules.depth_damage = (F32)atof(argv[7]);
    if (usual) rarity = depth < 4u ? RARE_BRIGHT : depth < 10u ? RARE_RADIANT : RARE_KINDLED;
    for (c = 0; c < CLASS_COUNT; c++)
    {
        Hero h; U8 look[4] = { 0 }; char name[16]; const PersonInfo *who = NULL;
        snprintf(name, sizeof name, "Diver%c", 'a' + (int)c);
        hero_init(&h, name, c, look); h.level = (U8)level;
        for (i = 0; i < DESCENT_COUNT; i++) h.best_depth[i] = 60;
        for (i = 0; i < SLOT_COUNT; i++) h.worn[i] = item_make(&world, i, level + (level == LEVEL_MAX ? depth / 2 : 0), rarity), h.worn[i].plus = (U8)(usual ? minu(10, depth / 2u) : 0);
        for (i = 0; i < TALENT_ROWS; i++) if (level >= TALENT_LEVEL[i]) h.talents[i] = (U8)talent;
        for (i = 0; i < PERSON_COUNT; i++) if ((PEOPLE[i].flags & NF_DESCENT)) { who = &PEOPLE[i]; break; }
        h.x = PLACES[who->place].x + who->dx + 2; h.z = PLACES[who->place].z + who->dz + 2;
        world_join(&world, c, c + 1u, &h); bot_init(&bots[c], c + 11);
        if (!alone) for (i = 0; i < CLASS_COUNT; i++) if (i != c) bot_order(&bots[c], ACT_HIRE, i, 0);
        bot_order(&bots[c], ACT_DESCEND, descent, depth);
    }
    for (t = 0; t < 40u; t++) world_tick(&world);     /* let the people arrive */
    for (t = 0; t < 20u * 60u * TICK_HZ; t++)
    {
        for (c = 0; c < CLASS_COUNT; c++)
        {
            Entity *e = entity_at(&world, players[c].entity);
            if (done_at[c]) continue;
            world_frame(&world, c, frame);
            bots[c].has_goal = 0;
            if (e->space)
            {
                Entity *best = NULL; F32 d = 1e9f;
                inside[c] = 1;
                for (i = 0; i < world.live_count; i++) { Entity *m = &world.entities[world.live[i]]; if (m->id && m->kind == KIND_MOB && m->alive && m->space == e->space && dist2(m->x, m->z, e->x, e->z) < d) { d = dist2(m->x, m->z, e->x, e->z); best = m; } }
                if (best && !(d < 12 * 12 && dig_sees(&world, e, best))) { bots[c].has_goal = dig_step_toward(&world.places[e->space].dig, e->x, e->z, best->x, best->z, &bots[c].goal_x, &bots[c].goal_z); }
                if (world.places[e->space].done) { done_at[c] = t; printf("%-11s cleared in %3.0f s (par %3.0f), %u deaths, %u companions, score %u, omens %u %u %u\n", CLASSES[c].name, (double)world.places[e->space].seconds, (double)world.places[e->space].par, players[c].hero.deaths, world.places[e->space].size - 1u, frame->score, frame->omens[0], frame->omens[1], frame->omens[2]); }
            }
            bot_think(&bots[c], frame); world_input(&world, c, &bots[c].in);
        }
        world_tick(&world);
    }
    for (c = 0; c < CLASS_COUNT; c++) if (!done_at[c]) { Entity *e = entity_at(&world, players[c].entity); Place *p = &world.places[e->space]; failed = 1; printf("%-11s did not finish: inside %u, deaths %u, foes %u leaders %u, at %.1f %.1f toward %.1f %.1f, target %x\n", CLASSES[c].name, inside[c], players[c].hero.deaths, p->foes, p->leaders, (double)e->x, (double)e->z, (double)bots[c].goal_x, (double)bots[c].goal_z, bots[c].in.target); }
    return failed;
}
