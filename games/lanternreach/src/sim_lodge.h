/* sim_lodge.h - what people do together over days: lodges, the dark of the day, and trade. Part of sim.c. */

/* ---- lodges ----
   A lodge lives in w->lodges; a hero carries its id. For players present w->lodge_of says
   which entry that is, because every update to everybody needs to know. */
static U32 lodge_level(U32 light) { U32 n = 1; while (n < LODGE_LEVELS && light >= LODGE_LIGHT * n * n) n++; return n; }
static Lodge *lodge_of(World *w, const Player *p) { U32 k = w->lodge_of[(U32)(p - w->players)]; return k ? &w->lodges[k - 1u] : NULL; }

static void lodge_light(World *w, Player *p, U32 light)
{
    Lodge *l = lodge_of(w, p);
    U32 before, i;
    if (!l) return;
    before = lodge_level(l->light); l->light = minu(l->light + light, 9999999u);
    if (lodge_level(l->light) == before) return;
    for (i = 0; i < w->player_limit; i++) if (w->players[i].entity && lodge_of(w, &w->players[i]) == l) note(&w->players[i], NOTE_LODGE_LEVEL, (S32)lodge_level(l->light));
}
static void lodge_enter(World *w, Player *p, Lodge *l, U32 rank)
{
    p->hero.lodge = l->id; p->hero.lodge_rank = rank; p->dirty = 1; l->members++;
    w->lodge_of[p - w->players] = (U16)(l - w->lodges + 1);
    deed_give(w, p, DEED_LODGE); note(p, NOTE_LODGE, 1);
}
static void lodge_leave(World *w, Player *p)
{
    Lodge *l = lodge_of(w, p);
    U32 i;
    p->hero.lodge = 0; w->lodge_of[p - w->players] = 0; p->dirty = 1;
    if (!l) return;
    note(p, NOTE_LODGE, 0);
    if (l->members) l->members--;
    if (!l->members) { memset(l, 0, sizeof *l); return; }
    if (p->hero.lodge_rank < 2u) return;
    /* somebody has to keep the key */
    for (i = 0; i < w->player_limit; i++) if (w->players[i].entity && lodge_of(w, &w->players[i]) == l) { w->players[i].hero.lodge_rank = 2; w->players[i].dirty = 1; break; }
    p->hero.lodge_rank = 0;
}
static void lodge_remember(World *w, U32 index)
{   /* on arrival: is the lodge this hero belonged to still there? */
    Player *p = &w->players[index];
    U32 i;
    w->lodge_of[index] = 0;
    if (!p->hero.lodge) return;
    for (i = 0; i < LODGE_MAX; i++) if (w->lodges[i].id == p->hero.lodge) { w->lodge_of[index] = (U16)(i + 1u); return; }
    p->hero.lodge = 0; p->hero.lodge_rank = 0;
}
static void lodge_found(World *w, Player *p, const char *raw)
{
    char name[NAME_MAX_LR];
    U32 i, n = 0, letters = 0, id = 0;
    for (i = 0; raw[i] && n + 1u < sizeof name; i++)
    {
        char c = raw[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) { name[n++] = c; letters++; }
        else if ((c == ' ' || c == '\'' || c == '-') && n && name[n - 1u] != c) name[n++] = c;
    }
    while (n && name[n - 1u] == ' ') n--;
    name[n] = 0;
    if (letters < 3u || lodge_of(w, p)) { note(p, NOTE_LODGE_NAME, 0); return; }
    if (p->hero.gold < LODGE_PRICE) { note(p, NOTE_NO_GOLD, 0); return; }
    for (i = 0; i < LODGE_MAX; i++)
    {
        const char *q = w->lodges[i].name;
        U32 k;
        id = maxu(id, w->lodges[i].id);
        if (!w->lodges[i].id) continue;
        for (k = 0; name[k] && (name[k] | 32) == (q[k] | 32); k++) { }
        if (!name[k] && !q[k]) { note(p, NOTE_LODGE_NAME, 1); return; }
    }
    for (i = 0; i < LODGE_MAX; i++) if (!w->lodges[i].id) break;
    if (i == LODGE_MAX) { note(p, NOTE_LODGE_NAME, 2); return; }
    memset(&w->lodges[i], 0, sizeof w->lodges[i]);
    w->lodges[i].id = id + 1u; text_copy(w->lodges[i].name, NAME_MAX_LR, name);
    p->hero.gold -= LODGE_PRICE;
    lodge_enter(w, p, &w->lodges[i], 2);
}
static void lodge_frame(World *w, U32 index, WireFrame *f)
{
    const Lodge *l = lodge_of(w, &w->players[index]);
    U32 i, k = 0, own = w->lodge_of[index];
    if (!l) return;
    memcpy(f->lodge.name, l->name, NAME_MAX_LR);
    f->lodge.light = l->light; f->lodge.level = (U8)lodge_level(l->light); f->lodge.rank = (U8)w->players[index].hero.lodge_rank; f->lodge.members = (U16)l->members;
    for (i = 0; i < w->player_limit; i++) if (w->lodge_of[i] == own && i != index)
    {
        const Hero *h = &w->players[i].hero;
        Entity *e = entity_at(w, w->players[i].entity);
        WireMember *m = &f->lodge.present[k];
        if (!e) continue;
        f->lodge.online++;
        if (k == LODGE_SHOWN) continue;
        m->id = e->id; memcpy(m->name, h->name, NAME_MAX_LR); m->level = h->level; m->class_id = h->class_id; m->rank = (U8)h->lodge_rank; m->zone = e->space ? 255 : (U8)island_zone(e->x, e->z);
        k++;
    }
}

/* ---- the dark of the day ----
   One descent a day is the same for everybody: the same halls, the same omens, one table of times.
   Its foes are as strong as those who enter, so a level 6 and a level 20 can both stand in it. */
void world_today(World *w, U32 day)
{
    if (day == w->today) return;
    w->today = day; w->daily_seed = hash2(day, 0x4c616d70u);
    if (w->daily_day != day) { w->daily_day = day; memset(w->daily_records, 0, sizeof w->daily_records); }
}
static U32 daily_descent(const World *w) { return w->daily_seed % DESCENT_COUNT; }
static void daily_omens(const World *w, U8 omens[3]) { U32 a = w->daily_seed / 7u % OMEN_COUNT, b = (a + 1u + w->daily_seed / 97u % (OMEN_COUNT - 1u)) % OMEN_COUNT; omens[0] = (U8)(a + 1u); omens[1] = (U8)(b + 1u); omens[2] = 0; }
static void daily_finish(World *w, Player *p)
{
    Entity *e = entity_at(w, p->entity);
    if (!e || p->hero.daily_day == w->today) return;      /* the reward once, the table as often as one likes */
    p->hero.daily_day = w->today; p->hero.dailies++; p->dirty = 1;
    deed_give(w, p, DEED_DAILY); if (p->hero.dailies >= 7u) deed_give(w, p, DEED_DAILY7);
    note(p, NOTE_DAILY, (S32)p->hero.dailies); lampling_try(w, p, LAMPLING_MOTHER);
    xp_give(w, p, level_xp(p->hero.level) / 2u);
    loot_drop(w, p, e->x, e->z, item_make(w, rng_below(&w->rng, SLOT_COUNT), p->hero.level + 3u, p->hero.dailies % 5u == 0 ? RARE_KINDLED : RARE_RADIANT), 0);
    loot_drop(w, p, e->x, e->z, goods_make(ITEM_GLIM, 6), 0);
    loot_drop(w, p, e->x, e->z, goods_make(0, 0), 60u + 20u * p->hero.level);
    lodge_light(w, p, 5);
}

/* ---- trade ----
   Two people, six things and some gold each. Whatever changes takes both promises back, and an
   offer names the very item it was made for: if that moved or shrank, the offer is gone. */
static Player *trade_partner(World *w, const Player *p)
{
    Entity *o = p->trade ? entity_at(w, p->trade) : NULL;
    Player *q = o ? player_of(w, o) : NULL;
    return q && q->trade == p->entity ? q : NULL;
}
static void trade_end(World *w, Player *p)
{
    Player *q = trade_partner(w, p);
    if (q) { q->trade = 0; note(q, NOTE_TRADE, 0); }
    if (p->trade) note(p, NOTE_TRADE, 0);
    p->trade = 0;
}
static void trade_begin(Player *p, Player *q)
{
    U32 i;
    p->trade = q->entity; q->trade = p->entity;
    p->trade_gold = q->trade_gold = 0; p->trade_agreed = q->trade_agreed = 0; p->trade_version++; q->trade_version = p->trade_version;
    for (i = 0; i < TRADE_SLOTS; i++) p->trade_slot[i] = q->trade_slot[i] = 0;
}
static void trade_changed(Player *p, Player *q) { p->trade_agreed = q->trade_agreed = 0; p->trade_version++; q->trade_version = p->trade_version; }
static int trade_check(Player *p)
{   /* drops offers that are no longer what they were; 0 when something had to go */
    U32 i;
    int fine = 1;
    for (i = 0; i < TRADE_SLOTS; i++) if (p->trade_slot[i] && memcmp(&p->hero.bag[p->trade_slot[i] - 1u], &p->trade_item[i], sizeof(Item))) { p->trade_slot[i] = 0; fine = 0; }
    if (p->trade_gold > p->hero.gold) { p->trade_gold = p->hero.gold; fine = 0; }
    return fine;
}
static U32 trade_room(const Player *p) { U32 i, n = 0; for (i = 0; i < BAG_MAX; i++) n += p->hero.bag[i].kind == 0; for (i = 0; i < TRADE_SLOTS; i++) n += p->trade_slot[i] != 0; return n; }
static U32 trade_size(const Player *p) { U32 i, n = 0; for (i = 0; i < TRADE_SLOTS; i++) n += p->trade_slot[i] != 0; return n; }
static void trade_do(Player *p, Player *q)
{
    static const Item none;
    Player *side[2];
    U32 i, k;
    side[0] = p; side[1] = q;
    if (trade_room(p) < trade_size(q) || trade_room(q) < trade_size(p)) { trade_changed(p, q); note(p, NOTE_BAG_FULL, 0); note(q, NOTE_BAG_FULL, 0); return; }
    for (k = 0; k < 2u; k++) for (i = 0; i < TRADE_SLOTS; i++) if (side[k]->trade_slot[i]) side[k]->hero.bag[side[k]->trade_slot[i] - 1u] = none;
    for (k = 0; k < 2u; k++)
    {
        Player *from = side[k], *to = side[1u - k];
        for (i = 0; i < TRADE_SLOTS; i++) if (from->trade_slot[i]) { bag_add(to, from->trade_item[i]); event_push(to, EV_ITEM, from->trade_item[i].rarity, from->trade_item[i].kind, from->trade_item[i].level | (U32)from->trade_item[i].seed << 8, 0, from->trade_item[i].count); }
        from->hero.gold -= from->trade_gold; to->hero.gold = minu(to->hero.gold + from->trade_gold, 9999999u); from->dirty = 1;
    }
    note(p, NOTE_TRADE, 1); note(q, NOTE_TRADE, 1);
    p->trade = q->trade = 0;
}
static void trade_tick(World *w, Player *p, Entity *e)
{
    Player *q = trade_partner(w, p);
    Entity *o;
    if (!p->trade) return;
    if (!q) { p->trade = 0; note(p, NOTE_TRADE, 0); return; }
    o = entity_at(w, q->entity);
    if (!e->alive || !o->alive || o->space != e->space || dist2(e->x, e->z, o->x, o->z) > 14 * 14) { trade_end(w, p); return; }
    if (!trade_check(p)) trade_changed(p, q);
}
static void trade_frame(World *w, const Player *p, WireFrame *f)
{
    const Player *q = trade_partner(w, p);
    U32 i;
    if (!q) return;
    memcpy(f->trade.who, q->hero.name, NAME_MAX_LR); f->trade.gold_mine = p->trade_gold; f->trade.gold_theirs = q->trade_gold; f->trade.version = p->trade_version;
    f->trade.agreed_mine = p->trade_agreed; f->trade.agreed_theirs = q->trade_agreed;
    for (i = 0; i < TRADE_SLOTS; i++) { f->trade.mine[i] = p->trade_slot[i]; if (q->trade_slot[i]) f->trade.theirs[i] = q->trade_item[i]; }
}

static void lodge_order(World *w, Player *p, const WireAction *a)
{
    Player *q = trade_partner(w, p);
    U32 i;
    switch (a->type)
    {
    case ACT_OFFER:                                     /* a: bag slot. Offers it, or takes it back */
        if (!q || a->a >= BAG_MAX || !p->hero.bag[a->a].kind) break;
        for (i = 0; i < TRADE_SLOTS; i++) if (p->trade_slot[i] == a->a + 1u) { p->trade_slot[i] = 0; trade_changed(p, q); return; }
        for (i = 0; i < TRADE_SLOTS; i++) if (!p->trade_slot[i]) { p->trade_slot[i] = (U8)(a->a + 1u); p->trade_item[i] = p->hero.bag[a->a]; trade_changed(p, q); break; }
        break;
    case ACT_OFFER_GOLD: if (q) { p->trade_gold = minu(a->b, p->hero.gold); trade_changed(p, q); } break;
    case ACT_AGREE:                                     /* b: the version that was on the screen */
        if (!q || a->b != p->trade_version) break;
        if (!trade_check(p) || !trade_check(q)) { trade_changed(p, q); break; }
        p->trade_agreed = !p->trade_agreed;
        if (p->trade_agreed && q->trade_agreed) trade_do(p, q);
        break;
    case ACT_TRADE_END: trade_end(w, p); break;
    case ACT_LODGE_LEAVE:                               /* b: 0 oneself, or the one a founder sends away */
        if (!a->b || a->b == p->entity) lodge_leave(w, p);
        else { Entity *o = entity_at(w, a->b); Player *m = o ? player_of(w, o) : NULL; if (m && p->hero.lodge_rank == 2u && p->hero.lodge && m->hero.lodge == p->hero.lodge) lodge_leave(w, m); }
        break;
    default: break;
    }
}
