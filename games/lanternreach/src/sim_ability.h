/* sim_ability.h - what heroes and their companions do on purpose. Part of sim.c. */

/* The parts of a caster that an ability reads: a player's or a companion's. */
typedef struct { Entity *self; Player *player; U32 charges; } Caster;

static const TalentInfo *talent_taken(const Player *p, U32 kind, U32 ability)
{
    U32 row;
    if (!p) return NULL;
    for (row = 0; row < TALENT_ROWS; row++)
    {
        const TalentInfo *t;
        if (!p->hero.talents[row]) continue;
        t = &TALENTS[p->hero.class_id][row][(p->hero.talents[row] - 1u) % TALENT_CHOICES];
        if (t->kind == kind && (ability == 255u || t->ability == ability)) return t;
    }
    return NULL;
}
static F32 ability_cooldown(const Player *p, const AbilityInfo *a, U32 slot)
{
    const TalentInfo *t = talent_taken(p, TALENT_COOLDOWN, slot);
    return a->cooldown * (t ? t->value : 1.0f);
}
static F32 haste_factor(const Entity *e) { return 1.0f / ((1.0f + e->haste) * (aura_on(e, AURA_HASTE) ? 1.25f : 1.0f)); }

static void ability_harm(World *w, Caster *c, U32 index, Entity *foe, F32 power)
{
    const AbilityInfo *a = &ABILITIES[index];
    U32 slot = index % ABILITY_SLOTS, flags = 0;
    const TalentInfo *t = talent_taken(c->player, TALENT_POWER, slot);
    F32 might = c->self->might, amount;
    if (t) power *= 1.0f + t->value;
    if (aura_on(c->self, AURA_CRIT_NEXT) && a->shape != SHAPE_LEAP) { flags |= HF_CRIT; aura_drop(c->self, AURA_CRIT_NEXT); }
    amount = might * power;
    if (amount > 0) harm(w, c->self, foe, amount, index, flags, a->threat);
    if (!foe->alive) return;
    if (a->aura && a->shape != SHAPE_SELF && a->aura != AURA_CRIT_NEXT)
    {
        const TalentInfo *longer = talent_taken(c->player, TALENT_AURA_TIME, slot);
        aura_put(w, foe, a->aura, a->aura_time * (longer ? longer->value : 1.0f), a->aura_power * might, c->self->id);
        if (a->aura == AURA_STUN || a->aura == AURA_SILENCE) foe->act_time = 0;
    }
    if (a->flags & AF_TAUNT)
    {
        U32 i; F32 top = 0;
        for (i = 0; i < THREAT_SLOTS; i++) top = maxf(top, foe->threat[i].amount);
        threat_add(foe, c->self->id, top * 1.2f + might * 6.0f);
        foe->target = c->self->id;
        if (foe->mind == MIND_IDLE) { foe->mind = MIND_CHASE; foe->fight_time = 0; }
    }
    if ((a->flags & AF_INTERRUPT) && foe->mind == MIND_ACT)
    {
        foe->act_time = 0; foe->mind = MIND_CHASE; foe->move_wait = maxf(foe->move_wait, 4);
        foe->act_stage = 9;       /* tells its warnings to vanish */
    }
}

/* Applies an ability where it lands. `power` already counts spent charges. */
static void ability_land(World *w, Caster *c, U32 index, Entity *target, F32 x, F32 z, F32 power, F32 heal)
{
    const AbilityInfo *a = &ABILITIES[index];
    Entity *self = c->self, *near[48];
    U32 slot = index % ABILITY_SLOTS, n, i;
    const TalentInfo *splash = talent_taken(c->player, TALENT_SPLASH, slot);
    Space s = space_of(w, self->space);
    switch (a->shape)
    {
    case SHAPE_FOE: case SHAPE_BOLT: case SHAPE_LEAP:
        if (!target || !hostile(w, self, target)) return;
        ability_harm(w, c, index, target, power);
        if (splash || (aura_on(self, AURA_FRENZY) && power > 0))
        {
            F32 share = aura_on(self, AURA_FRENZY) ? 0.7f : splash->value;
            n = world_near(w, target->space, target->x, target->z, 6, FIGHTERS, near, 48);
            for (i = 0; i < n; i++) if (near[i] != target && hostile(w, self, near[i])) ability_harm(w, c, index, near[i], power * share);
        }
        break;
    case SHAPE_CONE: case SHAPE_AROUND: case SHAPE_GROUND:
    {
        F32 reach = a->shape == SHAPE_CONE ? a->range : a->radius;
        n = world_near(w, self->space, x, z, reach, FIGHTERS, near, 48);
        for (i = 0; i < n; i++)
        {
            Entity *e = near[i];
            if (a->shape == SHAPE_CONE && fabsf(angle_wrap(atan2f(e->x - x, e->z - z) - self->face)) > a->radius && dist2(e->x, e->z, x, z) > 2.5f) continue;
            if (!space_sees(&s, self->x, self->z, e->x, e->z)) continue;
            if (hostile(w, self, e)) ability_harm(w, c, index, e, power);
            else if (heal > 0 && e->alive && e->kind == KIND_PLAYER && (same_party(w, self->id, e->id) || self->combat <= 0 || e->combat > 0)) mend(w, self, e, self->might * heal, index, 0);
        }
        if (index == 18u || index == 23u) patch_make(w, self, x, z, a->radius, a->aura_time, self->might * a->aura_power, index == 23u ? 2 : 1);
        event_near(w, self, EV_BLAST, index, 0, self->id, wire_point(x, z), (S32)(reach * 100));
        break;
    }
    case SHAPE_FRIEND:
        if (!target) return;
        if (heal > 0) { const TalentInfo *t = talent_taken(c->player, TALENT_POWER, slot); mend(w, self, target, self->might * heal * (t ? 1.0f + t->value : 1.0f), index, 0); }
        if (a->aura) { const TalentInfo *longer = talent_taken(c->player, TALENT_AURA_TIME, slot); aura_put(w, target, a->aura, a->aura_time * (longer ? longer->value : 1.0f), a->aura_power * self->might, self->id); }
        break;
    case SHAPE_SELF:
        if (a->aura)
        {
            const TalentInfo *longer = talent_taken(c->player, TALENT_AURA_TIME, slot);
            F32 strength = a->aura_power * self->might * (a->flags & AF_SPEND ? (F32)c->charges : 1.0f);
            aura_put(w, self, a->aura, a->aura_time * (longer ? longer->value : 1.0f), strength, self->id);
        }
        if (a->flags & AF_FORWARD)
        {   /* step ahead until something solid */
            F32 d;
            for (d = 0; d < a->range; d += 0.5f)
            {
                F32 nx = self->x + turn_sin(self->face) * 0.5f, nz = self->z + turn_cos(self->face) * 0.5f, ox = nx, oz = nz;
                if (space_push_out(&s, &nx, &nz, BODY_RADIUS) && dist2(nx, nz, ox, oz) > 0.02f) break;
                if (!s.dig && space_height(&s, nx, nz) < WATER_Y - 1.0f) break;
                self->x = nx; self->z = nz;
            }
            self->y = space_height(&s, self->x, self->z);
            if (c->player) { c->player->motion.x = self->x; c->player->motion.z = self->z; c->player->motion.y = self->y; }
        }
        break;
    case SHAPE_PARTY:
        n = world_near(w, self->space, self->x, self->z, a->range, KIND_BIT(KIND_PLAYER), near, 48);
        for (i = 0; i < n; i++) if (near[i]->alive && same_party(w, self->id, near[i]->id))
        {
            if (heal > 0) mend(w, self, near[i], self->might * heal, index, 0);
            if (a->aura) aura_put(w, near[i], a->aura, a->aura_time, a->aura_power * self->might, self->id);
        }
        break;
    default: break;
    }
}

static void pending_add(World *w, F32 time, Entity *source, Entity *target, U32 ability, F32 power, U32 charges)
{
    Pending *q;
    if (w->pending_count == PENDING_MAX) return;
    q = &w->pending[w->pending_count++];
    q->time = time; q->source = source->id; q->target = target->id; q->ability = (U8)ability; q->flags = 0; q->charges = (U16)charges;
    q->power = power; q->x = target->x; q->z = target->z;
}

/* Spends, pays and lets fly. Everything was checked before. Returns the charges left. */
static U32 ability_release(World *w, Caster *c, U32 index, Entity *target, F32 x, F32 z)
{
    const AbilityInfo *a = &ABILITIES[index];
    Entity *self = c->self;
    U32 slot = index % ABILITY_SLOTS, left = c->charges, refund = 0;
    F32 power = a->power, heal = a->heal;
    Space s = space_of(w, self->space);
    if (a->flags & AF_SPEND)
    {
        const TalentInfo *back = talent_taken(c->player, TALENT_REFUND, slot);
        power *= (F32)c->charges; heal *= (F32)c->charges;
        if (back) refund = (U32)back->value;
        if (c->player && (c->player->kindle_bits >> KINDLE_REFUND & 1u)) refund++;
        if (index == 9u) mend(w, self, self, self->health_max * 0.035f * (F32)c->charges, index, 0);     /* Snuff closes the matter for its owner as well */
        left = minu(5, refund);
    }
    if (a->flags & AF_BUILD)
    {
        const TalentInfo *lucky = talent_taken(c->player, TALENT_LUCKY, slot);
        left = minu(5, left + (lucky && rng01(&w->rng) < lucky->value ? 2u : 1u));
    }
    if (a->shape == SHAPE_LEAP && target)
    {
        F32 dx = target->x - self->x, dz = target->z - self->z, d = sqrtf(dx * dx + dz * dz + 0.01f), gap = 1.6f + target->size * 0.7f, nx, nz;
        if (a->flags & AF_BEHIND) { nx = target->x - turn_sin(target->face) * gap; nz = target->z - turn_cos(target->face) * gap; }
        else { nx = target->x - dx / d * gap; nz = target->z - dz / d * gap; }
        space_push_out(&s, &nx, &nz, BODY_RADIUS);
        if (!s.dig || !dig_solid(s.dig, nx, nz)) { self->x = nx; self->z = nz; self->y = space_height(&s, nx, nz); }
        if (c->player) { motion_init(&c->player->motion, self->x, self->y, self->z); }
        self->face = atan2f(target->x - self->x, target->z - self->z);
        if (a->aura == AURA_CRIT_NEXT) aura_put(w, self, AURA_CRIT_NEXT, a->aura_time, 0, self->id);
    }
    event_near(w, self, EV_CAST, index, 0, self->id, target ? target->id : 0, (S32)wire_point(x, z));
    if (a->shape == SHAPE_BOLT && target)
    {
        const TalentInfo *echo = talent_taken(c->player, TALENT_ECHO, slot);
        F32 fly = distance(self->x, self->z, target->x, target->z) / 32.0f;
        event_near(w, self, EV_BOLT, index, 0, self->id, target->id, (S32)(fly * 1000));
        pending_add(w, fly, self, target, index, power, c->charges);
        if (echo) { event_near(w, self, EV_BOLT, index, 1, self->id, target->id, (S32)((fly + 0.25f) * 1000)); pending_add(w, fly + 0.25f, self, target, index, power * echo->value, c->charges); }
    }
    else ability_land(w, c, index, target, x, z, power, heal);
    entity_act(self, a->shape == SHAPE_LEAP ? ACTION_LEAP : a->shape == SHAPE_BOLT || a->shape == SHAPE_GROUND ? ACTION_CAST :
               a->shape == SHAPE_AROUND || a->shape == SHAPE_PARTY || a->shape == SHAPE_SELF || a->shape == SHAPE_FRIEND ? ACTION_RAISE :
               index % 2u ? ACTION_THRUST : ACTION_SWING);
    return left;
}

static void pending_tick(World *w)
{
    U32 i = 0;
    while (i < w->pending_count)
    {
        Pending q = w->pending[i];
        w->pending[i].time -= TICK_DT;
        if (w->pending[i].time > 0) { i++; continue; }
        w->pending[i] = w->pending[--w->pending_count];
        {
            Entity *source = entity_at(w, q.source), *target = entity_at(w, q.target);
            Caster c;
            if (!source || !target || source->space != target->space) continue;
            if (source->kind == KIND_MOB) { if (target->alive) harm(w, source, target, q.power, 254, 0, 1); continue; }
            c.self = source; c.player = player_of(w, source); c.charges = q.charges;
            ability_land(w, &c, q.ability, target, target->x, target->z, q.power, 0);
        }
    }
}
