/* sim_fish.h - a quiet thing to do at the water. Part of sim.c.
   Cast, wait, and pull while it bites. Every shore has a common fish and one that comes only
   at its own hour; the heaviest of each kind is remembered. */
#define FISH_BITE    1.5f           /* seconds in which pulling helps */

static void fish_stop(Player *p, Entity *e)
{
    p->fish_state = FISH_NONE;
    if (e->action == ACTION_FISH) entity_act(e, ACTION_IDLE);
}
static void fish_wait(World *w, Player *p)
{
    /* they bite sooner in the rain, which never reaches the salt */
    F32 slow = w->rain > 0.5f && island_zone(p->fish_x, p->fish_z) != ZONE_SALT ? 0.5f : 1.0f;
    p->fish_state = FISH_WAITING; p->fish_time = (2.5f + 6.5f * rng01(&w->rng)) * slow;
}

static int fish_comes(const World *w, U32 when)
{
    switch (when)
    {
    case FISH_AT_NIGHT: return w->day < 0.22f || w->day > 0.80f;
    case FISH_AT_DUSK:  return w->day > 0.66f && w->day < 0.84f;
    case FISH_AT_DAWN:  return w->day > 0.18f && w->day < 0.36f;
    case FISH_IN_FOG:   return w->tide == TIDE_WARNING || w->tide == TIDE_HIGH;
    default: return 1;
    }
}
static void fish_land(World *w, Player *p, Entity *e)
{
    U32 zone = island_zone(e->x, e->z), kind, i, all = 1, weight;
    F32 roll = rng01(&w->rng), luck = rng01(&w->rng);
    if (letter_find(w, p, 0.06f, NULL)) { note(p, NOTE_FISH, 0); return; }      /* in a bottle */
    if (roll < 0.05f) { item_give(w, p, goods_make(ITEM_GLIM, 1u + rng_below(&w->rng, 3))); note(p, NOTE_FISH, 0); return; }
    if (roll < 0.09f) { item_give(w, p, goods_make(ITEM_TRINKET, 1)); note(p, NOTE_FISH, 0); return; }
    kind = zone * 2u;
    if (fish_comes(w, FISH[kind + 1u].when) && roll > 0.62f) kind++;
    weight = (U32)((F32)FISH[kind].weight * (0.5f + luck * luck * luck * 1.8f));
    item_give(w, p, goods_make(ITEM_FISH + kind, 1));
    if (weight > p->hero.fish_best[kind]) p->hero.fish_best[kind] = (U16)minu(weight, 65535);
    note(p, NOTE_FISH, (S32)(kind + 1u) | (S32)weight << 8);
    deed_give(w, p, DEED_FISH); lampling_try(w, p, LAMPLING_EEL);
    if (weight >= 2000u) deed_give(w, p, DEED_FISH_BIG);
    for (i = 0; i < FISH_COUNT; i++) all &= p->hero.fish_best[i] != 0;
    if (all) deed_give(w, p, DEED_FISH_ALL);
    quest_advance(w, p, GOAL_GATHER, ITEM_FISH, 1);
    xp_give(w, p, 6u + p->hero.level * 3u);
}
static void fish_order(World *w, Player *p, Entity *e)
{
    F32 x, z;
    if (p->fish_state == FISH_BITING) { fish_stop(p, e); entity_act(e, ACTION_RAISE); fish_land(w, p, e); p->dirty = 1; return; }
    if (p->fish_state) { fish_stop(p, e); return; }
    if (e->combat > 0) { note(p, NOTE_IN_FIGHT, 0); return; }
    if (e->space || !e->alive || p->motion.swimming || (e->state & ES_RIDE) || p->cast_time > 0) return;
    if (!fish_spot(&w->island, e->x, e->z, e->face, &x, &z)) return;
    entity_act(e, ACTION_FISH); p->fish_x = e->x; p->fish_z = e->z; fish_wait(w, p);
}
static void fish_tick(World *w, Player *p, Entity *e)
{
    if (!p->fish_state) return;
    if (e->action != ACTION_FISH || !e->alive || e->space || e->combat > 0 || dist2(e->x, e->z, p->fish_x, p->fish_z) > 0.5f * 0.5f) { fish_stop(p, e); return; }
    if ((p->fish_time -= TICK_DT) > 0) return;
    if (p->fish_state == FISH_WAITING) { p->fish_state = FISH_BITING; p->fish_time = FISH_BITE; }
    else fish_wait(w, p);
}
