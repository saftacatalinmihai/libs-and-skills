/* sim_tide.h - the Hushtide, when fog comes in from the sea and beacons must be held,
   and the five roaming terrors. Part of sim.c. */

static const U8 BEACON_AT[ZONE_COUNT] = { AT_BEACON_MOOR, AT_BEACON_THISTLE, AT_BEACON_SALT, AT_BEACON_BELFRY, AT_BEACON_CINDER };
static const U8 TERROR_OF[ZONE_COUNT] = { MOB_OLD_BRISTLE, MOB_QUEEN_MOTH, MOB_CAPTAIN, MOB_SEXTON, MOB_KILN };

static U32 beacon_defenders(World *w, U32 zone, Entity **out, U32 capacity)
{
    const PlaceInfo *p = &PLACES[BEACON_AT[zone]];
    U32 n = world_near(w, 0, p->x, p->z, 42, KIND_BIT(KIND_PLAYER), out, capacity), i, kept = 0;
    for (i = 0; i < n; i++) if (out[i]->player) out[kept++] = out[i];
    return kept;
}
static void beacons_make(World *w)
{
    U32 z;
    for (z = 0; z < ZONE_COUNT; z++)
    {
        const PlaceInfo *p = &PLACES[BEACON_AT[z]];
        Entity *e = entity_make(w, KIND_BEACON, z, 0, p->x, p->z);
        if (!e) continue;
        e->level = (U8)ZONES[z].level_hi; e->health = e->health_max = 3000 + 900.0f * (F32)z; e->ward = 0; e->size = 2;
        w->beacons[z] = e->id;
    }
}
static void beacon_fall(World *w, U32 zone)
{
    Entity *near[64], *b = entity_at(w, w->beacons[zone]);
    U32 n = beacon_defenders(w, zone, near, 64), i;
    w->flames[zone] = 0;
    if (b) b->alive = 0;
    for (i = 0; i < n; i++) note(player_of(w, near[i]), NOTE_TIDE_LOST, (S32)zone);
}
/* Showers of two or three minutes, about a quarter of the time. They pass when the fog comes in. */
static void rain_tick(World *w)
{
    F32 want;
    if ((w->rain_time -= TICK_DT) <= 0)
    {
        w->raining = !w->raining;
        w->rain_time = w->raining ? rng_range(&w->rng, 110, 190) : rng_range(&w->rng, 300, 560);
    }
    want = w->raining && w->tide != TIDE_HIGH ? 1.0f : 0.0f;
    w->rain += clampf(want - w->rain, -TICK_DT / 15, TICK_DT / 15);
}
static void tide_tick(World *w)
{
    U32 z, i;
    w->tide_time -= TICK_DT;
    if (w->tide == TIDE_CALM && w->tide_time <= 45) { w->tide = TIDE_WARNING; note_everyone(w, NOTE_TIDE_SOON, 45); }
    if (w->tide == TIDE_WARNING && w->tide_time <= 0)
    {
        w->tide = TIDE_HIGH; w->tide_time = w->rules.hush_length;
        note_everyone(w, NOTE_TIDE_NOW, 0);
        for (z = 0; z < ZONE_COUNT; z++) { Entity *b = entity_at(w, w->beacons[z]); w->beacon_wave[z] = 4; if (b) { b->health = b->health_max; b->alive = 1; } }
        for (i = 0; i < w->player_limit; i++) w->players[i].tide_part = 0;
    }
    if (w->tide != TIDE_HIGH) return;
    for (z = 0; z < ZONE_COUNT; z++)
    {
        Entity *near[64], *b = entity_at(w, w->beacons[z]);
        const PlaceInfo *p = &PLACES[BEACON_AT[z]];
        U32 n = beacon_defenders(w, z, near, 64), level = 0, foes, k;
        Entity *foe[48];
        if (!b || !b->alive || !n) continue;
        for (i = 0; i < n; i++) { Player *q = player_of(w, near[i]); level += near[i]->level; if (w->tick % 30u == 0 && near[i]->alive && q->tide_part < 250) q->tide_part++; }
        level = (level / n + ZONES[z].level_lo) / 2u + 1u;
        w->beacon_wave[z] -= TICK_DT;
        if (w->beacon_wave[z] > 0 || w->tide_time < 10) continue;
        w->beacon_wave[z] = 13;
        foes = world_near(w, 0, p->x, p->z, 60, KIND_BIT(KIND_MOB), foe, 48);
        for (i = 0, k = 0; i < foes; i++) if (MOBS[foe[i]->type].flags & MF_HUSH) k++;
        for (i = 0; i < 2u + minu(n * 2u, 18) && k + i < 40u; i++)
        {
            F32 a = rng_range(&w->rng, -PI_F, PI_F), r = rng_range(&w->rng, 30, 38);
            U32 maw = i == 0 && (U32)(w->rules.hush_length - w->tide_time) / 13u % 4u == 3u;
            Entity *m = mob_make(w, maw ? MOB_HUSHMAW : MOB_HUSHLING, level, 0, p->x + turn_sin(a) * r, p->z + turn_cos(a) * r);
            if (!m) break;
            m->mind = MIND_CHASE; m->target = b->id; threat_add(m, b->id, 2); m->home_x = p->x; m->home_z = p->z;
        }
    }
    if (w->tide_time > 0) return;
    w->tide = TIDE_CALM; w->tide_time = w->rules.hush_every;
    for (z = 0; z < ZONE_COUNT; z++)
    {
        Entity *near[64], *b = entity_at(w, w->beacons[z]);
        U32 n = beacon_defenders(w, z, near, 64), rewarded = 0;
        for (i = 0; i < n; i++)
        {
            Player *q = player_of(w, near[i]);
            if (!b || !b->alive || q->tide_part < 30u) continue;     /* half a minute at least */
            rewarded++;
            note(q, NOTE_TIDE_HELD, (S32)z);
            q->hero.beacons++; lodge_light(w, q, 2); lampling_try(w, q, LAMPLING_FOG);
            if (q->hero.beacons >= 5u) deed_give(w, q, DEED_BEACONS5);
            if (q->hero.beacons >= 25u) deed_give(w, q, DEED_BEACONS25);
            xp_give(w, q, level_xp(q->hero.level) / 7u);
            gold_give(w, q, 20u + q->hero.level * 5u);
            item_give(w, q, goods_make(ITEM_GLIM, 3));
            item_give(w, q, item_make(w, slot_wanted(w, q), q->hero.level + 1u, maxu(RARE_BRIGHT, rarity_roll(w, 3))));
            quest_advance(w, q, GOAL_BEACON, 0, 1);
            bounty_advance(w, q, GOAL_BEACON, 0, 1);
        }
        if (rewarded) w->flames[z] = (U8)minu(5, w->flames[z] + 1u);
        else if (w->flames[z]) w->flames[z]--;
    }
    note_everyone(w, NOTE_TIDE_OVER, 0);
    for (i = 0; i < w->live_count; i++)
    {   /* the fog takes its own back */
        Entity *e = &w->entities[w->live[i]];
        if (e->id && e->kind == KIND_MOB && !e->space && (MOBS[e->type].flags & MF_HUSH) && e->alive) { e->alive = 0; e->time = 2; e->state = ES_DEAD; entity_act(e, ACTION_DIE); }
    }
}
static void terrors_tick(World *w)
{
    U32 z;
    for (z = 0; z < ZONE_COUNT; z++)
    {
        F32 x, zz; U32 tries;
        Entity *e;
        if (entity_at(w, w->terrors[z])) continue;
        w->terror_wait[z] -= TICK_DT;
        if (w->terror_wait[z] > 0) continue;
        for (tries = 0; tries < 40u; tries++)
        {
            F32 a = rng_range(&w->rng, -PI_F, PI_F), r = rng_range(&w->rng, 40, 170);
            x = ZONES[z].x + turn_sin(a) * r; zz = ZONES[z].z + turn_cos(a) * r;
            if (island_spot_ok(&w->island, x, zz, 30) && island_zone(x, zz) == z) break;
        }
        if (tries == 40u) { w->terror_wait[z] = 5; continue; }
        e = mob_make(w, TERROR_OF[z], ZONES[z].level_hi, 0, x, zz);
        if (!e) continue;
        w->terrors[z] = e->id;
        note_everyone(w, NOTE_TERROR, (S32)z);
    }
}
