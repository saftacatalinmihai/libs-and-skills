/* sim_company.h - parties, duels, and hired companions who fight like patient players. Part of sim.c. */

static void lodge_enter(World *w, Player *p, Lodge *l, U32 rank);      /* sim_lodge.h */
static void trade_begin(Player *p, Player *q);

static const char *const HIRED_NAMES[CLASS_COUNT][3] = {
    { "Hob", "Marl", "Greta Stile" }, { "Sable", "Finch", "Nettle" }, { "Tinder", "Amity", "Cole" }, { "Peal", "Lark", "Dorrit" },
};

static const char *const FIGHTER_NAMES[24] = {         /* those who stand a long watch for pay */
    "Ansel", "Briony", "Corvin", "Dilly", "Edric", "Fern", "Garrick", "Hesper", "Ivo", "Juniper", "Kestrel", "Linnet",
    "Merrit", "Nim", "Osric", "Pike", "Quillon", "Rowan", "Sorrel", "Thatch", "Una", "Voss", "Wren", "Yarrow",
};
static U32 party_count(const Party *t) { U32 i, n = 0; for (i = 0; i < PARTY_MAX; i++) n += t->members[i] != 0; return n; }
static Party *party_start(World *w, Player *p, Entity *e)
{
    U32 i, k;
    if (p->party) return &w->parties[p->party - 1u];
    for (i = 0; i < PLAYER_MAX; i++) if (!party_count(&w->parties[i]))
    {
        for (k = 0; k < PARTY_MAX; k++) w->parties[i].members[k] = 0;
        w->parties[i].members[0] = e->id; w->parties[i].leader = e->id; w->parties[i].strangers = 0; p->party = i + 1u;
        return &w->parties[i];
    }
    return NULL;
}
static void party_remove(World *w, Entity *e)
{
    Player *p = player_of(w, e);
    U32 i, k;
    Party *t;
    if (p) { if (!p->party) return; t = &w->parties[p->party - 1u]; p->party = 0; }
    else
    {
        Entity *owner = entity_at(w, e->owner);
        Player *q = owner ? player_of(w, owner) : NULL;
        if (!q || !q->party) return;
        t = &w->parties[q->party - 1u];
    }
    for (i = 0; i < PARTY_MAX; i++) if (t->members[i] == e->id) t->members[i] = 0;
    if (p)
    {   /* whoever was hired leaves with the one who hired them */
        for (i = 0; i < PARTY_MAX; i++) { Entity *m = entity_at(w, t->members[i]); if (m && m->minion && m->owner == e->id) { t->members[i] = 0; entity_free(w, m); } }
        for (i = 0; i < PARTY_MAX; i++) { Entity *m = entity_at(w, t->members[i]); if (m && player_of(w, m)) note(player_of(w, m), NOTE_LEFT, 0); }
    }
    if (t->leader == e->id || !entity_at(w, t->leader))
    {
        t->leader = 0;
        for (i = 0; i < PARTY_MAX; i++) { Entity *m = entity_at(w, t->members[i]); if (m && m->player) { t->leader = m->id; break; } }
    }
    if (party_count(t) < 2u) for (k = 0; k < PARTY_MAX; k++) { Entity *m = entity_at(w, t->members[k]); if (m && player_of(w, m)) player_of(w, m)->party = 0; t->members[k] = 0; }
}

static void companion_stats(World *w, Entity *e, Player *boss)
{
    const ClassInfo *c = &CLASSES[e->type];
    Entity *b = entity_at(w, boss->entity);
    F32 level = (F32)boss->hero.level;
    (void)w;
    if (!b) return;
    e->level = boss->hero.level;
    e->health_max = c->health + c->health_level * (level - 1) + b->health_max * 0.25f + (e->type == CLASS_BULWARK ? 20 + 12 * level : 0);
    e->might = maxf(8 + 2.6f * level, b->might * 0.62f); e->crit = 0.08f; e->haste = 0; e->ward = c->ward + 0.05f;
}
static void companion_hire(World *w, Player *p, Entity *e, U32 class_id)
{
    Party *t;
    U32 i, slot;
    Entity *m;
    if (!w->rules.companions || class_id >= CLASS_COUNT || e->space) return;
    t = party_start(w, p, e);
    if (!t || t->leader != e->id) { note(p, NOTE_LEADER_ONLY, 0); return; }
    if (party_count(t) >= PARTY_MAX) { note(p, NOTE_PARTY_FULL, 0); return; }
    for (slot = 0; slot < COMPANION_MAX; slot++) if (!w->companions[slot].entity) break;
    if (slot == COMPANION_MAX) return;
    m = entity_make(w, KIND_PLAYER, class_id, 0, e->x + 1.5f, e->z + 1.5f);
    if (!m) return;
    m->minion = slot + 1u; m->owner = e->id;
    memset(&w->companions[slot], 0, sizeof w->companions[slot]);
    w->companions[slot].entity = m->id; w->companions[slot].owner = e->id; w->companions[slot].class_id = (U8)class_id;
    companion_stats(w, m, p); m->health = m->health_max;
    for (i = 0; i < PARTY_MAX; i++) if (!t->members[i]) { t->members[i] = m->id; break; }
    note(p, NOTE_JOINED, 0);
}

static void party_order(World *w, Player *p, Entity *e, const WireAction *a)
{
    switch (a->type)
    {
    case ACT_INVITE: case ACT_DUEL: case ACT_TRADE: case ACT_LODGE_INVITE:
    {
        Entity *o = entity_at(w, a->b);
        Player *q = o ? player_of(w, o) : NULL;
        if (!q || q == p) break;
        if (a->type == ACT_INVITE && (q->party || (p->party && party_count(&w->parties[p->party - 1u]) >= PARTY_MAX))) { note(p, NOTE_PARTY_FULL, 0); break; }
        if (a->type == ACT_DUEL && (e->space || o->space || dist2(e->x, e->z, o->x, o->z) > 30 * 30 || q->duel || p->duel)) break;
        if (a->type == ACT_TRADE && (o->space != e->space || dist2(e->x, e->z, o->x, o->z) > 12 * 12 || q->trade || p->trade)) { note(p, NOTE_TOO_FAR, 0); break; }
        if (a->type == ACT_LODGE_INVITE && (!lodge_of(w, p) || lodge_of(w, q))) { note(p, NOTE_LODGE_NAME, 3); break; }
        q->invite_from = e->id; q->invite_kind = (U8)(a->type == ACT_DUEL ? INVITE_DUEL : a->type == ACT_TRADE ? INVITE_TRADE : a->type == ACT_LODGE_INVITE ? INVITE_LODGE : INVITE_PARTY); q->invite_time = 30;
        note(q, NOTE_INVITED, 0);
        break;
    }
    case ACT_ACCEPT:
    {
        Entity *o = entity_at(w, p->invite_from);
        Player *q = o ? player_of(w, o) : NULL;
        U32 i;
        p->invite_from = 0;
        if (!q) break;
        if (p->invite_kind == INVITE_TRADE) { if (o->space == e->space && dist2(e->x, e->z, o->x, o->z) < 14 * 14 && !p->trade && !q->trade) { trade_begin(p, q); note(p, NOTE_TRADE, 2); note(q, NOTE_TRADE, 2); } break; }
        if (p->invite_kind == INVITE_LODGE) { if (lodge_of(w, q) && !lodge_of(w, p)) { lodge_enter(w, p, lodge_of(w, q), 1); note(q, NOTE_LODGE, 2); } break; }
        if (p->invite_kind) { if (o->space == e->space && !p->duel && !q->duel) { p->duel = o->id; q->duel = e->id; note(p, NOTE_DUEL, 1); note(q, NOTE_DUEL, 1); } break; }
        if (p->party) party_remove(w, e);
        {
            Party *t = party_start(w, q, o);
            if (!t || party_count(t) >= PARTY_MAX) { note(p, NOTE_PARTY_FULL, 0); break; }
            for (i = 0; i < PARTY_MAX; i++) if (!t->members[i]) { t->members[i] = e->id; p->party = q->party; break; }
            for (i = 0; i < PARTY_MAX; i++) { Entity *m = entity_at(w, t->members[i]); if (m && player_of(w, m)) note(player_of(w, m), NOTE_JOINED, 0); }
        }
        break;
    }
    case ACT_DECLINE: p->invite_from = 0; break;
    case ACT_LEAVE:
    {
        Entity *m = entity_at(w, a->b);
        if (m && m->minion && m->owner == e->id) { party_remove(w, m); entity_free(w, m); }
        else party_remove(w, e);
        break;
    }
    case ACT_HIRE: companion_hire(w, p, e, a->a); break;
    default: break;
    }
}

/* Is this spot about to hurt? Looks at the warnings on the ground. */
static Entity *danger_at(World *w, U32 space, F32 x, F32 z)
{
    Entity *near[24];
    U32 n = world_near(w, space, x, z, 26, KIND_BIT(KIND_WARNING), near, 24), i;
    for (i = 0; i < n; i++) if (warning_holds(near[i], x, z)) return near[i];
    return NULL;
}

/* What hired hands and the fighters of the long watch have in common: mending, and coming to blows. */
static void companion_mend(World *w, Entity *e, Companion *c, Entity *hurt)
{
    Caster caster;
    U32 slot;
    caster.self = e; caster.player = NULL; caster.charges = 3;
    if (c->wait_all > 0 || distance(e->x, e->z, hurt->x, hurt->z) >= 30) return;
    slot = hurt->health < hurt->health_max * 0.55f || c->cooldown[2] > 0 ? 1u : 2u;
    c->wait_all = slot == 1u ? 1.9f : 1.2f; c->cooldown[2] = slot == 2u ? 6 : c->cooldown[2];
    e->face = atan2f(hurt->x - e->x, hurt->z - e->z);
    ability_release(w, &caster, c->class_id * ABILITY_SLOTS + slot, hurt, 0, 0);
}
static void companion_strike(World *w, Entity *e, Companion *c, Entity *foe, F32 speed, U32 level)
{
    F32 reach = c->class_id == CLASS_BULWARK || c->class_id == CLASS_ASHBLADE ? 2.6f + foe->size * 0.7f : 16;
    Space s = space_of(w, e->space);
    F32 gap = distance(e->x, e->z, foe->x, foe->z);
    U32 base = c->class_id * ABILITY_SLOTS;
    int busy = foe->mind == MIND_ACT || (foe->player && w->players[foe->player - 1u].cast_time > 0);
    Caster caster;
    caster.self = e; caster.player = NULL; caster.charges = 3;
    if (!space_sees(&s, e->x, e->z, foe->x, foe->z)) reach = 1;
    if (gap > reach) walk_toward(w, e, foe->x, foe->z, speed, reach * 0.8f);
    else { e->vx = e->vz = 0; e->face = atan2f(foe->x - e->x, foe->z - e->z); }
    if (c->wait_all <= 0 && gap <= reach + 0.7f)
    {
        U32 slot = 0;
        F32 wait = 1.35f;
        if (c->class_id == CLASS_BULWARK)
        {
            Entity *victim = entity_at(w, foe->target);
            if (c->cooldown[4] <= 0 && victim != e) { slot = 4; c->cooldown[4] = 9; }
            else if (c->cooldown[5] <= 0 && level >= 8) { slot = 5; c->cooldown[5] = 9; }
            else if (c->cooldown[2] <= 0 && e->health < e->health_max * 0.7f) { slot = 2; c->cooldown[2] = 14; }
            else slot = hash2(w->tick, e->id) & 1u;
        }
        else if (c->class_id == CLASS_ASHBLADE) slot = c->cooldown[1] <= 0 ? 1 : c->cooldown[2] <= 0 && level >= 2 ? 2 : 0;
        else if (c->class_id == CLASS_EMBERWRIGHT) slot = c->cooldown[2] <= 0 && level >= 2 ? 2 : c->cooldown[1] <= 0 ? 1 : 0;
        if (slot == 1 && c->class_id != CLASS_BULWARK) c->cooldown[1] = 6;
        if (slot == 2) c->cooldown[2] = maxf(c->cooldown[2], 9);
        if (c->class_id == CLASS_CHIMEWRIGHT) wait = 1.8f;
        if (busy && (c->class_id == CLASS_ASHBLADE || c->class_id == CLASS_CHIMEWRIGHT) && level >= 8 && c->cooldown[5] <= 0) { slot = 5; c->cooldown[5] = 16; }
        c->wait_all = wait;
        ability_release(w, &caster, base + slot, foe, foe->x, foe->z);
    }
}

static void fighter_tick(World *w, Entity *e);       /* sim_watch.h */
static void companion_tick(World *w, Entity *e)
{
    Companion *c = &w->companions[e->minion - 1u];
    Entity *boss = entity_at(w, e->owner), *foe = NULL, *hurt = NULL, *danger, *near[24];
    Player *p = boss ? player_of(w, boss) : NULL;
    F32 speed = RUN_SPEED * 1.08f * entity_speed_factor(e), gap;
    U32 i, n;
    int fresh;
    Party *t;
    if (e->side) { fighter_tick(w, e); return; }
    if (!p) { entity_free(w, e); return; }
    if (boss->side) { e->vx = e->vz = 0; return; }      /* the long watch is no place for hired hands: they wait where they were left */
    e->think -= TICK_DT; fresh = e->think <= 0;       /* walk_toward asks for a new way by setting think to 0: do not overwrite that */
    for (i = 0; i < ABILITY_SLOTS; i++) c->cooldown[i] = maxf(0, c->cooldown[i] - TICK_DT);
    c->wait_all -= TICK_DT;
    if (!e->alive)
    {   /* gets up once the fight is over */
        if (boss->combat <= 0 && boss->alive && (e->time -= TICK_DT * 3) <= 0) { e->alive = 1; e->state = 0; e->health = e->health_max * 0.6f; e->x = boss->x; e->z = boss->z; }
        if (e->space != boss->space) { e->space = boss->space; e->x = boss->x; e->z = boss->z; }
        return;
    }
    if (e->level != p->hero.level) companion_stats(w, e, p);
    if (e->space != boss->space || dist2(e->x, e->z, boss->x, boss->z) > 45 * 45) { e->space = boss->space; e->x = boss->x + 1.2f; e->z = boss->z + 1.2f; e->think = 0; return; }
    e->state = (U8)((e->combat > 0 ? ES_FIGHT : 0) | (boss->state & ES_RIDE && e->combat <= 0 ? ES_RIDE : 0));
    if (e->state & ES_RIDE) speed *= 1.8f;
    if (e->combat <= 0) e->health = minf(e->health_max, e->health + e->health_max * 0.06f * TICK_DT);
    if (aura_on(e, AURA_STUN)) return;
    t = party_of(w, p);
    /* whom to fight: the leader's target once the fight is on, or whoever is on us */
    if (boss->combat > 0 || e->combat > 0 || (e->space && w->places[e->space].hold))
    {
        foe = entity_at(w, p->target);
        if (foe && (!hostile(w, boss, foe) || foe->space != e->space || (foe->combat <= 0 && !foe->tapped))) foe = NULL;
        n = world_near(w, e->space, boss->x, boss->z, 24, KIND_BIT(KIND_MOB), near, 24);
        for (i = 0; i < n; i++)
        {
            Entity *m = near[i], *victim;
            if (!m->alive || (m->mind != MIND_CHASE && m->mind != MIND_ACT)) continue;
            victim = entity_at(w, m->target);
            if (!victim || (!same_party(w, victim->id, e->id) && victim->kind != KIND_BEACON)) continue;
            if (!foe) foe = m;
            if (c->class_id == CLASS_BULWARK && victim != e && victim->kind == KIND_PLAYER) { foe = m; if (c->cooldown[4] <= 0) break; }     /* a guard goes where it hurts */
        }
    }
    if (c->class_id == CLASS_CHIMEWRIGHT && t)
        for (i = 0; i < PARTY_MAX; i++) { Entity *m = entity_at(w, t->members[i]); if (m && m->alive && m->space == e->space && m->health < m->health_max * 0.82f && (!hurt || m->health / m->health_max < hurt->health / hurt->health_max)) hurt = m; }

    /* out of the fire first: most of the time, and never perfectly */
    danger = danger_at(w, e->space, e->x, e->z);
    if (danger)
    {
        if (danger->time > 0.9f && c->dodge <= 0) c->dodge = rng01(&w->rng) < 0.85f ? 1.2f : -1;
        if (c->dodge > 0)
        {
            F32 best = 0, best_a = 0, a;
            c->dodge -= TICK_DT;
            for (a = 0; a < TAU_F; a += TAU_F / 12)
            {
                F32 r = 2.5f, x, z;
                Space s = space_of(w, e->space);
                for (; r < 10; r += 1.5f)
                {
                    x = e->x + turn_sin(a) * r; z = e->z + turn_cos(a) * r;
                    if (s.dig && dig_solid(s.dig, x, z)) break;
                    if (!danger_at(w, e->space, x, z)) { if (1 / r > best) { best = 1 / r; best_a = a; } break; }
                }
            }
            if (best > 0) { e->path_ok = 1; walk_toward(w, e, e->x + turn_sin(best_a) * 4, e->z + turn_cos(best_a) * 4, speed, 0); e->y = space_height(&(Space){ &w->island, e->space ? &w->places[e->space].dig : NULL }, e->x, e->z); return; }
        }
    }
    else c->dodge = 0;

    if (hurt) companion_mend(w, e, c, hurt);
    if (foe) companion_strike(w, e, c, foe, speed, p->hero.level);
    else
    {   /* stroll along behind */
        F32 a = boss->face + PI_F + ((F32)(e->minion % 3u) - 1.0f) * 0.9f, gx = boss->x + turn_sin(a) * 3.2f, gz = boss->z + turn_cos(a) * 3.2f;
        gap = distance(e->x, e->z, gx, gz);
        if (gap > 1.8f || (e->vx != 0 && gap > 0.6f)) walk_toward(w, e, gx, gz, minf(speed * 1.2f, maxf(3, gap * 2.2f)), 0.5f);
        else e->vx = e->vz = 0;
    }
    { Space s = space_of(w, e->space); e->y = space_height(&s, e->x, e->z); if (!s.dig && e->y < WATER_Y - 1.15f) { e->y = WATER_Y - 1.15f; e->state |= ES_SWIM; } }
    if (fresh) e->think = 0.4f;
}
