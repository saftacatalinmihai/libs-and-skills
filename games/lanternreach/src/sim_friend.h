/* sim_friend.h - friends, and a word in one ear only. Part of sim.c.
   A hero remembers up to FRIEND_MAX names; a name belongs to one hero on a server. Where a friend
   stands is looked up once, when either of the two arrives, and kept in p->friend_at: asking a
   thousand players for twelve names in every update would cost more than everything else in it. */

static int name_same(const char *a, const char *b)
{
    U32 i;
    for (i = 0; a[i] && b[i]; i++) if ((a[i] | 32) != (b[i] | 32)) return 0;
    return a[i] == b[i];
}
static U32 player_called(const World *w, const char *name)
{   /* index + 1, 0: nobody awake of that name */
    U32 i;
    for (i = 0; i < w->player_limit; i++) if (w->players[i].entity && name_same(w->players[i].hero.name, name)) return i + 1u;
    return 0;
}
static Player *friend_awake(World *w, const Player *p, U32 slot)
{
    U32 at = p->friend_at[slot];
    Player *q = at ? &w->players[at - 1u] : NULL;
    return q && q->entity && p->hero.friends[slot][0] && name_same(q->hero.name, p->hero.friends[slot]) ? q : NULL;
}
static void friends_arrive(World *w, U32 index)
{   /* on arrival: whom do I know, and who knows me? */
    Player *p = &w->players[index];
    U32 i, k;
    for (k = 0; k < FRIEND_MAX; k++) p->friend_at[k] = p->hero.friends[k][0] ? (U16)player_called(w, p->hero.friends[k]) : 0;
    for (i = 0; i < w->player_limit; i++) if (w->players[i].entity) for (k = 0; k < FRIEND_MAX && w->players[i].hero.friends[k][0]; k++) if (name_same(w->players[i].hero.friends[k], p->hero.name)) w->players[i].friend_at[k] = (U16)(index + 1u);
}
static void friend_order(World *w, Player *p, const WireAction *a)
{   /* a 0: remember b, somebody one can see; a 1: forget the name in slot b */
    Entity *o;
    Player *q;
    U32 i;
    if (a->a)
    {
        if (a->b >= FRIEND_MAX || !p->hero.friends[a->b][0]) return;
        for (i = a->b; i + 1u < FRIEND_MAX; i++) { memcpy(p->hero.friends[i], p->hero.friends[i + 1u], NAME_MAX_LR); p->friend_at[i] = p->friend_at[i + 1u]; }
        memset(p->hero.friends[FRIEND_MAX - 1u], 0, NAME_MAX_LR); p->friend_at[FRIEND_MAX - 1u] = 0; p->dirty = 1;
        return;
    }
    o = entity_at(w, a->b); q = o ? player_of(w, o) : NULL;
    if (!q || q == p) return;
    for (i = 0; i < FRIEND_MAX && p->hero.friends[i][0]; i++) if (name_same(p->hero.friends[i], q->hero.name)) { note(p, NOTE_FRIEND, 1); return; }
    if (i == FRIEND_MAX) { note(p, NOTE_FRIEND, 2); return; }
    memcpy(p->hero.friends[i], q->hero.name, NAME_MAX_LR); p->friend_at[i] = (U16)(q - w->players + 1); p->dirty = 1;
    note(p, NOTE_FRIEND, 0);
}
static void friends_frame(World *w, const Player *p, WireFrame *f)
{
    U32 i;
    for (i = 0; i < FRIEND_MAX && p->hero.friends[i][0]; i++)
    {
        WireMember *m = &f->friends[i];
        Player *q = friend_awake(w, p, i);
        Entity *e = q ? entity_at(w, q->entity) : NULL;
        memcpy(m->name, p->hero.friends[i], NAME_MAX_LR);
        if (!e) continue;
        m->id = e->id; m->level = q->hero.level; m->class_id = q->hero.class_id; m->rank = q->party != 0; m->zone = e->space ? 255 : (U8)island_zone(e->x, e->z);
    }
}

/* "Rowan are you coming": the name first. The speaker sees it too, as "To Rowan". */
static void whisper(World *w, Player *p, const char *text)
{
    char name[NAME_MAX_LR], to[NAME_MAX_LR + 3u];
    U32 i, at = 0, words = 0;
    /* a name may hold spaces: the longest one that somebody has is meant */
    for (i = 0; i < NAME_MAX_LR && text[i]; i++)
    {
        if (text[i] == ' ' && i && text[i + 1u]) { U32 found; name[i] = 0; found = player_called(w, name); if (found) { at = found; words = i + 1u; } }
        if (i + 1u < NAME_MAX_LR) name[i] = text[i];
    }
    if (!at || &w->players[at - 1u] == p) { note(p, NOTE_FRIEND, 3); return; }
    snprintf(to, sizeof to, "To %s", w->players[at - 1u].hero.name);
    said_push(&w->players[at - 1u], SAY_WHISPER, p->hero.name, text + words);
    said_push(p, SAY_WHISPER, to, text + words);
}
