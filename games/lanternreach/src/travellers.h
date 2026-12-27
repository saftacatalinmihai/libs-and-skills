/* travellers.h - people the game itself plays, so that a world with few people in it is not empty.
   Part of server.c and of the client's solo.c, after sim.c and hall.c. They are guests like any
   other, with a link and a bot, and wear a mark that says what they are. */
#ifndef LR_TRAVELLERS_H
#define LR_TRAVELLERS_H
#include "link.h"
#include "bot.h"

/* Raises a traveller to the people they walk with, or they could never come along. */
static void traveller_raise(Hall *h, U32 guest, U32 level)
{
    World *w = h->world; U32 i, n = h->guests[guest].player; Player *p; Entity *e;
    if (!n) return;
    p = &w->players[n - 1u]; e = entity_at(w, p->entity); level = minu(level, LEVEL_MAX);
    if (!e || p->hero.level >= level) return;
    p->hero.level = (U8)level; p->hero.xp = 0;
    for (i = 0; i < SLOT_COUNT; i++) if (p->hero.worn[i].level + 2u < level) p->hero.worn[i] = item_make(w, i, level, i & 1u ? RARE_FINE : RARE_BRIGHT);
    for (i = 0; i < QUEST_COUNT; i++) if (QUESTS[i].level + 1u < level) { WireQuest *q = quest_active(p, i); if (q) memset(q, 0, sizeof *q); p->hero.quests_done[i / 32u] |= 1u << (i % 32u); }       /* and have seen to the small errands, which leaves the boars to beginners */
    if (level >= 6u) p->hero.rides = 1;
    hero_stats(w, p); e->health = e->health_max; p->dirty = 1;
}

#define TRAVELLER_MAX 32u
#define TRAVELLER_STAY 120.0            /* seconds after the last person has left */
typedef struct { Link link; Bot bot; U32 guest; int live; U32 level; F32 quiet; } Traveller;
static const char *const TRAVELLER_NAMES[TRAVELLER_MAX] = {
    "Corwin", "Ysolde", "Tamsin", "Brindle", "Oswin", "Marigold", "Fenn", "Hesper", "Rook", "Linnet", "Absalom", "Perpetua", "Tobin", "Elspeth", "Quarrel", "Nettie",
    "Barnaby", "Sorrel", "Ignace", "Philippa", "Dunstan", "Bryony", "Lazlo", "Winifred", "Ambrose", "Tansy", "Caspian", "Odile", "Gideon", "Hyacinth", "Jasper", "Verity" };
static Traveller travellers[TRAVELLER_MAX];
static double travellers_until;

/* The key of a traveller is random like everybody's, with three bytes that mark it, and is found again by name after a restart. */
static int traveller_token(const U8 token[16]) { return token[0] == 0xee && token[14] == 0x4c && token[15] == 0x77; }
static void traveller_key(Hall *h, U32 i, U8 token[16])
{
    U64 r; U32 k;
    for (k = 0; k < h->hero_count; k++) if (!strcmp(h->heroes[k].name, TRAVELLER_NAMES[i]) && traveller_token(h->heroes[k].token)) { memcpy(token, h->heroes[k].token, 16); return; }
    r = hall_random(h); memcpy(token, &r, 8); r = hall_random(h); memcpy(token + 8, &r, 8); token[0] = 0xee; token[14] = 0x4c; token[15] = 0x77;
}
static Player *traveller_player(Hall *h, const Traveller *t) { U32 n = t->live ? h->guests[t->guest].player : 0; return n ? &h->world->players[n - 1u] : NULL; }
static void traveller_say(Hall *h, Traveller *t, const Player *near)
{   /* little, and only when something happened */
    static const char *const HELLO[] = { "Evening. Or morning. Hard to say here.", "Mind the boars past the bridge.", "Lamp still lit? Good.", "If you want company, just ask.", "I heard a bell under the ground. Did you?", "The stairs were different yesterday." };
    Player *p = traveller_player(h, t); Entity *e = p ? entity_at(h->world, p->entity) : NULL, *o = near ? entity_at(h->world, near->entity) : NULL; char text[48]; U32 dice = hash2(h->world->tick, t->guest);
    if (!e) return;
    if (t->level && p->hero.level > t->level && t->quiet <= 0) { snprintf(text, sizeof text, "Level %u. My mother would be proud.", p->hero.level); link_say(&t->link, SAY_NEAR, text); t->quiet = 90; }
    t->level = p->hero.level;
    if (o && t->quiet <= 0 && e->combat <= 0 && o->space == e->space && dist2(o->x, o->z, e->x, e->z) < 49) { link_order(&t->link, ACT_EMOTE, ACTION_WAVE, 0); if (dice % 3u == 0) link_say(&t->link, SAY_NEAR, HELLO[dice / 3u % COUNT_OF(HELLO)]); t->quiet = 240; }
}
static void traveller_step(Hall *h, Traveller *t, U32 i, const Player *with, double now)
{   /* with: the person this one keeps up with, or NULL */
    U8 b[MS_DATAGRAM]; U32 k; MoveInput move = { 0, 0, 0 }; World *w = h->world; Player *p;
    while ((k = hall_pop(h, t->guest, b, sizeof b)) != 0) link_receive(&t->link, b, k, now);
    link_update(&t->link, now);
    if ((p = traveller_player(h, t)) != NULL) p->helper = 1;
    if (p && t->link.self && t->link.frame)
    {
        const WireFrame *f = t->link.frame; Entity *o = with ? entity_at(w, with->entity) : NULL; t->quiet -= TICK_DT;
        t->bot.shy = o && !o->space && with->hero.level < 6u && w->tide != TIDE_HIGH; if (o) { t->bot.shy_x = o->x; t->bot.shy_z = o->z; }
        if (with && with->hero.level > 3u && !f->space && !(f->self_state & ES_FIGHT)) traveller_raise(h, t->guest, with->hero.level - minu(with->hero.level - 1u, 1u + i % 3u));
        if (with && w->tick % 40u == i % 8u * 5u && !f->space && !f->mates[0].id)
        {   /* whoever asks for strangers or for a match finds some of these willing */
            if (with->seek && !f->seek && !f->watch.waiting && (with->seek == SEEK_HOLD ? f->level >= HOLD_LEVEL : f->level + 1u >= DESCENTS[(with->seek - 1u) % DESCENT_COUNT].level)) link_order(&t->link, ACT_SEEK, with->seek, with->seek_depth);
            else if (with->watch_wait > 0 && !f->watch.waiting && !f->seek && f->level >= WATCH_LEVEL && i % 2u == 0) link_order(&t->link, ACT_WATCH, 1, 0);
        }
        if ((w->tick + i) % 2u == 0) { bot_think(&t->bot, f); while (t->bot.queue_count) { WireAction *q = &t->bot.queue[t->bot.queue_first % 16u]; link_order(&t->link, q->type, q->a, q->b); t->bot.queue_first++; t->bot.queue_count--; } }
        if (w->tick % 15u == i % 15u) traveller_say(h, t, with);
        { const char *words = bot_answer(&t->bot, f); if (words) { link_say(&t->link, SAY_WHISPER, words); t->quiet = maxf(t->quiet, 3); } }
        move = t->bot.in.moves[INPUT_MOVES - 1u];
    }
    link_step(&t->link, move, t->bot.in.target);
    while ((k = link_pop(&t->link, b, sizeof b)) != 0) hall_receive(h, t->guest, b, k, now);
}
/* Once a tick, before the hall's. They come with the first person and leave a while after the last. */
static void travellers_tick(Hall *h, U32 count, double now)
{
    World *w = h->world; const Player *people[64]; U32 i, n = 0, here = 0;
    for (i = 0; i < w->player_limit && n < 64u; i++) if (w->players[i].entity && !w->players[i].helper && !traveller_token(w->players[i].hero.token)) people[n++] = &w->players[i];
    if (n) travellers_until = now + TRAVELLER_STAY;
    for (i = 0; i < minu(count, TRAVELLER_MAX); i++)
    {
        Traveller *t = &travellers[i]; Player *p;
        if (t->live && (now > travellers_until || !h->guests[t->guest].memory)) { if (h->guests[t->guest].memory) hall_close(h, t->guest); link_free(&t->link); t->live = 0; }
        if (!t->live)
        {
            S32 g; if (now > travellers_until || w->tick % 32u != i || h->guest_count + 8u > h->guest_limit || (g = hall_open(h, now)) < 0) continue;
            if (!link_init(&t->link, h->random + 77u * i + 1u)) { hall_close(h, (U32)g); continue; }
            t->guest = (U32)g; t->live = 1; t->quiet = 10; t->level = 0; bot_init(&t->bot, 500u + i);
            traveller_key(h, i, t->link.me.token);
            t->link.me.class_id = (U8)((i + 1u) % CLASS_COUNT); t->link.me.look[0] = (U8)(i * 3u); t->link.me.look[1] = (U8)(i & 7u); t->link.me.look[2] = (U8)(i * 5u); t->link.me.look[3] = (U8)(1u + i); snprintf(t->link.me.name, NAME_MAX_LR, "%s", TRAVELLER_NAMES[i]);
        }
        traveller_step(h, t, i, n ? people[i % n] : NULL, now);
        p = traveller_player(h, t); here += p != NULL;
    }
    w->helpers = here;
}
#endif
