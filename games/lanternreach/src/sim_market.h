/* sim_market.h - the market board: things people leave at a shop, for gold. Part of sim.c.
   Every shop shows the same board. The thing leaves the bag when it is offered, so nothing is ever in two
   places; the gold waits on the board until its owner is awake. Names are unique in a world, so a name is
   who it belongs to, on the board as in the save file. What nobody wants goes back after two days. */
#define MARKET_MINE  6u
#define MARKET_STAY  2880u          /* minutes */
enum { LOT_FREE, LOT_OFFERED, LOT_SOLD, LOT_BACK };     /* sold: gold waits; back: the thing itself waits */

static int lot_mine(const MarketLot *l, const Player *p) { return l->state && !strcmp(l->who, p->hero.name); }
static int lot_shown(const MarketLot *l, const Player *p, U32 view)
{
    if (view == MARKET_OWN) return lot_mine(l, p) && l->state == LOT_OFFERED;
    return l->state == LOT_OFFERED && (view == MARKET_ALL || (view == MARKET_GEAR) == item_is_gear(l->item));
}
static void lot_offer(World *w, U32 i, const char *who, Item it, U32 price, U32 game)
{
    MarketLot *l = &w->market[i];
    memset(l, 0, sizeof *l); text_copy(l->who, NAME_MAX_LR, who);
    l->item = it; l->price = price; l->state = LOT_OFFERED; l->game = (U8)game; l->serial = ++w->market_serial; l->until = w->minute ? w->minute + MARKET_STAY : 0;
}
static U32 lot_free(const World *w) { U32 i; for (i = 0; i < MARKET_MAX && w->market[i].state; i++) { } return i; }

static void market_order(World *w, Player *p, Entity *e, const WireAction *a)
{
    static const Item none;
    U32 i, n;
    if (!hero_near_person(w, e, NF_SHOP)) return;
    if (a->type == ACT_MARKET_LOOK) { p->market_view = minu(a->a, MARKET_VIEWS); p->market_page = minu(a->b, MARKET_MAX); return; }
    if (a->type == ACT_MARKET_OFFER)
    {
        Item it;
        if (a->a >= BAG_MAX || !p->hero.bag[a->a].kind || !a->b || a->b > MARKET_PRICE_MAX) return;
        if (p->trade) return;           /* it may lie on that table */
        for (i = n = 0; i < MARKET_MAX; i++) n += lot_mine(&w->market[i], p);
        if (n >= MARKET_MINE) { note(p, NOTE_MARKET, -2); return; }
        i = lot_free(w); if (i == MARKET_MAX) { note(p, NOTE_MARKET, -1); return; }
        it = p->hero.bag[a->a]; p->hero.bag[a->a] = none; p->dirty = 1;
        lot_offer(w, i, p->hero.name, it, a->b, 0); note(p, NOTE_MARKET, -3);
        return;
    }
    for (i = 0; i < MARKET_MAX && !(w->market[i].state == LOT_OFFERED && w->market[i].serial == a->b); i++) { }
    if (i == MARKET_MAX) { note(p, NOTE_MARKET, -4); return; }      /* somebody was quicker */
    {
        MarketLot *l = &w->market[i]; int mine = lot_mine(l, p); Item it = l->item;
        if (a->type == ACT_MARKET_BACK && !mine) return;
        if (a->type == ACT_MARKET_BUY)
        {
            if (mine) return;
            if (p->hero.gold < l->price) { note(p, NOTE_NO_GOLD, 0); return; }
        }
        if (!bag_add(p, it)) { note(p, NOTE_BAG_FULL, 0); return; }
        p->dirty = 1;
        if (mine) { l->state = LOT_FREE; note(p, NOTE_MARKET, -5); return; }
        p->hero.gold -= l->price; l->state = l->game ? LOT_FREE : LOT_SOLD;
        { U32 lo, hi; memcpy(&lo, &it, 4); memcpy(&hi, (const U8 *)&it + 4, 4); event_push(p, EV_ITEM, it.rarity, 0, lo, hi, it.count); }
    }
}
/* Looks at one lot each tick: pays whoever is awake, gives back what stayed too long. */
static void market_tick(World *w)
{
    MarketLot *l = &w->market[w->tick % MARKET_MAX];
    U32 i;
    if (l->state == LOT_OFFERED && l->until && w->minute > l->until) l->state = l->game ? LOT_FREE : LOT_BACK;
    if (l->state == LOT_SOLD || l->state == LOT_BACK) for (i = 0; i < w->player_limit; i++)
    {
        Player *p = &w->players[i];
        if (!p->entity || !lot_mine(l, p)) continue;
        if (l->state == LOT_SOLD) { U32 gold = maxu(1, l->price - l->price / 20u); p->hero.gold = minu(p->hero.gold + gold, 9999999u); p->dirty = 1; note(p, NOTE_MARKET, (S32)gold); if (p->hero.gold >= 2000u) deed_give(w, p, DEED_RICH); }
        else { if (!bag_add(p, l->item)) break; p->dirty = 1; note(p, NOTE_MARKET, -6); }
        l->state = LOT_FREE;
        break;
    }
    /* While the game plays some of those here, they leave things on the board and take what is priced fairly,
       so a quiet world has a market too. */
    if (w->helpers && w->tick % (TICK_HZ * 2u) == 0)
    {
        U32 n = 0, people = 0, level = 0, at = rng_below(&w->rng, MARKET_MAX); const Player *who = NULL;
        for (i = 0; i < MARKET_MAX; i++) n += w->market[i].state == LOT_OFFERED && w->market[i].game;
        for (i = 0; i < w->player_limit; i++)
        {
            const Player *p = &w->players[i];
            if (!p->entity) continue;
            if (p->helper) { if (!who || rng_below(&w->rng, 3) == 0) who = p; }
            else if (rng_below(&w->rng, ++people) == 0) level = p->hero.level;
        }
        /* a new board fills in a quarter of a minute, then something new every twenty seconds or so */
        if (who && level && (n < 8u || (n < 14u && w->tick % (TICK_HZ * 20u) == 0)) && lot_free(w) + 12u < MARKET_MAX)
        {
            U32 roll = rng_below(&w->rng, 10); Item it;
            if (roll < 6u) it = item_make(w, rng_below(&w->rng, SLOT_COUNT), maxu(1, level + rng_below(&w->rng, 4) - 1u), maxu(RARE_FINE, rarity_roll(w, 2.0f)));
            else it = goods_make(roll == 6u ? ITEM_BLOOM : roll == 7u ? ITEM_ORE : roll == 8u ? ITEM_GLIM : ITEM_FISH + rng_below(&w->rng, FISH_COUNT), 2u + rng_below(&w->rng, 5));
            lot_offer(w, lot_free(w), who->hero.name, it, maxu(2, (U32)((F32)(item_price(it) * it.count) * rng_range(&w->rng, 2.6f, 5.0f))), 1);
        }
        l = &w->market[at];
        if (who && w->tick % (TICK_HZ * 20u) == 0 && l->state == LOT_OFFERED && l->price <= item_price(l->item) * l->item.count * 3u) l->state = l->game ? LOT_FREE : LOT_SOLD;
    }
}
static void market_frame(World *w, Player *p, Entity *e, WireFrame *f)
{
    U32 i, k, n = 0, first;
    WireMarket *m = &f->market;
    if (!p->market_view) return;
    if (!hero_near_person(w, e, NF_SHOP)) { p->market_view = 0; return; }
    m->view = (U8)p->market_view;
    for (i = 0; i < MARKET_MAX; i++) { n += (U32)lot_shown(&w->market[i], p, p->market_view); m->mine += (U8)(lot_mine(&w->market[i], p) != 0); }
    m->count = (U16)n; first = p->market_page * MARKET_SHOWN;
    if (first >= n) { p->market_page = n ? (n - 1u) / MARKET_SHOWN : 0; first = p->market_page * MARKET_SHOWN; }
    m->page = (U8)p->market_page;
    /* the newest first: the k-th is the one with k newer ones */
    for (i = 0; i < MARKET_MAX; i++)
    {
        const MarketLot *l = &w->market[i]; U32 newer = 0;
        if (!lot_shown(l, p, p->market_view)) continue;
        for (k = 0; k < MARKET_MAX; k++) newer += lot_shown(&w->market[k], p, p->market_view) && w->market[k].serial > l->serial;
        if (newer < first || newer >= first + MARKET_SHOWN) continue;
        { WireLot *t = &m->lots[newer - first]; t->item = l->item; t->price = l->price; t->serial = l->serial; t->mine = (U8)lot_mine(l, p); memcpy(t->who, l->who, NAME_MAX_LR); }
    }
}
/* The board as it was saved, without what could not have been on it. */
void market_restore(World *w, const MarketLot *saved)
{
    U32 i;
    for (i = 0; i < MARKET_MAX; i++)
    {
        MarketLot l = saved[i];
        l.who[NAME_MAX_LR - 1u] = 0;
        if (l.state > LOT_BACK || !l.item.kind || !item_sane(l.item) || !l.price || l.price > MARKET_PRICE_MAX || !l.who[0]) memset(&l, 0, sizeof l);
        w->market[i] = l; w->market_serial = maxu(w->market_serial, l.serial);
    }
}
