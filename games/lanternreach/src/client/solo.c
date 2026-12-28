/* solo.c - a whole world inside the client, for playing alone. The same code as the server. */
#define MARSHAL_STREAM_IMPLEMENTATION
#include "../sim.c"
#include "../hall.c"

#include "../travellers.h"

/* The travellers of a solo world grow with the one who plays. */
void solo_keep_up(Hall *h, U32 guest, U32 level);
void solo_keep_up(Hall *h, U32 guest, U32 level) { traveller_raise(h, guest, level); }
#if defined(LR_CHEATS)
/* For looking at things that take hours to reach. Not in the builds people play. */
int solo_cheat(Hall *h, U32 guest, const char *what, F32 a, F32 b);
int solo_cheat(Hall *h, U32 guest, const char *what, F32 a, F32 b)
{
    World *w = h->world; U32 i, n = h->guests[guest].player; Player *p; Entity *e;
    if (!n) return 0;
    p = &w->players[n - 1u]; e = entity_at(w, p->entity); if (!e) return 0;
    if (!strcmp(what, "level")) { p->hero.level = (U8)a; p->hero.xp = 0; for (i = 0; i < SLOT_COUNT; i++) { p->hero.worn[i] = item_make(w, i, (U32)a, (U32)b); if (p->hero.level > 8) p->hero.worn[i].plus = 2; } hero_stats(w, p); e->health = e->health_max; e->level = (U8)a; }
    else if (!strcmp(what, "at")) hero_place(w, p, 0, PLACES[(U32)a].x, PLACES[(U32)a].z + b);
    else if (!strcmp(what, "goto")) hero_place(w, p, e->space, a, b);
    else if (!strcmp(what, "hold"))
    {   /* the last lamp, from wave a on, with b in a hundred of its light */
        if (!e->space) descend_begin(w, p, e, 1, DIG_HOLD, 0, 0);
        if (e->space && w->places[e->space].hold) { Place *place = &w->places[e->space]; Entity *lamp = entity_at(w, place->end_boss); place->wave = maxu(1, (U32)a); place->omens[0] = (U8)hold_omen(place, place->wave); if (lamp && b) lamp->health = lamp->health_max * b / 100; }
    }
    else if (!strcmp(what, "deep")) { for (i = 0; i < DESCENT_COUNT; i++) p->hero.best_depth[i] = 30; hero_place(w, p, 0, PLACES[DESCENTS[(U32)a].place].x + 2, PLACES[DESCENTS[(U32)a].place].z + 2); for (i = 0; i < ENTITY_MAX; i++) if (w->entities[i].id && w->entities[i].kind == KIND_PERSON && (PEOPLE[w->entities[i].type].flags & NF_DESCENT) && PEOPLE[w->entities[i].type].place == DESCENTS[(U32)a].place) hero_place(w, p, 0, w->entities[i].x + 1, w->entities[i].z + 1); descend_order(w, p, e, (U32)a, (U32)b); }
    else if (!strcmp(what, "boss")) { const Place *q = &w->places[e->space]; U32 i; for (i = 0; i < q->dig.room_count; i++) if (q->dig.rooms[i].kind == ((U32)a ? ROOM_LEADER : ROOM_END)) hero_place(w, p, e->space, room_x(&q->dig.rooms[i]) + b, room_z(&q->dig.rooms[i])); }
    else if (!strcmp(what, "room")) { const Place *q = &w->places[e->space]; const Room *r = &q->dig.rooms[(U32)a < q->dig.room_count ? (U32)a : q->dig.room_count - 1u]; hero_place(w, p, e->space, room_x(r) + b, room_z(r)); }
    else if (!strcmp(what, "lampling")) { p->hero.lamplings = (U32)b ? (U32)b : LAMPLING_COUNT < 32u ? (1u << LAMPLING_COUNT) - 1u : ~0u; p->hero.lampling = (U32)a; }
    else if (!strcmp(what, "gold")) p->hero.gold += (U32)a;
    else if (!strcmp(what, "stag")) p->hero.rides = 1;
    else if (!strcmp(what, "gear")) for (i = 0; i < (U32)a; i++) item_give(w, p, item_make(w, rng_below(&w->rng, SLOT_COUNT), maxu(1, p->hero.level + 1u - rng_below(&w->rng, 4)), rng_below(&w->rng, 5)));
    else if (!strcmp(what, "rest")) { p->hero.rested = (U32)a; p->slept = 50; p->visit = 0; }
    else if (!strcmp(what, "glow")) xp_give(w, p, (U32)a);
    else if (!strcmp(what, "letter")) { Item it = letter_make(w, p, (U32)a); F32 x, z, cx, cz; item_give(w, p, it); letter_spot(&w->island, it, &x, &z, &cx, &cz); if (b > 0) hero_place(w, p, 0, x, z + b); }
    else if (!strcmp(what, "gold")) p->hero.gold = (U32)a;
    else if (!strcmp(what, "goods")) { item_give(w, p, goods_make(ITEM_GLIM, 60)); item_give(w, p, goods_make(ITEM_ORE, 20)); item_give(w, p, goods_make(ITEM_BLOOM, 20)); item_give(w, p, goods_make(ITEM_FISH, 5)); item_give(w, p, goods_make(ITEM_SUPPER, 2)); }
    else if (!strcmp(what, "tide")) { w->tide_time = 1; w->tide = TIDE_WARNING; }
    else if (!strcmp(what, "die")) { e->health = 0; hero_die(w, e); }
    else if (!strcmp(what, "tough")) { e->health_max = e->health = a; }
    else if (!strcmp(what, "hour")) w->day = a;
    else if (!strcmp(what, "rain")) { w->raining = a > 0; w->rain = a; w->rain_time = 600; }
    else if (!strcmp(what, "curio")) { Entity *e = entity_at(w, p->entity), *o = entity_make(w, KIND_CHEST, (U32)a, e->space, e->x + b, e->z + 4); if (o) o->level = 12; }
    else return 0;
    return 1;
}
#endif
