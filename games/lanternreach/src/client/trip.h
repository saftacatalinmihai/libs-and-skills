/* trip.h - walking somewhere by oneself: to an errand, to a person with work, to a thing one clicked, or to a spot on the map.
   A key, a push of the stick, a fight or a dead end stops it. */
static void trip_stop(App *a) { a->trip = TRIP_NONE; }
static int trip_spot(App *a, F32 *x, F32 *z, F32 *near)
{   /* where it goes and how close is close enough; 0: there is nowhere to go any more */
    if (a->trip == TRIP_POINT) { *x = a->trip_x; *z = a->trip_z; *near = 2; return 1; }
    if (a->trip == TRIP_THING) { const Actor *q = actor_find(a, a->trip_what); if (!q || q->t.flags & TF_USED) return 0; *x = q->x; *z = q->z; *near = q->t.kind == KIND_PERSON ? 4.2f : 2.4f; return 1; }
    if (a->trip == TRIP_PERSON) { person_place(a->trip_what, x, z); *near = 3.2f; return 1; }
    if (a->trip == TRIP_QUEST)
    {
        int board = a->trip_what >= QUEST_COUNT; const WireQuest *h = board ? NULL : quest_held(&a->frame, a->trip_what); U32 goal = board ? a->frame.bounties[(a->trip_what - QUEST_COUNT) % BOUNTY_SLOTS].kind : QUESTS[a->trip_what].goal;
        int to_person = !board && ((h && h->state & QS_READY) || goal == GOAL_TALK); if ((!h && !board) || !quest_spot(a, a->trip_what, x, z)) return 0;
        *near = to_person ? 3.2f : goal == GOAL_DESCEND || goal == GOAL_HOLD ? 12.0f : 6.0f;
        if (!to_person && (goal == GOAL_KILL || goal == GOAL_COLLECT || goal == GOAL_GATHER) && a->quarry[a->trip_what]) *near = goal == GOAL_GATHER ? 2.4f : 16;
        return 1;
    }
    return 0;
}
static void trip_begin(App *a, U32 kind, U32 what, F32 x, F32 z)
{
    F32 near, d; if ((a->space && kind != TRIP_THING) || !a->frame.health || a->frame.watch.side) return;
    if (a->trip == kind && a->trip_what == what && kind != TRIP_POINT && kind != TRIP_THING) { trip_stop(a); note_show(a, C_PLAIN, "You stop"); return; }
    a->trip = kind; a->trip_what = what; a->trip_x = x; a->trip_z = z; a->trip_best = 1e9f; a->trip_wait = 0; a->auto_attack = a->approach = a->auto_run = 0; a->way_off = a->way_time = 0;
    if (!trip_spot(a, &x, &z, &near)) { trip_stop(a); return; }
    d = distance(a->px, a->pz, x, z); if (d <= near) { trip_stop(a); if (kind != TRIP_THING) note_show(a, C_GREEN, "You are there"); return; }
    if (a->frame.rides && d > 60 && !(a->frame.self_state & (ES_RIDE | ES_FIGHT | ES_SWIM))) play_order(a, ACT_RIDE, 0, 0);
    if (kind != TRIP_THING) note_show(a, C_GREEN, a->touch ? "On your way. Touch the stick to stop" : "On your way. Any step of your own stops it"); sound_play(&a->sound, S_CLICK, 0.5f, 0);
}
static void trip_next(App *a)
{   /* the first errand on the list, or whoever is nearest with work */
    const WireFrame *f = &a->frame; U32 i, who = PERSON_COUNT; F32 best = 1e9f;
    if (a->trip) { trip_stop(a); note_show(a, C_PLAIN, "You stop"); return; }
    for (i = 0; i < QUEST_SLOTS; i++) if (f->quests[i].id) { trip_begin(a, TRIP_QUEST, (f->quests[i].id - 1u) % QUEST_COUNT, 0, 0); return; }
    for (i = 0; i < PERSON_COUNT; i++) if (person_mark(f, i) == 1u) { F32 x, z, d; person_place(i, &x, &z); d = distance(x, z, a->px, a->pz); if (d < best) { best = d; who = i; } }
    if (who < PERSON_COUNT) { trip_begin(a, TRIP_PERSON, who, 0, 0); return; }
    if (a->letter_slot && letter_far(a) > LETTER_CIRCLE) { trip_begin(a, TRIP_POINT, 0, a->circle_x, a->circle_z); return; }
    for (i = 0; i < BOUNTY_SLOTS; i++) if (f->bounties[i].need) { trip_begin(a, TRIP_QUEST, QUEST_COUNT + i, 0, 0); return; }
    note_show(a, C_PLAIN, "Nowhere to be. Point at the map");
}
/* One tick of it. Returns 1 while walking, with the way in walk_yaw. */
static int trip_step(App *a, const Space *s)
{
    F32 x, z, near, d;
    if (!a->trip) return 0;
    if (a->moving || a->auto_attack || (a->space && a->trip != TRIP_THING) || !a->frame.health || a->frame.self_state & (ES_DEAD | ES_FIGHT) || a->frame.cast_left || !trip_spot(a, &x, &z, &near)) { trip_stop(a); return 0; }
    d = distance(a->px, a->pz, x, z);
    if (d <= near) { if (a->trip == TRIP_THING) { U32 id = a->trip_what; const Actor *q = actor_find(a, id); trip_stop(a); if (!(q && q->t.kind == KIND_CHEST && q->t.type >= CHEST_LAMP)) play_touch_thing(a, id); return 0; }       /* what asks a price waits for a second word */ if (a->trip == TRIP_QUEST && a->quarry[a->trip_what] && foe_is(actor_find(a, a->quarry[a->trip_what]))) a->target = a->quarry[a->trip_what]; trip_stop(a); return 0; }
    if (d < a->trip_best - 1) { a->trip_best = d; a->trip_wait = 0; } else a->trip_wait += TICK_DT;
    if (a->trip_wait > 9) { trip_stop(a); note_show(a, C_RED, "No way through here by yourself"); return 0; }
    way_find(a, s, x, z, d);
    return 1;
}
