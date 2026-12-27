/* What people do together: founding, inviting, leaving; offers that change, vanish and lie; the dark of the day. */
#include "../src/sim.c"
#define EXPECT(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); return 1; } } while (0)
static World w; static Player p[4]; static WireFrame f;
static void act(U32 who, U32 type, U32 a, U32 b) { WireAction q; memset(&q, 0, sizeof q); q.type = (U16)type; q.a = (U16)a; q.b = b; hero_act(&w, &p[who], &q); }
static void ticks(U32 n) { while (n--) world_tick(&w); }
static U32 things(U32 who) { U32 i, n = 0; for (i = 0; i < BAG_MAX; i++) if (p[who].hero.bag[i].kind) n++; return n; }
int main(void)
{
    static const U8 look[4] = { 0 }; static const char *const NAMES[4] = { "Ada", "Bram", "Cleo", "Dov" };
    U32 i, before; Item sword;
    world_init(&w, p, 4, 9);
    for (i = 0; i < 4u; i++) { Hero h; hero_init(&h, NAMES[i], i, look); h.level = 10; h.gold = 1000; h.x = PLACES[0].x + (F32)i; h.z = PLACES[0].z + 20; EXPECT(world_join(&w, i, i + 1u, &h)); }
    /* lodges */
    lodge_found(&w, &p[0], "  The   Lamp-- House!! 99 "); EXPECT(p[0].hero.lodge && !strcmp(lodge_of(&w, &p[0])->name, "The Lamp- House") && p[0].hero.gold == 750);
    lodge_found(&w, &p[1], "the lamp- house"); EXPECT(!p[1].hero.lodge && p[1].hero.gold == 1000);
    act(1, ACT_LODGE_INVITE, 0, p[2].entity); EXPECT(!p[2].invite_from);               /* has none to invite into */
    act(0, ACT_LODGE_INVITE, 0, p[1].entity); act(1, ACT_ACCEPT, 0, 0); EXPECT(p[1].hero.lodge == p[0].hero.lodge && lodge_of(&w, &p[0])->members == 2);
    act(1, ACT_LODGE_LEAVE, 0, p[0].entity); EXPECT(p[0].hero.lodge);                   /* only the keeper sends people away */
    lodge_light(&w, &p[1], 25); EXPECT(lodge_level(lodge_of(&w, &p[0])->light) == 2);
    world_frame(&w, 0, &f); EXPECT(f.lodge.level == 2 && f.lodge.online == 1 && !strcmp(f.lodge.present[0].name, "Bram"));
    { Hero h = p[1].hero; world_leave(&w, 1); EXPECT(world_join(&w, 1, 9, &h) && lodge_of(&w, &p[1]) == lodge_of(&w, &p[0])); }
    act(0, ACT_LODGE_LEAVE, 0, 0); EXPECT(!p[0].hero.lodge && p[1].hero.lodge_rank == 2);
    act(1, ACT_LODGE_LEAVE, 0, 0); EXPECT(!w.lodges[0].id);
    /* trade */
    memset(p[0].hero.bag, 0, sizeof p[0].hero.bag); memset(p[1].hero.bag, 0, sizeof p[1].hero.bag);
    sword = p[0].hero.bag[3] = item_make(&w, SLOT_WEAPON, 9, RARE_KINDLED); p[1].hero.bag[0] = goods_make(ITEM_GLIM, 7); before = p[0].hero.gold;
    act(0, ACT_TRADE, 0, p[1].entity); act(1, ACT_ACCEPT, 0, 0); EXPECT(p[0].trade == p[1].entity);
    act(0, ACT_OFFER, 3, 0); act(1, ACT_OFFER_GOLD, 0, 99999); EXPECT(p[1].trade_gold == p[1].hero.gold); act(1, ACT_OFFER_GOLD, 0, 300);
    act(1, ACT_AGREE, 0, p[1].trade_version); EXPECT(p[1].trade_agreed);
    act(0, ACT_OFFER, 3, 0); EXPECT(!p[1].trade_agreed);                                /* taken back: the promise is gone too */
    act(1, ACT_AGREE, 0, p[1].trade_version - 1u); EXPECT(!p[1].trade_agreed);          /* agreed to what was there before */
    act(0, ACT_OFFER, 3, 0); act(1, ACT_AGREE, 0, p[1].trade_version);
    p[0].hero.bag[3].kind = 0; act(0, ACT_AGREE, 0, p[0].trade_version); EXPECT(!p[1].trade_agreed && !p[0].trade_slot[0]);        /* sold it meanwhile */
    p[0].hero.bag[3] = sword; act(0, ACT_OFFER, 3, 0); act(1, ACT_OFFER, 0, 0); act(0, ACT_AGREE, 0, p[0].trade_version); act(1, ACT_AGREE, 0, p[1].trade_version);
    EXPECT(!p[0].trade && !p[1].trade && p[0].hero.gold == before + 300 && p[1].hero.gold == 700); EXPECT(things(0) == 1 && things(1) == 1);
    for (i = 0; i < BAG_MAX && memcmp(&p[1].hero.bag[i], &sword, sizeof sword); i++) { } EXPECT(i < BAG_MAX);
    /* a full bag gives nothing away for nothing */
    for (i = 0; i < BAG_MAX; i++) p[2].hero.bag[i] = sword;
    act(2, ACT_TRADE, 0, p[1].entity); act(1, ACT_ACCEPT, 0, 0); for (i = 0; i < BAG_MAX && !p[1].hero.bag[i].kind; i++) { } act(1, ACT_OFFER, i, 0);
    act(1, ACT_AGREE, 0, p[1].trade_version); act(2, ACT_AGREE, 0, p[2].trade_version); EXPECT(p[1].trade && things(1) == 1 && things(2) == BAG_MAX);
    entity_at(&w, p[2].entity)->x += 40; ticks(2); EXPECT(!p[1].trade && !p[2].trade);
    /* the dark of the day */
    { U32 first, k; const PersonInfo *who = NULL; for (i = 0; i < PERSON_COUNT; i++) if (PEOPLE[i].flags & NF_DESCENT) { who = &PEOPLE[i]; break; }
      world_today(&w, 20000); ticks(30);
      for (k = 0; k < 2u; k++)
      {
          Entity *e; hero_place(&w, &p[3], 0, PLACES[who->place].x + who->dx + 1, PLACES[who->place].z + who->dz + 1); ticks(2); act(3, ACT_DAILY, 0, 0); e = entity_at(&w, p[3].entity); EXPECT(e->space);
          if (!k) first = w.places[e->space].seed; else EXPECT(w.places[e->space].seed == first);
          w.places[e->space].seconds = k ? 90 : 100; { Entity *b = entity_at(&w, w.places[e->space].end_boss); EXPECT(b && b->level == p[3].hero.level); b->alive = 0; descent_foe_died(&w, b); }
          EXPECT((p[3].hero.deeds >> DEED_DAILY & 1u) && p[3].hero.dailies == 1); EXPECT(w.daily_records[0].seconds == (k ? 90 : 100) && !w.daily_records[1].name[0]); EXPECT(!p[3].hero.best_depth[w.places[e->space].descent]);
          descend_leave(&w, &p[3], e); ticks(60);
      }
      world_today(&w, 20001); EXPECT(!w.daily_records[0].name[0]); world_frame(&w, 3, &f); EXPECT(f.daily_done == 1); }
    /* fishing: nothing from a dry place, nothing for pulling early, a fish for pulling in time, and the line comes in when one walks */
    { Entity *e; U32 k, caught = 0, had; F32 x, z;
      hero_place(&w, &p[0], 0, 292, 1196); e = entity_at(&w, p[0].entity); e->face = 1.9f; e->combat = 0; act(0, ACT_FISH, 0, 0); EXPECT(!p[0].fish_state);
      e->face = 5.0f; EXPECT(fish_spot(&w.island, e->x, e->z, e->face, &x, &z)); act(0, ACT_FISH, 0, 0); EXPECT(p[0].fish_state == FISH_WAITING);
      act(0, ACT_FISH, 0, 0); EXPECT(!p[0].fish_state && e->action != ACTION_FISH); memset(p[0].hero.bag, 0, sizeof p[0].hero.bag); w.day = 0.9f;
      for (k = 0; k < 60u; k++)
      {
          act(0, ACT_FISH, 0, 0); for (i = 0; i < 400u && p[0].fish_state != FISH_BITING; i++) { ticks(1); e->combat = 0; e->health = e->health_max; } EXPECT(p[0].fish_state == FISH_BITING);
          had = things(0); act(0, ACT_FISH, 0, 0); EXPECT(!p[0].fish_state && things(0) >= had);
      }
      for (i = 0; i < BAG_MAX; i++) if (p[0].hero.bag[i].kind >= ITEM_FISH && p[0].hero.bag[i].kind < ITEM_FISH + FISH_COUNT) caught += p[0].hero.bag[i].count;
      EXPECT(caught > 45 && p[0].hero.fish_best[0] && p[0].hero.fish_best[1] && !p[0].hero.fish_best[2] && (p[0].hero.deeds >> DEED_FISH & 1u));
      act(0, ACT_FISH, 0, 0); EXPECT(p[0].fish_state); e->x += 1; ticks(1); EXPECT(!p[0].fish_state);
      hero_place(&w, &p[0], 0, 292, 1196); e->face = 5.0f; act(0, ACT_FISH, 0, 0); e->combat = 3; ticks(1); EXPECT(!p[0].fish_state); act(0, ACT_FISH, 0, 0); EXPECT(!p[0].fish_state); }
    /* sparks: one at the start, three different ones to choose from, stronger while below, gone above */
    { Entity *e = entity_at(&w, p[1].entity); F32 life, more; U32 i, k; const PersonInfo *who = NULL; const Party *t;
      for (i = 0; i < PERSON_COUNT; i++) if (PEOPLE[i].flags & NF_DESCENT) { who = &PEOPLE[i]; break; }
      e->combat = 0; if (p[1].party) act(1, ACT_LEAVE, 0, 0); t = party_of(&w, &p[1]); EXPECT(!t); p[1].hero.level = 20; hero_stats(&w, &p[1]); hero_place(&w, &p[1], 0, PLACES[who->place].x + who->dx + 2, PLACES[who->place].z + who->dz + 2); ticks(1);
      act(1, ACT_SPARK, 0, 0); EXPECT(!p[1].sparks_taken);
      act(1, ACT_DESCEND, 0, 1); EXPECT(e->space && p[1].spark_waiting == 1); life = e->health_max;
      for (i = 0; i < 3; i++) { EXPECT(p[1].spark_offer[i] && p[1].spark_offer[i] <= SPARK_COUNT); for (k = 0; k < i; k++) EXPECT(p[1].spark_offer[i] != p[1].spark_offer[k]); }
      act(1, ACT_SPARK, 3, 0); EXPECT(p[1].spark_waiting == 1); k = p[1].spark_offer[1] - 1u; act(1, ACT_SPARK, 1, 0); EXPECT(!p[1].spark_waiting && p[1].sparks[k] == 1 && !p[1].spark_offer[0]); act(1, ACT_SPARK, 1, 0); EXPECT(p[1].sparks_taken == 1);
      for (i = 0; i < 60; i++) { spark_give(&w, &p[1], e->space); for (k = 0; k < 3 && !p[1].spark_offer[k]; k++) { } if (k < 3) spark_take(&w, &p[1], e, (k + i) % 3u); } for (i = 0; i < SPARK_COUNT; i++) EXPECT(p[1].sparks[i] <= SPARKS[i].most);
      EXPECT(p[1].sparks[SPARK_BREATH]); more = e->health_max; EXPECT(more > life * 1.2f); e->shield = 0; k = p[1].sparks[SPARK_BREATH]; harm(&w, NULL, e, 1e6f, 255, 0, 0); EXPECT(e->alive && e->health > 0 && p[1].sparks[SPARK_BREATH] == k - 1u);
      act(1, ACT_EXIT, 0, 0); EXPECT(!e->space && !p[1].sparks[SPARK_WOOL] && !p[1].spark_waiting && fabsf(e->health_max - life) < 1); }
    /* talents: three to a row and no fourth; the wall at one's back counts below half health */
    { Entity *e = entity_at(&w, p[1].entity); F32 full = 0, half = 0; U32 i; U8 was = p[1].hero.class_id; Entity *m = mob_make(&w, MOB_BOAR, 20, 0, e->x + 2, e->z); EXPECT(m); m->ward = 0; e->crit = 0; e->combat = 0;
      p[1].hero.class_id = CLASS_BULWARK; memset(p[1].hero.talents, 0, sizeof p[1].hero.talents); act(1, ACT_TALENT, 3, 3); EXPECT(!p[1].hero.talents[3]); act(1, ACT_TALENT, 3, 2); EXPECT(p[1].hero.talents[3] == 3 && talent_taken(&p[1], TALENT_DIRE, 255)); e->crit = 0;
      for (i = 0; i < 200; i++) { m->health = m->health_max = 1e7f; e->health = e->health_max; full += harm(&w, e, m, 100, 255, HF_NO_PROC, 0); e->health = e->health_max * 0.4f; half += harm(&w, e, m, 100, 255, HF_NO_PROC, 0); } EXPECT(half > full * 1.3f && half < full * 1.4f);
      entity_free(&w, m); p[1].hero.class_id = was; p[1].hero.talents[3] = 0; e->health = e->health_max; e->combat = 0; hero_stats(&w, &p[1]); }
    /* curios: over many descents each kind turns up; a lamp gives a spark and trouble, a well takes gold, a bell mends */
    { Entity *e = entity_at(&w, p[1].entity); const PersonInfo *who = NULL; U32 i, k, seen[7] = { 0 };
      for (i = 0; i < PERSON_COUNT; i++) if (PEOPLE[i].flags & NF_DESCENT) { who = &PEOPLE[i]; break; }
      p[1].hero.level = 20; hero_stats(&w, &p[1]);
      for (k = 0; k < 24; k++)
      {
          e->combat = 0; e->alive = 1; e->health = e->health_max; hero_place(&w, &p[1], 0, PLACES[who->place].x + who->dx + 2, PLACES[who->place].z + who->dz + 2); ticks(1); act(1, ACT_DESCEND, k % 4u, 1); EXPECT(e->space);
          for (i = 0; i < w.live_count; i++)
          {
              Entity *o = &w.entities[w.live[i]]; if (!o->id || o->space != e->space || o->kind != KIND_CHEST) continue; EXPECT(o->type < 7u); seen[o->type]++; if (o->type < CHEST_LAMP) continue;
              hero_place(&w, &p[1], e->space, o->x + 1.5f, o->z); ticks(1); e->health = e->health_max * 0.5f; p[1].hero.gold = 0; p[1].tonic_wait = 50;
              { U32 had = p[1].spark_waiting; act(1, ACT_INTERACT, 0, o->id);
                if (o->type == CHEST_LAMP) EXPECT(!o->alive && p[1].spark_waiting == had + 1u && e->health < e->health_max * 0.3f);
                if (o->type == CHEST_BELL) EXPECT(!o->alive && e->health > e->health_max * 0.98f && p[1].tonic_wait < 1);
                if (o->type == CHEST_WELL) { EXPECT(o->alive); p[1].hero.gold = 5000; act(1, ACT_INTERACT, 0, o->id); EXPECT(!o->alive && p[1].hero.gold <= 5000 - WELL_PRICE * o->level); } }
              break;
          }
          act(1, ACT_EXIT, 0, 0); ticks(45); EXPECT(!e->space);
      }
      printf("side rooms: %u chests, %u lamps, %u wells, %u bells\n", seen[1], seen[4], seen[5], seen[6]); EXPECT(seen[1] && seen[4] && seen[5] && seen[6]); }
    /* showers come and go by themselves, stop for the fog, and hurry the fish */
    { U32 i, wet = 0, turns = 0; U8 was = w.raining; F32 dry = 0, soon = 0; U8 tide = w.tide; w.tide = TIDE_CALM;
      for (i = 0; i < 30u * 60u * 60u; i++) { rain_tick(&w); EXPECT(w.rain >= 0 && w.rain <= 1); wet += w.rain > 0.5f; turns += was != w.raining; was = w.raining; }
      EXPECT(turns > 8 && wet > 30u * 60u * 8u && wet < 30u * 60u * 25u);
      p[0].fish_x = 292; p[0].fish_z = 1196; for (i = 0; i < 400; i++) { w.rain = 0; fish_wait(&w, &p[0]); dry += p[0].fish_time; w.rain = 1; fish_wait(&w, &p[0]); soon += p[0].fish_time; } EXPECT(soon < dry * 0.6f);
      w.raining = 1; w.rain_time = 1000; w.tide = TIDE_HIGH; for (i = 0; i < 30u * 16u; i++) rain_tick(&w); EXPECT(w.rain == 0); w.tide = tide; w.raining = 0; p[0].fish_state = FISH_NONE; }
    /* the afterglow: experience past the last level becomes steps, no more can be spent than were earned, and all come back */
    { U32 keep = p[0].hero.level, xp = p[0].hero.xp; Entity *e = entity_at(&w, p[0].entity); F32 might, life; e->combat = 0; act(0, ACT_GLOW, 0, 1); EXPECT(!p[0].hero.glow[0]);
      p[0].hero.level = LEVEL_MAX; p[0].hero.xp = 0; hero_stats(&w, &p[0]); might = e->might; life = e->health_max; xp_give(&w, &p[0], glow_xp(0) + glow_xp(1) + glow_xp(2) + 5u);
      EXPECT(p[0].hero.afterglow >= 3u); { U32 all = p[0].hero.afterglow; e->combat = 0; act(0, ACT_GLOW, STAT_MIGHT, 1); act(0, ACT_GLOW, STAT_VIGOR, 10);
        EXPECT(p[0].hero.glow[STAT_MIGHT] == 1 && p[0].hero.glow[STAT_VIGOR] == all - 1u && e->might > might && e->health_max > life); act(0, ACT_GLOW, STAT_CRIT, 1); EXPECT(!p[0].hero.glow[STAT_CRIT]);
        EXPECT(hero_check(&p[0].hero) && p[0].hero.glow[STAT_MIGHT] == 1); p[0].hero.glow[STAT_WARD] = 200; EXPECT(hero_check(&p[0].hero) && !p[0].hero.glow[STAT_WARD]); }
      act(0, ACT_GLOW, 255, 0); EXPECT(!p[0].hero.glow[STAT_VIGOR] && e->might == might); p[0].hero.level = (U8)keep; p[0].hero.xp = xp; p[0].hero.afterglow = 0; hero_stats(&w, &p[0]); }
    /* rest: half a day away is worth a level, never more than one and a half waits, and a clock that went back takes nothing */
    { Hero h = p[2].hero; U32 level = xp_wanted(h.level, h.afterglow); h.rested = 0; w.minute = 1000000; h.seen = w.minute - REST_MINUTES / 2u; EXPECT(world_join(&w, 2, 77, &h)); EXPECT(p[2].hero.rested >= level / 2u - 2u && p[2].hero.rested <= level / 2u + 2u && p[2].hero.seen == w.minute);
      h.seen = 5; EXPECT(world_join(&w, 2, 77, &h) && p[2].hero.rested == level / 100u * REST_MOST); h = p[2].hero; h.seen = w.minute + 500; EXPECT(world_join(&w, 2, 77, &h) && p[2].hero.rested == h.rested); w.minute = 0; }
    /* a supper: fish and flowers at a shop, and everybody near is fed, however far the cook is from the table afterwards */
    { U32 k, n = 0; Entity *e, *b; memset(p[0].hero.bag, 0, sizeof p[0].hero.bag); for (k = 0; k < PERSON_COUNT; k++) if (PEOPLE[k].flags & NF_SHOP) break;
      e = entity_at(&w, p[0].entity); b = entity_at(&w, p[1].entity); hero_place(&w, &p[0], 0, 292, 1196); EXPECT(bag_add(&p[0], goods_make(ITEM_FISH + 1u, 3)) && bag_add(&p[0], goods_make(ITEM_FISH, 2)) && bag_add(&p[0], goods_make(ITEM_BLOOM, 2)));
      act(0, ACT_COOK, 0, 0); EXPECT(!bag_count(&p[0], ITEM_SUPPER));                                       /* no pot here */
      hero_place(&w, &p[0], 0, PLACES[PEOPLE[k].place].x + PEOPLE[k].dx + 1.0f, PLACES[PEOPLE[k].place].z + PEOPLE[k].dz + 1.0f); act(0, ACT_COOK, 0, 0);
      EXPECT(bag_count(&p[0], ITEM_SUPPER) == 1 && !bag_count(&p[0], ITEM_FISH) && bag_count(&p[0], ITEM_FISH + 1u) == 2 && !bag_count(&p[0], ITEM_BLOOM));
      act(0, ACT_COOK, 0, 0); EXPECT(bag_count(&p[0], ITEM_SUPPER) == 1);
      hero_place(&w, &p[1], 0, e->x + 6, e->z); for (k = 0; k < BAG_MAX; k++) if (p[0].hero.bag[k].kind == ITEM_SUPPER) n = k; ticks(1); act(0, ACT_USE, n, 0);
      EXPECT(!bag_count(&p[0], ITEM_SUPPER) && aura_on(e, AURA_WELL_FED) && aura_on(b, AURA_WELL_FED) && aura_on(b, AURA_LAMPLIT)); }
    /* lamplings: luck runs out of excuses after twice the expected number, only met ones come along, and others see them */
    { Player *q = &p[0]; U32 k, n = 0; q->hero.lamplings = q->hero.lampling = 0; memset(q->hero.lampling_tries, 0, sizeof q->hero.lampling_tries);
      act(0, ACT_LAMPLING, LAMPLING_CRAB + 1u, 0); EXPECT(!q->hero.lampling);
      for (k = 0; k < LAMPLING_COUNT; k++) if (LAMPLINGS[k].from == LAMP_KILL) { for (n = 1; n <= 200u; n++) { lampling_kill(&w, q, LAMPLINGS[k].what); if (q->hero.lamplings >> k & 1u) break; } EXPECT(n <= LAMPLINGS[k].odds * 2u); }
      EXPECT(q->hero.lampling == LAMPLING_LEVERET + 1u); act(0, ACT_LAMPLING, LAMPLING_CRAB + 1u, 0); EXPECT(q->hero.lampling == LAMPLING_CRAB + 1u);
      act(0, ACT_LAMPLING, 0xffffffffu, 0); EXPECT(q->hero.lampling == LAMPLING_CRAB + 1u); world_frame(&w, 0, &f); EXPECT(f.lampling == LAMPLING_CRAB + 1u && f.lamplings == q->hero.lamplings);
      for (i = 0; i < BODY_MAX && f.bodies[i].id != f.self; i++) { } EXPECT(i < BODY_MAX && f.traits[i].lampling == LAMPLING_CRAB + 1u);
      act(0, ACT_LAMPLING, 0, 0); EXPECT(!q->hero.lampling); }
    /* going down with strangers: put together from anywhere, hired hands for the rest, and everybody back where they were */
    { Entity *e[4]; U32 k, hired = 0; F32 bx; Party *t;
      for (k = 0; k < 4u; k++) { act(k, ACT_EXIT, 0, 0); act(k, ACT_LEAVE, 0, 0); p[k].hero.level = 10; hero_place(&w, &p[k], 0, 330.0f + 70.0f * (F32)k, 1150); e[k] = entity_at(&w, p[k].entity); e[k]->combat = 0; EXPECT(!e[k]->space && !p[k].party); }
      act(0, ACT_SEEK, DESCENT_LANTERN + 1u, 1); EXPECT(!p[0].seek);                      /* too deep for level 10 */
      act(0, ACT_SEEK, DESCENT_CHOIR + 1u, 200); EXPECT(p[0].seek && p[0].seek_depth == p[0].hero.best_depth[DESCENT_CHOIR] + 1u); act(0, ACT_SEEK, 0, 0); EXPECT(!p[0].seek);
      act(1, ACT_SEEK, DESCENT_CHOIR + 1u, 1); ticks(60); act(0, ACT_SEEK, DESCENT_CHOIR + 1u, 1); act(2, ACT_SEEK, DESCENT_CHOIR + 1u, 1); ticks(30); EXPECT(!e[1]->space && p[1].seek_near == 3);
      w.rules.seek_wait = 3; bx = e[2]->x; for (k = 0; k < 90u && !e[1]->space; k++) ticks(1);
      EXPECT(e[1]->space && e[0]->space == e[1]->space && e[2]->space == e[1]->space && !e[3]->space); t = party_of(&w, &p[1]); EXPECT(t && t->leader == e[1]->id && t->strangers && party_count(t) == 4 && !p[0].seek && !p[1].seek && !p[2].seek);
      for (k = 0; k < PARTY_MAX; k++) { Entity *m = entity_at(&w, t->members[k]); EXPECT(m && m->space == e[1]->space); hired += m->minion != 0; } EXPECT(hired == 1);
      act(2, ACT_EXIT, 0, 0); EXPECT(!e[2]->space && !p[2].party && fabsf(e[2]->x - bx) < 1 && party_count(t) == 3);
      act(1, ACT_EXIT, 0, 0); EXPECT(!p[1].party); act(0, ACT_EXIT, 0, 0); EXPECT(!p[0].party && !e[0]->space); ticks(60);
      act(3, ACT_SEEK, DESCENT_CHOIR + 1u, 1); ticks(120); EXPECT(e[3]->space && party_count(party_of(&w, &p[3])) == 4); act(3, ACT_EXIT, 0, 0); ticks(60); }
    /* the last lamp with a stranger: found from anywhere, rising costs light, the end pays both and tells the errand */
    { Entity *e = entity_at(&w, p[0].entity), *b = entity_at(&w, p[1].entity), *lamp; Place *hall; F32 was; U32 k;
      p[0].hero.level = p[1].hero.level = 10; p[3].hero.level = 20; act(0, ACT_LEAVE, 0, 0); act(1, ACT_LEAVE, 0, 0); hero_place(&w, &p[0], 0, 330, 1150); hero_place(&w, &p[1], 0, 500, 1150); e->combat = b->combat = 0;
      p[2].hero.level = HOLD_LEVEL - 1u; act(2, ACT_SEEK, SEEK_HOLD, 1); EXPECT(!p[2].seek);
      act(0, ACT_SEEK, SEEK_HOLD, 1); act(1, ACT_SEEK, SEEK_HOLD, 1); act(3, ACT_SEEK, SEEK_HOLD, 1); for (k = 0; k < 150u && !e->space; k++) ticks(1);
      EXPECT(e->space && b->space == e->space && entity_at(&w, p[3].entity)->space != e->space); hall = &w.places[e->space]; EXPECT(hall->hold && hall->size == 4 && hall->wave == 1u);
      lamp = entity_at(&w, hall->end_boss); EXPECT(lamp && lamp->health == lamp->health_max && !hostile(&w, e, lamp)); was = lamp->health;
      hero_die(&w, e); p[0].dead_time = 3; act(0, ACT_RELEASE, 0, 0); EXPECT(e->alive && e->space == b->space && lamp->health < was && lamp->health > was * 0.85f);
      memset(p[0].hero.quests, 0, sizeof p[0].hero.quests); p[0].hero.quests[0].id = 36; p[0].hero.quests[1].id = 37; EXPECT(QUESTS[35].goal == GOAL_HOLD && QUESTS[36].goal == GOAL_HOLD);
      p[0].hero.best_hold = 0; p[1].hero.best_hold = 9; hall->wave = 5; lamp->health = 1; { Entity *m = mob_make(&w, MOB_SNUFFER, 10, e->space, lamp->x, lamp->z + 3); harm(&w, m, lamp, 50, 255, 0, 0); } ticks(2);
      EXPECT(hall->done && !lamp->alive && p[0].hero.best_hold == 4 && p[1].hero.best_hold == 9 && (p[0].hero.quests[0].state & QS_READY) && !(p[0].hero.quests[1].state & QS_READY));
      EXPECT(w.hold_records[0].depth == 4 && w.hold_records[1].depth == 4 && !w.hold_records[2].name[0]); world_frame(&w, 0, &f); EXPECT(f.depth == DIG_HOLD && f.dig_done && f.hold_best == 4 && f.hold_records[0].depth == 4);
      act(0, ACT_EXIT, 0, 0); act(1, ACT_EXIT, 0, 0); act(3, ACT_SEEK, 0, 0); act(3, ACT_EXIT, 0, 0); ticks(60); EXPECT(!e->space && !b->space && !hall->used); }
    /* the market board: a thing is in the bag or on the board, never both; gold finds its owner, awake or later; nothing for the wrong price or person */
    { Entity *e; U32 k, serial, had; Item it = item_make(&w, SLOT_COAT, 9, RARE_BRIGHT); for (k = 0; k < PERSON_COUNT; k++) if (PEOPLE[k].flags & NF_SHOP) break;
      for (i = 0; i < 3u; i++) { act(i, ACT_LEAVE, 0, 0); memset(p[i].hero.bag, 0, sizeof p[i].hero.bag); p[i].hero.gold = 1000; hero_place(&w, &p[i], 0, PLACES[PEOPLE[k].place].x + PEOPLE[k].dx + 1.0f, PLACES[PEOPLE[k].place].z + PEOPLE[k].dz + 1.0f); entity_at(&w, p[i].entity)->combat = 0; } ticks(1);
      p[0].hero.bag[4] = it; act(0, ACT_MARKET_OFFER, 4, 0); EXPECT(things(0) == 1); act(0, ACT_MARKET_OFFER, 5, 50); act(0, ACT_MARKET_OFFER, 4, 400); EXPECT(!things(0) && w.market[0].state == LOT_OFFERED); act(0, ACT_MARKET_OFFER, 4, 400); EXPECT(!w.market[1].state);
      act(1, ACT_MARKET_LOOK, MARKET_GEAR, 9); world_frame(&w, 1, &f); EXPECT(f.market.count == 1 && f.market.page == 0 && f.market.lots[0].price == 400 && !strcmp(f.market.lots[0].who, "Ada") && !f.market.lots[0].mine && !memcmp(&f.market.lots[0].item, &it, sizeof it)); serial = f.market.lots[0].serial;
      act(1, ACT_MARKET_LOOK, MARKET_GOODS, 0); world_frame(&w, 1, &f); EXPECT(!f.market.count);
      act(1, ACT_MARKET_BACK, 0, serial); EXPECT(!things(1)); p[1].hero.gold = 399; act(1, ACT_MARKET_BUY, 0, serial); EXPECT(!things(1)); act(0, ACT_MARKET_BUY, 0, serial); EXPECT(!things(0) && p[0].hero.gold == 1000);
      { Hero h = p[0].hero; world_leave(&w, 0); p[1].hero.gold = 1000; act(1, ACT_MARKET_BUY, 0, serial); EXPECT(things(1) == 1 && p[1].hero.gold == 600 && !memcmp(&p[1].hero.bag[0], &it, sizeof it)); act(2, ACT_MARKET_BUY, 0, serial); EXPECT(!things(2) && p[2].hero.gold == 1000);
        ticks(MARKET_MAX + 1u); EXPECT(w.market[0].state == LOT_SOLD); EXPECT(world_join(&w, 0, 5, &h)); ticks(MARKET_MAX + 1u); EXPECT(p[0].hero.gold == 1380 && !w.market[0].state); }
      /* six at most, back on request, and back by itself after two days, once there is room */
      hero_place(&w, &p[0], 0, PLACES[PEOPLE[k].place].x + PEOPLE[k].dx + 1.0f, PLACES[PEOPLE[k].place].z + PEOPLE[k].dz + 1.0f); ticks(1); w.minute = 1000; for (i = 0; i < 8u; i++) p[0].hero.bag[i] = it; for (i = 0; i < 8u; i++) act(0, ACT_MARKET_OFFER, i, 100 + i); EXPECT(things(0) == 2);
      act(0, ACT_MARKET_LOOK, MARKET_OWN, 0); world_frame(&w, 0, &f); EXPECT(f.market.count == 6 && f.market.mine == 6 && f.market.lots[0].price == 105 && f.market.lots[5].price == 100 && f.market.lots[5].mine); act(0, ACT_MARKET_BACK, 0, f.market.lots[5].serial); EXPECT(things(0) == 3);
      { static MarketLot kept[MARKET_MAX]; memcpy(kept, w.market, sizeof kept); kept[1].item.kind = 999; kept[2].price = 0; memset(w.market, 0, sizeof w.market); had = w.market_serial; w.market_serial = 0; market_restore(&w, kept); EXPECT(w.market_serial == had && !w.market[1].state && !w.market[2].state && w.market[3].state == LOT_OFFERED); }
      for (i = 0; i < BAG_MAX; i++) p[0].hero.bag[i] = it; w.minute += MARKET_STAY + 1u; ticks(MARKET_MAX + 1u); for (i = had = 0; i < MARKET_MAX; i++) had += w.market[i].state == LOT_BACK; EXPECT(had == 3); memset(p[0].hero.bag, 0, sizeof p[0].hero.bag); ticks(MARKET_MAX + 1u); EXPECT(things(0) == 3); for (i = 0; i < MARKET_MAX; i++) EXPECT(!w.market[i].state); w.minute = 0;
      /* the game's own people fill it a little, and buy what is priced fairly */
      w.helpers = 1; p[2].helper = 1; act(0, ACT_MARKET_OFFER, 0, 2); ticks(TICK_HZ * 1200u); for (i = had = 0; i < MARKET_MAX; i++) { had += w.market[i].game && w.market[i].state; EXPECT(!w.market[i].state || w.market[i].game); } EXPECT(had >= 8 && had <= 14); w.helpers = 0; p[2].helper = 0; e = entity_at(&w, p[0].entity); EXPECT(e != NULL); memset(w.market, 0, sizeof w.market); }
    /* another look: at the stable, for money, and never one that does not exist */
    { Entity *e = entity_at(&w, p[2].entity); U32 k; for (k = 0; k < PERSON_COUNT; k++) if (PEOPLE[k].flags & NF_STABLE) break;
      p[2].hero.gold = 1000; act(2, ACT_LOOK, 0, 0x02020202u); EXPECT(p[2].hero.gold == 1000);
      hero_place(&w, &p[2], 0, PLACES[PEOPLE[k].place].x + PEOPLE[k].dx + 1.0f, PLACES[PEOPLE[k].place].z + PEOPLE[k].dz + 1.0f); ticks(1); e = entity_at(&w, p[2].entity); EXPECT(e->alive);
      act(2, ACT_LOOK, 0, 0xffffffffu); EXPECT(p[2].hero.gold == 1000 - LOOK_PRICE * p[2].hero.level && p[2].hero.look[0] == 7 && p[2].hero.look[1] == 15 && p[2].hero.look[3] == 15);
      act(2, ACT_LOOK, 0, 0xffffffffu); EXPECT(p[2].hero.gold == 1000 - LOOK_PRICE * p[2].hero.level); }
    /* keepers' letters: every seed leads to dry open ground in its land; digging only there; the chest waits for its guards and shares with the company */
    { Entity *e = entity_at(&w, p[0].entity), *b = entity_at(&w, p[1].entity), *o = NULL, *g[16]; U32 k, n, slot; Item it; F32 x, z, cx, cz;
      for (k = 0; k < 2000u; k++) { memset(&it, 0, sizeof it); it.kind = ITEM_LETTER; it.count = 1; it.level = (U8)(k % ZONE_COUNT); it.rarity = (U8)(k % 3u); it.seed = (U16)(k * 31u); letter_spot(&w.island, it, &x, &z, &cx, &cz);
        EXPECT(island_zone(x, z) == it.level && island_height(&w.island, x, z) > WATER_Y && distance(x, z, cx, cz) < LETTER_CIRCLE - 6); }
      memset(p[0].hero.bag, 0, sizeof p[0].hero.bag); memset(p[1].hero.bag, 0, sizeof p[1].hero.bag); p[0].hero.level = 10; hero_stats(&w, &p[0]);
      act(0, ACT_LEAVE, 0, 0); act(1, ACT_LEAVE, 0, 0); hero_place(&w, &p[1], 0, 400, 1150); hero_place(&w, &p[0], 0, 402, 1150); ticks(1); act(0, ACT_INVITE, 0, b->id); act(1, ACT_ACCEPT, 0, 0); EXPECT(same_party(&w, e->id, b->id));
      it = letter_make(&w, &p[0], LETTER_LAST); EXPECT(ZONES[it.level].level_lo <= 10 && bag_add(&p[0], it) && bag_add(&p[0], letter_make(&w, &p[0], 0))); EXPECT(bag_count(&p[0], ITEM_LETTER) == 2 && p[0].hero.bag[0].count == 1);      /* two letters are two letters */
      EXPECT(!letter_find(&w, &p[0], 1, NULL)); slot = 0; act(0, ACT_USE, slot, 0); EXPECT(p[0].hero.bag[0].kind == ITEM_LETTER);
      letter_spot(&w.island, it, &x, &z, &cx, &cz); hero_place(&w, &p[0], 0, x + 1, z); hero_place(&w, &p[1], 0, x + 3, z); hero_place(&w, &p[3], 0, x + 2, z); e->combat = 0; ticks(1); e->combat = 0; act(0, ACT_USE, slot, 0); EXPECT(!p[0].hero.bag[0].kind); ticks(1);
      n = world_near(&w, 0, x, z, 2, KIND_BIT(KIND_CHEST), g, 16); EXPECT(n == 1); o = g[0]; EXPECT(o->type == CHEST_BURIED); n = letter_guards(&w, o, g, 16); EXPECT(n == 5);
      act(0, ACT_INTERACT, 0, o->id); EXPECT(o->alive); for (k = 0; k < n; k++) mob_die(&w, g[k], e);
      act(3, ACT_INTERACT, 0, o->id); EXPECT(o->alive); act(1, ACT_INTERACT, 0, o->id); EXPECT(!o->alive);        /* a stranger may not, a friend may */
      { U32 mine, theirs; ticks(1);
        for (k = mine = theirs = 0; k < w.live_count; k++) { Entity *l = &w.entities[w.live[k]]; if (l->id && l->kind == KIND_LOOT && item_is_gear(l->item) && l->item.rarity >= RARE_RADIANT) { mine += l->owner == e->id; theirs += l->owner == b->id; } } EXPECT(mine >= 1 && theirs >= 1); }
      /* one that nobody opens sinks again, guards and all */
      it = p[0].hero.bag[1]; letter_spot(&w.island, it, &x, &z, &cx, &cz); hero_place(&w, &p[0], 0, x, z); ticks(1); e->combat = 0; act(0, ACT_USE, 1, 0); ticks(1); n = world_near(&w, 0, x, z, 2, KIND_BIT(KIND_CHEST), g, 16); EXPECT(n == 1); o = g[0]; k = o->id; EXPECT(letter_guards(&w, o, g, 16) == 2);
      hero_place(&w, &p[0], 0, 400, 1150); o->time = 0.01f; { U32 m0 = g[0]->id, m1 = g[1]->id; ticks(2); EXPECT(!entity_at(&w, k) && !entity_at(&w, m0) && !entity_at(&w, m1)); } }
    /* friends: a name is kept through both leaving and coming, twelve at most, without gaps; whispers reach one pair of ears */
    { Hero ada = p[0].hero, bram; U32 i0, k; world_leave(&w, 0); EXPECT(world_join(&w, 0, 21, &ada)); ticks(1);
      act(0, ACT_FRIEND, 0, p[0].entity); act(0, ACT_FRIEND, 0, 0xffffffffu); EXPECT(!p[0].hero.friends[0][0]);
      act(0, ACT_FRIEND, 0, p[1].entity); act(0, ACT_FRIEND, 0, p[1].entity); act(0, ACT_FRIEND, 0, p[2].entity); EXPECT(!strcmp(p[0].hero.friends[0], "Bram") && !strcmp(p[0].hero.friends[1], "Cleo") && !p[0].hero.friends[2][0]);
      world_frame(&w, 0, &f); EXPECT(f.friends[0].id == p[1].entity && f.friends[1].id == p[2].entity && f.friends[0].level == p[1].hero.level);
      bram = p[1].hero; world_leave(&w, 1); world_frame(&w, 0, &f); EXPECT(!f.friends[0].id && !strcmp(f.friends[0].name, "Bram") && f.friends[1].id);
      p[0].say_wait = 0; i0 = p[2].said_count; hero_say(&w, &p[0], SAY_WHISPER, "bram are you there"); EXPECT(p[2].said_count == i0);
      EXPECT(world_join(&w, 1, 22, &bram)); world_frame(&w, 0, &f); EXPECT(f.friends[0].id == p[1].entity);
      ada = p[0].hero; world_leave(&w, 0); EXPECT(world_join(&w, 0, 23, &ada)); world_frame(&w, 0, &f); EXPECT(f.friends[0].id == p[1].entity && f.friends[1].id == p[2].entity);
      hero_say(&w, &p[0], SAY_WHISPER, "bram are you there"); EXPECT(p[2].said_count == i0 && p[1].said_count == 1 && p[0].said_count == 1);
      EXPECT(!strcmp(p[1].said[0].who, "Ada") && !strcmp(p[1].said[0].text, "are you there") && !strcmp(p[0].said[0].who, "To Bram"));
      act(0, ACT_INVITE, 0, f.friends[0].id); act(1, ACT_ACCEPT, 0, 0); EXPECT(same_party(&w, p[0].entity, p[1].entity));
      act(0, ACT_FRIEND, 1, 0); act(0, ACT_FRIEND, 1, 7); act(0, ACT_FRIEND, 1, 99999); world_frame(&w, 0, &f); EXPECT(!strcmp(p[0].hero.friends[0], "Cleo") && !p[0].hero.friends[1][0] && f.friends[0].id == p[2].entity && !f.friends[1].name[0]);
      for (k = 1; k < FRIEND_MAX; k++) snprintf(p[0].hero.friends[k], NAME_MAX_LR, "Other%c", (char)('a' + k)); act(0, ACT_FRIEND, 0, p[3].entity); for (k = 0; k < FRIEND_MAX; k++) EXPECT(strcmp(p[0].hero.friends[k], "Dov")); }
    printf("lodge: all fine\n");
    return 0;
}
