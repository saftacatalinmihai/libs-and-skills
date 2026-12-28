/* sim_hold.h - the last lamp: one hall, one lamp, and everything that wants it dark. Part of sim.c.
   A hall is a Place whose dig was built with DIG_HOLD. Waves rise behind four gates and walk to the lamp; they turn
   on whoever hurts them. It has no end but the one the company makes: what counts is how many waves it stood.
   Hero.best_hold is the best of each hero, World.hold_records the best of everybody. */

#define HOLD_REST      9.0f         /* seconds between waves */
#define HOLD_PATIENCE  70.0f        /* a wave that is not beaten by then is joined by the next */
#define HOLD_SHIELD      0.35f      /* less harm to the lamp while a Bulwark stands beside it */
#define HOLD_SHIELD_NEAR 9.0f
#define HOLD_RISE_COST 0.12f        /* of the lamp, for each time somebody gets up again; less for each when there are more of them */

static U32 hold_gates(U32 wave) { return wave < 3u ? 1u : wave < 6u ? 2u : wave < 11u ? 3u : 4u; }
static U32 hold_gate(const Place *p, U32 wave, U32 k) { return (p->seed + wave + k % hold_gates(wave)) % 4u; }
static U32 hold_gate_bits(const Place *p, U32 wave) { U32 k, bits = 0; for (k = 0; k < hold_gates(wave); k++) bits |= 1u << hold_gate(p, wave, k); return bits; }
/* From the fourth wave on every other one is bent by an omen, and so is a leader's from the tenth. Omen + 1, or 0. */
static U32 hold_omen(const Place *p, U32 wave)
{
    static const U8 WAVE[4] = { OMEN_SWIFT, OMEN_THORNS, OMEN_SPLIT, OMEN_FERVOR }, LEADER[2] = { OMEN_ECHO, OMEN_IRON };
    U32 roll = hash2(p->seed, wave);
    return wave >= 10u && wave % 5u == 0 ? LEADER[roll % 2u] + 1u : wave >= 4u && wave % 2u == 0 ? WAVE[roll % 4u] + 1u : 0u;
}

static void hold_begin(World *w, U32 space)
{
    Place *p = &w->places[space];
    const Room *hall = &p->dig.rooms[0];
    Entity *lamp = entity_make(w, KIND_BEACON, 0, space, room_x(hall), room_z(hall));
    U32 i;
    for (p->hold_level = 1, i = 0; i < w->player_limit; i++) { const Entity *m = entity_at(w, w->players[i].entity); if (m && m->space == space) p->hold_level = (U8)maxu(p->hold_level, m->level); }
    if (lamp) { lamp->level = p->hold_level; lamp->size = 2; lamp->health = lamp->health_max = foe_might(p->hold_level) * w->rules.foe_damage * 110; p->end_boss = lamp->id; }
    entity_make(w, KIND_STAIR, 0, space, room_x(hall) + 18, room_z(hall) + 18);
    p->wave = 1; p->hold_time = -HOLD_REST; p->rising = 0; p->foes = 0;
}
static void hold_rise(World *w, U32 space)
{
    Place *p = &w->places[space];
    const DescentInfo *folk = &DESCENTS[(p->seed / 5u + p->wave) % DESCENT_COUNT];
    const Room *gate = &p->dig.rooms[1u + hold_gate(p, p->wave, p->rising)];
    int leader = p->wave % 5u == 0 && p->rising == 1u;
    U32 type = folk->mobs[(p->rising + p->wave) % 4u];
    F32 power = (F32)(p->wave - 1u);
    Entity *m;
    if (leader) type = p->wave % 10u ? folk->boss_first : folk->boss_last;
    m = mob_make(w, type, p->hold_level, space, room_x(gate) + rng_range(&w->rng, -5, 5), room_z(gate) + rng_range(&w->rng, -3, 3));
    p->rising--;
    if (!m) return;
    m->health = m->health_max *= (leader ? 0.55f : 0.8f) * powf(1.075f, power); m->might *= 0.9f * powf(1.045f, power);
    m->mind = MIND_CHASE; m->target = p->end_boss; m->think = 0.3f; threat_add(m, p->end_boss, 2); p->foes++;
}
static void hold_over(World *w, U32 space)
{
    Place *p = &w->places[space];
    const Room *hall = &p->dig.rooms[0];
    U32 i, held = p->wave - 1u;
    if (p->done) return;
    p->done = 1; p->foes = p->rising = 0;
    for (i = 0; i < w->live_count; i++) { Entity *m = &w->entities[w->live[i]]; if (m->id && m->space == space && (m->kind == KIND_MOB || m->kind == KIND_PATCH || m->kind == KIND_WARNING)) entity_free(w, m); }     /* the dark has what it came for */
    if (held)
    {
        Entity *chest = entity_make(w, KIND_CHEST, CHEST_LAST, space, room_x(hall) + 5.5f, room_z(hall));
        if (chest) { chest->power = 1.2f + 0.24f * (F32)held; chest->level = (U8)minu(p->hold_level + held / 4u, 60); chest->owner = 1; }
    }
    for (i = 0; i < w->player_limit; i++)
    {
        Player *q = &w->players[i];
        Entity *m = entity_at(w, q->entity);
        WireRecord r;
        if (!m || m->space != space) continue;
        if (!m->alive) { m->alive = 1; m->state = 0; m->health = m->health_max * 0.6f; }
        if (held) { xp_give(w, q, level_xp(q->hero.level) * minu(held, 25) / 60u); lodge_light(w, q, 1u + held / 4u); quest_advance(w, q, GOAL_HOLD, held, 1); }
        event_push(q, EV_RESULT, p->descent, 2, held, (U32)p->seconds, (S32)q->hero.best_hold);
        q->hero.best_hold = maxu(q->hero.best_hold, held); q->dirty = 1;
        if (!held) continue;
        memset(&r, 0, sizeof r); r.class_id = q->hero.class_id; r.descent = p->descent; r.depth = (U16)held; r.seconds = (U16)minf(p->seconds, 65535);
        text_copy(r.name, sizeof r.name, q->hero.name); record_put(w->hold_records, r);
    }
}
static void hold_tick(World *w, U32 space)
{
    Place *p = &w->places[space];
    Entity *lamp = entity_at(w, p->end_boss);
    if (p->done || !lamp) return;
    if (!lamp->alive) { hold_over(w, space); return; }
    p->hold_time += TICK_DT;
    if (w->tick % 15u == 0)
    {   /* a Bulwark beside it holds the door over the lamp as well */
        Entity *near[16]; U32 n = world_near(w, space, lamp->x, lamp->z, HOLD_SHIELD_NEAR, KIND_BIT(KIND_PLAYER), near, 16), i;
        for (lamp->ward = 0, i = 0; i < n; i++) if (near[i]->alive && near[i]->type == CLASS_BULWARK) lamp->ward = HOLD_SHIELD;
    }
    if (p->rising && (p->hold_wait -= TICK_DT) <= 0) { hold_rise(w, space); p->hold_wait = maxf(0.5f, 1.8f - 0.08f * (F32)p->wave); return; }
    if (p->rising) return;
    if (p->hold_time <= 0) return;      /* between waves */
    if (p->fought && !p->foes)
    {   /* beaten: a breath, and every other time a spark */
        lamp->health = minf(lamp->health_max, lamp->health + lamp->health_max * 0.08f);
        if (p->wave % 2u == 0) spark_everyone(w, space);
    }
    else if (p->fought && p->hold_time < HOLD_PATIENCE) return;
    if (p->fought) { p->wave++; p->omens[0] = (U8)hold_omen(p, p->wave); }
    if (p->fought && !p->foes) { p->fought = 0; p->hold_time = -HOLD_REST; return; }
    p->fought = 1; p->hold_time = 0; p->hold_wait = 0;
    p->rising = minu(18, 3u + p->wave * 2u / 3u + (p->size > 1u ? (U32)(p->size - 1u) : 0u));
}
/* Somebody gets up again at the lamp, and the lamp pays for it. */
static void hold_get_up(World *w, Player *p, Entity *e)
{
    Place *place = &w->places[e->space];
    Entity *lamp = entity_at(w, place->end_boss);
    U32 i, people = 0;
    hero_place(w, p, e->space, room_x(&place->dig.rooms[0]) + 1, room_z(&place->dig.rooms[0]) + 4);
    if (!lamp || place->done) return;
    for (i = 0; i < w->player_limit; i++) { const Entity *m = entity_at(w, w->players[i].entity); if (m && m->space == e->space) people++; }
    lamp->health -= lamp->health_max * HOLD_RISE_COST * 2 / (F32)(1u + maxu(1, people));
    if (lamp->health <= 0) { lamp->health = 0; lamp->alive = 0; }
}
static void hold_order(World *w, Player *p, Entity *e)
{
    Party *party = party_of(w, p);
    if (e->space || !e->alive || !hero_near_person(w, e, NF_DESCENT)) return;
    if (p->hero.level < HOLD_LEVEL) { note(p, NOTE_LEVEL, HOLD_LEVEL); return; }
    if (party && party->leader != e->id) { note(p, NOTE_LEADER_ONLY, 0); return; }
    descend_begin(w, p, e, rng_below(&w->rng, DESCENT_COUNT), DIG_HOLD, 0, 0);
}
