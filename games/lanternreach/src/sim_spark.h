/* sim_spark.h - sparks: small powers picked up on the way down, one of three at a time.
   They last until the hero leaves the descent, so no two descents are played alike. Part of sim.c. */

static void spark_clear(World *w, Player *p)
{
    U32 i, any = 0;
    for (i = 0; i < SPARK_COUNT; i++) any |= p->sparks[i];
    memset(p->sparks, 0, sizeof p->sparks); memset(p->spark_offer, 0, sizeof p->spark_offer);
    p->spark_waiting = p->spark_kills = 0; p->sparks_taken = 0;
    if (any) hero_stats(w, p);
}
/* Three different ones. The same descent on the same day offers a calling the same choices. */
static void spark_roll(World *w, Player *p, U32 space)
{
    U32 rng = hash3(w->places[space].seed, p->sparks_taken, 700u + p->hero.class_id) | 1u, i, k, tries;
    memset(p->spark_offer, 0, sizeof p->spark_offer);
    for (i = 0; i < SPARK_CHOICES; i++) for (tries = 0; tries < 60u; tries++)
    {
        U32 s = rng_below(&rng, SPARK_COUNT);
        if (p->sparks[s] >= SPARKS[s].most) continue;
        for (k = 0; k < i && p->spark_offer[k] != s + 1u; k++) { }
        if (k == i) { p->spark_offer[i] = (U8)(s + 1u); break; }
    }
}
static void spark_give(World *w, Player *p, U32 space)
{
    if (p->spark_waiting < 200u) p->spark_waiting++;
    if (p->spark_waiting == 1u) spark_roll(w, p, space);
}
static void spark_everyone(World *w, U32 space)
{
    U32 i;
    for (i = 0; i < w->player_limit; i++) { Entity *e = entity_at(w, w->players[i].entity); if (e && e->space == space) spark_give(w, &w->players[i], space); }
}
static void spark_take(World *w, Player *p, Entity *e, U32 choice)
{
    U32 s;
    if (!e->space || !p->spark_waiting || choice >= SPARK_CHOICES || !p->spark_offer[choice]) return;
    s = p->spark_offer[choice] - 1u;
    p->sparks[s]++; p->sparks_taken++; p->spark_waiting--;
    memset(p->spark_offer, 0, sizeof p->spark_offer);
    if (p->spark_waiting) spark_roll(w, p, e->space);
    hero_stats(w, p);
}

/* What the sparks of whoever strikes make of a blow. */
static F32 spark_strike(const Player *p, const Entity *foe)
{
    const U8 *s = p->sparks;
    F32 more = 0.12f * s[SPARK_TINDER] + 0.25f * s[SPARK_ENDS] + 0.02f * s[SPARK_BELLOWS] * (F32)minu(p->spark_kills, 15);
    if (foe->health > foe->health_max * 0.8f) more += 0.4f * s[SPARK_FIRST];
    if (foe->health < foe->health_max / 3) more += 0.4f * s[SPARK_LAST];
    if (s[SPARK_COLD] && aura_on(foe, AURA_SLOW)) more += 0.15f * s[SPARK_COLD];
    return 1 + more;
}
static F32 spark_struck(const Player *p) { return (1 - 0.08f * p->sparks[SPARK_WALL]) * (1 + 0.12f * p->sparks[SPARK_ENDS]); }
/* A foe has fallen by this hero's hand. */
static void spark_felled(World *w, Player *p, Entity *self, Entity *foe)
{
    Entity *near[16];
    U32 n, i;
    if (p->spark_kills < 200u) p->spark_kills++;
    if (!p->sparks[SPARK_GOODBYE] || !foe->space) return;
    n = world_near(w, foe->space, foe->x, foe->z, 5, KIND_BIT(KIND_MOB), near, 16);
    event_near(w, foe, EV_BLAST, 230, 0, self->id, wire_point(foe->x, foe->z), 500);
    for (i = 0; i < n; i++) if (hostile(w, self, near[i])) harm(w, self, near[i], self->might * 0.9f * p->sparks[SPARK_GOODBYE], 255, HF_NO_PROC, 0.5f);
}
