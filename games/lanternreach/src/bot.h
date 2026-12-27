/* bot.h - a player made of rules. It sees only WireFrames and answers with WireInputs,
   exactly like a person's client, so it can test balance, load the server and record demos. */
#ifndef LR_BOT_H
#define LR_BOT_H
#include "wire.h"
#include "place.h"

typedef struct {
    WireInput in;
    WireAction queue[16]; U32 queue_first, queue_count, action_next;
    U32 state, target, tick, stuck, wait, look_count;
    F32 last_x, last_z, side, goal_x, goal_z;
    int has_goal, hired, want_descend, no_quests;
    U32 joined;
    int shy; F32 shy_x, shy_z;          /* leaves the foes around this place to somebody new */
    U32 lamp, lamp_wait;                /* in a long watch: where to, and for how long that stands */
    /* in somebody's company: walk in their steps, which also finds the way through a descent */
    U32 heard, answer_wait; char asker[NAME_MAX_LR]; U32 friend_id, friend_wait, trade_version, trade_wait; F32 trail[24][2]; U32 trail_first, trail_count, trail_space;
} Bot;

static void bot_init(Bot *b, U32 seed)
{
    memset(b, 0, sizeof *b);
    b->state = seed; b->action_next = 1;
}
static void bot_order(Bot *b, U32 type, U32 a, U32 value)
{
    WireAction *q;
    if (b->queue_count == 16u) return;
    q = &b->queue[(b->queue_first + b->queue_count++) % 16u];
    q->sequence = b->action_next++; q->type = (U16)type; q->a = (U16)a; q->b = value;
}
/* Trade: lays out what it does not wear, wants a good price for it, and does not wait for ever. */
static void bot_trade(Bot *b, const WireFrame *f)
{
    const WireTrade *t = &f->trade;
    U32 i, k, gives = t->gold_mine, gets = t->gold_theirs, laid = 0;
    if (b->trade_version != t->version) { b->trade_version = t->version; b->trade_wait = 0; }
    b->trade_wait++;
    for (i = 0; i < TRADE_SLOTS; i++)
    {
        if (t->mine[i]) { Item it = f->bag[(t->mine[i] - 1u) % BAG_MAX]; laid++; gives += item_price(it) * maxu(1, it.count) * 3u; }
        if (t->theirs[i].kind) gets += item_price(t->theirs[i]) * maxu(1, t->theirs[i].count) * 2u;
    }
    if (b->trade_wait % 12u == 6u && laid < 3u) for (i = 0; i < BAG_MAX; i++) if (item_is_gear(f->bag[i]))
    {
        for (k = 0; k < TRADE_SLOTS && t->mine[k] != i + 1u; k++) { }
        if (k == TRADE_SLOTS) { bot_order(b, ACT_OFFER, i, 0); return; }
    }
    if (b->trade_wait % 30u == 29u && gets && gets >= gives && !t->agreed_mine) bot_order(b, ACT_AGREE, 0, t->version);
    if (b->trade_wait > 900u) bot_order(b, ACT_TRADE_END, 0, 0);
}
static const WireBody *bot_body(const WireFrame *f, U32 id, const WireTraits **t)
{
    U32 i;
    for (i = 0; i < BODY_MAX; i++) if (f->bodies[i].id == id && id) { if (t) *t = &f->traits[i]; return &f->bodies[i]; }
    return NULL;
}
static int bot_warned(const WireFrame *f, F32 x, F32 z, F32 *away)
{
    U32 i;
    for (i = 0; i < BODY_MAX; i++) if (f->bodies[i].id && f->traits[i].kind == KIND_WARNING)
    {
        F32 bx = place_unwire(f->bodies[i].x), bz = place_unwire(f->bodies[i].z), dx = x - bx, dz = z - bz, d = sqrtf(dx * dx + dz * dz);
        F32 r = (F32)f->traits[i].health / 100, w = (F32)f->traits[i].health_max / 100, face = (F32)f->bodies[i].face * TAU_F / 256, along, side;
        switch (f->traits[i].type)
        {
        case SHAPE_DISC: if (d < r + 0.4f) { *away = atan2f(dx, dz); return 1; } break;
        case SHAPE_DONUT: if (d < r && d > w - 0.5f) { *away = atan2f(-dx, -dz); return 1; } break;
        case SHAPE_WEDGE: if (d < r && fabsf(angle_wrap(atan2f(dx, dz) - face)) < w + 0.1f) { *away = angle_wrap(atan2f(dx, dz) - face) > 0 ? face + 1.6f : face - 1.6f; return 1; } break;
        default:
            along = dx * turn_sin(face) + dz * turn_cos(face); side = dx * turn_cos(face) - dz * turn_sin(face);
            if (along > -1 && along < r && fabsf(side) < w + 0.4f) { *away = side > 0 ? face + 1.57f : face - 1.57f; return 1; }
        }
    }
    return 0;
}

static U32 bot_zone(const WireFrame *f, F32 x, F32 z)
{   /* the zone whose middle is nearest; good enough to choose a beacon */
    U32 i, best = 0; F32 d, near = 1e12f; (void)f;
    for (i = 0; i < ZONE_COUNT; i++) { d = dist2(x, z, ZONES[i].x, ZONES[i].z); if (d < near) { near = d; best = i; } }
    return best;
}
/* A long watch: which lamp needs somebody, and which way it is. */
static void bot_watch(Bot *b, const WireFrame *f, F32 x, F32 z, F32 *go_x, F32 *go_z, int *moving)
{
    static Dig field;
    const Room *r;
    U32 i;
    if (!field.room_count) dig_build(&field, 0, 0, 0);
    if (!b->lamp_wait)
    {
        F32 top = -1e9f;
        for (i = 0; i < WATCH_LAMPS; i++)
        {
            F32 worth = (f->watch.owner[i] != f->watch.side ? 1.0f : f->watch.fought[i] ? 0.8f : 0) - distance(x, z, room_x(&field.rooms[WATCH_ROOM + i]), room_z(&field.rooms[WATCH_ROOM + i])) / 80 + (F32)(hash3(b->state, b->tick, i) & 255u) / 400;
            if (worth > top) { top = worth; b->lamp = i; }
        }
        b->lamp_wait = 90;
    }
    b->lamp_wait--;
    r = &field.rooms[WATCH_ROOM + b->lamp];
    *go_x = room_x(r) + turn_sin((F32)b->state) * 3; *go_z = room_z(r) + turn_cos((F32)b->state) * 3;
    *moving = !f->watch.begin && dist2(x, z, *go_x, *go_z) > 2;
    { Space s = { NULL, &field }; if (!space_sees(&s, x, z, *go_x, *go_z)) dig_step_toward(&field, x, z, *go_x, *go_z, go_x, go_z); }
}
/* A traveller who is whispered to says where they are, a second later. Asked every tick, or a lively
   chat would push the question out of the ring unheard. Returns the words, name first, or NULL. */
static const char *bot_answer(Bot *b, const WireFrame *f)
{
    static char t[SAY_MAX_LR]; const char *words; U32 i, from = b->heard ? b->heard - 1u : f->said_count;      /* heard: the count + 1 */
    if (f->said_count - from > SAID_RING) from = f->said_count - minu(f->said_count, SAID_RING);
    b->heard = f->said_count + 1u;
    for (i = from; i != f->said_count; i++) if (f->said[i % SAID_RING].kind == SAY_WHISPER && strncmp(f->said[i % SAID_RING].who, "To ", 3)) { text_copy(b->asker, sizeof b->asker, f->said[i % SAID_RING].who); b->answer_wait = 30; }
    if (!b->answer_wait || --b->answer_wait) return NULL;
    words = !f->health ? "Lying down. It passes." : f->space ? "Below ground. Later?" : f->self_state & ES_FIGHT ? "Teeth everywhere. A moment!" : f->mates[0].id ? "I walk with others just now." : (f->tick / 30u) % 2u ? "On the road. Invite me, I'll come." : "Idle enough. Call me along.";
    snprintf(t, sizeof t, "%s %s", b->asker, words); return t;
}
static F32 bot_follow(Bot *b, const WireFrame *f, F32 x, F32 z, F32 *go_x, F32 *go_z, U32 *foe, int *lost)
{   /* returns how far away the friend is, or -1 without one */
    U32 i, last; const WireMate *m = NULL; F32 fx, fz, d; const WireTraits *t = NULL; const WireBody *o;
    if (!b->friend_id || f->is_leader) return -1;
    for (i = 0; i < PARTY_MAX - 1u; i++) if (f->mates[i].id == b->friend_id) m = &f->mates[i];
    if (!m) return -1;
    if (!m->space_same) { *lost = 1; return -1; }
    fx = place_unwire(m->x); fz = place_unwire(m->z); d = distance(x, z, fx, fz);
    if (b->trail_space != f->space || d < 4) { b->trail_space = f->space; b->trail_count = 0; }
    last = (b->trail_first + b->trail_count + 23u) % 24u;
    if (!b->trail_count || dist2(b->trail[last][0], b->trail[last][1], fx, fz) > 2.5f)
    {
        if (b->trail_count == 24u) { b->trail_first = (b->trail_first + 1u) % 24u; b->trail_count--; }
        last = (b->trail_first + b->trail_count++) % 24u; b->trail[last][0] = fx; b->trail[last][1] = fz;
    }
    while (b->trail_count > 1u && dist2(b->trail[b->trail_first][0], b->trail[b->trail_first][1], x, z) < 2.6f) { b->trail_first = (b->trail_first + 1u) % 24u; b->trail_count--; }
    *go_x = b->trail[b->trail_first][0]; *go_z = b->trail[b->trail_first][1];
    o = bot_body(f, b->friend_id, &t);
    if (o && o->state & ES_FIGHT && t->target) { const WireTraits *q = NULL; const WireBody *e = bot_body(f, t->target, &q); if (e && q->kind == KIND_MOB && !(e->state & ES_DEAD)) *foe = t->target; }
    return d;
}

/* Fills b->in for one tick. */
static void bot_think(Bot *b, const WireFrame *f)
{
    MoveInput m;
    F32 x = f->motion.x, z = f->motion.z, go_x = x, go_z = z, best = 1e9f, away, stop = 0.8f;
    U32 i, foe = 0, want_mob = 255, base = f->class_id * ABILITY_SLOTS, k, helped = 0; F32 friend_far; int lost = 0, guard;
    const WireBody *tb; const WireTraits *tt = NULL;
    int moving = 0;
    b->tick++;
    m.move_yaw = 0; m.face = b->in.moves[INPUT_MOVES - 1u].face; m.buttons = 0;
    if (f->self && !b->joined) b->joined = 1;
    while (b->queue_count && b->queue[b->queue_first % 16u].sequence <= f->action_ack) { b->queue_first++; b->queue_count--; }
    if (!f->self) goto send;
    if (f->self_state & ES_DEAD) { if (b->tick % 40u == 0) bot_order(b, ACT_RELEASE, 0, 0); goto send; }

    if (f->spark_waiting && f->spark_offer[0] && b->tick % 45u == 0) bot_order(b, ACT_SPARK, hash2(b->state, b->tick) % SPARK_CHOICES, 0);
    /* once in a while: better gear, talents */
    if (b->tick % 150u == 0)
    {
        for (i = 0; i < BAG_MAX; i++) if (item_is_gear(f->bag[i]) && item_score(f->bag[i]) > item_score(f->worn[f->bag[i].kind - ITEM_GEAR])) { bot_order(b, ACT_WEAR, i, 0); break; }
        for (i = 0; i < TALENT_ROWS; i++) if (!f->talents[i] && f->level >= TALENT_LEVEL[i]) { bot_order(b, ACT_TALENT, i, hash2(b->state, i) % TALENT_CHOICES); break; }
    }
    if (f->health * 10u < f->health_max * 4u && !f->tonic_wait && b->tick % 15u == 0) for (i = 0; i < BAG_MAX; i++) if (f->bag[i].kind == ITEM_TONIC) { bot_order(b, ACT_USE, i, 0); break; }

    if (f->invite_from) { if (++b->friend_wait > 24u) { b->friend_wait = 0; if (!f->invite_kind) b->friend_id = f->invite_from; bot_order(b, ACT_ACCEPT, 0, 0); } } else b->friend_wait = 0;
    if (f->trade.who[0]) { bot_trade(b, f); if (!(f->self_state & ES_FIGHT)) goto send; }
    if (!f->is_leader && !f->invite_from)
    {   /* put together with strangers: any of them will do */
        for (i = 0; i < PARTY_MAX - 1u && f->mates[i].id != b->friend_id; i++) { }
        if (i == PARTY_MAX - 1u) for (i = 0; i < PARTY_MAX - 1u; i++) if (f->mates[i].id && !(f->mates[i].flags & TF_COMPANION)) { b->friend_id = f->mates[i].id; break; }
    }
    friend_far = bot_follow(b, f, x, z, &go_x, &go_z, &helped, &lost);
    if (lost && f->space && b->tick % 40u == 0) bot_order(b, ACT_EXIT, 0, 0);
    /* what to do: a friend's plans, then the beacon when the fog is in, then errands */
    if (friend_far >= 0) { moving = friend_far > 4.5f; stop = 1; if (f->tide == TIDE_HIGH && !f->space) want_mob = 252; }
    else if (!f->space && f->tide == TIDE_HIGH && f->beacon_life[bot_zone(f, x, z)] && f->level + 2u >= ZONES[bot_zone(f, x, z)].level_lo)
    {
        static const U8 AT[ZONE_COUNT] = { AT_BEACON_MOOR, AT_BEACON_THISTLE, AT_BEACON_SALT, AT_BEACON_BELFRY, AT_BEACON_CINDER };
        const PlaceInfo *place = &PLACES[AT[bot_zone(f, x, z)]]; F32 a = (F32)(b->state * 7u % 13u) * 0.48f;
        go_x = place->x + turn_sin(a) * 9; go_z = place->z + turn_cos(a) * 9; stop = 3; want_mob = 252; moving = dist2(x, z, go_x, go_z) > stop * stop;
    }
    else if (!f->space)
    {
        int found = 0; U32 q;
        for (i = 0; i < QUEST_SLOTS && !found; i++) if (f->quests[i].id && (f->quests[i].state & QS_READY))
        {
            const PersonInfo *who = &PEOPLE[QUESTS[f->quests[i].id - 1u].taker];
            go_x = PLACES[who->place].x + who->dx; go_z = PLACES[who->place].z + who->dz; found = 1; stop = 3;
            if (dist2(x, z, go_x, go_z) < 36 && b->tick % 20u == 0) bot_order(b, ACT_QUEST_DONE, f->quests[i].id - 1u, 0);
        }
        for (q = 0; q < QUEST_COUNT && !found; q++)
        {
            int active = 0;
            if (QUESTS[q].goal == GOAL_DESCEND || QUESTS[q].goal == GOAL_HOLD || QUESTS[q].goal == GOAL_BEACON || (QUESTS[q].goal == GOAL_GATHER && QUESTS[q].target == ITEM_FISH)) continue;
            for (i = 0; i < QUEST_SLOTS; i++) if (f->quests[i].id == q + 1u) active = 1;
            if (active || (f->quests_done[q / 32u] >> (q % 32u) & 1u) || f->level < QUESTS[q].level) continue;
            { S32 after = QUESTS[q].after; while (after >= 0 && (QUESTS[after].goal == GOAL_DESCEND || QUESTS[after].goal == GOAL_BEACON)) after = QUESTS[after].after;
              if (QUESTS[q].after >= 0 && !(f->quests_done[QUESTS[q].after / 32] >> (QUESTS[q].after % 32) & 1u)) continue; }
            { const PersonInfo *who = &PEOPLE[QUESTS[q].giver]; go_x = PLACES[who->place].x + who->dx; go_z = PLACES[who->place].z + who->dz; }
            found = 1; stop = 3;
            if (dist2(x, z, go_x, go_z) < 36 && b->tick % 20u == 0) bot_order(b, ACT_QUEST_TAKE, q, 0);
        }
        for (i = 0; i < QUEST_SLOTS && !found; i++) if (f->quests[i].id)
        {
            const QuestInfo *info = &QUESTS[f->quests[i].id - 1u];
            if (info->goal == GOAL_DESCEND || info->goal == GOAL_HOLD || info->goal == GOAL_BEACON || (info->goal == GOAL_GATHER && info->target == ITEM_FISH)) continue;
            found = 1;
            if (info->goal == GOAL_TALK)
            {
                const PersonInfo *who = &PEOPLE[info->target]; go_x = PLACES[who->place].x + who->dx; go_z = PLACES[who->place].z + who->dz; stop = 3;
                if (dist2(x, z, go_x, go_z) < 36 && b->tick % 20u == 0) for (k = 0; k < BODY_MAX; k++) if (f->bodies[k].id && f->traits[k].kind == KIND_PERSON && f->traits[k].type == info->target) bot_order(b, ACT_INTERACT, 0, f->bodies[k].id);
            }
            else if (info->goal == GOAL_VISIT) { go_x = PLACES[info->target].x; go_z = PLACES[info->target].z + 5; }
            else
            {
                U32 zone = info->goal == GOAL_GATHER ? (info->target == ITEM_ORE ? ZONE_SALT : ZONE_MOOR) : MOBS[info->target].zone;
                F32 a = (F32)(hash2(b->state, b->look_count) & 1023u) / 1024 * TAU_F, r = 30 + (F32)(hash2(b->state, b->look_count + 7u) & 127u);
                want_mob = info->goal == GOAL_GATHER ? 254u : info->target;
                go_x = ZONES[zone].x + turn_sin(a) * r; go_z = ZONES[zone].z + turn_cos(a) * r; stop = 4;
                if (info->target == MOB_SNUFFER || info->target == MOB_SNUFFER_MAGE) { go_x = PLACES[AT_SNUFFER_CAMP].x + turn_sin(a) * 18; go_z = PLACES[AT_SNUFFER_CAMP].z + turn_cos(a) * 18; }
                if (info->goal != GOAL_GATHER && info->target == MOB_CHOIRLESS) { go_x = PLACES[AT_CHAPEL].x + turn_sin(a) * 25; go_z = PLACES[AT_CHAPEL].z + turn_cos(a) * 25; }
                if (info->goal != GOAL_GATHER && info->target == MOB_MOTH) { go_x = PLACES[AT_MOTHWOOD].x + turn_sin(a) * 25; go_z = PLACES[AT_MOTHWOOD].z + turn_cos(a) * 25; }
            }
        }
        b->no_quests = !found;
        if (!found)
        {   /* hunt where the level fits */
            U32 zone = 0; F32 a = (F32)(hash2(b->state, b->look_count) & 1023u) / 1024 * TAU_F, r = 40 + (F32)(hash2(b->state, b->look_count + 9u) & 127u);
            for (i = 0; i < ZONE_COUNT; i++) if (f->level >= ZONES[i].level_lo) zone = i;
            go_x = ZONES[zone].x + turn_sin(a) * r; go_z = ZONES[zone].z + turn_cos(a) * r; stop = 4; want_mob = 253;
        }
        moving = dist2(x, z, go_x, go_z) > stop * stop;
        if (want_mob != 255u && (!moving || b->tick % 1200u == 0)) b->look_count++;     /* looked here: try elsewhere */
    }

    if (f->space && b->has_goal) { go_x = b->goal_x; go_z = b->goal_z; moving = dist2(x, z, go_x, go_z) > 1; }     /* the test knows the way */

    if (f->watch.side) { bot_watch(b, f, x, z, &go_x, &go_z, &moving); friend_far = -1; }
    /* the last lamp stands in the middle of its hall: be there, whatever the others do */
    guard = f->space && f->depth == DIG_HOLD && !f->dig_done;
    if (guard && !b->has_goal) { go_x = 96 + turn_sin((F32)(b->state % 7u)) * 7; go_z = 96 + turn_cos((F32)(b->state % 7u)) * 7; moving = dist2(x, z, go_x, go_z) > 6; stop = 1; }
    /* fight what fights us, or what the errand wants */
    for (i = 0; i < BODY_MAX; i++)
    {
        const WireTraits *t = &f->traits[i]; const WireBody *o = &f->bodies[i];
        F32 d;
        if (!o->id || (o->state & ES_DEAD)) continue;
        d = distance(x, z, place_unwire(o->x), place_unwire(o->z));
        if (t->kind == KIND_LOOT && d < 14 && !foe && !(f->self_state & ES_FIGHT)) { go_x = place_unwire(o->x); go_z = place_unwire(o->z); moving = 1; stop = 0.5f; }
        if (t->kind == KIND_NODE && want_mob == 254u && d < 40 && !(f->self_state & ES_FIGHT))
        { go_x = place_unwire(o->x); go_z = place_unwire(o->z); moving = d > 3; if (d < 5 && b->tick % 20u == 0) bot_order(b, ACT_INTERACT, 0, o->id); }
        if (t->kind == KIND_PLAYER && t->flags & TF_HOSTILE) { if (d - 100 < best && d < 22) { best = d - 100; foe = o->id; } continue; }     /* a duel, or a watch */
        if (t->kind != KIND_MOB) continue;
        if (guard)
        {   /* who gnaws at the lamp first, then who is nearest to it; not everybody after the same one */
            F32 far = distance(96, 96, place_unwire(o->x), place_unwire(o->z));
            if (far > 27) continue;
            d = d * 0.5f + far + (F32)(hash2(o->id, b->state) & 7u) - (t->target == f->self ? 12.0f : 0) - (o->id == b->in.target ? 6.0f : 0);
        }
        else if (o->id == helped) d -= 40;
        else if (t->target == f->self && (o->state & ES_FIGHT)) d -= 60;
        else if (friend_far >= 0 && !(want_mob == 252u && d < 14)) continue;
        else if (f->space) { if (d > 12) continue; }
        else if (!(want_mob == t->type || (want_mob == 253u && t->level <= f->level + 1u) || (want_mob == 252u && MOBS[t->type % MOB_COUNT].flags & MF_HUSH)) || (t->flags & (TF_ELITE | TF_GLEAM)) || (o->state & ES_FIGHT) || (b->shy && dist2(place_unwire(o->x), place_unwire(o->z), b->shy_x, b->shy_z) < 45 * 45) || t->level > f->level + 3u || d > 38) continue;
        if (d < best) { best = d; foe = o->id; }
    }
    if (foe && (f->self_state & ES_RIDE) && friend_far < 0) foe = 0;
    b->in.target = foe;
    tb = bot_body(f, foe, &tt);
    if (tb)
    {
        F32 tx = place_unwire(tb->x), tz = place_unwire(tb->z), d = distance(x, z, tx, tz), reach = f->class_id < 2u ? 2.6f + (F32)tt->size * 0.05f : 18;
        if (!(f->space && b->has_goal)) { go_x = tx; go_z = tz; moving = d > reach; }
        m.face = (U8)(angle_pack(atan2f(tx - x, tz - z)) >> 8);
        if (!b->queue_count && !f->cast_left && !f->wait_all)
            for (i = ABILITY_SLOTS; i-- > 0;)
            {
                U32 slot = i;
                const AbilityInfo *a = &ABILITIES[base + slot];
                if (f->level < a->level || f->cooldown[slot] || f->resource < a->cost * 10) continue;
                if ((a->flags & AF_SPEND) && f->charges < 4u) continue;
                if ((a->flags & AF_BUILD) && f->charges == 5u && f->class_id == 1u) continue;     /* save up for the thrust */
                if ((a->flags & AF_TAUNT) || (a->flags & AF_FORWARD) || (a->shape == SHAPE_PARTY && friend_far < 0)) continue;
                if (a->shape == SHAPE_FRIEND) { if (f->health * 10u > f->health_max * 6u) continue; }
                else if (a->shape == SHAPE_SELF) { if (a->aura != AURA_FRENZY && f->health * 10u > f->health_max * 7u) continue; }
                else if (a->shape == SHAPE_AROUND) { if (d > a->radius) continue; }
                else if (d > a->range + (F32)tt->size * 0.07f) continue;
                bot_order(b, ACT_CAST, slot, wire_point(tx, tz));
                break;
            }
    }
    else if (!f->space && f->rides && !(f->self_state & (ES_RIDE | ES_FIGHT)) && (friend_far >= 0 ? friend_far > 30 : dist2(x, z, go_x, go_z) > 80 * 80) && b->tick % 60u == 0) bot_order(b, ACT_RIDE, 0, 0);
    else if ((f->self_state & ES_RIDE) && (friend_far >= 0 ? friend_far < 12 : dist2(x, z, go_x, go_z) < 45 * 45) && b->tick % 30u == 0) bot_order(b, ACT_RIDE, 0, 0);

    if (moving)
    {
        F32 a = atan2f(go_x - x, go_z - z);
        if (b->tick % 20u == 0) { if (dist2(x, z, b->last_x, b->last_z) < 1.2f && !(f->cast_left)) { b->side = b->side > 0 ? -1.4f : 1.4f; b->stuck = 35; } b->last_x = x; b->last_z = z; }
        if (b->stuck) { b->stuck--; a += b->side; }
        m.move_yaw = angle_pack(a); m.buttons |= MOVE_GO;
        if (!foe) m.face = (U8)(angle_pack(a) >> 8);
    }
    if (bot_warned(f, x, z, &away) && (hash2(b->state, b->tick / 45u) & 7u) != 0) { m.move_yaw = angle_pack(away); m.buttons |= MOVE_GO; if (f->motion.roll_wait <= 0) m.buttons |= MOVE_ROLL; }
send:
    for (i = 0; i + 1u < INPUT_MOVES; i++) b->in.moves[i] = b->in.moves[i + 1u];
    b->in.moves[INPUT_MOVES - 1u] = m;
    b->in.move_sequence++;
    for (i = 0; i < 2u; i++)
    {
        if (i < b->queue_count) b->in.actions[i] = b->queue[(b->queue_first + i) % 16u];
        else memset(&b->in.actions[i], 0, sizeof b->in.actions[i]);
    }
}
#endif
