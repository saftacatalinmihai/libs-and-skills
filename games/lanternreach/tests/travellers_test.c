/* The people the game plays: they come with the first person, keep up, answer who asks for strangers, and leave after the last. */
#define MARSHAL_STREAM_IMPLEMENTATION
#include "../src/sim.c"
#include "../src/hall.c"
#include "../src/travellers.h"
#include <unistd.h>
#define EXPECT(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); return 1; } } while (0)
static Hall h; static Link me; static S32 mine; static double now = 1;
static void run(U32 ticks, U32 count)
{
    U8 b[MS_DATAGRAM]; U32 n; MoveInput none = { 0, 0, 0 };
    while (ticks--)
    {
        if (mine >= 0) { link_update(&me, now); link_step(&me, none, 0); while ((n = link_pop(&me, b, sizeof b)) != 0) hall_receive(&h, (U32)mine, b, n, now); while ((n = hall_pop(&h, (U32)mine, b, sizeof b)) != 0) link_receive(&me, b, n, now); }
        travellers_tick(&h, 6, now); hall_tick(&h, now); now += 1.0 / 30;
    }
}
int main(void)
{
    const char *path = "build/travellers_test.marshal"; Player *p, *q; U32 i, k; U8 key[16];
    unlink(path); unlink("build/travellers_test.marshal.prev"); mine = -1;
    EXPECT(hall_init(&h, 16, 100, 77, path)); run(100, 6); EXPECT(!h.guest_count);                                  /* nobody to come for */
    EXPECT(link_init(&me, 5)); mine = hall_open(&h, now); EXPECT(mine >= 0); me.me.token[0] = 1; snprintf(me.me.name, sizeof me.me.name, "Wick");
    run(300, 6); EXPECT(me.self && h.world->online == 7 && h.world->helpers == 6 && me.frame->online == 1);
    p = &h.players[h.guests[mine].player - 1u]; EXPECT(!p->helper); q = traveller_player(&h, &travellers[2]); EXPECT(q && q->helper && traveller_token(q->hero.token)); memcpy(key, q->hero.token, 16);
    p->hero.level = 15; hero_stats(h.world, p); run(600, 6); for (i = 0, k = 0; i < 6u; i++) { q = traveller_player(&h, &travellers[i]); k += q && q->hero.level >= 12 && q->hero.level < 15; } EXPECT(k >= 5u);
    link_order(&me, ACT_SEEK, 1, 1); run(30u * 45u, 6);
    { Entity *e = entity_at(h.world, p->entity); U32 with = 0; EXPECT(e && e->space); for (i = 0; i < 6u; i++) { q = traveller_player(&h, &travellers[i]); if (q) { Entity *o = entity_at(h.world, q->entity); with += o && o->space == e->space; } } EXPECT(with >= 1u); printf("%u travellers came along\n", with); }
    hall_close(&h, (U32)mine); link_free(&me); mine = -1; run(30u * 20u, 6); EXPECT(h.world->online == 6 && h.world->helpers == 6); now += TRAVELLER_STAY; run(60, 6); EXPECT(!h.world->online && !h.world->helpers);
    travellers_until = now + 100; run(200, 6); q = traveller_player(&h, &travellers[2]); EXPECT(q && !memcmp(q->hero.token, key, 16) && q->hero.level >= 12);        /* the same people come back */
    printf("travellers: all fine\n");
    return 0;
}
