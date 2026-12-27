/* sim_lampling.h - small creatures that carry a light and choose whom they follow. Part of sim.c.
   They do nothing but be there. Each kind comes from one thing worth doing again; every try
   without luck counts, and after twice the expected number the next one is certain. */

static void lampling_join(World *w, Player *p, U32 kind)
{
    (void)w;
    if (p->hero.lamplings >> kind & 1u) return;
    p->hero.lamplings |= 1u << kind; p->hero.lampling_tries[kind] = 0;
    if (!p->hero.lampling) p->hero.lampling = kind + 1u;
    p->dirty = 1;
    note(p, NOTE_LAMPLING, (S32)kind + 1);
}
static void lampling_try(World *w, Player *p, U32 kind)
{
    U32 odds = LAMPLINGS[kind].odds;
    if (p->hero.lamplings >> kind & 1u) return;
    if (p->hero.lampling_tries[kind] + 1u >= odds * 2u || rng_below(&w->rng, odds) == 0) { lampling_join(w, p, kind); return; }
    p->hero.lampling_tries[kind]++; p->dirty = 1;
}
static void lampling_kill(World *w, Player *p, U32 mob)
{
    U32 i;
    for (i = 0; i < LAMPLING_COUNT; i++) if (LAMPLINGS[i].from == LAMP_KILL && LAMPLINGS[i].what == mob) lampling_try(w, p, i);
}
static void lampling_order(Player *p, U32 kind)
{
    if (kind > LAMPLING_COUNT || (kind && !(p->hero.lamplings >> (kind - 1u) & 1u))) return;
    p->hero.lampling = kind; p->dirty = 1;
}
