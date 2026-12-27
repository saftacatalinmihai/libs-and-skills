/* sim_watch.h - the long watch: two sides of four, three lamps, first to WATCH_GOAL. Part of sim.c.
   Whoever asks to stand waits a moment for other people; empty places are taken by hired fighters,
   so there is always a match. Everybody is equally strong in there apart from what they do and
   the finer points of their gear. Lamp i stands in room WATCH_ROOM + i of a dig of depth 0. */
#define WATCH_LAMP_TIME 5.0f            /* seconds for one person to turn a lamp halfway */
#define WATCH_LENGTH    600.0f
#define WATCH_RESPAWN   6.0f

static U32 watch_side_count(World *w, U32 space, U32 side)
{
    U32 i, n = 0;
    for (i = 0; i < w->live_count; i++) { const Entity *e = &w->entities[w->live[i]]; n += e->id && e->kind == KIND_PLAYER && e->space == space && e->side == side; }
    return n;
}
static void watch_stand(Entity *e, const Place *place, U32 nth, F32 *x, F32 *z)
{
    const Room *r = &place->dig.rooms[e->side - 1u];
    *x = room_x(r) + ((F32)(nth % 4u) - 1.5f) * 2.4f; *z = room_z(r); e->face = e->side == 1u ? 0 : PI_F;
}
/* The same body for all: gear only colours it. */
static void watch_stats(Entity *e)
{
    const ClassInfo *c = &CLASSES[e->type];
    F32 part = e->health / maxf(1, e->health_max);
    e->health_max = floorf((c->health + c->health_level * 19.0f) * 1.4f); e->health = e->health_max * part; e->might = 60;
    e->crit = minf(e->crit, 0.3f); e->haste = minf(e->haste, 0.25f); e->ward = clampf(e->ward, c->ward, c->ward + 0.15f); e->leech = minf(e->leech, 0.08f);
}
static void fighter_make(World *w, U32 space, U32 side, U32 nth)
{
    Place *place = &w->places[space];
    U32 slot, i, have[CLASS_COUNT] = { 0 }, class_id = 0;
    Entity *e;
    for (i = 0; i < w->live_count; i++) { const Entity *o = &w->entities[w->live[i]]; if (o->id && o->kind == KIND_PLAYER && o->space == space && o->side == side) have[o->type % CLASS_COUNT]++; }
    for (i = 0; i < CLASS_COUNT; i++) { U32 k = (i + nth + place->seed) % CLASS_COUNT; if (have[k] < have[class_id]) class_id = k; }
    for (slot = 0; slot < COMPANION_MAX; slot++) if (!w->companions[slot].entity) break;
    if (slot == COMPANION_MAX) return;
    e = entity_make(w, KIND_PLAYER, class_id, space, 0, 0);
    if (!e) return;
    memset(&w->companions[slot], 0, sizeof w->companions[slot]);
    w->companions[slot].entity = e->id; w->companions[slot].class_id = (U8)class_id; w->companions[slot].goal = 3;
    e->minion = slot + 1u; e->side = (U8)side; e->level = place->watch.level; e->crit = 0.08f;
    watch_stand(e, place, nth, &e->x, &e->z); e->health = e->health_max; watch_stats(e); e->health = e->health_max; e->might *= 0.8f;
}

static void watch_order(World *w, Player *p, Entity *e, U32 want)
{
    Party *t = party_of(w, p);
    U32 i;
    if (e->space) return;
    if (want && p->hero.level < WATCH_LEVEL) { note(p, NOTE_LEVEL, WATCH_LEVEL); return; }
    if (t && t->leader == e->id)
        for (i = 0; i < PARTY_MAX; i++) { Entity *m = entity_at(w, t->members[i]); Player *q = m ? player_of(w, m) : NULL; if (q && !m->space && q->hero.level >= WATCH_LEVEL) { q->watch_wait = want ? 0.01f : 0; note(q, NOTE_WATCH, want ? 1 : 0); } }
    else { p->watch_wait = want ? 0.01f : 0; note(p, NOTE_WATCH, want ? 1 : 0); }
}
static void watch_enter(World *w, Player *p, Entity *e, U32 space, U32 side)
{
    F32 x, z;
    p->watch_wait = 0; p->return_x = e->x; p->return_z = e->z; p->fight_kills = p->fight_deaths = 0;
    e->side = (U8)side; e->state &= (U8)~ES_RIDE; e->action = ACTION_IDLE;
    watch_stand(e, &w->places[space], watch_side_count(w, space, side), &x, &z);
    hero_place(w, p, space, x, z);
    hero_stats(w, p); e->health = e->health_max; p->resource = p->hero.class_id == CLASS_BULWARK ? 0 : 100; p->charges = 0;
    { U32 i; for (i = 0; i < ABILITY_SLOTS; i++) p->cooldown[i] = 0; }
}
static int watch_ready(World *w, Player *p) { Entity *e = entity_at(w, p->entity); return p->watch_wait > 0 && e && !e->space && e->alive; }
static void watch_begin(World *w)
{
    U32 space, i, k, side, got[3] = { 0 }, levels = 0, heads = 0;
    Place *place;
    for (space = 1; space < SPACE_MAX; space++) if (!w->places[space].used) break;
    if (space == SPACE_MAX) return;
    place = &w->places[space];
    memset(place, 0, sizeof *place);
    place->used = 1; place->seed = rng_u32(&w->rng); place->descent = (U8)rng_below(&w->rng, DESCENT_COUNT);
    dig_build(&place->dig, place->seed, place->descent, 0);
    place->watch.on = 1; place->watch.begin = WATCH_COUNTDOWN;
    for (i = 0; i < w->player_limit; i++)
    {   /* friends stand together: the leader's company first */
        Player *p = &w->players[i];
        Entity *e = entity_at(w, p->entity);
        Party *t = party_of(w, p);
        if (!watch_ready(w, p) || (t && t->leader != e->id)) continue;
        side = got[1] <= got[2] ? 1u : 2u; if (got[side] >= WATCH_SIDE) continue;
        watch_enter(w, p, e, space, side); got[side]++; levels += e->level; heads++;
        if (t) for (k = 0; k < PARTY_MAX; k++)
        {
            Entity *m = entity_at(w, t->members[k]);
            Player *q = m ? player_of(w, m) : NULL;
            if (!q || q == p || !watch_ready(w, q) || got[side] >= WATCH_SIDE) continue;
            watch_enter(w, q, m, space, side); got[side]++; levels += m->level; heads++;
        }
    }
    for (i = 0; i < w->player_limit; i++)
    {   /* then those whose leader is elsewhere */
        Player *p = &w->players[i];
        if (!watch_ready(w, p)) continue;
        side = got[1] <= got[2] ? 1u : 2u; if (got[side] >= WATCH_SIDE) break;
        { Entity *e = entity_at(w, p->entity); watch_enter(w, p, e, space, side); got[side]++; levels += e->level; heads++; }
    }
    if (!heads) { place->used = 0; return; }
    place->watch.level = (U8)maxu(8, levels / heads);
}

static void watch_finish(World *w, U32 space)
{
    Place *place = &w->places[space];
    Watch *m = &place->watch;
    U32 i;
    m->winner = m->score[0] == m->score[1] ? 3 : m->score[0] > m->score[1] ? 1 : 2; m->end = 12; place->done = 1;
    for (i = 0; i < w->player_limit; i++)
    {
        Player *p = &w->players[i];
        Entity *e = entity_at(w, p->entity);
        int won;
        if (!e || e->space != space) continue;
        won = e->side == m->winner; p->hero.watches++;
        if (won) { p->hero.watches_won++; p->hero.watch_streak++; } else p->hero.watch_streak = 0;
        p->dirty = 1;
        note(p, NOTE_WATCH, m->winner == 3 ? 4 : won ? 2 : 3);
        xp_give(w, p, level_xp(p->hero.level) * (won ? 18u : 9u) / 100u);
        gold_give(w, p, (won ? 20u + 4u * p->hero.level : 8u + 2u * p->hero.level) + 5u * minu(p->hero.watch_streak, 6));
        item_give(w, p, goods_make(ITEM_GLIM, won ? 4 : 2));
        if (won && p->hero.watch_streak % 3u == 0) item_give(w, p, item_make(w, rng_below(&w->rng, SLOT_COUNT), p->hero.level + 2u, p->hero.watch_streak >= 6u ? RARE_KINDLED : RARE_RADIANT));
        if (won) { lampling_try(w, p, LAMPLING_MOSS); deed_give(w, p, DEED_WATCH); if (p->hero.watches_won >= 10u) deed_give(w, p, DEED_WATCH10); }
        lodge_light(w, p, won ? 4 : 2);
    }
}

static void watch_fell(World *w, Entity *e, Entity *killer)
{
    Watch *m = &w->places[e->space].watch;
    Player *p = player_of(w, e), *k = killer ? player_of(w, killer) : NULL;
    if (p) p->fight_deaths++; else e->time = WATCH_RESPAWN;
    if (!killer || killer->side == e->side || !killer->side || m->winner) return;
    m->score[killer->side - 1u] += 3; if (k) k->fight_kills++;
}

static void watch_tick(World *w, U32 space)
{
    Place *place = &w->places[space];
    Watch *m = &place->watch;
    U32 i, k, side, held[2] = { 0, 0 };
    if (m->winner)
    {
        if ((m->end -= TICK_DT) > 0) return;
        for (i = 0; i < w->player_limit; i++) { Entity *e = entity_at(w, w->players[i].entity); if (e && e->space == space) descend_leave(w, &w->players[i], e); }
        return;
    }
    if (w->tick % TICK_HZ == space % TICK_HZ) for (side = 1; side <= 2u; side++) if ((k = watch_side_count(w, space, side)) < WATCH_SIDE) fighter_make(w, space, side, k);
    for (i = 0; i < w->player_limit; i++)
    {   /* the fallen get up in their camp */
        Player *p = &w->players[i];
        Entity *e = entity_at(w, p->entity);
        F32 x, z;
        if (!e || e->space != space || e->alive || p->dead_time < WATCH_RESPAWN) continue;
        e->alive = 1; e->state = 0; e->health = e->health_max; e->combat = 0; p->resource = p->hero.class_id == CLASS_BULWARK ? 0 : 100;
        watch_stand(e, place, i, &x, &z); hero_place(w, p, space, x, z);
    }
    if (m->begin > 0) { m->begin -= TICK_DT; if (m->begin <= 0) for (i = 0; i < w->player_limit; i++) { Entity *e = entity_at(w, w->players[i].entity); if (e && e->space == space) note(&w->players[i], NOTE_WATCH, 5); } return; }
    for (i = 0; i < WATCH_LAMPS; i++)
    {
        const Room *r = &place->dig.rooms[WATCH_ROOM + i];
        Entity *near[16];
        U32 n = world_near(w, space, room_x(r), room_z(r), WATCH_REACH, KIND_BIT(KIND_PLAYER), near, 16), here[2] = { 0, 0 };
        F32 before = m->hold[i], way;
        for (k = 0; k < n; k++) if (near[k]->alive && near[k]->side) here[near[k]->side - 1u]++;
        m->fought[i] = here[0] && here[1];
        if (!m->fought[i] && (here[0] || here[1]))
        {
            side = here[1] != 0; way = side ? -1.0f : 1.0f;
            m->hold[i] = clampf(m->hold[i] + way * TICK_DT / WATCH_LAMP_TIME * (1 + 0.3f * (F32)(here[side] - 1u)), -1, 1);
            if (m->owner[i] && m->owner[i] != side + 1u && m->hold[i] * way >= 0) m->owner[i] = 0;
            if (m->hold[i] * way >= 1 && before * way < 1 && m->owner[i] != side + 1u)
            {
                m->owner[i] = (U8)(side + 1u); m->score[side] += 5;
                for (k = 0; k < w->player_limit; k++) { Entity *e = entity_at(w, w->players[k].entity); if (e && e->space == space) note(&w->players[k], NOTE_WATCH_LAMP, (S32)(i | (e->side == side + 1u ? 256u : 0u))); }
            }
        }
        if (m->owner[i]) held[m->owner[i] - 1u]++;
    }
    for (i = 0; i < 2u; i++) m->score[i] += TICK_DT * (F32)(held[i] + (held[i] == WATCH_LAMPS ? 2u : 0u));
    if (m->score[0] >= WATCH_GOAL || m->score[1] >= WATCH_GOAL || place->seconds > WATCH_LENGTH) { m->score[0] = minf(m->score[0], WATCH_GOAL); m->score[1] = minf(m->score[1], WATCH_GOAL); watch_finish(w, space); }
}

/* Who waits, and for how long: a world with one person in it starts almost at once. */
static void watches_tick(World *w)
{
    U32 i, waiting = 0, s;
    F32 longest = 0;
    for (s = 1; s < SPACE_MAX; s++) if (w->places[s].used && w->places[s].watch.on) watch_tick(w, s);
    for (i = 0; i < w->player_limit; i++) if (w->players[i].entity && w->players[i].watch_wait > 0) { w->players[i].watch_wait += TICK_DT; if (watch_ready(w, &w->players[i])) { waiting++; longest = maxf(longest, w->players[i].watch_wait); } }
    w->watch_waiting = waiting;
    if (waiting && (waiting >= 2u * WATCH_SIDE || longest > w->rules.watch_wait)) watch_begin(w);
}

/* A hired fighter: goes where a lamp needs somebody, fights whom it meets, mends whom it can. */
static void fighter_tick(World *w, Entity *e)
{
    Companion *c = &w->companions[e->minion - 1u];
    Place *place = &w->places[e->space];
    Watch *m = &place->watch;
    Entity *near[24], *foe = NULL, *hurt = NULL;
    F32 speed = RUN_SPEED * entity_speed_factor(e), best = 1e9f, gx, gz;
    U32 i, n;
    int fresh;
    Space s = space_of(w, e->space);
    if (!place->used || !m->on) { entity_free(w, e); return; }
    for (i = 0; i < ABILITY_SLOTS; i++) c->cooldown[i] = maxf(0, c->cooldown[i] - TICK_DT);
    c->wait_all -= TICK_DT; c->goal_wait -= TICK_DT; e->think -= TICK_DT; fresh = e->think <= 0;
    e->state = (U8)(e->alive ? e->combat > 0 ? ES_FIGHT : 0 : ES_DEAD);
    if (!e->alive)
    {
        if ((e->time -= TICK_DT) > 0) return;
        e->alive = 1; e->state = 0; e->health = e->health_max; e->combat = 0; watch_stand(e, place, e->minion, &e->x, &e->z); c->goal = 3; e->think = 0;
        return;
    }
    if (e->combat <= 0) e->health = minf(e->health_max, e->health + e->health_max * 0.06f * TICK_DT);
    if (m->begin > 0 || m->winner || aura_on(e, AURA_STUN)) { e->vx = e->vz = 0; return; }
    n = world_near(w, e->space, e->x, e->z, 28, KIND_BIT(KIND_PLAYER), near, 24);
    for (i = 0; i < n; i++)
    {
        Entity *o = near[i];
        F32 d = distance(e->x, e->z, o->x, o->z), rank;
        if (!o->alive) continue;
        if (o->side == e->side) { if (c->class_id == CLASS_CHIMEWRIGHT && o->health < o->health_max * 0.75f && (!hurt || o->health / o->health_max < hurt->health / hurt->health_max)) hurt = o; continue; }
        if (d > (o->id == e->target ? 22.0f : 15.0f) || !space_sees(&s, e->x, e->z, o->x, o->z)) continue;
        rank = d + 12 * o->health / o->health_max - (o->id == e->target ? 5.0f : 0);
        if (rank < best) { best = rank; foe = o; }
    }
    e->target = foe ? foe->id : 0;
    if (c->goal_wait <= 0 || c->goal >= WATCH_LAMPS)
    {   /* choose a lamp: not ours, near, and not already crowded with friends */
        F32 top = -1e9f;
        U32 pick = 0, k;
        for (i = 0; i < WATCH_LAMPS; i++)
        {
            const Room *r = &place->dig.rooms[WATCH_ROOM + i];
            F32 worth = -distance(e->x, e->z, room_x(r), room_z(r)) / 70.0f + rng01(&w->rng) * 0.5f + (c->goal == i ? 0.3f : 0);
            worth += m->owner[i] != e->side ? 1.0f : m->fought[i] ? 0.9f : 0.15f;
            for (k = 0; k < w->live_count; k++) { const Entity *o = &w->entities[w->live[k]]; if (o != e && o->id && o->minion && o->space == e->space && o->side == e->side && o->alive && w->companions[o->minion - 1u].goal == i) worth -= 0.45f; }
            if (worth > top) { top = worth; pick = i; }
        }
        c->goal = (U8)pick; c->goal_wait = rng_range(&w->rng, 3, 6);
    }
    if (hurt) companion_mend(w, e, c, hurt);
    if (foe) companion_strike(w, e, c, foe, speed, 20);
    else
    {
        const Room *r = &place->dig.rooms[WATCH_ROOM + c->goal];
        F32 a = (F32)e->minion * 1.9f + (F32)(w->tick / 200u);
        gx = room_x(r) + turn_sin(a) * 3.0f; gz = room_z(r) + turn_cos(a) * 3.0f;
        if (dist2(e->x, e->z, gx, gz) > 1.2f * 1.2f) walk_toward(w, e, gx, gz, speed, 0.8f); else e->vx = e->vz = 0;
    }
    e->y = 0; if (fresh) e->think = 0.4f;
}

static void watch_frame(World *w, const Player *p, const Entity *e, WireFrame *f)
{
    const Place *place = &w->places[e->space];
    const Watch *m = &place->watch;
    WireWatch *t = &f->watch;
    U32 i;
    t->won = (U16)minu(p->hero.watches_won, 65535); t->stood = (U16)minu(p->hero.watches, 65535); t->streak = (U16)minu(p->hero.watch_streak, 65535);
    t->waiting = (U8)(p->watch_wait > 0 ? minu(maxu(1, w->watch_waiting), 255) : 0); t->wait_seconds = (U8)minf(p->watch_wait, 255);
    if (!e->space || !m->on) return;
    t->side = e->side; t->winner = m->winner; t->begin = (U8)ceilf(maxf(0, m->begin)); t->kills = (U8)minu(p->fight_kills, 255); t->deaths = (U8)minu(p->fight_deaths, 255);
    for (i = 0; i < 2u; i++) t->score[i] = (U16)m->score[i];
    for (i = 0; i < WATCH_LAMPS; i++) { t->hold[i] = (S8)(m->hold[i] * 100); t->owner[i] = m->owner[i]; t->fought[i] = m->fought[i]; }
    t->rise = (U8)(e->alive ? 0 : ceilf(maxf(0, WATCH_RESPAWN - p->dead_time)));
}
