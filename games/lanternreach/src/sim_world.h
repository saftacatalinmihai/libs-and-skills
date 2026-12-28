/* sim_world.h - birth, one tick, and the frame each player is sent. Part of sim.c. */

void world_init(World *w, Player *players, U32 player_limit, U32 seed)
{
    U32 i;
    memset(w, 0, sizeof *w);            /* large numeric tables whose starting value is 0 */
    memset(players, 0, player_limit * sizeof *players);
    w->players = players; w->player_limit = minu(player_limit, PLAYER_MAX);
    for (i = 0; i < ENTITY_MAX; i++) w->free_slots[i] = (U16)(ENTITY_MAX - 1u - i);
    w->free_count = ENTITY_MAX;
    w->rng = seed; w->day = 0.42f; world_today(w, 1);
    rules_init(&w->rules);
    w->tide = TIDE_CALM; w->tide_time = 300; w->rain_time = 200;
    island_build(&w->island, w->scratch);
    spawns_make(w);
    beacons_make(w);
    for (i = 0; i < ZONE_COUNT; i++) { w->flames[i] = i == 0; w->terror_wait[i] = 40 + 60.0f * (F32)i; }
    world_hash(w);
}

U32 world_join(World *w, U32 index, U32 connection, const Hero *hero)
{
    Player *p = &w->players[index];
    Entity *e;
    F32 x, z;
    Space s = space_of(w, 0);
    if (p->entity) world_leave(w, index);
    memset(p, 0, sizeof *p);            /* a fresh visit: every field starts at none */
    p->hero = *hero; p->connection = connection; p->loaded = 1;
    x = hero->x; z = hero->z;
    space_push_out(&s, &x, &z, BODY_RADIUS);
    e = entity_make(w, KIND_PLAYER, hero->class_id, 0, x, z);
    if (!e) return 0;
    e->player = index + 1u; p->entity = e->id;
    motion_init(&p->motion, x, maxf(e->y, WATER_Y - 1.1f), z);
    if (w->minute && p->hero.seen && w->minute > p->hero.seen)
    {   /* time away rests a hero */
        U32 level = xp_wanted(p->hero.level, p->hero.afterglow), away = minu(w->minute - p->hero.seen, REST_MINUTES * 2u), most = level / 100u * REST_MOST, had = p->hero.rested;
        p->hero.rested = maxu(had, minu(most, had + (U32)((F32)level * (F32)away / REST_MINUTES))); p->slept = (p->hero.rested - had) * 100u / maxu(1, level);
    }
    if (w->minute) p->hero.seen = w->minute;
    hero_stats(w, p); e->health = e->health_max;
    p->resource = hero->class_id == CLASS_BULWARK ? 0 : 100.0f;
    for (index = 0; index < BOUNTY_SLOTS; index++) if (!p->hero.bounties[index].need) bounty_new(w, p, index);
    lodge_remember(w, (U32)(p - w->players)); friends_arrive(w, (U32)(p - w->players));
    w->online++;
    return e->id;
}
void world_leave(World *w, U32 index)
{
    Player *p = &w->players[index];
    Entity *e = entity_at(w, p->entity);
    if (!p->entity) return;
    if (e)
    {
        if (e->space) { p->hero.x = p->return_x; p->hero.z = p->return_z; }
        party_remove(w, e); trade_end(w, p);
        entity_free(w, e);
    }
    w->lodge_of[index] = 0;
    p->entity = 0; p->connection = 0;
    if (w->online) w->online--;
}

static void world_wake(World *w)
{
    U32 i;
    for (i = 0; i < w->player_limit; i++)
    {
        Entity *e = entity_at(w, w->players[i].entity);
        S32 cx, cz, a, b;
        if (!e || e->space) continue;
        cx = (S32)(e->x / 24); cz = (S32)(e->z / 24);
        for (b = cz - 3; b <= cz + 3; b++) for (a = cx - 3; a <= cx + 3; a++) if (a >= 0 && b >= 0 && a < 64 && b < 64) w->awake[b * 64 + a] = w->tick;
    }
}

void world_tick(World *w)
{
    U32 i, count;
    w->tick++;
    w->day += TICK_DT / w->rules.day_length; if (w->day >= 1) w->day -= 1;
    world_hash(w);
    world_wake(w);
    spawns_tick(w);
    tide_tick(w); rain_tick(w);
    if (w->online) terrors_tick(w);
    places_tick(w); watches_tick(w); seek_tick(w); market_tick(w);
    for (i = 0; i < w->player_limit; i++) if (w->players[i].entity) hero_tick(w, i);
    pending_tick(w);
    count = w->live_count;
    for (i = 0; i < count; i++)
    {
        Entity *e = &w->entities[w->live[i]];
        if (!e->id) continue;
        if (e->action_time > 0 && (e->action_time -= TICK_DT) <= 0 && e->action < ACTION_WAVE && e->alive) e->action = ACTION_IDLE;
        switch (e->kind)
        {
        case KIND_MOB:
            if (!e->alive) { if ((e->time -= TICK_DT) <= 0) entity_free(w, e); break; }
            if (!e->space && e->mind == MIND_IDLE && !(MOBS[e->type].flags & (MF_WORLD | MF_HUSH)))
            {   /* nobody near: not even a thought */
                U32 at = (U32)clampf(e->z / 24, 0, 63) * 64u + (U32)clampf(e->x / 24, 0, 63);
                if (w->awake[at] != w->tick) break;
            }
            if ((e->flags & 2) && e->owner && e->space && !entity_at(w, e->owner)) { e->time = 1; }
            e->combat = maxf(0, e->combat - TICK_DT);
            auras_tick(w, e);
            if (e->alive) mob_tick(w, e);
            break;
        case KIND_PLAYER:
            e->combat = maxf(0, e->combat - TICK_DT);
            if (e->alive) auras_tick(w, e);
            if (e->minion) companion_tick(w, e);
            break;
        case KIND_WARNING:
        {
            Entity *owner = entity_at(w, e->source);
            if (!owner || !owner->alive || owner->act_stage == 9) { entity_free(w, e); break; }
            if ((e->time -= TICK_DT) <= 0) { warning_burst(w, e); entity_free(w, e); }
            break;
        }
        case KIND_PATCH:
        {
            Entity *owner = entity_at(w, e->source), *near[24];
            U32 n, k;
            if (!owner || (e->time -= TICK_DT) <= 0) { entity_free(w, e); break; }
            if ((e->beat -= TICK_DT) > 0) break;
            e->beat = 1;
            n = world_near(w, e->space, e->x, e->z, e->radius, FIGHTERS, near, 24);
            for (k = 0; k < n; k++) if (hostile(w, owner, near[k])) harm(w, owner, near[k], e->power, 255, HF_TICK, 1);
            break;
        }
        case KIND_LOOT:
        {
            Entity *owner = entity_at(w, e->owner);
            Player *p = owner ? player_of(w, owner) : NULL;
            e->wait -= TICK_DT;
            if (!p || (e->time -= TICK_DT) <= 0) { entity_free(w, e); break; }
            if (e->wait > 0 || !owner->alive || owner->space != e->space || dist2(owner->x, owner->z, e->x, e->z) > 2.6f * 2.6f) break;
            if (e->gold) gold_give(w, p, e->gold);
            if (e->item.kind) item_give(w, p, e->item);
            entity_free(w, e);
            break;
        }
        case KIND_NODE: case KIND_CHEST:
            if (e->type == CHEST_BURIED && e->kind == KIND_CHEST && letter_forgotten(w, e)) break;
            if (!e->alive && (e->time -= TICK_DT) <= 0) entity_free(w, e); break;
        case KIND_BEACON:
            if (!e->alive && !e->space && w->tide != TIDE_HIGH) { e->alive = 1; e->health = e->health_max; }
            break;
        default: break;
        }
    }
}

/* ---- frames ---- */
static F32 frame_rank(World *w, const Player *p, const Entity *self, const Entity *e)
{   /* lower is more important */
    F32 d = distance(self->x, self->z, e->x, e->z);
    if (e->id == self->id) return -1000;
    if (e->id == p->target) return -500;
    if (e->kind == KIND_WARNING) return -200 + d * 0.1f;
    if (e->kind == KIND_PLAYER && p->party && same_party(w, e->id, self->id)) return -100;
    if (e->kind == KIND_MOB && !e->alive) d += 30;
    else if (e->kind == KIND_MOB && (MOBS[e->type].flags & (MF_BOSS | MF_WORLD))) return -150 + d * 0.1f;   /* no crowd hides it */
    else if (e->kind == KIND_MOB && e->target == self->id) return -50 + d * 0.1f;
    if (e->kind == KIND_PATCH) d *= 0.7f;
    return d;
}

static void frame_body(World *w, const Entity *e, WireBody *b)
{
    b->id = e->id; b->x = wire_place(e->x); b->z = wire_place(e->z); b->y = (S16)clampf(e->y * 40, -32000, 32000);
    b->face = (U8)(angle_pack(e->face) >> 8);
    b->action = e->action; b->action_count = e->action_count; b->state = e->state;
    b->life = (U8)(e->alive ? maxf(1, 255 * e->health / maxf(1, e->health_max)) : 0);
    b->progress = 0;
    if (!e->alive) b->state |= ES_DEAD;
    if (e->kind == KIND_WARNING || e->kind == KIND_PATCH) b->progress = (U8)(255 * clampf(1 - e->time / maxf(0.01f, e->total), 0, 1));
    else if (e->kind == KIND_MOB) { if (e->mind == MIND_ACT) { b->state |= ES_CAST; b->progress = (U8)(255 * clampf(1 - e->act_time / maxf(0.01f, e->act_total), 0, 1)); } if (e->combat > 0) b->state |= ES_FIGHT; }
    else if (e->player) { const Player *q = &w->players[e->player - 1u]; if (q->cast_time > 0) b->progress = (U8)(255 * clampf(1 - q->cast_time / maxf(0.01f, q->cast_total), 0, 1)); }
}
/* The same for whoever looks; frame_show adds what depends on that. */
static void frame_traits(World *w, const Entity *e, WireTraits *t)
{
    U32 i, n = 0;
    memset(t, 0, sizeof *t);
    t->kind = e->kind; t->type = e->type; t->level = e->level; t->target = e->target;
    t->health = (U32)maxf(0, e->health); t->health_max = (U32)e->health_max; t->size = (U8)clampf(e->size * 10, 1, 255);
    for (i = 0; i < AURA_SLOTS && n < 6u; i++) if (e->auras[i].time > 0) t->auras[n++] = e->auras[i].kind;
    switch (e->kind)
    {
    case KIND_PLAYER:
        if (e->player)
        {
            const Player *q = &w->players[e->player - 1u];
            for (i = 0; i < 4u; i++) t->look[i] = q->hero.look[i];
            t->title = q->hero.title; t->lampling = (U8)q->hero.lampling; t->weapon_glow = q->hero.worn[SLOT_WEAPON].rarity; t->coat_glow = q->hero.worn[SLOT_COAT].rarity; t->target = q->target;
            memcpy(t->name, q->hero.name, NAME_MAX_LR); { const Lodge *l = lodge_of(w, q); if (l) memcpy(t->lodge, l->name, NAME_MAX_LR); }
            if (q->helper) t->flags |= TF_USED;
        }
        else
        {
            U32 h = hash2(e->minion, e->type);
            for (i = 0; i < 4u; i++) t->look[i] = (U8)(h >> (i * 8u));
            t->flags |= TF_COMPANION;
            text_copy(t->name, NAME_MAX_LR, e->side ? FIGHTER_NAMES[(e->minion * 7u + e->side) % 24u] : HIRED_NAMES[e->type][e->minion % 3u]);
        }
        t->side = e->side;
        break;
    case KIND_MOB:
    {
        U32 f = MOBS[e->type].flags;
        t->flags = (U8)((f & MF_ELITE ? TF_ELITE : 0) | (f & MF_BOSS ? TF_BOSS : 0) | (f & MF_WORLD ? TF_WORLD : 0) | (e->flags & 1 ? TF_GLEAM : 0) | (f & MF_HOSTILE ? TF_HOSTILE : 0));
        break;
    }
    case KIND_WARNING: t->health = (U32)(e->radius * 100); t->health_max = (U32)(e->width * 100); break;
    case KIND_PATCH: t->health = (U32)(e->radius * 100); break;
    case KIND_LOOT: t->type = e->item.kind ? (U8)(1 + e->item.rarity) : 0; t->level = (U8)e->item.kind; t->flags = TF_MINE; break;
    case KIND_CHEST: t->flags = (U8)(e->alive ? 0 : TF_USED); break;
    case KIND_BEACON: t->type = e->space ? 0 : w->flames[e->type]; break;
    default: break;
    }
}

#define FRAME_NEAR 600u
/* Everything near a hero, ring by ring outward. In a crowd the scan stops taking people once it has twice what a
   frame can hold, but never a target or anything that is not a person: no crowd hides a boss or a warning. */
static U32 frame_near(World *w, const Player *p, const Entity *self, F32 radius, Entity *out[FRAME_NEAR])
{
    S32 x0 = (S32)floorf(self->x / HASH_CELL), z0 = (S32)floorf(self->z / HASH_CELL), rings = (S32)(radius / HASH_CELL) + 1, r, cx, cz, at;
    U32 count = 0, people = 0, full = 0;
    for (r = 0; r <= rings; r++)
    {
        for (cz = z0 - r; cz <= z0 + r; cz++) for (cx = x0 - r; cx <= x0 + r; cx += r && cz != z0 - r && cz != z0 + r ? 2 * r : 1)
            for (at = w->hash_head[hash_cell(self->space, cx, cz)]; at >= 0; at = w->hash_next[at])
            {
                Entity *e = &w->entities[at];
                F32 reach;
                if (w->hash_x[at] != cx || w->hash_z[at] != cz || !e->id || e->space != self->space) continue;
                if (e->kind == KIND_PLAYER && (full || people >= FRAME_NEAR - 120u) && e != self && e->id != p->target) continue;
                reach = radius + (e->kind == KIND_MOB ? e->size * 0.5f : 0.0f);
                if (dist2(e->x, e->z, self->x, self->z) > reach * reach) continue;
                if (count < FRAME_NEAR) out[count++] = e;
                people += e->kind == KIND_PLAYER;
            }
        full = people >= BODY_MAX * 2u;
    }
    return count;
}
static void frame_show(World *w, const Player *p, const Entity *self, const Entity *e, WireBody *b, WireTraits *t)
{
    U32 at = e->id & (ENTITY_MAX - 1u);
    if (w->shown_tick[at] != w->tick + 1u || w->shown_body[at].id != e->id)
    {
        w->shown_tick[at] = w->tick + 1u; frame_body(w, e, &w->shown_body[at]); frame_traits(w, e, &w->shown_traits[at]);
    }
    *b = w->shown_body[at]; *t = w->shown_traits[at];
    if (t->kind != KIND_PLAYER) return;
    if (p->duel == b->id || (t->side && self->side && self->side != t->side)) t->flags |= TF_HOSTILE;
    if (t->flags & TF_COMPANION && e->owner == p->entity) t->flags |= TF_MINE;
}

void world_frame(World *w, U32 index, WireFrame *f)
{
    Player *p = &w->players[index];
    Entity *e = entity_at(w, p->entity), *near[FRAME_NEAR];
    F32 rank[FRAME_NEAR];
    U32 n, i, k, kept = 0;
    Hero *h = &p->hero;
    memset(f, 0, sizeof *f);            /* padding must match between frames, or deltas grow */
    f->tick = w->tick;
    if (!e) return;
    f->self = e->id; f->move_ack = p->move_done; f->action_ack = p->action_done; f->motion = p->motion;
    f->speed = p->speed;
    f->resource = (U16)(p->resource * 10); f->charges = (U16)p->charges;
    f->wait_all = (U16)(p->wait_all * 100); f->cast_left = (U16)(p->cast_time * 100); f->cast_total = (U16)(p->cast_total * 100); f->cast_ability = (U8)p->cast_ability; f->self_state = e->state;
    for (i = 0; i < ABILITY_SLOTS; i++) f->cooldown[i] = (U16)(p->cooldown[i] * 10);
    f->say_ack = p->say_done; f->event_count = p->event_count; f->said_count = p->said_count;
    { Entity *t = entity_at(w, p->target); f->target_of_target = t ? t->target : 0; }
    f->health = (U32)ceilf(e->health); f->health_max = (U32)e->health_max; f->shield = (U32)e->shield; f->gold = h->gold;
    f->xp = h->xp; f->xp_next = xp_wanted(h->level, h->afterglow); f->afterglow = h->afterglow; f->rested = h->rested; memcpy(f->glow, h->glow, sizeof f->glow); f->level = h->level; f->class_id = h->class_id; f->title = h->title;
    for (i = 0; i < TALENT_ROWS; i++) f->talents[i] = h->talents[i];
    f->seek = (U8)p->seek; f->seek_depth = (U8)p->seek_depth; f->seek_near = (U8)p->seek_near; f->seek_seconds = (U8)minf(p->seek_time, 255);
    f->fish_state = (U8)p->fish_state; memcpy(f->fish_best, h->fish_best, sizeof f->fish_best); f->lamplings = h->lamplings; f->lampling = h->lampling; memcpy(f->lampling_tries, h->lampling_tries, sizeof f->lampling_tries);
    f->rides = h->rides; for (i = 0; i < 4u; i++) f->look[i] = h->look[i];
    f->home = h->home; f->tonic_wait = (U16)(p->tonic_wait * 10); f->kills_shown = (U16)h->kills;
    f->stats[0] = (U16)p->stat[0]; f->stats[1] = (U16)p->stat[1]; for (i = 2; i < STAT_COUNT; i++) f->stats[i] = (U16)(p->stat[i] * 1000);
    for (i = 0; i < SLOT_COUNT; i++) f->score += item_score(h->worn[i]);
    for (i = 0, k = 0; i < AURA_SLOTS; i++) if (e->auras[i].time > 0) { f->auras[k].kind = e->auras[i].kind; f->auras[k++].seconds = (U8)minf(255, ceilf(e->auras[i].time)); }
    memcpy(f->bag, h->bag, sizeof f->bag); memcpy(f->worn, h->worn, sizeof f->worn); memcpy(f->quests, h->quests, sizeof f->quests);
    f->quests_done[0] = h->quests_done[0]; f->quests_done[1] = h->quests_done[1]; f->deeds = h->deeds;
    memcpy(f->bounties, h->bounties, sizeof f->bounties); memcpy(f->best_depth, h->best_depth, sizeof f->best_depth);
    f->space = e->space;
    if (e->space)
    {
        const Place *place = &w->places[e->space];
        f->dig_seed = place->seed; f->descent = place->descent; f->depth = place->depth; memcpy(f->omens, place->omens, 3); memcpy(f->sparks, p->sparks, sizeof f->sparks); memcpy(f->spark_offer, p->spark_offer, sizeof f->spark_offer); f->spark_waiting = p->spark_waiting;
        f->foes_left = (U8)minu(place->foes, 255); f->leaders_left = (U8)place->leaders; f->dig_done = place->done;
        f->descent_seconds = (U16)place->seconds; f->descent_par = (U16)place->par;
        if (place->hold) { f->depth = DIG_HOLD; f->omens[0] = (U8)hold_gate_bits(place, place->wave); f->omens[1] = place->omens[0]; { const Entity *lamp = entity_at(w, place->end_boss); f->omens[2] = lamp && lamp->ward > 0; } f->leaders_left = (U8)minu(place->wave, 255); f->foes_left = (U8)minu(place->foes + place->rising, 255); f->descent_par = (U16)(place->hold_time < 0 ? 1 - place->hold_time : 0); }
    }
    if (p->party)
    {
        Party *t = &w->parties[p->party - 1u];
        for (i = 0, k = 0; i < PARTY_MAX; i++)
        {
            Entity *m = entity_at(w, t->members[i]);
            WireMate *q;
            if (!m || m == e || k >= PARTY_MAX - 1u) continue;
            q = &f->mates[k++];
            q->id = m->id; q->life = (U8)(255 * m->health / maxf(1, m->health_max)); q->level = m->level; q->class_id = m->type; q->x = wire_place(m->x); q->z = wire_place(m->z);
            q->space_same = m->space == e->space; q->flags = m->minion ? TF_COMPANION : 0;
            if (m->player) { q->resource = (U8)w->players[m->player - 1u].resource; memcpy(q->name, w->players[m->player - 1u].hero.name, NAME_MAX_LR); }
            else { q->resource = 100; text_copy(q->name, NAME_MAX_LR, HIRED_NAMES[m->type][m->minion % 3u]); }
        }
        f->is_leader = t->leader == e->id;
    }
    if (p->invite_from) { Entity *o = entity_at(w, p->invite_from); if (o && o->player) { memcpy(f->invite, w->players[o->player - 1u].hero.name, NAME_MAX_LR); f->invite_from = o->id; f->invite_kind = p->invite_kind; } }
    watch_frame(w, p, e, f); trade_frame(w, p, f); lodge_frame(w, index, f); market_frame(w, p, e, f); friends_frame(w, p, f);
    { U8 o[3]; daily_omens(w, o); f->daily_descent = (U8)daily_descent(w); f->daily_depth = DAILY_DEPTH; f->daily_omens[0] = o[0]; f->daily_omens[1] = o[1]; f->daily_minutes = w->daily_minutes; f->daily_done = (U16)(minu(h->dailies, 32767u) | (h->daily_day == w->today ? 32768u : 0)); memcpy(f->daily_records, w->daily_records, sizeof f->daily_records); }
    f->day = (U16)(w->day * 65535); f->rain = (U8)(clampf(w->rain, 0, 1) * 255); f->tide = w->tide; f->tide_seconds = (U16)maxf(0, w->tide_time); f->online = (U16)(w->online - minu(w->online, w->helpers));
    for (i = 0; i < ZONE_COUNT; i++)
    {
        Entity *b = entity_at(w, w->beacons[i]), *t = entity_at(w, w->terrors[i]);
        f->flames[i] = w->flames[i]; f->beacon_life[i] = (U16)(b && b->alive ? 1000 * b->health / b->health_max : 0);
        /* where a terror roams is told to about 16 m: enough for a map */
        if (t && t->alive) { f->terrors[i].alive = 1; f->terrors[i].zone = (U8)i; f->terrors[i].x = (U16)(wire_place(t->x) & ~639u); f->terrors[i].z = (U16)(wire_place(t->z) & ~639u); }
    }
    memcpy(f->records, w->records, sizeof f->records); memcpy(f->hold_records, w->hold_records, sizeof f->hold_records); f->hold_best = (U8)minu(h->best_hold, 255); memcpy(f->said, p->said, sizeof f->said); memcpy(f->events, p->events, sizeof f->events);

    /* who is near: the most important ones, each keeping its slot */
    n = frame_near(w, p, e, 75, near);
    for (i = 0; i < n; i++)
    {
        F32 far = distance(e->x, e->z, near[i]->x, near[i]->z);
        if (near[i]->kind == KIND_LOOT && near[i]->owner != e->id) continue;
        if ((near[i]->kind == KIND_NODE || near[i]->kind == KIND_LOOT) && far > 50) continue;
        near[kept] = near[i]; rank[kept++] = frame_rank(w, p, e, near[i]);
    }
    if (kept > BODY_MAX)
    {   /* partial selection: the BODY_MAX smallest ranks, in no order */
        U32 lo = 0, hi = kept - 1u;
        while (lo < hi)
        {
            F32 pivot = rank[(lo + hi) / 2u]; U32 a = lo, b = hi;
            for (;;)
            {
                while (rank[a] < pivot) a++;
                while (rank[b] > pivot) b--;
                if (a >= b) break;
                { F32 r = rank[a]; Entity *q = near[a]; rank[a] = rank[b]; near[a] = near[b]; rank[b] = r; near[b] = q; }
                a++; b--;
            }
            if (b >= BODY_MAX) hi = b; else lo = b + 1u;
        }
        kept = BODY_MAX;
    }
    for (k = 0; k < kept; k++) w->frame_at[near[k] - w->entities] = (U16)k;
    for (i = 0; i < BODY_MAX; i++)
    {
        if (!p->slots[i]) continue;
        k = w->frame_at[p->slots[i] & (ENTITY_MAX - 1u)];           /* may be left from another frame, so it is checked */
        if (k >= kept || !near[k] || near[k]->id != p->slots[i]) { p->slots[i] = 0; continue; }
        frame_show(w, p, e, near[k], &f->bodies[i], &f->traits[i]);
        near[k] = NULL;
    }
    for (k = 0, i = 0; k < kept; k++) if (near[k])
    {
        while (i < BODY_MAX && p->slots[i]) i++;
        if (i == BODY_MAX) break;
        p->slots[i] = near[k]->id;
        frame_show(w, p, e, near[k], &f->bodies[i], &f->traits[i]);
    }
}
