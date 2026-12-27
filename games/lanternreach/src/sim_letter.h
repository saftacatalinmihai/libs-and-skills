/* sim_letter.h - keepers' letters: found on foes, in chests and on fishing lines. Part of sim.c.
   A letter leads to a spot somewhere on the island (letter_spot in place.h). Digging there brings up
   a chest and whoever sat on it; the chest opens when they are gone, for everybody who came along,
   and half the time there is another letter in it. The third one of a row is worth the walk. */
#define LETTER_LAST  2u
#define LETTER_TIME  300.0f     /* then the chest sinks again */

static Item letter_make(World *w, const Player *p, U32 step)
{
    Item it = goods_make(ITEM_LETTER, 1);
    U32 lands = 0;
    while (lands < ZONE_COUNT && ZONES[lands].level_lo <= p->hero.level) lands++;
    /* one of the last two lands this hero is up to: near enough to matter, not always the same */
    it.level = (U8)(lands - 1u - rng_below(&w->rng, minu(lands, 2u)));
    it.rarity = (U8)step; it.seed = (U16)(rng_u32(&w->rng) >> 9);
    return it;
}
/* from: what it falls out of, or NULL for straight into the bag. Whoever has one to follow finds no other. */
static int letter_find(World *w, Player *p, F32 chance, const Entity *from)
{
    if (bag_count(p, ITEM_LETTER) || rng01(&w->rng) >= chance) return 0;
    if (from) loot_drop(w, p, from->x, from->z, letter_make(w, p, 0), 0); else item_give(w, p, letter_make(w, p, 0));
    return 1;
}
static int letter_dig(World *w, Player *p, Entity *e, Item it)
{
    static const U8 GUARDS[ZONE_COUNT][2] = { { MOB_SNUFFER, MOB_WISP }, { MOB_STALKER, MOB_SPORELING }, { MOB_SALTWALKER, MOB_GULLWRAITH }, { MOB_CHOIRLESS, MOB_RINGER }, { MOB_HOUND, MOB_EMBERLING } };
    U32 zone = it.level % ZONE_COUNT, step = minu(it.rarity, LETTER_LAST), i, n, count = 2u + step, level = maxu(p->hero.level, ZONES[zone].level_lo);
    Entity *near[8], *chest;
    F32 x, z, cx, cz;
    letter_spot(&w->island, it, &x, &z, &cx, &cz);
    if (e->combat > 0) { note(p, NOTE_IN_FIGHT, 0); return 0; }
    if (e->space || dist2(e->x, e->z, x, z) > LETTER_REACH * LETTER_REACH) { note(p, NOTE_LETTER, 0); return 0; }
    chest = entity_make(w, KIND_CHEST, CHEST_BURIED, 0, x, z);
    if (!chest) return 0;
    chest->level = (U8)level; chest->owner = e->id; chest->power = (F32)step; chest->time = LETTER_TIME;
    n = world_near(w, 0, e->x, e->z, 30, KIND_BIT(KIND_PLAYER), near, 8);
    for (i = 0; i < n; i++) if (near[i] != e && near[i]->alive && same_party(w, near[i]->id, e->id)) count++;
    for (i = 0; i < count; i++)
    {
        F32 a = TAU_F * (F32)i / (F32)count + 0.6f; Entity *m = mob_make(w, GUARDS[zone][i & 1u], level, 0, x + turn_sin(a) * 6, z + turn_cos(a) * 6);
        if (!m) continue;
        if (step == LETTER_LAST && !i && !(m->flags & 1)) { m->flags |= 1; m->health = m->health_max *= 2.4f; m->might *= 1.25f; m->size *= 1.3f; }
        m->owner = chest->id; m->mind = MIND_CHASE; threat_add(m, e->id, 5);
    }
    entity_act(e, ACTION_BOW);
    event_near(w, chest, EV_BLAST, 234, 0, e->id, wire_point(x, z), 500);
    note(p, NOTE_LETTER, 1);
    return 1;
}
static U32 letter_guards(World *w, const Entity *chest, Entity **out, U32 capacity)
{
    Entity *near[48];
    U32 n = world_near(w, chest->space, chest->x, chest->z, 60, KIND_BIT(KIND_MOB), near, 48), i, count = 0;
    for (i = 0; i < n; i++) if (near[i]->alive && near[i]->owner == chest->id && count < capacity) out[count++] = near[i];
    return count;
}
static int letter_chest(World *w, Player *p, Entity *e, Entity *o)
{
    Entity *near[16];
    U32 step = (U32)o->power, n, i;
    if (!same_party(w, o->owner, e->id)) { note(p, NOTE_LETTER, 3); return 0; }
    if (letter_guards(w, o, near, 1)) { note(p, NOTE_LETTER, 2); return 0; }
    n = world_near(w, o->space, o->x, o->z, 40, KIND_BIT(KIND_PLAYER), near, 16);
    for (i = 0; i < n; i++)
    {
        Player *q = player_of(w, near[i]);
        if (!q || !same_party(w, near[i]->id, e->id)) continue;
        loot_drop(w, q, o->x, o->z + 1, item_make(w, slot_wanted(w, q), minu(o->level + 1u + step, 60), maxu(RARE_BRIGHT + (step == LETTER_LAST), rarity_roll(w, 2.5f + 2.0f * (F32)step))), 0);
        loot_drop(w, q, o->x, o->z + 1, goods_make(ITEM_GLIM, 2u + 2u * step), 0);
        loot_drop(w, q, o->x, o->z + 1, goods_make(0, 0), (10u + o->level * 8u) * (1u + step));
        xp_give(w, q, level_xp(q->hero.level) / 16u * (1u + step));
        lampling_try(w, q, LAMPLING_DIBBLE);
        if (near[i]->id == o->owner && step < LETTER_LAST && rng01(&w->rng) < 0.5f && !bag_count(q, ITEM_LETTER)) { item_give(w, q, letter_make(w, q, step + 1u)); note(q, NOTE_LETTER, 4 + (S32)step); }
    }
    return 1;
}
/* A chest nobody opens sinks again, and its guards with it. 1: it is gone. */
static int letter_forgotten(World *w, Entity *chest)
{
    Entity *left[16];
    U32 n, i;
    if (!chest->alive || (chest->time -= TICK_DT) > 0) return 0;
    n = letter_guards(w, chest, left, 16);
    for (i = 0; i < n; i++) entity_free(w, left[i]);
    entity_free(w, chest);
    return 1;
}
