/* sim_descent.h - running dungeons, one copy for each party. Part of sim.c. */

static Party *party_of(World *w, const Player *p) { return p->party ? &w->parties[p->party - 1u] : NULL; }

static void hold_begin(World *w, U32 space);        /* sim_hold.h */
static void hold_tick(World *w, U32 space);
static void descent_fill(World *w, U32 space)
{
    Place *p = &w->places[space];
    const DescentInfo *info = &DESCENTS[p->descent];
    U32 i, k, level = info->level, leaders = 0, sides = 0;
    if (p->daily)
    {   /* as strong as the strongest who came */
        for (level = 1, i = 0; i < w->player_limit; i++) { const Entity *m = entity_at(w, w->players[i].entity); if (m && m->space == space) level = maxu(level, m->level); }
    }
    else if (p->depth > 1u) level = maxu(level, 8u + p->depth);     /* deep stairs are never a stroll */
    if (!p->daily) level = minu(level + (p->depth - 1u) / 2u, 40);
    p->foes = 0; p->leaders = 0;
    for (i = 0; i < p->dig.room_count; i++)
    {
        const Room *r = &p->dig.rooms[i];
        F32 x = room_x(r), z = room_z(r);
        Entity *e;
        if (r->kind == ROOM_ENTRY) continue;
        if (r->kind == ROOM_CHEST)
        {
            /* one side room may hold something other than a chest */
            U32 roll = hash2(p->seed, 90u + i) % 8u; int odd = sides++ || roll < 3u;
            if (odd) { e = entity_make(w, KIND_CHEST, CHEST_LAMP + hash2(p->seed, 95u + i) % 3u, space, x, z); if (e) e->level = (U8)level; sides = 0; continue; }
            e = entity_make(w, KIND_CHEST, CHEST_SIDE, space, x, z);
            if (e) { e->power = 1.5f + 0.1f * (F32)p->depth + (place_has_omen(w, space, OMEN_TITHE) ? 1.5f : 0); e->level = (U8)level; }
            continue;
        }
        if (r->kind == ROOM_LEADER || r->kind == ROOM_END)
        {
            e = mob_make(w, r->kind == ROOM_END ? info->boss_last : info->boss_first, level, space, x, z);
            if (e) { leaders++; if (r->kind == ROOM_END) p->end_boss = e->id; e->face = 0; }
            continue;
        }
        k = 3u + minu(p->size, 3) / 2u + (p->depth > 6u);
        while (k--)
        {
            F32 a = TAU_F * (F32)k / 5.0f + (F32)i, rr = 2.2f + 1.0f * (F32)(k & 1u);
            e = mob_make(w, info->mobs[(k + i) % 4u], level, space, x + turn_sin(a) * rr, z + turn_cos(a) * rr);
            if (!e) continue;
            p->foes++;
            if (k == 0 && (i & 1u)) { e->flags |= 1; e->health = e->health_max *= 2.0f; e->might *= 1.2f; e->size *= 1.25f; }
        }
    }
    p->leaders = leaders; p->foes_first = p->foes;
}

/* The curios. A cold lamp gives everybody a spark and wakes what slept around it, a well turns gold into gear,
   and a quiet bell makes everybody whole. Each does so once. */
static int curio_use(World *w, Player *p, Entity *e, Entity *o)
{
    Entity *near[24];
    U32 n = world_near(w, o->space, o->x, o->z, 60, KIND_BIT(KIND_PLAYER), near, 24), i, k;
    if (o->type == CHEST_WELL)
    {
        U32 price = WELL_PRICE * o->level;
        if (p->hero.gold < price) { note(p, NOTE_NO_GOLD, 0); return 0; }
        p->hero.gold -= price; p->dirty = 1;
        for (i = 0; i < n; i++) if (near[i]->player) loot_drop(w, player_of(w, near[i]), o->x, o->z + 1.8f, item_make(w, slot_wanted(w, player_of(w, near[i])), minu(o->level + 1u, 60), maxu(RARE_BRIGHT, rarity_roll(w, 3.0f + 0.1f * (F32)w->places[o->space].depth))), 0);
    }
    else if (o->type == CHEST_LAMP)
    {
        const DescentInfo *info = &DESCENTS[w->places[o->space].descent];
        e->health = maxf(1, e->health - e->health_max * 0.25f);
        for (i = 0; i < n; i++) if (near[i]->player) spark_give(w, player_of(w, near[i]), o->space);
        for (i = 0; i < 3u; i++)
        {
            F32 a = TAU_F * (F32)i / 3.0f; Entity *m = mob_make(w, info->mobs[i], o->level, o->space, o->x + turn_sin(a) * 3.2f, o->z + turn_cos(a) * 3.2f);
            if (m) { m->flags = 2; m->mind = MIND_CHASE; threat_add(m, e->id, 5); }
        }
    }
    else for (i = 0; i < n; i++) if (near[i]->alive)
    {
        Player *q = player_of(w, near[i]);
        mend(w, NULL, near[i], near[i]->health_max, 255, 0);
        if (q) { q->tonic_wait = 0; q->resource = q->hero.class_id == CLASS_BULWARK ? q->resource : 100; for (k = 0; k < ABILITY_SLOTS; k++) q->cooldown[k] = 0; }
    }
    return 1;
}

static void party_remove(World *w, Entity *e);      /* sim_company.h */
static void descend_begin(World *w, Player *p, Entity *e, U32 descent, U32 depth, int daily, int from_anywhere);
static void descend_order(World *w, Player *p, Entity *e, U32 descent, U32 depth)
{
    Party *party = party_of(w, p);
    int daily = descent == DESCENT_COUNT;       /* the dark of the day, sim_lodge.h */
    if (descent > DESCENT_COUNT || e->space || !hero_near_person(w, e, NF_DESCENT)) return;
    if (daily && p->hero.level < DAILY_LEVEL) { note(p, NOTE_LEVEL, DAILY_LEVEL); return; }
    if (daily) descent = daily_descent(w);
    if (party && party->leader != e->id) { note(p, NOTE_LEADER_ONLY, 0); return; }
    if (!daily && p->hero.level + 1u < DESCENTS[descent].level) { note(p, NOTE_LEVEL, DESCENTS[descent].level); return; }
    if (depth < 1u) depth = 1;
    if (depth > p->hero.best_depth[descent] + 1u) depth = p->hero.best_depth[descent] + 1u;
    if (depth > 60u) depth = 60;
    if (daily) depth = DAILY_DEPTH;
    descend_begin(w, p, e, descent, depth, daily, 0);
}
/* Digs a place and takes the company there: those who stand near, or all of them wherever they are. */
static void descend_begin(World *w, Player *p, Entity *e, U32 descent, U32 depth, int daily, int from_anywhere)
{
    Party *party = party_of(w, p);
    U32 space, i, members[PARTY_MAX] = { 0 }, count = 0, seed;
    Place *place;
    const Room *entry;
    if (party) { for (i = 0; i < PARTY_MAX; i++) if (party->members[i]) members[count++] = party->members[i]; }
    else members[count++] = e->id;
    for (space = 1; space < SPACE_MAX; space++) if (!w->places[space].used) break;
    if (space == SPACE_MAX) { note(p, NOTE_PARTY_FULL, 1); return; }
    place = &w->places[space];
    seed = daily ? w->daily_seed : rng_u32(&w->rng);
    memset(place, 0, sizeof *place);
    place->used = 1; place->descent = (U8)descent; place->depth = (U8)depth; place->seed = seed;
    dig_build(&place->dig, seed, descent, depth);
    entry = &place->dig.rooms[0];
    if (depth == DIG_HOLD) { place->hold = 1; place->depth = 1; depth = 0; }
    place->daily = (U8)daily;
    if (daily) daily_omens(w, place->omens);
    else for (i = 0; i < 3u; i++)
    {   /* omens differ from each other */
        U32 wanted = depth >= 9u ? 3u : depth >= 5u ? 2u : depth >= 2u ? 1u : 0u, omen, tries;
        if (i >= wanted) break;
        for (tries = 0; tries < 20u; tries++) { omen = 1u + rng_below(&w->rng, OMEN_COUNT); if (omen != place->omens[0] && omen != place->omens[1]) break; }
        place->omens[i] = (U8)omen;
    }
    for (i = 0; i < count; i++)
    {
        Entity *m = entity_at(w, members[i]);
        Player *q = m ? player_of(w, m) : NULL;
        F32 a = (F32)i * 1.6f, ez = room_z(entry) + (place->hold ? 6 : 0);
        if (!m || m->space || (!m->minion && !from_anywhere && dist2(m->x, m->z, e->x, e->z) > 60 * 60)) continue;
        if (!m->alive) { if (!m->minion) continue; m->alive = 1; m->health = m->health_max; m->state = 0; }
        place->size++;
        if (q)
        {
            q->seek = 0; q->return_x = m->x; q->return_z = m->z; q->untouched = 1;
            hero_place(w, q, space, room_x(entry) + turn_sin(a), ez + turn_cos(a));
            m->state &= (U8)~ES_RIDE;
        }
        else { m->space = (U16)space; m->x = room_x(entry) + turn_sin(a); m->z = ez + turn_cos(a); m->y = 0; m->target = 0; }
    }
    place->par = (320 + 10.0f * (F32)depth) * (descent == 3u ? 1.35f : descent == 2u ? 1.15f : 1.0f);
    if (place->hold) hold_begin(w, space); else descent_fill(w, space);
    spark_everyone(w, space);
}

static void record_put(WireRecord *table, WireRecord r);
static void record_add(WireRecord *table, const Player *p, const Place *place)
{
    WireRecord r;
    memset(&r, 0, sizeof r);
    text_copy(r.name, sizeof r.name, p->hero.name);
    r.class_id = p->hero.class_id; r.descent = place->descent; r.depth = place->depth; r.seconds = (U16)minf(place->seconds, 65535);
    record_put(table, r);
}
static void record_put(WireRecord *table, WireRecord r)
{
    U32 i, k;
    for (i = 0; i < RECORDS_MAX; i++) if (!strcmp(table[i].name, r.name))
    {   /* one line for each name */
        if (table[i].depth > r.depth || (table[i].depth == r.depth && table[i].seconds <= r.seconds)) return;
        for (k = i; k + 1u < RECORDS_MAX; k++) table[k] = table[k + 1u];
        memset(&table[RECORDS_MAX - 1u], 0, sizeof r);
        break;
    }
    for (i = 0; i < RECORDS_MAX; i++) if (table[i].depth < r.depth || (table[i].depth == r.depth && table[i].seconds > r.seconds)) break;
    if (i == RECORDS_MAX) return;
    for (k = RECORDS_MAX - 1u; k > i; k--) table[k] = table[k - 1u];
    table[i] = r;
}

static void descent_foe_died(World *w, Entity *e)
{
    Place *p = &w->places[e->space];
    U32 i, people = 0;
    if (p->hold) { if (!(e->flags & 2) && p->foes) p->foes--; return; }
    if (MOBS[e->type].flags & MF_BOSS) { if (p->leaders) p->leaders--; }
    else if (!(e->flags & 2) && p->foes) p->foes--;
    /* a spark at each quarter of the way, and one for a leader */
    if (MOBS[e->type].flags & MF_BOSS) { if (e->id != p->end_boss) spark_everyone(w, e->space); }
    else if (p->offered < 3u && p->foes_first && (p->foes_first - p->foes) * 4u >= p->foes_first * (p->offered + 1u)) { p->offered++; spark_everyone(w, e->space); }
    if (place_has_omen(w, e->space, OMEN_SPLIT) && !(e->flags & 2) && !(MOBS[e->type].flags & MF_BOSS) && rng01(&w->rng) < 0.35f)
        for (i = 0; i < 2u; i++)
        {
            Entity *m = mob_make(w, e->type, e->level, e->space, e->x + (i ? 0.8f : -0.8f), e->z);
            if (!m) break;
            m->health = m->health_max *= 0.35f; m->size *= 0.7f; m->flags = 2; m->mind = MIND_CHASE; m->think = 0;
            { U32 k; for (k = 0; k < THREAT_SLOTS; k++) m->threat[k] = e->threat[k]; }
        }
    if (e->id != p->end_boss || p->done) return;
    p->done = 1;
    for (i = 0; i < w->player_limit; i++) { Entity *m = entity_at(w, w->players[i].entity); if (m && m->space == e->space) people++; }
    {
        Entity *chest = entity_make(w, KIND_CHEST, CHEST_LAST, e->space, e->home_x, e->home_z + 3), *stair = entity_make(w, KIND_STAIR, 0, e->space, e->home_x, e->home_z - 4);
        int swift = p->seconds <= p->par;
        if (chest) { chest->power = 3.0f + 0.22f * (F32)p->depth + (swift ? 1.5f : 0) + (place_has_omen(w, e->space, OMEN_TITHE) ? 1.5f : 0); chest->level = (U8)minu(e->level + 1u + p->depth / 3u, 60); chest->owner = 1; }
        (void)stair;
        for (i = 0; i < w->player_limit; i++)
        {
            Player *q = &w->players[i];
            Entity *m = entity_at(w, q->entity);
            static const U8 deed_of[DESCENT_COUNT] = { DEED_CHOIR, DEED_VAULT, DEED_KNELL, DEED_LANTERN };
            if (!m || m->space != e->space) continue;
            xp_give(w, q, level_xp(q->hero.level) * (10u + minu(p->depth, 10)) / 60u);
            quest_advance(w, q, GOAL_DESCEND, p->descent + 1000u * p->depth, 1);
            bounty_advance(w, q, GOAL_DESCEND, p->descent, 1);
            deed_give(w, q, deed_of[p->descent]);
            lampling_try(w, q, LAMPLING_CANTOR + p->descent);
            if (p->depth >= 5) deed_give(w, q, DEED_DEPTH5);
            if (p->depth >= 10) deed_give(w, q, DEED_DEPTH10);
            if (p->depth >= 20) deed_give(w, q, DEED_DEPTH20);
            if (people > 1u) deed_give(w, q, DEED_FRIENDS);
            if (q->untouched) deed_give(w, q, DEED_UNTOUCHED);
            if (!p->daily && q->hero.best_depth[p->descent] < p->depth) { q->hero.best_depth[p->descent] = p->depth; note(q, NOTE_NEW_DEPTH, p->depth); }
            note(q, swift ? NOTE_DESCENT_DONE : NOTE_DESCENT_LATE, (S32)p->seconds);
            event_push(q, EV_RESULT, p->descent, (U32)swift, p->depth, (U32)p->seconds, (S32)p->par);
            record_add(p->daily ? w->daily_records : w->records, q, p);
            if (p->daily) daily_finish(w, q);
            lodge_light(w, q, 2u + p->depth / 3u);
            q->dirty = 1;
        }
    }
}

static void descend_leave(World *w, Player *p, Entity *e)
{
    if (!e->space) return;
    if (!e->alive) { e->alive = 1; e->state = 0; e->health = e->health_max * 0.6f; }
    hero_place(w, p, 0, p->return_x, p->return_z);
    { Party *t = party_of(w, p); if (t && t->strangers) party_remove(w, e); }       /* strangers part where they met */
}

static void places_tick(World *w)
{
    U32 count[SPACE_MAX], i, s;
    for (s = 0; s < SPACE_MAX; s++) count[s] = 0;
    for (i = 0; i < w->player_limit; i++) { Entity *e = entity_at(w, w->players[i].entity); if (e) count[e->space]++; }
    for (s = 1; s < SPACE_MAX; s++)
    {
        Place *p = &w->places[s];
        if (!p->used) continue;
        if (!p->done) p->seconds += TICK_DT;
        if (count[s]) { p->empty = 0; if (p->hold) hold_tick(w, s); continue; }
        p->empty += TICK_DT;
        if (p->empty < 1) continue;     /* nobody left: the stairs move on */
        for (i = 0; i < w->live_count; i++)
        {
            Entity *e = &w->entities[w->live[i]];
            if (!e->id || e->space != s) continue;
            if (e->minion) { Entity *boss = entity_at(w, e->owner); if (boss) { e->space = boss->space; e->x = boss->x; e->z = boss->z; continue; } }
            entity_free(w, e);
        }
        p->used = 0;
    }
}
