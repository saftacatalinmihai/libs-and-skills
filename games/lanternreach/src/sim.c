/* sim.c - the authoritative world: one translation unit, read top to bottom.
   core (entities, space, harm) -> abilities -> creatures -> heroes -> descents
   -> the tide -> frames. */
#include "sim.h"

#define GCD 1.0f
static const Entity ENTITY_NIL;     /* what a stale id refers to: nobody, never written */

void rules_init(Rules *r)
{
    r->hush_every = 480; r->hush_length = 150; r->day_length = 1200; r->xp_rate = 1; r->loot_rate = 1;
    r->foe_health = 1; r->foe_damage = 1; r->depth_health = 1.05f; r->depth_damage = 1.022f; r->companions = 1; r->watch_wait = 20; r->seek_wait = 30;
}

/* ================= core ================= */

static Entity *entity_at(World *w, U32 id)
{
    Entity *e = &w->entities[id & (ENTITY_MAX - 1u)];
    return id && e->id == id ? e : NULL;
}
static Player *player_of(World *w, const Entity *e) { return e->player ? &w->players[e->player - 1u] : NULL; }
static Space space_of(const World *w, U32 space)
{
    Space s;
    s.island = &w->island;
    s.dig = space ? &w->places[space].dig : NULL;
    return s;
}

static Entity *entity_make(World *w, U32 kind, U32 type, U32 space, F32 x, F32 z)
{
    Entity *e;
    Space s = space_of(w, space);
    U32 slot;
    if (w->free_count < 2u || (kind != KIND_PLAYER && w->free_count < 600u && kind != KIND_WARNING)) { w->dropped_entities++; return NULL; }
    slot = w->free_slots[--w->free_count];
    e = &w->entities[slot];
    memset(e, 0, sizeof *e);        /* all fields of an Entity mean "none" at zero */
    w->generation = (w->generation + 1u) & ((1u << (32u - ENTITY_BITS)) - 1u);
    if (!w->generation) w->generation = 1;
    e->id = slot | w->generation << ENTITY_BITS;
    e->kind = (U8)kind; e->type = (U8)type; e->space = (U16)space; e->alive = 1;
    e->x = e->home_x = x; e->z = e->home_z = z; e->y = space_height(&s, x, z);
    e->size = 1; e->damage_scale = 1; e->health = e->health_max = 1; e->path_ok = 1;
    w->live[w->live_count++] = (U16)slot;
    return e;
}
static void entity_free(World *w, Entity *e)
{
    if (!e->id) return;
    if (e->minion) { w->companions[e->minion - 1u].entity = 0; }
    e->id = 0; e->kind = KIND_NONE; e->alive = 0;
    /* the slot returns to the pool when the live list is packed at the next tick */
}

static U32 hash_cell(U32 space, S32 cx, S32 cz) { return hash3((U32)cx, (U32)cz, space) & (HASH_CELLS - 1u); }
static void world_hash(World *w)
{
    U32 i, kept = 0;
    for (i = 0; i < HASH_CELLS; i++) w->hash_head[i] = -1;
    for (i = 0; i < w->live_count; i++)
    {
        U16 slot = w->live[i];
        Entity *e = &w->entities[slot];
        U32 cell;
        if (!e->id) { w->free_slots[w->free_count++] = slot; continue; }
        w->live[kept++] = slot;
        w->hash_x[slot] = (S16)floorf(e->x / HASH_CELL); w->hash_z[slot] = (S16)floorf(e->z / HASH_CELL);
        cell = hash_cell(e->space, w->hash_x[slot], w->hash_z[slot]);
        w->hash_next[slot] = w->hash_head[cell];
        w->hash_head[cell] = (S32)slot;
    }
    w->live_count = kept;
}
/* Entities within `radius` of a point, as of the start of this tick. */
static U32 world_near(World *w, U32 space, F32 x, F32 z, F32 radius, U32 kinds, Entity **out, U32 capacity)
{
    S32 x0 = (S32)floorf((x - radius) / HASH_CELL), x1 = (S32)floorf((x + radius) / HASH_CELL);
    S32 z0 = (S32)floorf((z - radius) / HASH_CELL), z1 = (S32)floorf((z + radius) / HASH_CELL), cx, cz, at;
    U32 count = 0;
    for (cz = z0; cz <= z1; cz++) for (cx = x0; cx <= x1; cx++)
        for (at = w->hash_head[hash_cell(space, cx, cz)]; at >= 0; at = w->hash_next[at])
        {
            Entity *e = &w->entities[at];
            F32 reach;
            if (!e->id || e->space != space || !(kinds >> e->kind & 1u)) continue;
            if (w->hash_x[at] != cx || w->hash_z[at] != cz) continue;    /* another cell in the same bucket */
            reach = radius + (e->kind == KIND_MOB ? e->size * 0.5f : 0.0f);
            if (dist2(e->x, e->z, x, z) > reach * reach) continue;
            if (count < capacity) out[count++] = e;
        }
    return count;
}
#define KIND_BIT(k) (1u << (k))
#define FIGHTERS (KIND_BIT(KIND_PLAYER) | KIND_BIT(KIND_MOB) | KIND_BIT(KIND_BEACON))

/* ---- telling players ---- */
static void event_push(Player *p, U32 kind, U32 a, U32 flags, U32 source, U32 target, S32 value)
{
    WireEvent *e = &p->events[p->event_count++ % EVENT_RING];
    e->kind = (U8)kind; e->a = (U8)a; e->flags = (U16)flags; e->source = source; e->target = target; e->value = value;
}
static void note(Player *p, U32 what, S32 value) { if (p) event_push(p, EV_NOTICE, what, 0, 0, 0, value); }
static void note_everyone(World *w, U32 what, S32 value)
{
    U32 i;
    for (i = 0; i < w->player_limit; i++) if (w->players[i].entity) note(&w->players[i], what, value);
}
static int same_party(World *w, U32 a, U32 b)
{
    Entity *ea = entity_at(w, a), *eb = entity_at(w, b);
    Player *pa, *pb;
    if (a == b) return 1;
    if (!ea || !eb) return 0;
    if (ea->side || eb->side) return ea->side == eb->side && ea->space == eb->space;
    if (ea->minion) { a = ea->owner; ea = entity_at(w, a); }
    if (eb->minion) { b = eb->owner; eb = entity_at(w, b); }
    if (a == b) return 1;
    if (!ea || !eb) return 0;
    pa = player_of(w, ea); pb = player_of(w, eb);
    return pa && pb && pa->party && pa->party == pb->party;
}
/* Everybody involved hears of it; bystanders hear of some, so a crowd stays affordable. */
static void event_near(World *w, const Entity *at, U32 kind, U32 a, U32 flags, U32 source, U32 target, S32 value)
{
    Entity *near[64];
    U32 n = world_near(w, at->space, at->x, at->z, 45, KIND_BIT(KIND_PLAYER), near, 64), i;
    for (i = 0; i < n; i++)
    {
        Player *p = player_of(w, near[i]);
        if (!p) continue;
        if (near[i]->id != source && near[i]->id != target && n > 12u && !same_party(w, near[i]->id, source) && (hash2(w->tick, i) % n) > 10u) continue;
        event_push(p, kind, a, flags, source, target, value);
    }
}
static void entity_act(Entity *e, U32 action) { e->action = (U8)action; e->action_count++; e->action_time = 0.6f; }

/* ---- auras ---- */
static Aura *aura_find(Entity *e, U32 kind)
{
    U32 i;
    for (i = 0; i < AURA_SLOTS; i++) if (e->auras[i].kind == kind && e->auras[i].time > 0) return &e->auras[i];
    return NULL;
}
static int aura_on(const Entity *e, U32 kind)
{
    U32 i;
    for (i = 0; i < AURA_SLOTS; i++) if (e->auras[i].kind == kind && e->auras[i].time > 0) return 1;
    return 0;
}
static void aura_put(World *w, Entity *e, U32 kind, F32 time, F32 power, U32 source)
{
    U32 i, at = 0;
    Aura *a = NULL;
    if (!kind || time <= 0) return;
    if (e->kind == KIND_MOB && (MOBS[e->type].flags & (MF_BOSS | MF_WORLD)) && (kind == AURA_STUN || kind == AURA_ROOT || kind == AURA_SLOW || kind == AURA_SILENCE)) return;
    if (e->kind == KIND_BEACON) return;
    for (i = 0; i < AURA_SLOTS; i++)
        if (e->auras[i].kind == kind && e->auras[i].time > 0 && (e->auras[i].source == source || (kind != AURA_BLEED && kind != AURA_BURN && kind != AURA_MEND))) { a = &e->auras[i]; break; }
    if (!a) { for (i = 0; i < AURA_SLOTS; i++) if (e->auras[i].time <= 0) { a = &e->auras[i]; break; } }
    if (!a) { for (i = 1; i < AURA_SLOTS; i++) if (e->auras[i].time < e->auras[at].time) at = i; a = &e->auras[at]; }
    if (a->kind != kind || a->time <= 0) a->beat = 1;
    else if (kind == AURA_WELL_FED || kind == AURA_LAMPLIT) time = maxf(time, a->time);        /* a snack does not cut a supper short */
    a->kind = (U8)kind; a->stacks = 1; a->time = time; a->power = power; a->source = source;
    if (kind == AURA_SHIELD) e->shield = maxf(e->shield, power);
}
static void aura_drop(Entity *e, U32 kind) { U32 i; for (i = 0; i < AURA_SLOTS; i++) if (e->auras[i].kind == kind) e->auras[i].time = 0; }

/* ---- harm ---- */
static F32 foe_might(U32 level) { return (5.0f + 3.4f * (F32)level); }
static F32 foe_health(U32 level) { return 55.0f + 37.0f * (F32)level; }

static int hostile(World *w, const Entity *a, const Entity *b)
{
    int fa, fb;
    if (a == b || !a->alive || !b->alive) return 0;
    fa = a->kind == KIND_MOB; fb = b->kind == KIND_MOB;
    if (b->kind == KIND_BEACON) return fa;
    if (a->kind == KIND_PLAYER && b->kind == KIND_PLAYER)
    {
        Player *p = player_of(w, a);
        if (a->side && b->side) return a->side != b->side && a->space == b->space && w->places[a->space].watch.begin <= 0 && !w->places[a->space].watch.winner;
        return p && p->duel && p->duel == b->id;
    }
    return fa != fb && (fa || a->kind == KIND_PLAYER) && (fb || b->kind == KIND_PLAYER);
}

static void threat_add(Entity *e, U32 who, F32 amount)
{
    U32 i, low = 0;
    for (i = 0; i < THREAT_SLOTS; i++) if (e->threat[i].who == who) { e->threat[i].amount += amount; return; }
    for (i = 0; i < THREAT_SLOTS; i++) { if (!e->threat[i].who) { low = i; break; } if (e->threat[i].amount < e->threat[low].amount) low = i; }
    if (e->threat[low].who && e->threat[low].amount > amount) return;
    e->threat[low].who = who; e->threat[low].amount = amount;
}

static void mob_die(World *w, Entity *e, Entity *killer);
static void hero_die(World *w, Entity *e);
static void hero_kindle_hit(World *w, Player *p, Entity *self, Entity *foe, F32 amount, int crit);
static void beacon_fall(World *w, U32 zone);
static const TalentInfo *talent_taken(const Player *p, U32 kind, U32 ability);
static F32 spark_strike(const Player *p, const Entity *foe);
static F32 spark_struck(const Player *p);
static void spark_felled(World *w, Player *p, Entity *self, Entity *foe);
static void spark_clear(World *w, Player *p);
static void spark_take(World *w, Player *p, Entity *e, U32 choice);
static void watch_fell(World *w, Entity *e, Entity *killer);

enum { HF_TICK = 1, HF_NO_PROC = 2, HF_WARNED = 4, HF_CRIT = 8, HF_NO_CRIT = 16 };
/* The one place where health goes down. Returns what was taken. */
static F32 harm(World *w, Entity *source, Entity *e, F32 amount, U32 ability, U32 flags, F32 threat)
{
    Player *ps = source ? player_of(w, source) : NULL, *pe = player_of(w, e);
    int crit = 0;
    F32 taken;
    if (!e->alive || amount <= 0) return 0;
    if (e->kind == KIND_MOB && e->mind == MIND_RETURN) return 0;
    if (source)
    {
        if ((flags & HF_CRIT) || (!(flags & (HF_TICK | HF_NO_CRIT)) && rng01(&w->rng) < source->crit)) { crit = 1; amount *= 1.75f; }
        if (aura_on(source, AURA_WEAK)) amount *= 0.8f;
        if (aura_on(source, AURA_RAGE)) amount *= 1.5f;
        if (aura_on(source, AURA_WELL_FED)) amount *= 1.08f;
        if (ps && (ps->kindle_bits >> KINDLE_NIGHT & 1u) && (w->day > 0.75f || w->day < 0.25f)) amount *= 1.15f;
        { const TalentInfo *dire = talent_taken(ps, TALENT_DIRE, 255); if (dire && source->health < source->health_max * 0.5f) amount *= 1 + dire->value; }
        if (ps && e->space) amount *= spark_strike(ps, e);
        amount *= rng_range(&w->rng, 0.93f, 1.07f);
    }
    if (aura_on(e, AURA_VEIL) && !(flags & HF_TICK) && rng01(&w->rng) < 0.8f)
    {
        event_near(w, e, EV_MISS, 0, 0, source ? source->id : 0, e->id, 0);
        return 0;
    }
    if (e->state & ES_ROLL && !(flags & HF_TICK))       /* a roll slips through anything */
    {
        event_near(w, e, EV_MISS, 1, 0, source ? source->id : 0, e->id, 0);
        return 0;
    }
    if (e->side) amount *= 0.9f;                        /* a watch should leave time to answer */
    if (aura_on(e, AURA_MARK)) amount *= 1.15f;
    if (aura_on(e, AURA_BRACE)) amount *= 0.5f;
    amount *= 1.0f - e->ward;
    if (pe && e->space) amount *= spark_struck(pe);
    if (e->shield > 0)
    {
        F32 held = minf(e->shield, amount);
        e->shield -= held; amount -= held;
        if (e->shield <= 0) aura_drop(e, AURA_SHIELD);
        if (amount <= 0.5f) { event_near(w, e, EV_HIT, ability, HIT_ABSORB, source ? source->id : 0, e->id, (S32)held); amount = 0; }
    }
    taken = minf(amount, e->health);
    e->health -= amount;
    e->combat = 6;
    if (source) source->combat = 6;
    if (amount > 0) event_near(w, e, EV_HIT, ability, (crit ? HIT_CRIT : 0u) | (flags & HF_TICK ? HIT_TICK : 0u) | (flags & HF_WARNED ? HIT_HEAVY : 0u), source ? source->id : 0, e->id, (S32)(amount + 0.5f));
    if (pe)
    {
        if (flags & HF_WARNED) pe->untouched = 0;
        if (e->type == CLASS_BULWARK) pe->resource = minf(100, pe->resource + 5);
        if (e->state & ES_RIDE) e->state &= (U8)~ES_RIDE;
        if ((pe->kindle_bits >> KINDLE_LASTSHIELD & 1u) && pe->stubborn_wait <= 0 && e->health > 0 && e->health < e->health_max * 0.3f)
        { pe->stubborn_wait = 30; aura_put(w, e, AURA_SHIELD, 10, e->health_max * 0.35f, e->id); }
        if ((pe->kindle_bits >> KINDLE_THORNS & 1u) && source && source != e && !(flags & (HF_TICK | HF_NO_PROC)) && source->kind == KIND_MOB)
            harm(w, e, source, e->might * 0.4f, 255, HF_NO_PROC | HF_TICK, 1);
        { const TalentInfo *briar = talent_taken(pe, TALENT_THORNS, 255); if (briar && source && source != e && source->alive && !(flags & (HF_TICK | HF_NO_PROC)) && source->kind == KIND_MOB) harm(w, e, source, e->might * briar->value, 255, HF_NO_PROC | HF_TICK, 1); }
    }
    if (source && source != e)
    {
        if (e->kind == KIND_MOB)
        {
            threat_add(e, source->id, amount * maxf(threat, 0.1f) * (ps && source->type == CLASS_BULWARK ? 2.2f : source->minion && w->companions[source->minion - 1u].class_id == CLASS_BULWARK ? 3.0f : 1.0f));
            if (!e->tapped) e->tapped = source->minion ? source->owner : source->id;
            if (e->mind == MIND_IDLE) { e->mind = MIND_CHASE; e->fight_time = 0; }
            if (e->space && w->places[e->space].omens[0] | w->places[e->space].omens[1] | w->places[e->space].omens[2])
            {
                Place *place = &w->places[e->space];
                U32 k;
                for (k = 0; k < 3u; k++) if (place->omens[k] == OMEN_THORNS + 1u && !(flags & (HF_NO_PROC | HF_TICK))) harm(w, e, source, amount * 0.1f, 255, HF_NO_PROC | HF_TICK | HF_NO_CRIT, 0);
            }
        }
        if (source->leech > 0 && !(flags & HF_NO_PROC)) source->health = minf(source->health_max, source->health + taken * source->leech);
        if (ps && !(flags & (HF_NO_PROC | HF_TICK))) hero_kindle_hit(w, ps, source, e, amount, crit);
    }
    if (e->health <= 0 && pe && pe->sparks[SPARK_BREATH])
    {   /* the second breath */
        pe->sparks[SPARK_BREATH]--; e->health = e->health_max * 0.4f; aura_put(w, e, AURA_SHIELD, 6, e->health_max * 0.25f, e->id);
        event_near(w, e, EV_BLAST, 230, 0, e->id, wire_point(e->x, e->z), 500);
    }
    if (e->health <= 0)
    {
        e->health = 0;
        if (e->kind == KIND_MOB) mob_die(w, e, source);
        else if (e->kind == KIND_BEACON) { U32 z; for (z = 0; z < ZONE_COUNT; z++) if (w->beacons[z] == e->id) beacon_fall(w, z); if (e->space) e->alive = 0;  }
        else if (e->kind == KIND_PLAYER)
        {
            Player *foe = source ? player_of(w, source) : NULL;
            if (pe && foe && pe->duel == source->id)
            {   /* duels end on one knee */
                e->health = 1; note(pe, NOTE_DUEL_WON, 0); note(foe, NOTE_DUEL_WON, 1);
                pe->duel = foe->duel = 0;
            }
            else { hero_die(w, e); if (e->side) watch_fell(w, e, source); }
        }
    }
    return taken;
}

static void mend(World *w, Entity *source, Entity *e, F32 amount, U32 ability, U32 flags)
{
    F32 room = e->health_max - e->health;
    int crit = 0;
    if (!e->alive || amount <= 0) return;
    if (e->side) amount *= 0.55f;                       /* and somebody has to fall */
    if (source && !(flags & HF_TICK) && rng01(&w->rng) < source->crit) { crit = 1; amount *= 1.6f; }
    if (source && aura_on(source, AURA_WELL_FED)) amount *= 1.08f;
    e->health = minf(e->health_max, e->health + amount);
    if (room > 0.5f || !(flags & HF_TICK)) event_near(w, e, EV_HEAL, ability, (crit ? HIT_CRIT : 0u) | (flags & HF_TICK ? HIT_TICK : 0u), source ? source->id : 0, e->id, (S32)(minf(amount, room) + 0.5f));
    if (source && room > 1)
    {   /* foes resent healing */
        Entity *near[24];
        U32 n = world_near(w, e->space, e->x, e->z, 25, KIND_BIT(KIND_MOB), near, 24), i;
        for (i = 0; i < n; i++) if (near[i]->mind == MIND_CHASE || near[i]->mind == MIND_ACT) threat_add(near[i], source->id, minf(amount, room) * 0.35f);
        source->combat = maxf(source->combat, e->combat);
    }
}

static F32 entity_speed_factor(const Entity *e)
{
    F32 f = 1;
    if (aura_on(e, AURA_STUN) || aura_on(e, AURA_ROOT)) return 0;
    if (aura_on(e, AURA_SLOW)) f *= 0.5f;
    if (aura_on(e, AURA_HASTE)) f *= 1.25f;
    if (aura_on(e, AURA_VEIL)) f *= 1.35f;
    if (aura_on(e, AURA_HUSHED)) f *= 0.8f;
    return f;
}

static void auras_tick(World *w, Entity *e)
{
    U32 i;
    for (i = 0; i < AURA_SLOTS; i++)
    {
        Aura *a = &e->auras[i];
        if (a->time <= 0) continue;
        a->time -= TICK_DT;
        if (a->time <= 0) { if (a->kind == AURA_SHIELD) e->shield = 0; continue; }
        if (a->kind != AURA_BLEED && a->kind != AURA_BURN && a->kind != AURA_MEND && a->kind != AURA_BRACE && a->kind != AURA_HUSHED) continue;
        a->beat -= TICK_DT;
        if (a->beat > 0) continue;
        a->beat += 1;
        if (a->kind == AURA_MEND || a->kind == AURA_BRACE) mend(w, entity_at(w, a->source), e, a->power, 255, HF_TICK);
        else if (a->kind == AURA_HUSHED) harm(w, NULL, e, e->health_max * 0.04f, 255, HF_TICK, 0);
        else harm(w, entity_at(w, a->source), e, a->power, 255, HF_TICK, 1);
        if (!e->alive) return;
    }
}

/* Something on the ground that burns the other side for a while. */
static void patch_make(World *w, Entity *owner, F32 x, F32 z, F32 radius, F32 time, F32 power, U32 look)
{
    Entity *e = entity_make(w, KIND_PATCH, look, owner->space, x, z);
    if (!e) return;
    e->radius = radius; e->time = e->total = time; e->power = power; e->source = owner->id; e->beat = 0.2f;
}

#include "sim_ability.h"
#include "sim_foes.h"
#include "sim_hero.h"
#include "sim_lampling.h"
#include "sim_letter.h"
#include "sim_fish.h"
#include "sim_spark.h"
#include "sim_descent.h"
#include "sim_hold.h"
#include "sim_tide.h"
#include "sim_company.h"
#include "sim_lodge.h"
#include "sim_market.h"
#include "sim_friend.h"
#include "sim_watch.h"
#include "sim_seek.h"
#include "sim_world.h"
