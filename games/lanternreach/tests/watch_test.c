/* The long watch: eight at the lamps, from asking to being home again. */
#include "../src/sim.c"
#define EXPECT(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); return 1; } } while (0)
#define N 6u
static World w; static Player p[N]; static WireFrame f;
static void act(U32 who, U32 type, U32 a, U32 b) { WireAction q; memset(&q, 0, sizeof q); q.type = (U16)type; q.a = (U16)a; q.b = b; hero_act(&w, &p[who], &q); }
static void ticks(U32 n) { while (n--) world_tick(&w); }
static Entity *of(U32 who) { return entity_at(&w, p[who].entity); }
int main(int argc, char **argv)
{
    static const U8 look[4] = { 0 }; static const char *const NAMES[N] = { "Ada", "Bram", "Cleo", "Dov", "Edda", "Fenn" };
    U32 i, k, rounds = argc > 1 ? (U32)atoi(argv[1]) : 6, wins[4] = { 0 }; F32 total = 0; F32 x, z;
    world_init(&w, p, N, 5);
    for (i = 0; i < N; i++) { Hero h; hero_init(&h, NAMES[i], i % CLASS_COUNT, look); h.level = (U8)(i == 5u ? 1 : 10 + i); h.x = PLACES[0].x + (F32)i; h.z = PLACES[0].z + 20; EXPECT(world_join(&w, i, i + 1u, &h)); }
    ticks(2);
    /* too young; changed their mind; alone against the clock */
    act(5, ACT_WATCH, 1, 0); EXPECT(!p[5].watch_wait);
    act(0, ACT_WATCH, 1, 0); ticks(30); world_frame(&w, 0, &f); EXPECT(f.watch.waiting == 1); act(0, ACT_WATCH, 0, 0); ticks(TICK_HZ * 21u); EXPECT(!of(0)->space);
    /* a company of two stands together, two strangers fill the other side, hired fighters the rest */
    act(0, ACT_INVITE, 0, p[1].entity); act(1, ACT_ACCEPT, 0, 0); act(1, ACT_HIRE, 2, 0); act(0, ACT_HIRE, 2, 0); ticks(3); x = of(0)->x; z = of(0)->z;
    act(0, ACT_WATCH, 1, 0); act(2, ACT_WATCH, 1, 0); act(3, ACT_WATCH, 1, 0); EXPECT(p[1].watch_wait > 0); ticks(TICK_HZ * 22u);
    { U32 space = of(0)->space, a = 0; F32 y; Place *place = &w.places[space]; Watch *m = &place->watch; const Room *r; Entity *e, *o;
      EXPECT(space && of(1)->space == space && of(2)->space == space && of(3)->space == space && of(0)->side == of(1)->side && of(2)->side != of(0)->side); EXPECT(!of(4)->space && !of(5)->space);
      EXPECT(watch_side_count(&w, space, 1) == 4 && watch_side_count(&w, space, 2) == 4); EXPECT(same_party(&w, p[0].entity, p[1].entity) && !same_party(&w, p[0].entity, p[2].entity)); EXPECT(!hostile(&w, of(0), of(2)));
      for (i = 0; i < w.live_count; i++) { e = &w.entities[w.live[i]]; if (e->id && e->minion && e->owner == p[0].entity) { a++; EXPECT(!e->space); } } EXPECT(a == 1);
      EXPECT(of(0)->health_max > 500 && of(0)->might == 60); while (m->begin > 0) ticks(1); ticks(1); EXPECT(hostile(&w, of(0), of(2)) && !hostile(&w, of(0), of(1)));
      world_frame(&w, 0, &f); EXPECT(f.watch.side == of(0)->side); for (i = k = 0; i < BODY_MAX; i++) if (f.traits[i].kind == KIND_PLAYER && f.bodies[i].id && f.traits[i].flags & TF_HOSTILE) { k++; EXPECT(f.traits[i].reserved[0] != of(0)->side); }
      /* a lamp turns, and a fight over it freezes it */
      for (i = 0; i < w.live_count; i++) { e = &w.entities[w.live[i]]; if (e->id && e->minion && e->side) { e->alive = 0; e->time = 1e6f; } }
      r = &place->dig.rooms[WATCH_ROOM + 1]; hero_place(&w, &p[0], space, room_x(r), room_z(r)); ticks(TICK_HZ * 6u); EXPECT(m->owner[1] == of(0)->side && m->score[of(0)->side - 1u] >= 5);
      hero_place(&w, &p[2], space, room_x(r) + 3, room_z(r)); ticks(2); y = m->hold[1]; ticks(30); EXPECT(m->fought[1] && m->hold[1] == y);
      o = of(2); harm(&w, of(0), o, 1e5f, 0, 0, 1); EXPECT(!o->alive && p[0].fight_kills == 1 && p[2].fight_deaths == 1); act(2, ACT_RELEASE, 0, 0); ticks(TICK_HZ * 3u); EXPECT(!o->alive); ticks(TICK_HZ * 4u); EXPECT(o->alive && o->health == o->health_max && o->z == room_z(&place->dig.rooms[o->side - 1u]));
      /* somebody goes home early: the place is filled, and nothing is owed */
      act(3, ACT_EXIT, 0, 0); EXPECT(!of(3)->space && !of(3)->side && of(3)->might < 60); ticks(TICK_HZ + 2u); EXPECT(watch_side_count(&w, space, 1) == 4 && watch_side_count(&w, space, 2) == 4 && !p[3].hero.watches);
      m->score[of(0)->side - 1u] = WATCH_GOAL - 1; ticks(TICK_HZ * 2u); EXPECT(m->winner == of(0)->side && p[0].hero.watches_won == 1 && p[1].hero.watches_won == 1 && p[2].hero.watches == 1 && !p[2].hero.watches_won && (p[0].hero.deeds >> DEED_WATCH & 1u)); EXPECT(!hostile(&w, of(0), of(2)));
      ticks(TICK_HZ * 13u); for (i = 0; i < 4u; i++) EXPECT(!of(i)->space && !of(i)->side); EXPECT(dist2(of(0)->x, of(0)->z, x, z) < 4); ticks(60); EXPECT(!place->used); }
    /* hired fighters against each other: neither side is favoured, and it ends in good time */
    act(0, ACT_LEAVE, 0, 0); ticks(3);
    for (k = 0; k < rounds; k++)
    {
        U32 space, t; Watch *m; act(4, ACT_WATCH, 1, 0); for (t = 0; t < TICK_HZ * 25u && !of(4)->space; t++) ticks(1); space = of(4)->space; EXPECT(space); of(4)->side = 0; m = &w.places[space].watch;
        for (t = 0; t < TICK_HZ * 700u && !m->winner; t++) { of(4)->alive = 0; p[4].dead_time = 0; ticks(1); } EXPECT(m->winner); wins[m->winner]++; total += w.places[space].seconds; if (getenv("SHOW")) printf("%.0f to %.0f in %.0f s\n", m->score[0], m->score[1], w.places[space].seconds);
        of(4)->alive = 1; ticks(TICK_HZ * 14u); EXPECT(!of(4)->space);
    }
    printf("watch: all fine; %u rounds of %.0f s, won by the far side %u\n", rounds, total / (F32)rounds, wins[2]);
    return 0;
}
