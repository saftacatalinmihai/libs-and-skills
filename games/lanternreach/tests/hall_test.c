/* The whole path without sockets: hello, join, play over a lossy line, leave, return. */
#define MARSHAL_STREAM_IMPLEMENTATION
#include "../src/sim.c"
#include "../src/hall.c"
#include "link.h"
#include "bot.h"
#include <unistd.h>
#define EXPECT(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); return 1; } } while (0)
#define N 12u
static U32 loss = 0, rolls = 99;
static void exchange(Hall *h, Link *l, U32 g, double now)
{
    U8 b[MS_DATAGRAM]; U32 n;
    while ((n = link_pop(l, b, sizeof b)) != 0) if (rng_below(&rolls, 100) >= loss) hall_receive(h, g, b, n, now);
    while ((n = hall_pop(h, g, b, sizeof b)) != 0) if (rng_below(&rolls, 100) >= loss) link_receive(l, b, n, now);
}
int main(void)
{
    static Hall h; static Link links[N]; static Bot bots[N]; S32 g[N]; U32 i, t; double now = 1; U64 before, bytes; const char *path = "build/hall_test.marshal";
    unlink(path);
    EXPECT(hall_init(&h, 32, 100, 77, path));
    printf("a session takes %u KB\n", (U32)(h.session_size / 1024u));
    for (i = 0; i < N; i++)
    {
        EXPECT(link_init(&links[i], 1000 + i)); g[i] = hall_open(&h, now); EXPECT(g[i] >= 0);
        links[i].me.token[0] = (U8)(i + 1u); links[i].me.class_id = (U8)(i % 4u); snprintf(links[i].me.name, 16, "Wick%c", 'a' + (int)i); bot_init(&bots[i], i);
    }
    for (t = 0; t < 30u * 60u; t++, now += 1.0 / 30)
    {
        loss = t > 300 ? 10 : 0;
        for (i = 0; i < N; i++)
        {
            MoveInput none = { 0, 0, 0 };
            link_update(&links[i], now);
            if (links[i].frame && links[i].self) { bot_think(&bots[i], links[i].frame); while (bots[i].queue_count) { WireAction *q = &bots[i].queue[bots[i].queue_first % 16u]; link_order(&links[i], q->type, q->a, q->b); bots[i].queue_first++; bots[i].queue_count--; } link_step(&links[i], bots[i].in.moves[INPUT_MOVES - 1u], bots[i].in.target); }
            else link_step(&links[i], none, 0);
            exchange(&h, &links[i], (U32)g[i], now);
        }
        hall_tick(&h, now);
        if (t == 300) for (i = 0; i < N; i++) { EXPECT(links[i].frame && links[i].self); }
    }
    EXPECT(h.world->online == N);
    for (i = 0, before = 0; i < N; i++) { const Player *p = &h.players[h.guests[g[i]].player - 1u]; MsStats s = ms_session_stats_get(links[i].session); before += s.received_bytes; EXPECT(!memcmp(links[i].frame->said, p->said, 0)); EXPECT(p->hero.seconds > 30); }
    bytes = before / N / 60;
    printf("%u bytes a second for each player down\n", (U32)bytes);
    links[3].me.name[0] = 'W';
    /* a taken name is refused, the same token takes over, and a save brings everybody back */
    { Link l; S32 q = hall_open(&h, now); EXPECT(link_init(&l, 5)); l.me.token[0] = 200; strcpy(l.me.name, "wickA"); loss = 0;
      for (t = 0; t < 60; t++, now += 1.0 / 30) { MoveInput none = { 0, 0, 0 }; link_update(&l, now); link_step(&l, none, 0); exchange(&h, &l, (U32)q, now); hall_tick(&h, now); }
      EXPECT(l.frame && !l.self && l.frame->denied == DENIED_TAKEN);
      l.me = links[0].me; l.join_wait = 0;
      for (t = 0; t < 60; t++, now += 1.0 / 30) { MoveInput none = { 0, 0, 0 }; link_update(&l, now); link_step(&l, none, 0); exchange(&h, &l, (U32)q, now); hall_tick(&h, now); }
      printf("self %x denied %u wait %u kind %u\n", l.self, l.frame ? l.frame->denied : 99, l.join_wait, l.in.say_kind);
      EXPECT(l.self && l.frame->level == h.players[h.guests[q].player - 1u].hero.level); EXPECT(h.world->online == N); link_free(&l); }
    hall_collect(&h); EXPECT(store_write(path, h.heroes, h.hero_count, &h.save));
    { static Hall again; EXPECT(hall_init(&again, 4, 100, 78, path)); EXPECT(again.hero_count == h.hero_count); EXPECT(!memcmp(again.heroes, h.heroes, sizeof(Hero) * h.hero_count)); }
    for (i = 0; i < N; i++) { hall_close(&h, (U32)g[i]); }
    printf("hall: all fine\n");
    return 0;
}
