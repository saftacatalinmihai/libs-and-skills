/* sim_seek.h - going down with strangers. Part of sim.c.
   Whoever wants company for a descent says so from anywhere and goes on with what they do.
   People after the same descent at about the same depth are put together; whoever has waited
   longest leads. When that one's patience ends, hired hands take the empty places. */
#define SEEK_SPREAD 3u              /* depths this far apart still suit each other */

static int seek_ready(World *w, const Player *p) { const Entity *e = entity_at(w, p->entity); return p->seek && e && !e->space && e->alive && p->watch_wait <= 0; }
static void seek_stop(Player *p) { p->seek = p->seek_depth = 0; p->seek_time = 0; }

static void seek_order(World *w, Player *p, Entity *e, U32 want, U32 depth)
{
    Party *t = party_of(w, p);
    if (!want || want > SEEK_HOLD) { if (p->seek) note(p, NOTE_SEEK, 0); seek_stop(p); return; }
    if (e->space) return;
    if (t && t->leader != e->id) { note(p, NOTE_LEADER_ONLY, 0); return; }
    if (want == SEEK_HOLD)
    {   /* the last lamp: no depth to agree on, but levels should be near each other */
        if (p->hero.level < HOLD_LEVEL) { note(p, NOTE_LEVEL, HOLD_LEVEL); return; }
        p->seek = want; p->seek_depth = 1u + p->hero.level / 2u; p->seek_time = 0.01f; note(p, NOTE_SEEK, (S32)want); return;
    }
    if (p->hero.level + 1u < DESCENTS[want - 1u].level) { note(p, NOTE_LEVEL, DESCENTS[want - 1u].level); return; }
    p->seek = want; p->seek_depth = maxu(1, minu(depth, minu(p->hero.best_depth[want - 1u] + 1u, 60))); p->seek_time = 0.01f;
    note(p, NOTE_SEEK, (S32)want);
}

/* The one who leads, everybody who suits them, and hired hands for the rest. */
static void seek_begin(World *w, Player *p, Entity *e, Player *const *others, U32 count)
{
    Party *t = party_start(w, p, e);
    U32 i, k, have[CLASS_COUNT] = { 0 }, descent = p->seek - 1u, depth = p->seek_depth;
    static const U8 NEED[CLASS_COUNT] = { CLASS_BULWARK, CLASS_CHIMEWRIGHT, CLASS_EMBERWRIGHT, CLASS_ASHBLADE };
    if (!t) return;
    if (count) t->strangers = 1;
    for (i = 0; i < count && party_count(t) < PARTY_MAX; i++)
    {
        Entity *m = entity_at(w, others[i]->entity);
        for (k = 0; k < PARTY_MAX; k++) if (!t->members[k]) { t->members[k] = m->id; others[i]->party = p->party; break; }
        seek_stop(others[i]);
    }
    for (i = 0; i < PARTY_MAX; i++) { Entity *m = entity_at(w, t->members[i]); if (m) { have[m->type % CLASS_COUNT]++; if (player_of(w, m)) note(player_of(w, m), NOTE_JOINED, 0); } }
    for (i = 0; i < CLASS_COUNT * 2u && party_count(t) < PARTY_MAX; i++) if (!have[NEED[i % CLASS_COUNT]] || i >= CLASS_COUNT) { have[NEED[i % CLASS_COUNT]]++; companion_hire(w, p, e, NEED[i % CLASS_COUNT]); }
    seek_stop(p);
    if (descent == DESCENT_COUNT) descend_begin(w, p, e, rng_below(&w->rng, DESCENT_COUNT), DIG_HOLD, 0, 1);
    else descend_begin(w, p, e, descent, depth, 0, 1);
}

static void seek_tick(World *w)
{
    U32 i, k, count;
    Player *lead = NULL, *others[PARTY_MAX];
    for (i = 0; i < w->player_limit; i++) if (w->players[i].entity && w->players[i].seek) w->players[i].seek_time += TICK_DT;
    if (w->tick % 15u) return;
    /* one group each half second, for whoever has waited longest and can go */
    for (i = 0; i < w->player_limit; i++)
    {
        Player *p = &w->players[i];
        Entity *e;
        Party *t;
        U32 room;
        if (!p->entity || !seek_ready(w, p)) continue;
        e = entity_at(w, p->entity); t = party_of(w, p);
        if (t && t->leader != e->id) { seek_stop(p); continue; }
        room = PARTY_MAX - (t ? party_count(t) : 1u); count = 0;
        for (k = 0; k < w->player_limit && count < room; k++)
        {
            Player *q = &w->players[k];
            if (q == p || !q->entity || q->party || q->seek != p->seek || !seek_ready(w, q) || maxu(q->seek_depth, p->seek_depth) - minu(q->seek_depth, p->seek_depth) > SEEK_SPREAD) continue;
            others[count++] = q;
        }
        p->seek_near = count + PARTY_MAX - room;
        if ((count == room || p->seek_time > w->rules.seek_wait) && (!lead || p->seek_time > lead->seek_time)) lead = p;
    }
    if (!lead) return;
    {
        Entity *e = entity_at(w, lead->entity);
        Party *t = party_of(w, lead);
        U32 room = PARTY_MAX - (t ? party_count(t) : 1u);
        for (k = 0, count = 0; k < w->player_limit && count < room; k++)
        {
            Player *q = &w->players[k];
            if (q == lead || !q->entity || q->party || q->seek != lead->seek || !seek_ready(w, q) || maxu(q->seek_depth, lead->seek_depth) - minu(q->seek_depth, lead->seek_depth) > SEEK_SPREAD) continue;
            others[count++] = q;
        }
        seek_begin(w, lead, e, others, count);
    }
}
