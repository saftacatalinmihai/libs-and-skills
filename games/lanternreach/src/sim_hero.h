/* sim_hero.h - players: statistics, orders, quests, loot, death. Part of sim.c. */

/* in sim_lodge.h */
static U32 lodge_level(U32 light);
static Lodge *lodge_of(World *w, const Player *p);
static void lodge_light(World *w, Player *p, U32 light);
static void trade_tick(World *w, Player *p, Entity *e);
static void trade_end(World *w, Player *p);
static U32 daily_descent(const World *w);
static void daily_omens(const World *w, U8 omens[3]);
static void hold_order(World *w, Player *p, Entity *e);        /* sim_hold.h */
static void hold_get_up(World *w, Player *p, Entity *e);
static void daily_finish(World *w, Player *p);

static const char *const HERO_STARTER_NOTE = "";

void hero_init(Hero *h, const char *name, U32 class_id, const U8 look[4])
{
    U32 i;
    memset(h, 0, sizeof *h);            /* zero means empty for every field; also keeps saves free of noise */
    text_copy(h->name, sizeof h->name, name);
    h->version = 1; h->class_id = (U8)(class_id % CLASS_COUNT); h->level = 1; h->home = AT_TALLOWMERE;
    for (i = 0; i < 4u; i++) h->look[i] = look[i];
    h->worn[SLOT_WEAPON].kind = ITEM_GEAR + SLOT_WEAPON; h->worn[SLOT_WEAPON].level = 1; h->worn[SLOT_WEAPON].count = 1; h->worn[SLOT_WEAPON].seed = 3;
    h->worn[SLOT_COAT].kind = ITEM_GEAR + SLOT_COAT; h->worn[SLOT_COAT].level = 1; h->worn[SLOT_COAT].count = 1; h->worn[SLOT_COAT].seed = 9;
    h->bag[0].kind = ITEM_TONIC; h->bag[0].count = 3;
    h->bag[1].kind = ITEM_RECALL; h->bag[1].count = 2;
    h->x = PLACES[AT_TALLOWMERE].x + 3; h->z = PLACES[AT_TALLOWMERE].z + 22;
}
static int item_sane(Item it)
{
    if (!it.kind) return 1;
    if (item_is_gear(it)) return it.rarity < RARE_COUNT && it.level <= 60 && it.plus <= 10;
    return goods_find(it.kind) != NULL && it.count > 0;
}
int hero_check(Hero *h)
{
    static const Item none;
    U32 i, letters = 0;
    h->name[NAME_MAX_LR - 1u] = 0;
    for (i = 0; h->name[i]; i++) { char c = h->name[i]; if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) letters++; else if (c != ' ' && c != '\'' && c != '-') return 0; }
    if (letters < 2u || h->class_id >= CLASS_COUNT || h->level < 1u || h->level > LEVEL_MAX) return 0;
    for (i = 0; i < BAG_MAX; i++) if (!item_sane(h->bag[i])) h->bag[i] = none;
    for (i = 0; i < SLOT_COUNT; i++) if (!item_sane(h->worn[i]) || (h->worn[i].kind && h->worn[i].kind != ITEM_GEAR + i)) h->worn[i] = none;
    for (i = 0; i < QUEST_SLOTS; i++) if (h->quests[i].id > QUEST_COUNT) memset(&h->quests[i], 0, sizeof h->quests[i]);
    for (i = 0; i < TALENT_ROWS; i++) if (h->talents[i] > TALENT_CHOICES) h->talents[i] = 0;
    { U32 spent = 0; for (i = 0; i < STAT_COUNT; i++) { if (h->glow[i] > GLOW_CAP) h->glow[i] = GLOW_CAP; spent += h->glow[i]; } if (spent > h->afterglow) memset(h->glow, 0, sizeof h->glow); }
    if (h->home >= PLACE_COUNT) h->home = 0;
    if (h->title > DEED_COUNT) h->title = 0;
    for (i = 0; i < FRIEND_MAX; i++) h->friends[i][NAME_MAX_LR - 1u] = 0;
    if (!(h->x > 20 && h->x < ISLAND_SIZE - 20 && h->z > 20 && h->z < ISLAND_SIZE - 20)) { h->x = PLACES[0].x + 3; h->z = PLACES[0].z + 22; }
    return 1;
}

static void watch_stats(Entity *e);                 /* sim_watch.h */
static void watch_order(World *w, Player *p, Entity *e, U32 want);
/* Statistics follow from level, equipment and talents; recomputed whenever one of them changes. */
static void hero_stats(World *w, Player *p)
{
    const ClassInfo *c = &CLASSES[p->hero.class_id];
    Entity *e = entity_at(w, p->entity);
    F32 sum[STAT_COUNT] = { 0 }, s[STAT_COUNT], level = (F32)p->hero.level, scale = 45.0f + 11.0f * level, life, before;
    const TalentInfo *t;
    U32 i, k;
    if (!e) return;
    p->kindle_bits = 0;
    for (i = 0; i < SLOT_COUNT; i++)
    {
        item_stats(p->hero.worn[i], s);
        for (k = 0; k < STAT_COUNT; k++) sum[k] += s[k];
        p->kindle_bits |= 1u << item_kindle(p->hero.worn[i]);
    }
    p->kindle_bits &= ~1u;
    life = c->health + c->health_level * (level - 1) + sum[STAT_VIGOR] * 3.0f;
    if ((t = talent_taken(p, TALENT_HEALTH, 255))) life *= 1 + t->value;
    if (p->hero.level >= LEVEL_MAX) life *= 1 + GLOW_WORTH[STAT_VIGOR] * p->hero.glow[STAT_VIGOR];
    before = e->health_max > 1 ? e->health / e->health_max : 1;
    e->health_max = floorf(life); e->health = minf(e->health_max, before * e->health_max);
    e->might = 9.0f + 2.0f * level + sum[STAT_MIGHT];
    e->crit = 0.06f + 0.5f * sum[STAT_CRIT] / (sum[STAT_CRIT] + scale);
    e->haste = 0.45f * sum[STAT_HASTE] / (sum[STAT_HASTE] + scale);
    e->ward = c->ward + (0.6f - c->ward) * sum[STAT_WARD] / (sum[STAT_WARD] + scale * 1.4f);
    e->leech = 0.25f * sum[STAT_LEECH] / (sum[STAT_LEECH] + scale);
    if ((t = talent_taken(p, TALENT_CRIT, 255))) e->crit += t->value;
    if ((t = talent_taken(p, TALENT_HASTE, 255))) e->haste += t->value;
    if ((t = talent_taken(p, TALENT_WARD, 255))) e->ward += t->value;
    if ((t = talent_taken(p, TALENT_LEECH, 255))) e->leech += t->value;
    if (p->hero.level >= LEVEL_MAX)
    {
        const U8 *g = p->hero.glow; e->might *= 1 + GLOW_WORTH[STAT_MIGHT] * g[STAT_MIGHT]; e->crit += GLOW_WORTH[STAT_CRIT] * g[STAT_CRIT]; e->haste += GLOW_WORTH[STAT_HASTE] * g[STAT_HASTE];
        e->ward += GLOW_WORTH[STAT_WARD] * g[STAT_WARD]; e->leech += GLOW_WORTH[STAT_LEECH] * g[STAT_LEECH];
    }
    if (e->space)
    {   /* what was picked up on the way down */
        F32 more = 1 + 0.15f * p->sparks[SPARK_WOOL]; e->health_max = floorf(e->health_max * more); e->health = minf(e->health_max, before * e->health_max);
        e->haste += 0.12f * p->sparks[SPARK_HANDS]; e->crit += 0.08f * p->sparks[SPARK_EYE]; e->leech += 0.04f * p->sparks[SPARK_THIRST];
    }
    e->level = p->hero.level;
    if (e->side) watch_stats(e);
    p->stat[0] = e->might; p->stat[1] = e->health_max; p->stat[2] = e->crit; p->stat[3] = e->haste; p->stat[4] = e->ward; p->stat[5] = e->leech;
}

/* ---- belongings ---- */
static int bag_add(Player *p, Item it)
{
    U32 i;
    if (!item_is_gear(it) && it.kind != ITEM_LETTER) for (i = 0; i < BAG_MAX; i++) if (p->hero.bag[i].kind == it.kind && p->hero.bag[i].count < 200)
    {
        U32 fits = minu(it.count, 200u - p->hero.bag[i].count);
        p->hero.bag[i].count = (U8)(p->hero.bag[i].count + fits); it.count = (U8)(it.count - fits);
        if (!it.count) return 1;
    }
    for (i = 0; i < BAG_MAX; i++) if (!p->hero.bag[i].kind) { p->hero.bag[i] = it; return 1; }
    return 0;
}
static U32 bag_count(const Player *p, U32 kind) { U32 i, n = 0; for (i = 0; i < BAG_MAX; i++) if (p->hero.bag[i].kind == kind) n += p->hero.bag[i].count; return n; }
static void bag_take(Player *p, U32 kind, U32 count)
{
    static const Item none;
    U32 i;
    for (i = 0; i < BAG_MAX && count; i++) if (p->hero.bag[i].kind == kind)
    {
        U32 n = minu(count, p->hero.bag[i].count);
        p->hero.bag[i].count = (U8)(p->hero.bag[i].count - n); count -= n;
        if (!p->hero.bag[i].count) p->hero.bag[i] = none;
    }
}
/* What luck brings: two times in five the piece this hero wears the worst one of, otherwise anything. */
static U32 slot_wanted(World *w, const Player *p)
{
    U32 i, worst = 0, low = 1000;
    if (rng01(&w->rng) >= 0.4f) return rng_below(&w->rng, SLOT_COUNT);
    for (i = 0; i < SLOT_COUNT; i++) { Item it = p->hero.worn[i]; U32 worth = it.kind ? 1u + it.level + 2u * it.rarity + it.plus : 0u; if (worth < low) { low = worth; worst = i; } }
    return worst;
}
static Item item_make(World *w, U32 slot, U32 level, U32 rarity)
{
    Item it;
    it.kind = (U16)(ITEM_GEAR + slot); it.rarity = (U8)rarity; it.level = (U8)minu(level, 60); it.seed = (U16)(rng_u32(&w->rng) >> 9); it.count = 1; it.plus = 0;
    return it;
}
static Item goods_make(U32 kind, U32 count) { Item it; it.kind = (U16)kind; it.rarity = 0; it.level = 0; it.seed = 0; it.count = (U8)count; it.plus = 0; return it; }
static U32 rarity_roll(World *w, F32 luck)
{
    F32 r = rng01(&w->rng) / luck;
    return r < 0.012f ? RARE_KINDLED : r < 0.06f ? RARE_RADIANT : r < 0.24f ? RARE_BRIGHT : r < 0.62f ? RARE_FINE : RARE_PLAIN;
}

static int letter_find(World *w, Player *p, F32 chance, const Entity *from);
static int letter_dig(World *w, Player *p, Entity *e, Item it);
static int letter_chest(World *w, Player *p, Entity *e, Entity *o);
static void market_order(World *w, Player *p, Entity *e, const WireAction *a);
static void friend_order(World *w, Player *p, const WireAction *a);
static void whisper(World *w, Player *p, const char *text);
static void lampling_join(World *w, Player *p, U32 kind);
static void lampling_try(World *w, Player *p, U32 kind);
static void lampling_kill(World *w, Player *p, U32 mob);
static void lampling_order(Player *p, U32 kind);
static void deed_give(World *w, Player *p, U32 deed)
{
    (void)w;
    if (p->hero.deeds >> deed & 1u) return;
    p->hero.deeds |= 1u << deed;
    p->dirty = 1;
    event_push(p, EV_DEED, deed, 0, 0, 0, 0);
}
static void gold_give(World *w, Player *p, U32 gold)
{
    if (!gold) return;
    p->hero.gold = minu(p->hero.gold + gold, 9999999u);
    event_push(p, EV_GOLD, 0, 0, 0, 0, (S32)gold);
    if (p->hero.gold >= 2000u) deed_give(w, p, DEED_RICH);
}
static void item_give(World *w, Player *p, Item it)
{
    if (!bag_add(p, it))
    {   /* a full bag turns things into money instead of losing them */
        note(p, NOTE_BAG_FULL, 0);
        gold_give(w, p, item_price(it) * it.count);
        return;
    }
    if (it.rarity == RARE_KINDLED && item_is_gear(it)) deed_give(w, p, DEED_KINDLED);
    { U32 lo, hi; memcpy(&lo, &it, 4); memcpy(&hi, (const U8 *)&it + 4, 4); event_push(p, EV_ITEM, it.rarity, 0, lo, hi, it.count); }
    p->dirty = 1;
}
static void xp_give(World *w, Player *p, U32 xp)
{
    Entity *e = entity_at(w, p->entity);
    xp = (U32)((F32)xp * w->rules.xp_rate);
    if (!e || !xp) return;
    if (aura_on(e, AURA_LAMPLIT)) xp += xp / 4u;
    { const Lodge *l = lodge_of(w, p); if (l) xp += xp * lodge_level(l->light) / 100u; }
    event_push(p, EV_XP, 0, 0, 0, 0, (S32)xp);
    p->hero.xp += xp;
    while (p->hero.level < LEVEL_MAX && p->hero.xp >= level_xp(p->hero.level))
    {
        p->hero.xp -= level_xp(p->hero.level);
        p->hero.level++;
        hero_stats(w, p);
        e->health = e->health_max; p->resource = p->hero.class_id == CLASS_BULWARK ? p->resource : 100;
        event_near(w, e, EV_LEVEL, p->hero.level, 0, e->id, e->id, p->hero.level);
        if (p->hero.level >= 3) lampling_join(w, p, LAMPLING_HOGLET);
        if (p->hero.level >= 5) deed_give(w, p, DEED_LEVEL5);
        if (p->hero.level >= 10) deed_give(w, p, DEED_LEVEL10);
        if (p->hero.level >= LEVEL_MAX) deed_give(w, p, DEED_LEVEL20);
        p->dirty = 1;
    }
    while (p->hero.level >= LEVEL_MAX && p->hero.xp >= glow_xp(p->hero.afterglow))
    {   /* past the last level the light still grows, and a little glim falls out */
        p->hero.xp -= glow_xp(p->hero.afterglow); p->hero.afterglow++; p->dirty = 1;
        note(p, NOTE_GLOW, (S32)p->hero.afterglow); event_near(w, e, EV_LEVEL, LEVEL_MAX, 0, e->id, e->id, 0);
        item_give(w, p, goods_make(ITEM_GLIM, 4));
    }
}

/* ---- quests ---- */
static int quest_done(const Player *p, U32 q) { return (int)(p->hero.quests_done[q / 32u] >> (q % 32u) & 1u); }
static WireQuest *quest_active(Player *p, U32 q)
{
    U32 i;
    for (i = 0; i < QUEST_SLOTS; i++) if (p->hero.quests[i].id == q + 1u) return &p->hero.quests[i];
    return NULL;
}
static int quest_open(Player *p, U32 q)
{
    return !quest_done(p, q) && !quest_active(p, q) && p->hero.level + 1u >= QUESTS[q].level && (QUESTS[q].after < 0 || quest_done(p, (U32)QUESTS[q].after));
}
static void quest_advance(World *w, Player *p, U32 goal, U32 target, U32 amount)
{
    U32 i;
    (void)w;
    for (i = 0; i < QUEST_SLOTS; i++)
    {
        WireQuest *a = &p->hero.quests[i];
        const QuestInfo *q;
        if (!a->id || (a->state & QS_READY)) continue;
        q = &QUESTS[a->id - 1u];
        if (q->goal != goal) continue;
        if (goal == GOAL_DESCEND && q->target >= 100u) { if (target / 1000u < q->target - 100u) continue; }
        else if (goal == GOAL_HOLD) { if (target < q->target) continue; }
        else if (goal == GOAL_DESCEND ? target % 1000u != q->target : goal != GOAL_BEACON && target != q->target) continue;
        a->count = (U8)minu(q->count, a->count + amount);
        event_push(p, EV_QUEST, a->id - 1u, 0, a->count, q->count, 0);
        if (a->count >= q->count) { a->state |= QS_READY; event_push(p, EV_QUEST_READY, a->id - 1u, 0, 0, 0, 0); }
        p->dirty = 1;
    }
}

/* ---- the bounty board: small errands made for whoever asks ---- */
static void bounty_roll(World *w, Player *p, Bounty *b)
{
    U32 tries, roll = rng_below(&w->rng, 10), level = p->hero.level;
    b->count = 0;
    if (roll < 6u)
    {
        U32 pick = MOB_BOAR;
        for (tries = 0; tries < 60u; tries++)
        {
            U32 m = rng_below(&w->rng, MOB_HUSHLING);
            if (MOBS[m].level <= level + 1u && MOBS[m].level + 5u >= level) { pick = m; break; }
        }
        b->kind = GOAL_KILL; b->target = (U8)pick; b->need = (U8)(6u + rng_below(&w->rng, 5));
    }
    else if (roll < 8u || level < 4u) { b->kind = GOAL_GATHER; b->target = (U8)(roll & 1u ? ITEM_BLOOM : ITEM_ORE); b->need = 5; }
    else if (roll < 9u || level < 5u) { b->kind = GOAL_BEACON; b->target = 0; b->need = 1; }
    else { b->kind = GOAL_DESCEND; b->target = 0; b->need = 1; }
}
static void bounty_new(World *w, Player *p, U32 slot)
{   /* never the errand just done, and never the same one twice on the board */
    U32 tries, i; Bounty *b = &p->hero.bounties[slot], old = *b;
    for (tries = 0; tries < 24u; tries++)
    {
        int same = 0;
        bounty_roll(w, p, b);
        if (old.need && old.kind == b->kind && old.target == b->target) same = 1;
        for (i = 0; i < BOUNTY_SLOTS; i++) if (i != slot && p->hero.bounties[i].need && p->hero.bounties[i].kind == b->kind && p->hero.bounties[i].target == b->target) same = 1;
        if (!same) break;
    }
}
static void bounty_advance(World *w, Player *p, U32 goal, U32 target, U32 amount)
{
    U32 i;
    for (i = 0; i < BOUNTY_SLOTS; i++)
    {
        Bounty *b = &p->hero.bounties[i];
        if (!b->need || b->kind != goal || b->count >= b->need || ((goal == GOAL_KILL || goal == GOAL_GATHER) && b->target != target)) continue;
        b->count = (U8)minu(b->need, b->count + amount);
        event_push(p, EV_BOUNTY, i, 0, b->count, b->need, 0);
        if (b->count >= b->need)
        {
            U32 worth = goal == GOAL_DESCEND ? 3u : goal == GOAL_BEACON ? 2u : 1u;
            p->hero.bounties_done++; lodge_light(w, p, 1);
            gold_give(w, p, worth * (15u + p->hero.level * 6u));
            xp_give(w, p, worth * level_xp(p->hero.level) / 9u);
            item_give(w, p, goods_make(ITEM_GLIM, 1u + worth));
            if (rng01(&w->rng) < 0.3f * (F32)worth) item_give(w, p, item_make(w, slot_wanted(w, p), p->hero.level + 1u, maxu(RARE_BRIGHT, rarity_roll(w, 2))));
            if (p->hero.bounties_done >= 10u) deed_give(w, p, DEED_BOUNTIES10);
            lampling_try(w, p, LAMPLING_CAT);
            bounty_new(w, p, i);
        }
        p->dirty = 1;
    }
}

/* ---- loot: everybody gets their own ---- */
static void loot_drop(World *w, Player *p, F32 x, F32 z, Item it, U32 gold)
{
    Entity *e, *self = entity_at(w, p->entity);
    F32 a = rng_range(&w->rng, -PI_F, PI_F), r = rng_range(&w->rng, 0.4f, 1.8f);
    Space s;
    F32 lx = x + turn_sin(a) * r, lz = z + turn_cos(a) * r;
    if (!self) return;
    s = space_of(w, self->space);
    if (s.dig && dig_solid(s.dig, lx, lz)) { lx = x; lz = z; }
    e = entity_make(w, KIND_LOOT, 0, self->space, lx, lz);
    if (!e) { if (it.kind) item_give(w, p, it); gold_give(w, p, gold); return; }
    if (e->y < WATER_Y) e->y = WATER_Y;
    e->item = it; e->gold = gold; e->owner = self->id; e->time = 90; e->wait = 0.7f;
}

static void hero_reward_kill(World *w, Player *p, Entity *e, U32 sharers)
{
    const MobInfo *info = &MOBS[e->type];
    Entity *self = entity_at(w, p->entity);
    int gleam = (e->flags & 1) != 0, big = (info->flags & (MF_BOSS | MF_WORLD)) != 0;
    F32 worth = big ? 9.0f : info->flags & MF_ELITE ? 3.0f : gleam ? 4.0f : info->health < 0.6f ? 0.5f : 1.0f, luck = big ? 3.0f : gleam ? 4.0f : 1.0f, chance;
    U32 level = e->level, xp;
    if (!self || (e->flags & 2)) return;       /* called help is worth nothing */
    if (e->space) { luck += 0.12f * (F32)w->places[e->space].depth; level = minu(level + w->places[e->space].depth / 2u, 60); }
    p->hero.kills++;
    if (p->hero.kills >= 100u) deed_give(w, p, DEED_KILLS100);
    if (p->hero.kills >= 1000u) deed_give(w, p, DEED_KILLS1000);
    lampling_kill(w, p, e->type);
    if (info->flags & MF_WORLD) { lampling_try(w, p, LAMPLING_BRISTLE); lodge_light(w, p, 4); p->hero.terrors |= 1u << info->zone; deed_give(w, p, DEED_TERROR); if (p->hero.terrors == 31u) deed_give(w, p, DEED_ALL_TERRORS); }
    xp = (U32)((F32)mob_xp(e->level) * worth / (1.0f + 0.35f * (F32)(sharers - 1u)));
    if (p->hero.level > e->level + 4u) xp = xp * (U32)(p->hero.level - e->level > 10 ? 1 : 11 - (p->hero.level - e->level)) / 10u;
    { U32 twice = minu(xp, p->hero.rested); p->hero.rested -= twice; xp_give(w, p, xp + twice); }
    quest_advance(w, p, GOAL_KILL, e->type, 1);
    if (rng01(&w->rng) < 0.7f) quest_advance(w, p, GOAL_COLLECT, e->type, 1);
    bounty_advance(w, p, GOAL_KILL, e->type, 1);
    if (p->kindle_bits >> KINDLE_HARVEST & 1u) mend(w, NULL, self, self->health_max * 0.08f, 255, HF_TICK);
    if (p->kindle_bits >> KINDLE_CHASE & 1u) aura_put(w, self, AURA_HASTE, 5, 0, self->id);
    { const TalentInfo *t = talent_taken(p, TALENT_KILL_RESET, 255); if (t) p->cooldown[t->ability] = 0; }
    if (p->kindle_bits >> KINDLE_GREED & 1u) { luck *= 1.4f; }
    {
        U32 gold = (U32)(rng_range(&w->rng, 0.6f, 1.4f) * (1.0f + (F32)level * 0.8f) * worth);
        if (p->kindle_bits >> KINDLE_GREED & 1u) gold *= 2u;
        if (rng01(&w->rng) < 0.55f || worth > 1) loot_drop(w, p, e->x, e->z, goods_make(0, 0), maxu(1, gold));
    }
    chance = (big ? 1.0f : gleam ? 1.0f : info->flags & MF_ELITE ? 0.6f : 0.13f) * w->rules.loot_rate;
    if (rng01(&w->rng) < chance) loot_drop(w, p, e->x, e->z, item_make(w, slot_wanted(w, p), level, maxu(big || gleam ? RARE_BRIGHT : 0, rarity_roll(w, luck))), 0);
    if (big && rng01(&w->rng) < 0.5f) loot_drop(w, p, e->x, e->z, item_make(w, slot_wanted(w, p), level + 1u, maxu(RARE_BRIGHT, rarity_roll(w, luck))), 0);
    if (big || gleam) loot_drop(w, p, e->x, e->z, goods_make(ITEM_GLIM, big ? 4 : 2), 0);
    else if (letter_find(w, p, p->hero.kills == 25u ? 1 : worth > 1 ? 0.04f : 0.012f, e)) { }
    else if (rng01(&w->rng) < 0.10f) loot_drop(w, p, e->x, e->z, goods_make(rng01(&w->rng) < 0.4f ? ITEM_TONIC : ITEM_TRINKET, 1), 0);
}

static void descent_foe_died(World *w, Entity *e);
static int curio_use(World *w, Player *p, Entity *e, Entity *o);
static void mob_die(World *w, Entity *e, Entity *killer)
{
    Entity *near[64];
    U32 n, i, sharers = 0;
    int world_foe = (MOBS[e->type].flags & (MF_WORLD | MF_HUSH)) != 0;
    if (!e->alive) return;
    e->alive = 0; e->time = 4; e->mind = MIND_IDLE; e->act_stage = 9; e->state = ES_DEAD;
    entity_act(e, ACTION_DIE);
    event_near(w, e, EV_KILL, 0, 0, killer ? killer->id : 0, e->id, e->type);
    if (e->spawn) { w->spawns[e->spawn - 1u].wait = e->flags & 1 ? 60 : rng_range(&w->rng, 28, 50); w->spawns[e->spawn - 1u].entity = 0; }
    n = world_near(w, e->space, e->x, e->z, 55, KIND_BIT(KIND_PLAYER), near, 64);
    for (i = 0; i < n; i++)
    {   /* whoever helped, and the first striker's party */
        int helped = 0; U32 k;
        if (!near[i]->player) { near[i]->tapped = 0; continue; }
        for (k = 0; k < THREAT_SLOTS; k++) if (e->threat[k].who && e->threat[k].amount > 1 && same_party(w, e->threat[k].who, near[i]->id)) helped = 1;
        if (e->tapped && same_party(w, e->tapped, near[i]->id)) helped = 1;
        near[i]->tapped = (U32)helped;
        sharers += (U32)helped;
    }
    for (i = 0; i < n; i++) if (near[i]->player && near[i]->tapped) { near[i]->tapped = 0; hero_reward_kill(w, player_of(w, near[i]), e, world_foe ? 1u : minu(sharers, 4)); }
    if (e->space) descent_foe_died(w, e);
    { Entity *by = killer && killer->minion ? NULL : killer; Player *q = by ? player_of(w, by) : NULL; if (q && !(e->flags & 2)) spark_felled(w, q, by, e); }
    if (MOBS[e->type].flags & MF_WORLD) for (i = 0; i < ZONE_COUNT; i++) if (w->terrors[i] == e->id) { w->terrors[i] = 0; w->terror_wait[i] = rng_range(&w->rng, 300, 540); }
}

static void hero_die(World *w, Entity *e)
{
    Player *p = player_of(w, e);
    U32 i;
    e->alive = 0; e->health = 0; e->state = ES_DEAD; e->shield = 0;
    for (i = 0; i < AURA_SLOTS; i++) e->auras[i].time = 0;
    entity_act(e, ACTION_DIE);
    event_near(w, e, EV_KILL, 1, 0, 0, e->id, 0);
    e->time = 12;       /* companions get up by themselves */
    if (!p) return;
    p->dead_time = 0; p->cast_time = 0; p->hero.deaths++; p->charges = 0;
    if (p->duel) { Entity *o = entity_at(w, p->duel); if (o && player_of(w, o)) player_of(w, o)->duel = 0; p->duel = 0; }
}

/* Kindled powers that answer a blow. */
static void hero_kindle_hit(World *w, Player *p, Entity *self, Entity *foe, F32 amount, int crit)
{
    Entity *near[12];
    U32 n, i;
    if (p->sparks[SPARK_COLD] && rng01(&w->rng) < 0.25f) aura_put(w, foe, AURA_SLOW, 3, 0, self->id);
    if (p->kindle_bits >> KINDLE_FIFTH & 1u) if (++p->fifth % 5u == 0)
    {
        n = world_near(w, foe->space, foe->x, foe->z, 5, FIGHTERS, near, 12);
        event_near(w, foe, EV_BLAST, 230, 0, self->id, wire_point(foe->x, foe->z), 500);
        for (i = 0; i < n; i++) if (hostile(w, self, near[i])) harm(w, self, near[i], self->might * 0.8f, 255, HF_NO_PROC, 1);
    }
    if (!crit) return;
    if (p->kindle_bits >> KINDLE_METRONOME & 1u) for (i = 0; i < ABILITY_SLOTS; i++) p->cooldown[i] = maxf(0, p->cooldown[i] - 1);
    if (p->kindle_bits >> KINDLE_ARC & 1u)
    {
        n = world_near(w, foe->space, foe->x, foe->z, 9, FIGHTERS, near, 12);
        for (i = 0; i < n; i++) if (near[i] != foe && hostile(w, self, near[i]))
        {
            event_near(w, foe, EV_BOLT, 230, 0, foe->id, near[i]->id, 120);
            harm(w, self, near[i], amount * 0.5f, 255, HF_NO_PROC, 1);
            break;
        }
    }
}

/* ---- orders ---- */
static void hero_place(World *w, Player *p, U32 space, F32 x, F32 z)
{
    Entity *e = entity_at(w, p->entity);
    Space s = space_of(w, space);
    if (!e) return;
    if (!space && e->side) { e->side = 0; hero_stats(w, p); }
    if (space != e->space) spark_clear(w, p);
    space_push_out(&s, &x, &z, BODY_RADIUS);
    e->space = (U16)space; e->x = x; e->z = z; e->y = space_height(&s, x, z);
    motion_init(&p->motion, x, e->y, z);
    p->target = 0; p->cast_time = 0; p->move_credit = 0;
}

static void hero_cast(World *w, Player *p, U32 slot, F32 x, F32 z)
{
    Entity *e = entity_at(w, p->entity), *target;
    const AbilityInfo *a;
    U32 index;
    F32 cost, d;
    Caster c;
    Space s;
    if (!e || !e->alive || slot >= ABILITY_SLOTS) return;
    index = p->hero.class_id * ABILITY_SLOTS + slot;
    a = &ABILITIES[index];
    s = space_of(w, e->space);
    if (p->hero.level < a->level) { note(p, NOTE_LEVEL, a->level); return; }
    if (aura_on(e, AURA_STUN) || aura_on(e, AURA_SILENCE) || p->cast_time > 0) return;
    if (p->cooldown[slot] > 0.12f || (!(a->flags & AF_NO_GCD) && p->wait_all > 0.12f)) { note(p, NOTE_NOT_READY, (S32)slot); return; }
    if ((a->flags & AF_SPEND) && !p->charges) { note(p, NOTE_NO_CHARGE, 0); return; }
    cost = a->cost;
    if (p->resource < cost) { note(p, NOTE_NO_RESOURCE, 0); return; }
    target = entity_at(w, p->target);
    if (a->shape == SHAPE_FOE || a->shape == SHAPE_BOLT || a->shape == SHAPE_LEAP)
    {
        F32 reach;
        if (!target || !hostile(w, e, target) || target->space != e->space) { note(p, NOTE_NO_TARGET, 0); return; }
        d = distance(e->x, e->z, target->x, target->z); reach = a->range + target->size * 0.7f + 0.6f;
        if (d > reach) { note(p, NOTE_TOO_FAR, 0); return; }
        if (!space_sees(&s, e->x, e->z, target->x, target->z)) { note(p, NOTE_NO_SIGHT, 0); return; }
        e->face = atan2f(target->x - e->x, target->z - e->z);
    }
    else if (a->shape == SHAPE_FRIEND)
    {
        if (!target || target->kind != KIND_PLAYER || !target->alive || target->space != e->space || hostile(w, e, target)) target = e;
        if (distance(e->x, e->z, target->x, target->z) > a->range + 1) { note(p, NOTE_TOO_FAR, 0); return; }
    }
    if (a->shape == SHAPE_GROUND)
    {
        d = distance(e->x, e->z, x, z);
        if (d > a->range) { x = e->x + (x - e->x) * a->range / d; z = e->z + (z - e->z) * a->range / d; }
        e->face = atan2f(x - e->x, z - e->z);
    }
    else { x = e->x; z = e->z; }
    e->state &= (U8)~ES_RIDE;
    if (!(a->flags & AF_NO_GCD)) p->wait_all = maxf(0.6f, GCD * haste_factor(e));
    if (a->cast > 0)
    {
        p->cast_total = p->cast_time = a->cast * haste_factor(e); p->cast_ability = slot; p->cast_target = target ? target->id : 0; p->cast_x = x; p->cast_z = z;
        return;
    }
    p->resource = clampf(p->resource - cost + a->gain, 0, 100);
    p->cooldown[slot] = ability_cooldown(p, a, slot) * haste_factor(e);
    c.self = e; c.player = p; c.charges = p->charges;
    p->charges = ability_release(w, &c, index, target, x, z);
    e->combat = maxf(e->combat, 1.5f);
}
static void hero_cast_finish(World *w, Player *p, Entity *e)
{
    U32 slot = p->cast_ability, index = p->hero.class_id * ABILITY_SLOTS + slot;
    const AbilityInfo *a = &ABILITIES[index];
    Entity *target = entity_at(w, p->cast_target);
    Caster c;
    p->cast_time = 0;
    if ((a->shape == SHAPE_BOLT || a->shape == SHAPE_FOE) && (!target || !hostile(w, e, target))) return;
    if (a->shape == SHAPE_FRIEND && (!target || !target->alive)) target = e;
    if (p->resource < a->cost) { note(p, NOTE_NO_RESOURCE, 0); return; }
    p->resource = clampf(p->resource - a->cost + a->gain, 0, 100);
    p->cooldown[slot] = ability_cooldown(p, a, slot) * haste_factor(e);
    c.self = e; c.player = p; c.charges = p->charges;
    p->charges = ability_release(w, &c, index, target, p->cast_x, p->cast_z);
}

static Entity *hero_near_person(World *w, Entity *e, U32 flag)
{
    Entity *near[8];
    U32 n = world_near(w, e->space, e->x, e->z, 7, KIND_BIT(KIND_PERSON), near, 8), i;
    for (i = 0; i < n; i++) if (PEOPLE[near[i]->type].flags & flag) return near[i];
    return NULL;
}
static int hero_near_who(World *w, Entity *e, U32 who)
{
    Entity *near[8];
    U32 n = world_near(w, e->space, e->x, e->z, 8, KIND_BIT(KIND_PERSON), near, 8), i;
    for (i = 0; i < n; i++) if (near[i]->type == who) return 1;
    return 0;
}

static void hero_use(World *w, Player *p, Entity *e, U32 slot)
{
    static const Item none;
    Item *it;
    if (slot >= BAG_MAX || !e->alive) return;
    it = &p->hero.bag[slot];
    switch (it->kind)
    {
    case ITEM_TONIC:
        if (p->tonic_wait > 0) { note(p, NOTE_NOT_READY, 99); return; }
        p->tonic_wait = 20; mend(w, NULL, e, e->health_max * 0.4f, 255, 0);
        break;
    case ITEM_FISH: case ITEM_FISH + 2u: case ITEM_FISH + 4u: case ITEM_FISH + 6u: case ITEM_FISH + 8u: aura_put(w, e, AURA_WELL_FED, 300, 0, e->id); break;
    case ITEM_FISH + 1u: case ITEM_FISH + 3u: case ITEM_FISH + 5u: case ITEM_FISH + 7u: case ITEM_FISH + 9u:
    case ITEM_STEW: aura_put(w, e, AURA_WELL_FED, 900, 0, e->id); break;
    case ITEM_SUPPER:
    {
        Entity *near[48];
        U32 n = world_near(w, e->space, e->x, e->z, SUPPER_REACH, KIND_BIT(KIND_PLAYER), near, 48), i, fed = 0;
        event_near(w, e, EV_BLAST, 233, 0, e->id, wire_point(e->x, e->z), (S32)(SUPPER_REACH * 100));
        for (i = 0; i < n; i++) if (near[i]->alive) { aura_put(w, near[i], AURA_WELL_FED, 1800, 0, e->id); aura_put(w, near[i], AURA_LAMPLIT, 600, 0, e->id); fed++; }
        note(p, NOTE_SUPPER, (S32)fed);
        break;
    }
    case ITEM_FLARE:
    {
        Entity *near[32];
        U32 n = world_near(w, e->space, e->x, e->z, 12, KIND_BIT(KIND_MOB), near, 32), i;
        event_near(w, e, EV_BLAST, 231, 0, e->id, wire_point(e->x, e->z), 1200);
        for (i = 0; i < n; i++) if (near[i]->alive) { harm(w, e, near[i], e->might * (MOBS[near[i]->type].flags & MF_HUSH ? 5.0f : 1.5f), 255, 0, 1); aura_put(w, near[i], AURA_SLOW, 6, 0, e->id); }
        break;
    }
    case ITEM_RECALL:
        if (e->combat > 0) { note(p, NOTE_IN_FIGHT, 0); return; }
        if (e->space) { note(p, NOTE_NOT_READY, 98); return; }
        event_near(w, e, EV_BLAST, 232, 0, e->id, wire_point(e->x, e->z), 300);
        hero_place(w, p, 0, PLACES[p->hero.home].x + 3, PLACES[p->hero.home].z + (PLACES[p->hero.home].kind == PLACE_TOWN ? 22.0f : 14.0f));
        break;
    case ITEM_LETTER: if (!letter_dig(w, p, e, *it)) return; break;
    default: return;
    }
    if (--it->count == 0) *it = none;
    p->dirty = 1;
}

static void descend_leave(World *w, Player *p, Entity *e);
static void fish_order(World *w, Player *p, Entity *e);
static void fish_tick(World *w, Player *p, Entity *e);
static void seek_order(World *w, Player *p, Entity *e, U32 want, U32 depth);
static void hero_interact(World *w, Player *p, Entity *e, U32 id)
{
    Entity *o = entity_at(w, id);
    if (!o || o->space != e->space || dist2(o->x, o->z, e->x, e->z) > 7 * 7 || !e->alive) return;
    if (o->kind == KIND_NODE && o->alive)
    {
        U32 kind = o->type == NODE_BLOOM ? ITEM_BLOOM : ITEM_ORE;
        o->alive = 0; o->time = 0.5f;
        if (o->spawn) { w->spawns[o->spawn - 1u].wait = 45; w->spawns[o->spawn - 1u].entity = 0; }
        entity_act(e, ACTION_BOW);
        event_push(p, EV_TAKE, kind, 0, o->id, 0, 0);
        item_give(w, p, goods_make(kind, 1u + (rng01(&w->rng) < 0.25f) + (p->kindle_bits >> KINDLE_GREED & 1u)));
        quest_advance(w, p, GOAL_GATHER, kind, 1);
        bounty_advance(w, p, GOAL_GATHER, kind, 1);
        xp_give(w, p, 4u + p->hero.level * 2u);
    }
    else if (o->kind == KIND_CHEST && o->alive)
    {
        F32 luck = o->power > 0 ? o->power : 2.0f;
        U32 level = o->level ? o->level : p->hero.level, k, count = o->power > 2.5f ? 2u : 1u;
        if (o->type == CHEST_BURIED) { if (!letter_chest(w, p, e, o)) return; }
        else if (o->type >= CHEST_LAMP) { if (!curio_use(w, p, e, o)) return; }
        else if (o->space)
        {   /* in descents a chest has something for everyone who stands by */
            Entity *near[16];
            U32 n = world_near(w, o->space, o->x, o->z, 60, KIND_BIT(KIND_PLAYER), near, 16), i;
            if (w->places[o->space].leaders && o->owner == 1u) { note(p, NOTE_SEALED, 0); return; }
            for (i = 0; i < n; i++) if (near[i]->player)
            {
                Player *q = player_of(w, near[i]);
                for (k = 0; k < count; k++) loot_drop(w, q, o->x, o->z + 1, item_make(w, slot_wanted(w, q), level, maxu(RARE_FINE, rarity_roll(w, luck))), 0);
                loot_drop(w, q, o->x, o->z + 1, goods_make(ITEM_GLIM, 1u + count * 2u), 0);
                loot_drop(w, q, o->x, o->z + 1, goods_make(0, 0), (U32)((F32)level * 5 * luck));
            }
        }
        else
        {
            loot_drop(w, p, o->x, o->z + 1, item_make(w, slot_wanted(w, p), level, maxu(RARE_FINE, rarity_roll(w, luck))), 0);
            loot_drop(w, p, o->x, o->z + 1, goods_make(0, 0), 5u + level * 6u);
            if (rng01(&w->rng) < 0.6f) loot_drop(w, p, o->x, o->z + 1, goods_make(ITEM_TONIC, 2), 0);
            letter_find(w, p, 0.1f, o);
            if (o->spawn) { w->spawns[o->spawn - 1u].wait = 240; w->spawns[o->spawn - 1u].entity = 0; }
        }
        o->alive = 0; o->time = o->type >= CHEST_LAMP ? 1e6f : 6;
        entity_act(e, ACTION_BOW);
        event_near(w, o, EV_TAKE, o->type >= CHEST_LAMP ? 97u + o->type : 100, 0, o->id, 0, 0);
    }
    else if (o->kind == KIND_STAIR) descend_leave(w, p, e);
    else if (o->kind == KIND_PERSON)
    {
        U32 i, home = PEOPLE[o->type].place;
        quest_advance(w, p, GOAL_TALK, o->type, 1);
        for (i = 0; i < BOUNTY_SLOTS; i++) if ((PEOPLE[o->type].flags & NF_BOUNTY) && !p->hero.bounties[i].need) bounty_new(w, p, i);
        if ((PLACES[home].kind == PLACE_TOWN || PLACES[home].kind == PLACE_CAMP) && p->hero.home != home) { p->hero.home = (U8)home; p->dirty = 1; note(p, NOTE_LAMP, (S32)home); }
    }
}

static void quest_finish(World *w, Player *p, Entity *e, U32 q)
{
    const QuestInfo *info;
    WireQuest *a;
    if (q >= QUEST_COUNT) return;
    info = &QUESTS[q];
    a = quest_active(p, q);
    if (!a || !(a->state & QS_READY) || !hero_near_who(w, e, info->taker)) return;
    memset(a, 0, sizeof *a);
    p->hero.quests_done[q / 32u] |= 1u << (q % 32u);
    event_push(p, EV_QUEST_DONE, q, 0, 0, 0, 0);
    xp_give(w, p, level_xp(minu(info->level, p->hero.level)) * info->xp_percent / 100u);
    gold_give(w, p, info->gold);
    if (info->reward_slot != NO_ITEM) item_give(w, p, item_make(w, info->reward_slot, maxu(info->level, info->level >= LEVEL_MAX ? p->hero.level + 3u : 1u), info->reward_rarity));
    if (q == QUEST_STAG) p->hero.rides = 1;
    if (q == 1u) item_give(w, p, goods_make(ITEM_STEW, 2));
    deed_give(w, p, DEED_FIRST_LIGHT);
    p->dirty = 1;
}

static void party_order(World *w, Player *p, Entity *e, const WireAction *a);
static void lodge_order(World *w, Player *p, const WireAction *a);
static void lodge_found(World *w, Player *p, const char *raw);
static void descend_order(World *w, Player *p, Entity *e, U32 descent, U32 depth);
static void descend_leave(World *w, Player *p, Entity *e);

static void hero_act(World *w, Player *p, const WireAction *a)
{
    static const Item none;
    Entity *e = entity_at(w, p->entity);
    if (!e) return;
    switch (a->type)
    {
    case ACT_CAST: hero_cast(w, p, a->a, place_unwire((U16)(a->b & 65535u)), place_unwire((U16)(a->b >> 16))); break;
    case ACT_USE: hero_use(w, p, e, a->a); break;
    case ACT_WEAR:
        if (a->a < BAG_MAX && item_is_gear(p->hero.bag[a->a]))
        {
            Item it = p->hero.bag[a->a];
            U32 slot = it.kind - ITEM_GEAR;
            p->hero.bag[a->a] = p->hero.worn[slot]; p->hero.worn[slot] = it;
            hero_stats(w, p); p->dirty = 1;
        }
        break;
    case ACT_UNWEAR:
        if (a->a < SLOT_COUNT && p->hero.worn[a->a].kind && bag_add(p, p->hero.worn[a->a])) { p->hero.worn[a->a] = none; hero_stats(w, p); p->dirty = 1; }
        break;
    case ACT_SWAP:
        if (a->a < BAG_MAX && a->b < BAG_MAX) { Item it = p->hero.bag[a->a]; p->hero.bag[a->a] = p->hero.bag[a->b]; p->hero.bag[a->b] = it; p->dirty = 1; }
        break;
    case ACT_SELL:
        if (a->a < BAG_MAX && p->hero.bag[a->a].kind && hero_near_person(w, e, NF_SHOP))
        { gold_give(w, p, item_price(p->hero.bag[a->a]) * p->hero.bag[a->a].count); p->hero.bag[a->a] = none; p->dirty = 1; }
        break;
    case ACT_SELL_JUNK:
        if (hero_near_person(w, e, NF_SHOP))
        {
            U32 i, gold = 0;
            for (i = 0; i < BAG_MAX; i++)
            {
                Item it = p->hero.bag[i];
                if (it.kind != ITEM_TRINKET && !(item_is_gear(it) && it.rarity <= a->a)) continue;
                if (item_is_gear(it) && item_score(it) > item_score(p->hero.worn[it.kind - ITEM_GEAR])) continue;      /* never sells an improvement */
                gold += item_price(it) * it.count; p->hero.bag[i] = none;
            }
            gold_give(w, p, gold); p->dirty = 1;
        }
        break;
    case ACT_BUY:
    {
        const GoodsInfo *g = goods_find(a->a);
        U32 count = clampf((F32)a->b, 1, 20);
        if (!g || a->a >= ITEM_LETTER || !hero_near_person(w, e, NF_SHOP)) break;
        if (p->hero.gold < g->price * count) { note(p, NOTE_NO_GOLD, 0); break; }
        if (!bag_add(p, goods_make(a->a, count))) { note(p, NOTE_BAG_FULL, 0); break; }
        p->hero.gold -= g->price * count; p->dirty = 1;
        break;
    }
    case ACT_COOK:
    {   /* fish and flowers into a supper; the everyday fish go into the pot first */
        U32 fish = 0, k, pass, need = SUPPER_FISH;
        if (!hero_near_person(w, e, NF_SHOP)) break;
        for (k = 0; k < FISH_COUNT; k++) fish += bag_count(p, ITEM_FISH + k);
        if (fish < SUPPER_FISH || bag_count(p, ITEM_BLOOM) < SUPPER_BLOOM) { note(p, NOTE_SUPPER, 0); break; }
        for (pass = 0; pass < 2u; pass++) for (k = pass; k < FISH_COUNT && need; k += 2u) { U32 take = minu(need, bag_count(p, ITEM_FISH + k)); if (take) bag_take(p, ITEM_FISH + k, take); need -= take; }
        bag_take(p, ITEM_BLOOM, SUPPER_BLOOM); item_give(w, p, goods_make(ITEM_SUPPER, 1)); p->dirty = 1;
        break;
    }
    case ACT_BREAK:
        if (a->a < BAG_MAX && item_is_gear(p->hero.bag[a->a]) && hero_near_person(w, e, NF_SMITH))
        {
            Item it = p->hero.bag[a->a];
            p->hero.bag[a->a] = none;
            item_give(w, p, goods_make(ITEM_GLIM, 1u + it.rarity * (1u + it.rarity) / 2u + it.plus));
        }
        break;
    case ACT_STRENGTHEN:
        if (a->a < SLOT_COUNT && p->hero.worn[a->a].kind && hero_near_person(w, e, NF_SMITH))
        {
            Item *it = &p->hero.worn[a->a];
            U32 glim = 2u + it->plus * 2u, gold = 10u + it->level * 3u * (1u + it->plus), other = it->plus >= 3u ? it->plus - 2u : 0u;
            if (it->plus >= 10u) break;
            if (bag_count(p, ITEM_GLIM) < glim || bag_count(p, ITEM_ORE) < other) { note(p, NOTE_NO_GLIM, (S32)glim); break; }
            if (p->hero.gold < gold) { note(p, NOTE_NO_GOLD, 0); break; }
            bag_take(p, ITEM_GLIM, glim); bag_take(p, ITEM_ORE, other); p->hero.gold -= gold; it->plus++;
            if (it->plus == 10u) deed_give(w, p, DEED_PLUS10);
            hero_stats(w, p); p->dirty = 1; note(p, NOTE_STRONGER, it->plus);
        }
        break;
    case ACT_REFORGE:
        if (a->a < SLOT_COUNT && p->hero.worn[a->a].kind && hero_near_person(w, e, NF_SMITH))
        {   /* new statistics, or a new power for a Kindled one; the level catches up a little */
            Item *it = &p->hero.worn[a->a];
            U32 glim = 4u + it->rarity * 3u, bloom = 3;
            if (bag_count(p, ITEM_GLIM) < glim || bag_count(p, ITEM_BLOOM) < bloom) { note(p, NOTE_NO_GLIM, (S32)glim); break; }
            bag_take(p, ITEM_GLIM, glim); bag_take(p, ITEM_BLOOM, bloom);
            it->seed = (U16)(rng_u32(&w->rng) >> 9);
            if (it->level < p->hero.level) it->level = (U8)minu(p->hero.level, it->level + 2u);
            hero_stats(w, p); p->dirty = 1; note(p, NOTE_STRONGER, 0);
        }
        break;
    case ACT_TALENT:
        if (a->a < TALENT_ROWS && a->b < TALENT_CHOICES && p->hero.level >= TALENT_LEVEL[a->a])
        {
            if (e->combat > 0) { note(p, NOTE_IN_FIGHT, 0); break; }
            p->hero.talents[a->a] = (U8)(a->b + 1u); hero_stats(w, p); p->dirty = 1; note(p, NOTE_LEARNED, 0);
        }
        break;
    case ACT_SPARK: spark_take(w, p, e, a->a); break;
    case ACT_MARKET_LOOK: case ACT_MARKET_OFFER: case ACT_MARKET_BUY: case ACT_MARKET_BACK: market_order(w, p, e, a); break;
    case ACT_HOLD: hold_order(w, p, e); break;
    case ACT_FRIEND: friend_order(w, p, a); break;
    case ACT_LOOK:
    {   /* b: skin, hair, its colour, cloth and build, a byte each */
        U32 i, price = LOOK_PRICE * p->hero.level; static const U8 mask[4] = { 7, 15, 7, 15 }; U8 look[4];
        for (i = 0; i < 4u; i++) look[i] = (U8)(a->b >> (i * 8u) & mask[i]);
        if (!hero_near_person(w, e, NF_STABLE) || !memcmp(look, p->hero.look, 4)) break;
        if (p->hero.gold < price) { note(p, NOTE_NO_GOLD, 0); break; }
        p->hero.gold -= price; memcpy(p->hero.look, look, 4); p->dirty = 1;
        event_near(w, e, EV_BLAST, 235, 0, e->id, wire_point(e->x, e->z), 150);
        break;
    }
    case ACT_GLOW:
    {   /* a: a statistic, or anything else to take every step back */
        U32 i, spent = 0;
        if (p->hero.level < LEVEL_MAX) break;
        if (e->combat > 0) { note(p, NOTE_IN_FIGHT, 0); break; }
        for (i = 0; i < STAT_COUNT; i++) spent += p->hero.glow[i];
        if (a->a >= STAT_COUNT) memset(p->hero.glow, 0, sizeof p->hero.glow);
        else for (i = clampf((F32)a->b, 1, 10); i && spent < p->hero.afterglow && p->hero.glow[a->a] < GLOW_CAP; i--, spent++) p->hero.glow[a->a]++;
        hero_stats(w, p); p->dirty = 1;
        break;
    }
    case ACT_QUEST_TAKE:
        if (a->a < QUEST_COUNT && quest_open(p, a->a) && hero_near_who(w, e, QUESTS[a->a].giver))
        {
            U32 i;
            for (i = 0; i < QUEST_SLOTS; i++) if (!p->hero.quests[i].id)
            {
                p->hero.quests[i].id = (U8)(a->a + 1u); p->hero.quests[i].count = 0; p->hero.quests[i].state = QS_ACTIVE;
                event_push(p, EV_QUEST, a->a, 1, 0, QUESTS[a->a].count, 0); p->dirty = 1;
                break;
            }
        }
        break;
    case ACT_QUEST_DONE: quest_finish(w, p, e, a->a); break;
    case ACT_QUEST_DROP: { WireQuest *q = a->a < QUEST_COUNT ? quest_active(p, a->a) : NULL; if (q) { memset(q, 0, sizeof *q); p->dirty = 1; } break; }
    case ACT_INTERACT: hero_interact(w, p, e, a->b); break;
    case ACT_RIDE:
        if (e->state & ES_RIDE) { e->state &= (U8)~ES_RIDE; break; }
        if (!p->hero.rides) { note(p, NOTE_NO_STAG, 0); break; }
        if (e->combat > 0) { note(p, NOTE_IN_FIGHT, 0); break; }
        if (!e->space && e->alive && !p->motion.swimming) e->state |= ES_RIDE;
        break;
    case ACT_EMOTE: if (a->a >= ACTION_WAVE && a->a <= ACTION_LAUGH && e->alive) { entity_act(e, a->a); e->action_time = 3; } break;
    case ACT_TITLE: if (a->a == 0 || (a->a <= DEED_COUNT && (p->hero.deeds >> (a->a - 1u) & 1u) && DEEDS[a->a - 1u].title[0])) { p->hero.title = (U8)a->a; p->dirty = 1; } break;
    case ACT_RELEASE:
        if (e->alive || p->dead_time < 2 || e->side) break;
        e->alive = 1; e->state = 0; e->health = e->health_max * 0.6f; e->combat = 0;
        if (e->space && w->places[e->space].hold) hold_get_up(w, p, e);
        else if (e->space) { const Room *r = &w->places[e->space].dig.rooms[0]; hero_place(w, p, e->space, room_x(r), room_z(r)); }
        else
        {   /* the nearest lamp */
            U32 i, best = 0;
            for (i = 0; i < PLACE_COUNT; i++) if ((PLACES[i].kind == PLACE_TOWN || PLACES[i].kind == PLACE_CAMP) && dist2(e->x, e->z, PLACES[i].x, PLACES[i].z) < dist2(e->x, e->z, PLACES[best].x, PLACES[best].z)) best = i;
            hero_place(w, p, 0, PLACES[best].x + 3, PLACES[best].z + 14);
        }
        break;
    case ACT_BOUNTY:
        if (a->a < BOUNTY_SLOTS && hero_near_person(w, e, NF_BOUNTY))
        { if (p->hero.gold < 10u) { note(p, NOTE_NO_GOLD, 0); break; } p->hero.gold -= 10u; bounty_new(w, p, a->a); p->dirty = 1; }
        break;
    case ACT_DESCEND: descend_order(w, p, e, a->a, a->b); break;
    case ACT_EXIT: descend_leave(w, p, e); break;
    case ACT_WATCH: watch_order(w, p, e, a->a); break;
    case ACT_FISH: fish_order(w, p, e); break;
    case ACT_SEEK: seek_order(w, p, e, a->a, a->b); break;
    case ACT_LAMPLING: lampling_order(p, a->a); break;
    case ACT_DAILY: descend_order(w, p, e, DESCENT_COUNT, 0); break;
    case ACT_OFFER: case ACT_OFFER_GOLD: case ACT_AGREE: case ACT_TRADE_END: case ACT_LODGE_LEAVE: lodge_order(w, p, a); break;
    default: party_order(w, p, e, a); break;
    }
}

static void said_push(Player *p, U32 kind, const char *who, const char *text)
{
    WireSaid *s = &p->said[p->said_count++ % SAID_RING];
    s->kind = (U8)kind;
    text_copy(s->who, sizeof s->who, who);
    text_copy(s->text, sizeof s->text, text);
}
static void hero_say(World *w, Player *p, U32 kind, const char *raw)
{
    char text[SAY_MAX_LR];
    U32 i, n = 0;
    Entity *e = entity_at(w, p->entity);
    if (!e || (p->say_wait > 0 && !(p->helper && kind == SAY_WHISPER))) return;      /* a traveller always finds breath to answer */
    for (i = 0; i < 59u && raw[i]; i++) if (raw[i] >= 32 && raw[i] < 127) text[n++] = raw[i];
    text[n] = 0;
    if (!n) return;
    p->say_wait = 0.7f;
    if (kind == SAY_FOUND) { lodge_found(w, p, text); return; }
    if (kind == SAY_WHISPER) { whisper(w, p, text); return; }
    if (kind == SAY_LODGE && !p->hero.lodge) return;
    for (i = 0; i < w->player_limit; i++)
    {
        Player *q = &w->players[i];
        Entity *o = entity_at(w, q->entity);
        if (!o) continue;
        if (kind == SAY_NEAR && (o->space != e->space || dist2(o->x, o->z, e->x, e->z) > 50 * 50)) continue;
        if (kind == SAY_PARTY && !same_party(w, o->id, e->id)) continue;
        if (kind == SAY_LODGE && q->hero.lodge != p->hero.lodge) continue;
        said_push(q, kind, p->hero.name, text);
    }
}

/* Takes one packet of a player's wishes. Nothing in it is trusted. */
void world_input(World *w, U32 index, const WireInput *in)
{
    Player *p = &w->players[index];
    U32 i;
    if (!p->entity) return;
    if (in->move_sequence > p->move_seen && in->move_sequence - p->move_seen < 100000u)
    {
        for (i = 0; i < INPUT_MOVES; i++)
        {
            U32 seq;
            if (in->move_sequence + i + 1u < INPUT_MOVES + 1u) continue;
            seq = in->move_sequence - (INPUT_MOVES - 1u) + i;
            if (seq <= p->move_seen) continue;
            if (seq > p->move_seen + 1u && p->move_seen && seq - p->move_seen > INPUT_MOVES) p->move_done = seq - 1u;     /* a long gap: forget it */
            p->moves[seq & 31u] = in->moves[i];
            p->move_seen = seq;
        }
        if (p->move_seen - p->move_done > 12u) p->move_done = p->move_seen - 3u;
    }
    p->target = in->target;
    for (i = 0; i < 2u; i++) if (in->actions[i].sequence == p->action_done + 1u && in->actions[i].type)
    {
        p->action_done++;
        if (in->actions[i].type < ACT_COUNT) hero_act(w, p, &in->actions[i]);
    }
    if (in->say_sequence > p->say_done)
    {
        char text[60];
        memcpy(text, in->say, 59); text[59] = 0;
        p->say_done = in->say_sequence;
        if (in->say_kind > SAY_JOIN && in->say_kind <= SAY_WHISPER) hero_say(w, p, in->say_kind, text);
    }
}

static void hero_tick(World *w, U32 index)
{
    Player *p = &w->players[index];
    Entity *e = entity_at(w, p->entity);
    U32 i, steps;
    Space s;
    F32 rate;
    if (!e) return;
    s = space_of(w, e->space);
    p->hero.seconds += w->tick % TICK_HZ == 0; if (w->minute) p->hero.seen = w->minute;
    p->visit += TICK_DT; if (p->slept >= 5u && p->visit > 2.5f) { note(p, NOTE_REST, (S32)p->slept); p->slept = 0; }
    p->wait_all = maxf(0, p->wait_all - TICK_DT); p->tonic_wait = maxf(0, p->tonic_wait - TICK_DT); p->stubborn_wait = maxf(0, p->stubborn_wait - TICK_DT);
    p->say_wait = maxf(0, p->say_wait - TICK_DT);
    trade_tick(w, p, e); fish_tick(w, p, e);
    p->invite_time -= TICK_DT; if (p->invite_time <= 0) p->invite_from = 0;
    rate = TICK_DT * (aura_on(e, AURA_HASTE) ? 1.25f : 1.0f);
    for (i = 0; i < ABILITY_SLOTS; i++) p->cooldown[i] = maxf(0, p->cooldown[i] - rate);

    /* feet: one order a tick, two when some arrived late; never more than time allows */
    p->speed = RUN_SPEED * entity_speed_factor(e) * (e->state & ES_RIDE ? 1.85f : 1.0f) * (1 + 0.1f * p->sparks[SPARK_STRIDE]);
    if (!e->alive || (e->side && w->places[e->space].watch.begin > 0)) p->speed = 0;
    if (p->cast_time > 0) p->speed *= 0.35f;
    p->move_credit = minu(p->move_credit + 1u, 8);
    steps = p->move_seen - p->move_done;
    if (steps > 3u) steps = 2; else if (steps > 1u) steps = 1;
    while (steps-- && p->move_credit)
    {
        MoveInput in = p->moves[++p->move_done & 31u];
        p->move_credit--;
        if (!e->alive) in.buttons = 0;
        if (in.buttons & (MOVE_JUMP | MOVE_ROLL | MOVE_GO)) if (e->action >= ACTION_WAVE) e->action = ACTION_IDLE;
        if (e->state & ES_RIDE) in.buttons &= (U8)~MOVE_ROLL;
        { U8 rolling = p->motion.rolling; motion_step(&s, &p->motion, in, p->speed);
          if (p->motion.rolling && !rolling) { p->cast_time = 0;
            if ((p->kindle_bits >> KINDLE_TRAIL & 1u) || talent_taken(p, TALENT_ROLL_FIRE, 255) || p->sparks[SPARK_ROLLING]) patch_make(w, e, e->x, e->z, 2.4f, 4, e->might * (0.45f + 0.35f * p->sparks[SPARK_ROLLING]), 1); } }
        e->face = (F32)in.face * (TAU_F / 256.0f);
        e->x = p->motion.x; e->y = p->motion.y; e->z = p->motion.z;
        p->idle = in.buttons ? 0 : p->idle + TICK_DT;
    }
    e->state = (U8)((e->state & (ES_RIDE | ES_DEAD)) | (e->combat > 0 ? ES_FIGHT : 0) | (p->motion.rolling ? ES_ROLL : 0) | (p->motion.swimming ? ES_SWIM : 0) |
                    (!p->motion.on_ground && !p->motion.swimming ? ES_AIR : 0) | (p->cast_time > 0 ? ES_CAST : 0));
    if (p->motion.swimming) e->state &= (U8)~ES_RIDE;
    if (!e->alive) { p->dead_time += TICK_DT; return; }

    /* breath, blood */
    if (p->hero.class_id == CLASS_BULWARK) { if (e->combat <= 0) p->resource = maxf(0, p->resource - 4 * TICK_DT); else p->resource = minf(100, p->resource + CLASSES[0].regen * TICK_DT); }
    else p->resource = minf(100, p->resource + CLASSES[p->hero.class_id].regen * (1 + e->haste) * (aura_on(e, AURA_HASTE) ? 1.25f : 1) * (e->combat > 0 ? 1.0f : 2.0f) * TICK_DT);
    if (e->combat <= 0)
    {
        if (!place_has_omen(w, e->space, OMEN_TITHE)) e->health = minf(e->health_max, e->health + e->health_max * 0.045f * TICK_DT);
        if (p->charges && w->tick % 90u == 0) p->charges--;
    }
    if (p->cast_time > 0)
    {
        if (aura_on(e, AURA_STUN) || aura_on(e, AURA_SILENCE)) p->cast_time = 0;
        else { p->cast_time -= TICK_DT; if (p->cast_time <= 0) hero_cast_finish(w, p, e); }
    }
    if ((p->kindle_bits >> KINDLE_ORBIT & 1u) && e->combat > 0 && (p->orbit_wait -= TICK_DT) <= 0)
    {
        Entity *t = entity_at(w, p->target);
        p->orbit_wait = 1.5f;
        if (t && hostile(w, e, t) && t->space == e->space && dist2(t->x, t->z, e->x, e->z) < 20 * 20)
        { event_near(w, e, EV_BOLT, 230, 0, e->id, t->id, 300); harm(w, e, t, e->might * 0.4f, 255, HF_NO_PROC, 0.3f); }
    }

    if (p->sparks[SPARK_SUN] && e->combat > 0 && (p->sun_wait -= TICK_DT) <= 0)
    {
        Entity *t = entity_at(w, p->target);
        p->sun_wait = 1.5f;
        if (t && hostile(w, e, t) && t->space == e->space && dist2(t->x, t->z, e->x, e->z) < 20 * 20)
        { event_near(w, e, EV_BOLT, 230, 0, e->id, t->id, 300); harm(w, e, t, e->might * 0.4f * p->sparks[SPARK_SUN], 255, HF_NO_PROC, 0.3f); }
    }

    /* once a second: where are we? */
    if ((w->tick + index) % TICK_HZ == 0)
    {
        if (!e->space)
        {
            U32 zone = island_zone(e->x, e->z), q;
            if (p->seen_zone != zone + 1u) { p->seen_zone = zone + 1u; note(p, NOTE_ZONE, (S32)zone); }
            if (!(p->hero.lands >> zone & 1u)) { p->hero.lands |= 1u << zone; p->dirty = 1; if (p->hero.lands == 31u) deed_give(w, p, DEED_WALKER); }
            if (w->flames[zone] >= 1u) aura_put(w, e, AURA_LAMPLIT, 3, 0, 0);
            for (q = 0; q < PLACE_COUNT; q++) if (dist2(e->x, e->z, PLACES[q].x, PLACES[q].z) < PLACES[q].radius * PLACES[q].radius) quest_advance(w, p, GOAL_VISIT, q, 1);
            if (space_height(&s, e->x, e->z) < -12) aura_put(w, e, AURA_HUSHED, 1.5f, 0, 0);
            p->hero.x = e->x; p->hero.z = e->z;
        }
    }
    if (p->duel) { Entity *o = entity_at(w, p->duel); if (!o || o->space != e->space || dist2(o->x, o->z, e->x, e->z) > 60 * 60) { if (o && player_of(w, o)) player_of(w, o)->duel = 0; p->duel = 0; note(p, NOTE_DUEL, 0); } }
}
