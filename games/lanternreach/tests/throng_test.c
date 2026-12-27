/* Seven hundred people on one spot: everybody still sees themselves, their target, the boss and its warnings,
   what one hero is shown of another is right for that hero, and slots stay put from frame to frame. */
#include "../src/sim.c"
#define EXPECT(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); return 1; } } while (0)
#define N 700u
static World w; static Player p[N]; static WireFrame f, g;
static U32 slot_of(const WireFrame *frame, U32 id) { U32 i; for (i = 0; i < BODY_MAX && frame->bodies[i].id != id; i++) { } return i; }
int main(void)
{
    static const U8 look[4] = { 0 };
    U32 i, k, n, same = 0, all = 0; Entity *e, *boss, *far; F32 x = PLACES[0].x, z = PLACES[0].z + 20;
    world_init(&w, p, N, 9);
    for (i = 0; i < N; i++)
    {
        Hero h; hero_init(&h, "Ada", i % CLASS_COUNT, look); h.level = 10; h.x = x + (F32)(i % 30u); h.z = z + (F32)(i / 30u);
        EXPECT(world_join(&w, i, i + 1u, &h)); hero_place(&w, &p[i], 0, x + (F32)(i % 30u), z + (F32)(i / 30u));
    }
    for (k = 0; k < MOB_COUNT && !(MOBS[k].flags & MF_WORLD); k++) { }
    EXPECT(k < MOB_COUNT); boss = mob_make(&w, k, 10, 0, x + 60, z); EXPECT(boss); boss->wait = 1000; world_tick(&w);
    far = entity_at(&w, p[N - 1u].entity); p[0].target = far->id; p[0].duel = p[1].entity;
    for (i = 0; i < N; i += 37u)
    {
        world_frame(&w, i, &f); EXPECT(slot_of(&f, p[i].entity) < BODY_MAX && slot_of(&f, boss->id) < BODY_MAX);
        for (k = n = 0; k < BODY_MAX; k++) if (f.bodies[k].id) { n++; EXPECT(slot_of(&f, f.bodies[k].id) == k); } EXPECT(n == BODY_MAX);
    }
    world_frame(&w, 0, &f); EXPECT(slot_of(&f, far->id) < BODY_MAX); k = slot_of(&f, p[1].entity); EXPECT(k < BODY_MAX && f.traits[k].flags & TF_HOSTILE);
    world_frame(&w, 2, &g); k = slot_of(&g, p[1].entity); EXPECT(k < BODY_MAX && !(g.traits[k].flags & TF_HOSTILE));          /* the duel is nobody else's */
    /* a change shows on the very next tick, and who stays in sight stays in the same slot */
    e = entity_at(&w, p[1].entity); e->health = 1; world_tick(&w); world_frame(&w, 0, &g); k = slot_of(&g, e->id); EXPECT(k < BODY_MAX && g.traits[k].health <= 40);
    for (k = 0; k < BODY_MAX; k++) if (slot_of(&g, f.bodies[k].id) < BODY_MAX) { all++; same += g.bodies[k].id == f.bodies[k].id; } EXPECT(all > BODY_MAX / 2u && same == all);
    printf("throng: all fine\n");
    return 0;
}
