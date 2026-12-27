/* sim_foes.h - creatures: what they notice, how they move, and the warnings they give. Part of sim.c. */

#define SEAT_COUNT 6u

static int place_has_omen(const World *w, U32 space, U32 omen)
{
    const Place *p = &w->places[space];
    return space && (p->omens[0] == omen + 1u || p->omens[1] == omen + 1u || p->omens[2] == omen + 1u);
}

static Entity *mob_make(World *w, U32 type, U32 level, U32 space, F32 x, F32 z)
{
    const MobInfo *info = &MOBS[type];
    Entity *e = entity_make(w, KIND_MOB, type, space, x, z);
    F32 health = info->health, damage = info->damage;
    if (!e) return NULL;
    e->level = (U8)minu(level, 99);
    e->size = info->size;
    e->face = rng_range(&w->rng, -PI_F, PI_F);
    if (level > LEVEL_MAX) { health *= powf(1.06f, (F32)(level - LEVEL_MAX)); damage *= powf(1.03f, (F32)(level - LEVEL_MAX)); }
    if (space)
    {   /* descents grow with the company and with depth */
        Place *p = &w->places[space];
        health *= 0.5f + 0.5f * (F32)maxu(1, p->size); damage *= 0.68f + 0.08f * (F32)minu(maxu(1, p->size), 4);
        if (p->depth > 1u) { health *= 1.2f * powf(w->rules.depth_health, (F32)(p->depth - 1u)); damage *= 1.1f * powf(w->rules.depth_damage, (F32)(p->depth - 1u)); }
        if ((info->flags & MF_BOSS) && place_has_omen(w, space, OMEN_IRON)) health *= 1.5f;
    }
    e->health = e->health_max = foe_health(e->level) * health * w->rules.foe_health;
    e->might = foe_might(e->level) * damage * w->rules.foe_damage;
    e->move_wait = rng_range(&w->rng, 3, 6);
    e->wait = rng_range(&w->rng, 0, 6);
    e->think = rng_range(&w->rng, 0, 0.3f);
    if (!space && !(info->flags & (MF_ELITE | MF_HUSH)) && rng01(&w->rng) < 0.035f)
    {   /* a gleaming one: tougher, and worth it */
        e->flags |= 1; e->health = e->health_max *= 3.2f; e->might *= 1.35f; e->size *= 1.3f;
    }
    return e;
}

/* ---- warnings: shapes on the ground that hurt when they are full ---- */
static Entity *warning_make(World *w, Entity *owner, U32 shape, F32 x, F32 z, F32 face, F32 radius, F32 width, F32 time, F32 power)
{
    Entity *e = entity_make(w, KIND_WARNING, shape, owner->space, x, z);
    if (!e) return NULL;
    e->face = face; e->radius = radius; e->width = width; e->time = e->total = time; e->power = power; e->source = owner->id;
    e->target = owner->act_stage;       /* which cast it belongs to; unused on the wire */
    return e;
}
static int warning_holds(const Entity *e, F32 x, F32 z)
{
    F32 dx = x - e->x, dz = z - e->z, d = sqrtf(dx * dx + dz * dz);
    switch (e->type)
    {
    case SHAPE_DISC:  return d < e->radius;
    case SHAPE_DONUT: return d < e->radius && d > e->width;
    case SHAPE_WEDGE: return d < e->radius && (d < 1.0f || fabsf(angle_wrap(atan2f(dx, dz) - e->face)) < e->width);
    default:
    {   /* strip: starts at its place and runs ahead */
        F32 along = dx * turn_sin(e->face) + dz * turn_cos(e->face), side = dx * turn_cos(e->face) - dz * turn_sin(e->face);
        return along > -0.5f && along < e->radius && fabsf(side) < e->width;
    }
    }
}
static void warning_burst(World *w, Entity *e)
{
    Entity *near[64], *owner = entity_at(w, e->source);
    U32 n = world_near(w, e->space, e->x, e->z, e->radius + 1, KIND_BIT(KIND_PLAYER) | KIND_BIT(KIND_BEACON), near, 64), i;
    event_near(w, e, EV_BLAST, 200u + e->type, 0, e->source, wire_point(e->x, e->z), (S32)(e->radius * 100));
    for (i = 0; i < n; i++) if (near[i]->alive && warning_holds(e, near[i]->x, near[i]->z))
    {
        F32 hurt = near[i]->minion ? 0.6f : 1.0f;
        harm(w, owner, near[i], e->power * hurt, 253, HF_WARNED | HF_NO_CRIT, 0);
    }
}

/* ---- finding the way in a descent ---- */
static int dig_step_toward(const Dig *d, F32 x, F32 z, F32 goal_x, F32 goal_z, F32 *out_x, F32 *out_z)
{
    static const S32 sx[4] = { 1, 0, -1, 0 }, sz[4] = { 0, 1, 0, -1 };
    U16 queue[DIG_N * DIG_N];
    U8 seen[DIG_N][DIG_N];
    U32 head = 0, tail = 0, cx = (U32)clampf(x / DIG_CELL, 0, DIG_N - 1), cz = (U32)clampf(z / DIG_CELL, 0, DIG_N - 1);
    U32 gx = (U32)clampf(goal_x / DIG_CELL, 0, DIG_N - 1), gz = (U32)clampf(goal_z / DIG_CELL, 0, DIG_N - 1), k;
    if ((cx == gx && cz == gz) || !d->open[gz][gx]) { *out_x = goal_x; *out_z = goal_z; return 1; }
    memset(seen, 0, sizeof seen);
    seen[gz][gx] = 1; queue[tail++] = (U16)(gz * DIG_N + gx);
    while (head < tail)     /* outward from the goal; the first cell that touches us is the way */
    {
        U32 qx = queue[head] % DIG_N, qz = queue[head] / DIG_N;
        head++;
        for (k = 0; k < 4u; k++)
        {
            U32 nx = qx + (U32)sx[k], nz = qz + (U32)sz[k];
            if (nx >= DIG_N || nz >= DIG_N || seen[nz][nx]) continue;
            if (nx == cx && nz == cz) { *out_x = ((F32)qx + 0.5f) * DIG_CELL; *out_z = ((F32)qz + 0.5f) * DIG_CELL; return 1; }
            if (!d->open[nz][nx]) continue;
            seen[nz][nx] = 1; queue[tail++] = (U16)(nz * DIG_N + nx);
        }
    }
    return 0;
}

/* One step toward a point, around walls and each other. */
static void walk_toward(World *w, Entity *e, F32 x, F32 z, F32 speed, F32 stop)
{
    Space s = space_of(w, e->space);
    F32 gx = x, gz = z, dx, dz, d, nx, nz, push_x = 0, push_z = 0, radius = 0.35f + 0.35f * e->size;
    Entity *near[10];
    U32 n, i;
    if (radius > 1.3f) radius = 1.3f;
    if (dist2(e->x, e->z, x, z) <= stop * stop) { e->vx = e->vz = 0; return; }
    if (s.dig)
    {
        if (e->think <= 0) { e->path_ok = (U8)space_sees(&s, e->x, e->z, x, z); if (!e->path_ok) dig_step_toward(s.dig, e->x, e->z, x, z, &e->path_x, &e->path_z); }
        if (!e->path_ok) { gx = e->path_x; gz = e->path_z; if (dist2(e->x, e->z, gx, gz) < 0.6f) e->think = 0; }
    }
    dx = gx - e->x; dz = gz - e->z; d = sqrtf(dx * dx + dz * dz) + 0.001f;
    n = world_near(w, e->space, e->x, e->z, 1.2f + e->size, KIND_BIT(KIND_MOB), near, 10);
    for (i = 0; i < n; i++) if (near[i] != e)
    {
        F32 ox = e->x - near[i]->x, oz = e->z - near[i]->z, o = sqrtf(ox * ox + oz * oz) + 0.01f, room = 0.6f * (e->size + near[i]->size);
        if (o < room) { push_x += ox / o * (room - o); push_z += oz / o * (room - o); }
    }
    e->vx = dx / d * speed + push_x * 3; e->vz = dz / d * speed + push_z * 3;
    nx = e->x + e->vx * TICK_DT; nz = e->z + e->vz * TICK_DT;
    space_push_out(&s, &nx, &nz, radius);
    if (s.dig && dig_solid(s.dig, nx, nz)) return;
    if (!s.dig && space_height(&s, nx, nz) < -1.8f && MOBS[e->type].rig != RIG_FLOATER && MOBS[e->type].rig != RIG_MOTH) return;
    e->x = nx; e->z = nz;
    e->face = atan2f(dx, dz);
}

static Entity *mob_pick_target(World *w, Entity *e)
{
    U32 i;
    Entity *best = NULL;
    F32 top = 0;
    for (i = 0; i < THREAT_SLOTS; i++)
    {
        Entity *who;
        if (!e->threat[i].who) continue;
        who = entity_at(w, e->threat[i].who);
        if (!who || !who->alive || who->space != e->space || dist2(who->x, who->z, e->x, e->z) > 70 * 70) { e->threat[i].who = 0; e->threat[i].amount = 0; continue; }
        /* stick to the present target unless somebody is clearly louder */
        if (e->threat[i].amount * (who->id == e->target ? 1.25f : 1.0f) > top) { top = e->threat[i].amount * (who->id == e->target ? 1.25f : 1.0f); best = who; }
    }
    return best;
}

static void mob_notice(World *w, Entity *e)
{
    const MobInfo *info = &MOBS[e->type];
    Entity *near[24], *best = NULL;
    F32 best_d = 1e9f, sight = (info->flags & (MF_BOSS | MF_WORLD)) ? 17.0f : info->flags & MF_HUSH ? 60.0f : 11.5f;
    Space s = space_of(w, e->space);
    U32 n, i;
    if (!(info->flags & MF_HOSTILE)) return;
    if (place_has_omen(w, e->space, OMEN_FOG)) sight *= 0.7f;
    n = world_near(w, e->space, e->x, e->z, sight, KIND_BIT(KIND_PLAYER) | (info->flags & MF_HUSH ? KIND_BIT(KIND_BEACON) : 0u), near, 24);
    for (i = 0; i < n; i++)
    {
        F32 d = distance(e->x, e->z, near[i]->x, near[i]->z), reach = sight;
        if (!near[i]->alive) continue;
        if (near[i]->kind == KIND_PLAYER && !e->space && !(info->flags & MF_HUSH) && near[i]->level > e->level + 4u) reach *= 0.45f;     /* they know better */
        if (near[i]->state & ES_RIDE) reach *= 0.6f;
        if (d < reach && d < best_d && space_sees(&s, e->x, e->z, near[i]->x, near[i]->z)) { best_d = d; best = near[i]; }
    }
    if (best)
    {
        e->mind = MIND_CHASE; e->target = best->id; e->fight_time = 0; threat_add(e, best->id, 1);
        if (info->flags & MF_PACK)
        {   /* and tells its friends */
            Entity *friends[12];
            n = world_near(w, e->space, e->x, e->z, 9, KIND_BIT(KIND_MOB), friends, 12);
            for (i = 0; i < n; i++) if (friends[i] != e && friends[i]->mind == MIND_IDLE && (MOBS[friends[i]->type].flags & MF_PACK))
            { friends[i]->mind = MIND_CHASE; friends[i]->target = best->id; friends[i]->fight_time = 0; threat_add(friends[i], best->id, 1); }
        }
    }
}

/* Starts one of the creature's special moves: it stands still while the warning fills. */
static void mob_move_begin(World *w, Entity *e, Entity *target)
{
    const MobInfo *info = &MOBS[e->type];
    U32 count = 0, move, i, repeat = 1u + (U32)(place_has_omen(w, e->space, OMEN_ECHO) && (info->flags & MF_ELITE));
    F32 power = e->might * 2.1f, wind = info->flags & (MF_BOSS | MF_WORLD) ? 1.7f : 1.45f, reach = 0.6f + e->size * 1.0f, angle = atan2f(target->x - e->x, target->z - e->z);
    int hard = e->space && w->places[e->space].depth >= 5, big = (info->flags & (MF_BOSS | MF_WORLD)) != 0;
    while (count < 4u && info->moves[count]) count++;
    if (!count) return;
    move = info->moves[e->move_index++ % count];
    if (place_has_omen(w, e->space, OMEN_SWIFT)) wind *= 0.8f;
    e->act_move = (U8)move; e->act_stage = (U8)(1u + (e->act_stage + 1u) % 8u); e->act_total = e->act_time = wind;
    e->mind = MIND_ACT; e->face = angle; e->aim_x = target->x; e->aim_z = target->z; e->echo = (U8)(repeat - 1u);
    entity_act(e, move == MOVE_SLAM || move == MOVE_RING ? ACTION_SLAM : ACTION_CAST);
    switch (move)
    {
    case MOVE_SLAM: warning_make(w, e, SHAPE_DISC, e->x + turn_sin(angle) * reach, e->z + turn_cos(angle) * reach, 0, 3.2f + e->size * 1.5f, 0, wind, power * 1.2f); break;
    case MOVE_CONE: warning_make(w, e, SHAPE_WEDGE, e->x, e->z, angle, 5.0f + e->size * 2.6f, big ? 0.9f : 0.65f, wind, power); break;
    case MOVE_LINE:
        warning_make(w, e, SHAPE_STRIP, e->x, e->z, angle, 15.0f + e->size * 3, 1.1f + e->size * 0.4f, wind, power * 1.1f);
        if (big) { warning_make(w, e, SHAPE_STRIP, e->x, e->z, angle + 0.6f, 22, 1.8f, wind + 0.35f, power); warning_make(w, e, SHAPE_STRIP, e->x, e->z, angle - 0.6f, 22, 1.8f, wind + 0.35f, power); }
        break;
    case MOVE_RAIN:
    {
        Entity *near[12];
        U32 n = world_near(w, e->space, e->x, e->z, 28, KIND_BIT(KIND_PLAYER), near, 12), drops = big ? minu(3u + 2u * n, 12u) : 1u;
        for (i = 0; i < drops; i++)
        {
            Entity *on = n ? near[i % n] : target;
            F32 a = rng_range(&w->rng, -PI_F, PI_F), r = i < n || !big ? 0 : rng_range(&w->rng, 3, 8);
            warning_make(w, e, SHAPE_DISC, on->x + turn_sin(a) * r, on->z + turn_cos(a) * r, 0, big ? 3.6f : 3.0f, 0, wind + 0.25f * (F32)(i / maxu(1, n)), power);
        }
        break;
    }
    case MOVE_RING:
        if (big && (e->moves_done & 1u)) warning_make(w, e, SHAPE_DONUT, e->x, e->z, 0, 15, 4.6f, wind + 0.4f, power * 1.3f);      /* stay close this time */
        else warning_make(w, e, SHAPE_DISC, e->x, e->z, 0, 4.2f + e->size * 1.9f, 0, wind, power);
        break;
    case MOVE_CROSS:
        for (i = 0; i < (hard ? 6u : 4u); i++) warning_make(w, e, SHAPE_STRIP, e->x, e->z, angle + (F32)i * TAU_F / (hard ? 6.0f : 4.0f), 26, 1.9f, wind + 0.2f, power);
        break;
    case MOVE_GAZE: warning_make(w, e, SHAPE_WEDGE, e->x, e->z, angle, 24, 0.42f, wind + 0.3f, power * 1.4f); break;
    case MOVE_LEAP: warning_make(w, e, SHAPE_DISC, target->x, target->z, 0, 2.2f + e->size * 1.2f, 0, wind * 0.85f, power); e->act_total = e->act_time = wind * 0.85f; break;
    case MOVE_VOLLEY:
        for (i = 0; i < (big ? 5u : 3u); i++) warning_make(w, e, SHAPE_STRIP, e->x, e->z, angle + ((F32)i - (big ? 2.0f : 1.0f)) * 0.32f, 20, 0.85f, wind, power * 0.9f);
        break;
    default: break;
    }
}
static void mob_move_end(World *w, Entity *e)
{
    const MobInfo *info = &MOBS[e->type];
    U32 i;
    e->moves_done++;
    e->move_wait = (info->flags & (MF_BOSS | MF_WORLD)) ? rng_range(&w->rng, 3.0f, 4.6f) : rng_range(&w->rng, 6.5f, 10);
    if (e->health < e->health_max * 0.35f && (info->flags & MF_ELITE)) e->move_wait *= 0.7f;
    e->mind = MIND_CHASE;
    if (e->act_move == MOVE_SUMMON)
    {
        Entity *near[32];
        U32 n = world_near(w, e->space, e->x, e->z, 30, KIND_BIT(KIND_MOB), near, 32), alike = 0;
        for (i = 0; i < n; i++) if (near[i]->type == info->summon && near[i] != e) alike++;
        for (i = 0; i < 3u && alike + i < 7u; i++)
        {
            F32 a = rng_range(&w->rng, -PI_F, PI_F);
            Space s = space_of(w, e->space);
            F32 x = e->x + turn_sin(a) * 4, z = e->z + turn_cos(a) * 4;
            Entity *m;
            if (s.dig && dig_solid(s.dig, x, z)) { x = e->x; z = e->z; }
            m = mob_make(w, info->summon, e->level, e->space, x, z);
            if (!m) break;
            m->health = m->health_max *= 0.45f; m->mind = MIND_CHASE; m->target = e->target; m->flags |= 2; threat_add(m, e->target, 5);
            m->owner = e->id;
        }
    }
    else if (e->act_move == MOVE_MEND)
    {
        Entity *near[8];
        U32 n = world_near(w, e->space, e->x, e->z, 14, KIND_BIT(KIND_MOB), near, 8);
        for (i = 0; i < n; i++) mend(w, NULL, near[i], near[i]->health_max * 0.15f, 252, 0);
    }
    else if (e->act_move == MOVE_LEAP)
    {
        Space s = space_of(w, e->space);
        F32 x = e->aim_x, z = e->aim_z;
        space_push_out(&s, &x, &z, 0.8f);
        if (!s.dig || !dig_solid(s.dig, x, z)) { e->x = x; e->z = z; }
        entity_act(e, ACTION_LEAP);
    }
    if (e->echo && e->alive)
    {   /* the same warnings once more, where people are now */
        Entity *target = entity_at(w, e->target);
        if (target && target->alive) { e->move_index--; e->move_wait = 0; mob_move_begin(w, e, target); e->echo = 0; }
    }
}

static void mob_reset(Entity *e)
{
    U32 i;
    for (i = 0; i < THREAT_SLOTS; i++) { e->threat[i].who = 0; e->threat[i].amount = 0; }
    for (i = 0; i < AURA_SLOTS; i++) e->auras[i].time = 0;
    e->tapped = 0; e->target = 0; e->shield = 0; e->moves_done = 0;
}

static void mob_tick(World *w, Entity *e)
{
    const MobInfo *info = &MOBS[e->type];
    Entity *target = entity_at(w, e->target);
    F32 speed = info->speed * entity_speed_factor(e) * (place_has_omen(w, e->space, OMEN_SWIFT) ? 1.25f : 1.0f), leash = info->flags & MF_WORLD ? 60.0f : 42.0f;
    Space s = space_of(w, e->space);
    e->think -= TICK_DT;
    e->swing -= TICK_DT; e->move_wait -= TICK_DT;
    e->vx = e->vz = 0;
    if (aura_on(e, AURA_STUN)) { return; }
    if (place_has_omen(w, e->space, OMEN_FERVOR) && e->health < e->health_max / 3 && !aura_on(e, AURA_RAGE)) aura_put(w, e, AURA_RAGE, 60, 0, e->id);
    switch (e->mind)
    {
    case MIND_IDLE:
        if (e->think <= 0) mob_notice(w, e);
        e->wait -= TICK_DT;
        if (e->wait <= 0 && e->wait > -2.5f && !(info->flags & MF_BOSS))
        {   /* stroll near home */
            if (e->wait + TICK_DT > 0) { F32 a = rng_range(&w->rng, -PI_F, PI_F), r = rng_range(&w->rng, 1, info->flags & MF_WORLD ? 26 : 6); e->aim_x = e->home_x + turn_sin(a) * r; e->aim_z = e->home_z + turn_cos(a) * r; }
            walk_toward(w, e, e->aim_x, e->aim_z, speed * 0.35f, 0.5f);
        }
        else if (e->wait <= -2.5f) e->wait = rng_range(&w->rng, 2, 8);
        if (e->health < e->health_max) e->health = minf(e->health_max, e->health + e->health_max * 0.1f * TICK_DT);
        break;
    case MIND_RETURN:
        walk_toward(w, e, e->home_x, e->home_z, info->speed * 2.0f, 1);
        e->health = minf(e->health_max, e->health + e->health_max * 0.5f * TICK_DT);
        e->fight_time += TICK_DT;
        if (dist2(e->x, e->z, e->home_x, e->home_z) < 2.5f || e->fight_time > 12)
        {
            if (e->fight_time > 12) { e->x = e->home_x; e->z = e->home_z; }
            e->mind = MIND_IDLE; e->health = e->health_max; e->wait = 2;
        }
        break;
    case MIND_ACT:
        e->act_time -= TICK_DT;
        if (e->act_stage == 9) { e->mind = MIND_CHASE; break; }
        if (e->act_time <= 0) mob_move_end(w, e);
        break;
    default:
    {
        F32 d, reach;
        e->fight_time += TICK_DT;
        if (e->think <= 0 || !target || !target->alive || target->space != e->space)
        {
            target = mob_pick_target(w, e);
            e->target = target ? target->id : 0;
        }
        if (!target || (!e->space && !(info->flags & MF_HUSH) && dist2(e->x, e->z, e->home_x, e->home_z) > leash * leash))
        {
            if (info->flags & MF_HUSH) { mob_reset(e); e->mind = MIND_IDLE; break; }
            mob_reset(e); e->mind = MIND_RETURN; e->fight_time = 0;
            break;
        }
        d = distance(e->x, e->z, target->x, target->z);
        reach = info->range + (info->flags & MF_RANGED ? 0 : (e->size - 1) * 0.6f) + (target->kind == KIND_BEACON ? 2.6f : 0);
        if ((info->flags & MF_RANGED) && !space_sees(&s, e->x, e->z, target->x, target->z)) reach = 2.5f;
        if (e->move_wait <= 0 && info->moves[0] && !aura_on(e, AURA_SILENCE) && d < (info->flags & MF_RANGED ? 20 : 9 + e->size) && target->kind == KIND_PLAYER && space_sees(&s, e->x, e->z, target->x, target->z))
        { mob_move_begin(w, e, target); break; }
        if (d > reach) walk_toward(w, e, target->x, target->z, speed, reach * 0.8f);
        else
        {
            e->face = atan2f(target->x - e->x, target->z - e->z);
            if ((info->flags & MF_RANGED) && d < 5 && speed > 0 && !(info->flags & MF_BOSS)) walk_toward(w, e, e->x * 2 - target->x, e->z * 2 - target->z, speed * 0.6f, 0);
            if (e->swing <= 0)
            {
                F32 pace = place_has_omen(w, e->space, OMEN_SWIFT) ? 1.6f : 2.0f;
                e->swing = pace;
                entity_act(e, info->flags & MF_RANGED ? ACTION_CAST : ACTION_SWING);
                if (info->flags & MF_RANGED)
                {
                    F32 fly = d / 20.0f;
                    event_near(w, e, EV_BOLT, 254, 0, e->id, target->id, (S32)(fly * 1000));
                    pending_add(w, fly, e, target, 254, e->might * 0.9f, 0);
                }
                else harm(w, e, target, e->might, 255, 0, 0);
            }
        }
        if (e->think <= 0 && !s.dig) { F32 y = 0; (void)y; }
        break;
    }
    }
    if (e->think <= 0) e->think = 0.35f;
    e->y = space_height(&s, e->x, e->z);
    if (!s.dig && e->y < WATER_Y - 0.4f) e->y = info->rig == RIG_FLOATER || info->rig == RIG_MOTH ? WATER_Y : maxf(e->y, WATER_Y - 1.0f);
}

/* ---- spawns ---- */
static void spawn_add(World *w, U32 kind, U32 type, U32 zone, U32 level, F32 x, F32 z)
{
    Spawn *s;
    if (w->spawn_count == SPAWN_MAX) return;
    s = &w->spawns[w->spawn_count++];
    s->x = x; s->z = z; s->kind = (U8)kind; s->type = (U8)type; s->zone = (U8)zone; s->level = (U8)level; s->wait = 0; s->entity = 0;
}
static int spawn_spot_ok(const World *w, F32 x, F32 z, F32 clear)
{
    U32 i, at;
    if (x < 40 || z < 40 || x > ISLAND_SIZE - 40 || z > ISLAND_SIZE - 40) return 0;
    if (island_height(&w->island, x, z) < 0.6f) return 0;
    at = (U32)(z / GRID_STEP) * GRID_N + (U32)(x / GRID_STEP);
    if (w->island.road[at] > 60u && clear > 0) return 0;
    if (fabsf(island_height(&w->island, x + 1.5f, z) - island_height(&w->island, x - 1.5f, z)) > 3.2f) return 0;
    for (i = 0; i < PLACE_COUNT; i++)
        if ((PLACES[i].kind == PLACE_TOWN || PLACES[i].kind == PLACE_CAMP || PLACES[i].kind == PLACE_DESCENT || PLACES[i].kind == PLACE_TOWER || PLACES[i].kind == PLACE_BEACON) &&
            dist2(x, z, PLACES[i].x, PLACES[i].z) < (PLACES[i].radius + clear) * (PLACES[i].radius + clear)) return 0;
    return 1;
}
static void spawns_make(World *w)
{
    static const struct { U8 mob, at; U8 count; F32 spread; } camps[] = {
        { MOB_SNUFFER, AT_SNUFFER_CAMP, 14, 34 }, { MOB_SNUFFER_MAGE, AT_SNUFFER_CAMP, 7, 26 }, { MOB_WISP, AT_OLDSTONES, 8, 46 },
        { MOB_MOTH, AT_MOTHWOOD, 12, 44 }, { MOB_SALTWALKER, AT_WRECKS, 14, 50 }, { MOB_GULLWRAITH, AT_WRECKS, 8, 56 },
        { MOB_CHOIRLESS, AT_CHAPEL, 11, 46 }, { MOB_RINGER, AT_CHAPEL, 6, 40 }, { MOB_SOOTGIANT, AT_FORGE, 7, 46 }, { MOB_HOUND, AT_FORGE, 8, 40 },
    };
    U32 state = 12345u, i, k, cx, cz;
    /* people */
    for (i = 0; i < PERSON_COUNT; i++) spawn_add(w, KIND_PERSON, i, PLACES[PEOPLE[i].place].zone, 1, PLACES[PEOPLE[i].place].x + PEOPLE[i].dx, PLACES[PEOPLE[i].place].z + PEOPLE[i].dz);
    /* where stories happen */
    for (i = 0; i < COUNT_OF(camps); i++) for (k = 0; k < camps[i].count; k++)
    {
        const PlaceInfo *p = &PLACES[camps[i].at];
        F32 a = rng_range(&state, -PI_F, PI_F), r = 4 + sqrtf(rng01(&state)) * camps[i].spread;
        F32 x = p->x + turn_sin(a) * r, z = p->z + turn_cos(a) * r;
        if (spawn_spot_ok(w, x, z, 0)) spawn_add(w, KIND_MOB, camps[i].mob, p->zone, MOBS[camps[i].mob].level + rng_below(&state, 2), x, z);
    }
    /* the wild: one try for every 22 m square, thicker away from lamps */
    for (cz = 0; cz < 70u; cz++) for (cx = 0; cx < 70u; cx++)
    {
        F32 x = ((F32)cx + rng01(&state)) * 22, z = ((F32)cz + rng01(&state)) * 22, roll = rng01(&state);
        U32 zone, type, group, level;
        if (!spawn_spot_ok(w, x, z, 14)) continue;
        zone = island_zone(x, z);
        if (roll < 0.13f)
        {
            spawn_add(w, KIND_NODE, zone == ZONE_SALT || zone == ZONE_CINDER || roll < 0.05f ? NODE_ORE : NODE_BLOOM, zone, 1, x, z);
            continue;
        }
        if (roll < 0.142f) { spawn_add(w, KIND_CHEST, 0, zone, ZONES[zone].level_lo + 2u, x, z); continue; }
        if (roll < 0.58f) continue;
        {
            static const U8 wild[ZONE_COUNT][4] = {
                { MOB_BOAR, MOB_HARE, MOB_WISP, MOB_BOAR }, { MOB_SPORELING, MOB_MOTH, MOB_STALKER, MOB_BRIARBACK },
                { MOB_CRAB, MOB_CRAB, MOB_SALTWALKER, MOB_GULLWRAITH }, { MOB_EEL, MOB_RINGER, MOB_EEL, MOB_CHOIRLESS }, { MOB_HOUND, MOB_EMBERLING, MOB_SOOTGIANT, MOB_EMBERLING },
            };
            type = wild[zone][rng_below(&state, 4)];
            /* close to the first town only what a first-timer can handle */
            if (zone == ZONE_MOOR && dist2(x, z, PLACES[0].x, PLACES[0].z) < 105 * 105) type = roll < 0.75f ? MOB_BOAR : MOB_HARE;
            if (type == MOB_STALKER && dist2(x, z, PLACES[AT_BRIARHOLD].x, PLACES[AT_BRIARHOLD].z) < 80 * 80) type = MOB_SPORELING;
        }
        group = type == MOB_SPORELING ? 3u : type == MOB_HOUND ? 2u : type == MOB_BRIARBACK || type == MOB_SOOTGIANT ? 1u : 1u + rng_below(&state, 2);
        level = MOBS[type].level;
        for (k = 0; k < group; k++) spawn_add(w, KIND_MOB, type, zone, level + rng_below(&state, 2), x + 2.6f * (F32)k, z + 1.7f * (F32)(k & 1u));
    }
}
static void spawns_tick(World *w)
{
    U32 i;
    /* a slice each tick; everything is visited once a second */
    for (i = w->tick % TICK_HZ; i < w->spawn_count; i += TICK_HZ)
    {
        Spawn *s = &w->spawns[i];
        Entity *e;
        if (entity_at(w, s->entity)) continue;
        s->wait -= 1;
        if (s->wait > 0) continue;
        e = s->kind == KIND_MOB ? mob_make(w, s->type, s->level, 0, s->x, s->z) : entity_make(w, s->kind, s->type, 0, s->x, s->z);
        if (!e) continue;
        e->spawn = (U16)(i + 1u); e->level = s->level;
        if (s->kind == KIND_PERSON) { e->face = atan2f(PLACES[PEOPLE[s->type].place].x - e->x, PLACES[PEOPLE[s->type].place].z - e->z) + PI_F; if (PEOPLE[s->type].dz > 0) e->face = 0; if (s->type == WHO_WICK) e->size = 0.65f; }
        s->entity = e->id;
    }
}
