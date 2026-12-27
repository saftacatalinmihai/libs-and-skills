/* hud.h - what lies on the glass while playing. Layout is in points; Ui.scale turns them into pixels. */

/* Where a quest's quarry lives: the thickest spot near whoever asks. Written by counting the spawns. */
static const U16 QUARRY[QUEST_COUNT][2] = { { 338, 1046 }, { 267, 1080 }, { 277, 1076 }, { 0, 0 }, { 555, 1185 }, { 559, 1187 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 557, 603 }, { 309, 597 }, { 0, 0 }, { 310, 755 }, { 520, 729 }, { 0, 0 }, { 874, 422 }, { 763, 339 }, { 752, 487 }, { 680, 258 }, { 0, 0 }, { 0, 0 }, { 1205, 579 }, { 1247, 860 }, { 1322, 606 }, { 0, 0 }, { 0, 0 }, { 1139, 1226 }, { 1209, 1063 }, { 1166, 1210 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 440, 1211 }, { 292, 1196 } };

static void person_place(U32 who, F32 *x, F32 *z) { *x = PLACES[PEOPLE[who].place].x + PEOPLE[who].dx; *z = PLACES[PEOPLE[who].place].z + PEOPLE[who].dz; }
static int quest_was_done(const WireFrame *f, U32 q) { return (int)(f->quests_done[q / 32u] >> (q % 32u) & 1u); }
static const WireQuest *quest_held(const WireFrame *f, U32 q) { U32 i; for (i = 0; i < QUEST_SLOTS; i++) if (f->quests[i].id == q + 1u) return &f->quests[i]; return NULL; }
static int quest_offered(const WireFrame *f, U32 q) { return !quest_was_done(f, q) && !quest_held(f, q) && f->level + 1u >= QUESTS[q].level && (QUESTS[q].after < 0 || quest_was_done(f, (U32)QUESTS[q].after)); }
/* 0 nothing, 1 has work, 2 has work above one's level, 3 waits for a report */
static U32 person_mark(const WireFrame *f, U32 who)
{
    U32 q, mark = 0; for (q = 0; q < QUEST_COUNT; q++) { const WireQuest *h = quest_held(f, q); if (h && h->state & QS_READY && QUESTS[q].taker == who) return 3; if (QUESTS[q].giver == who && quest_offered(f, q)) mark = QUESTS[q].level > f->level ? maxu(mark, 1) * (mark == 0 ? 2 : 1) : 1; } return mark;
}
/* Does some work in hand ask for this very creature or thing? */
static int quest_wants(const WireFrame *f, const Actor *q)
{
    U32 i, mob = q->t.kind == KIND_MOB, what = mob ? q->t.type : q->t.type == NODE_BLOOM ? ITEM_BLOOM : ITEM_ORE; if ((!mob && q->t.kind != KIND_NODE) || q->state & ES_DEAD) return 0;
    for (i = 0; i < QUEST_SLOTS; i++) if (f->quests[i].id && !(f->quests[i].state & QS_READY)) { const QuestInfo *k = &QUESTS[f->quests[i].id - 1u]; if ((mob ? k->goal == GOAL_KILL || k->goal == GOAL_COLLECT : k->goal == GOAL_GATHER) && k->target == what) return 1; }
    for (i = 0; i < BOUNTY_SLOTS; i++) { const Bounty *b = &f->bounties[i]; if (b->need && b->count < b->need && b->kind == (mob ? GOAL_KILL : GOAL_GATHER) && b->target == what) return 1; }
    return 0;
}
static const char *bounty_text(const Bounty *b);     /* panels.h */
/* Where a goal is. q: which memory of the last one shown; home: where such things are known to live. */
static int goal_spot(App *a, U32 q, U32 goal, U32 target, const U16 home[2], F32 *x, F32 *z)
{
    U32 b, kept = 0; F32 near = 1e9f;
    switch (goal)
    {
    case GOAL_TALK: person_place(target, x, z); return 1; case GOAL_VISIT: *x = PLACES[target].x; *z = PLACES[target].z; return 1;
    case GOAL_HOLD: b = target < 5u ? DESCENTS[DESCENT_CHOIR].place : DESCENTS[DESCENT_VAULT].place; *x = PLACES[b].x; *z = PLACES[b].z; return 1;
    case GOAL_DESCEND: b = target < DESCENT_COUNT ? DESCENTS[target].place : AT_FIRST_LANTERN; *x = PLACES[b].x; *z = PLACES[b].z; return 1;
    case GOAL_BEACON: for (b = 0; b < ZONE_COUNT; b++) { const PlaceInfo *p = &PLACES[BEACON_PLACE[b]]; F32 d = dist2(p->x, p->z, a->px, a->pz) + (F32)(ZONES[b].level_lo > a->frame.level ? 1e6 : 0); if (d < near) { near = d; *x = p->x; *z = p->z; } } return 1;
    default:    /* the nearest one in sight, or else where they are known to live. The last one shown holds on, or the arrow would swing about */
        *x = home[0]; *z = home[1]; if (*x > 0) near = dist2(*x, *z, a->px, a->pz);
        if (!a->space) for (b = 0; b < ACTOR_MAX; b++) { const Actor *k = &a->actors[b]; F32 d; if (!k->id || k->state & ES_DEAD || !(goal == GOAL_GATHER ? k->t.kind == KIND_NODE && (k->t.type == NODE_BLOOM ? ITEM_BLOOM : ITEM_ORE) == target : k->t.kind == KIND_MOB && k->t.type == target)) continue; d = dist2(k->x, k->z, a->px, a->pz); if (k->id == a->quarry[q]) d *= 0.45f; if (d < near) { near = d; kept = k->id; *x = k->x; *z = k->z; } }
        a->quarry[q] = kept;
        return *x > 0;
    }
}
/* q: an errand, or QUEST_COUNT and up for the names on the bounty board */
static int quest_spot(App *a, U32 q, F32 *x, F32 *z)
{
    static const U16 WELL[2] = { 0, 0 }; U32 k;
    if (q >= QUEST_COUNT)
    {
        const Bounty *b = &a->frame.bounties[(q - QUEST_COUNT) % BOUNTY_SLOTS]; const U16 *home = WELL; U16 land[2]; if (!b->need) return 0;
        for (k = 0; k < QUEST_COUNT && home == WELL; k++) if (QUESTS[k].target == b->target && QUARRY[k][0] && (b->kind == GOAL_GATHER ? QUESTS[k].goal == GOAL_GATHER : QUESTS[k].goal == GOAL_KILL || QUESTS[k].goal == GOAL_COLLECT)) home = QUARRY[k];
        if (home == WELL && b->kind == GOAL_KILL) { const ZoneInfo *l = &ZONES[MOBS[b->target % MOB_COUNT].zone]; land[0] = (U16)l->x; land[1] = (U16)l->z; home = land; }
        if (b->kind == GOAL_DESCEND) { U32 best = 0; for (k = 0; k < DESCENT_COUNT; k++) if (a->frame.level + 1u >= DESCENTS[k].level) best = k; return goal_spot(a, q, GOAL_DESCEND, best, home, x, z); }
        return goal_spot(a, q, b->kind, b->target, home, x, z);
    }
    { const WireQuest *h = quest_held(&a->frame, q); if (h && h->state & QS_READY) { person_place(QUESTS[q].taker, x, z); return 1; } }
    return goal_spot(a, q, QUESTS[q].goal, QUESTS[q].target, QUARRY[q], x, z);
}
static const char *clock_text(U32 seconds) { return TextFormat("%u:%02u", seconds / 60u, seconds % 60u); }
static Color life_color(const Actor *q) { if (q->t.kind == KIND_MOB) return q->t.flags & TF_USED ? rgba(130, 126, 132, 1) : q->t.flags & TF_HOSTILE || q->state & ES_FIGHT ? rgba(206, 58, 50, 1) : rgba(222, 178, 64, 1); if (q->t.kind == KIND_BEACON) return EMBER; return q->t.flags & TF_HOSTILE ? rgba(206, 58, 50, 1) : rgba(84, 176, 92, 1); }
static U32 glow_left(const WireFrame *f) { U32 i, spent = 0; for (i = 0; i < STAT_COUNT; i++) spent += f->glow[i]; return f->afterglow > spent ? f->afterglow - spent : 0; }
static const char *actor_name(const Actor *q) { switch (q->t.kind) { case KIND_MOB: return MOBS[q->t.type % MOB_COUNT].name; case KIND_PERSON: return PEOPLE[q->t.type % PERSON_COUNT].name; case KIND_PLAYER: return q->t.name; case KIND_NODE: return q->t.type == NODE_BLOOM ? "Emberbloom" : "Glass Ore"; case KIND_CHEST: return q->t.type == CHEST_LAMP ? "Cold Lamp" : q->t.type == CHEST_WELL ? "Wishing Well" : q->t.type == CHEST_BELL ? "Quiet Bell" : "Chest"; case KIND_STAIR: return "The way up"; case KIND_BEACON: return "Beacon"; default: return ""; } }
static Color level_color(U32 mine, U32 theirs) { S32 d = (S32)theirs - (S32)mine; return d >= 4 ? rgba(255, 90, 80, 1) : d >= 2 ? rgba(255, 170, 90, 1) : d >= -2 ? rgba(250, 232, 150, 1) : d >= -5 ? rgba(150, 220, 140, 1) : rgba(170, 164, 160, 1); }

static void aura_row(App *a, F32 x, F32 y, F32 size, const U8 *kinds, U32 count, const WireAura *times)
{
    Ui *u = &a->ui; U32 i; for (i = 0; i < count; i++) { U32 k = times ? times[i].kind : kinds[i]; if (!k || k >= AURA_COUNT) continue; icon_draw(u, ICON_AURA + k, x, y, size, 1, 1); slot_frame(u, x, y, size, AURAS[k].good ? rgba(150, 220, 150, 0.9f) : rgba(230, 90, 80, 0.95f)); if (times && times[i].seconds < 255) text_mid(u, FONT_SMALL, x + size / 2, y + size - 2, PAPER, times[i].seconds >= 60 ? TextFormat("%um", times[i].seconds / 60) : TextFormat("%u", times[i].seconds)); if (inside(u, x, y, size, size)) tip_set(u, x + size / 2, y, AURAS[k].name, AURAS[k].color, AURAS[k].text); x += size + 4; }
}
static F32 name_rects[48][4]; static U32 name_count;
static int name_free(const Ui *u, U32 font, F32 x, F32 y, const char *text)
{
    F32 w = text_width(u, font, text) / 2 + 2, h = 14; U32 i; for (i = 0; i < name_count; i++) if (fabsf(name_rects[i][0] - x) < name_rects[i][2] + w && fabsf(name_rects[i][1] - y) < h) return 0; if (name_count < COUNT_OF(name_rects)) { name_rects[name_count][0] = x; name_rects[name_count][1] = y; name_rects[name_count++][2] = w; } return 1;
}
static void quest_glyph(const Ui *u, F32 x, F32 y, F32 k, U32 mark)
{
    Color c = mark == 3 ? rgba(255, 214, 90, 1) : mark == 1 ? rgba(255, 214, 90, 1) : rgba(170, 170, 180, 1), d = rgba(40, 24, 8, 0.9f);
    if (mark == 3) { disc(u, x, y, 9 * k, d); disc(u, x, y, 7.4f * k, c); line_at(u, x - 3.4f * k, y + 0.4f * k, x - 0.8f * k, y + 3.2f * k, 2.4f * k, d); line_at(u, x - 0.8f * k, y + 3.2f * k, x + 3.8f * k, y - 3 * k, 2.4f * k, d); }
    else { box_round(u, x - 4 * k, y - 11 * k, 8 * k, 15 * k, 3 * k, d); disc(u, x, y + 8.5f * k, 4.2f * k, d); box_round(u, x - 2.4f * k, y - 9.5f * k, 4.8f * k, 12 * k, 2 * k, c); disc(u, x, y + 8.5f * k, 2.7f * k, c); }
}

/* names, bars and marks over heads; then the numbers */
static void hud_heads(App *a)
{
    Ui *u = &a->ui; U32 i, k, lamp, order[ACTOR_MAX], n = 0; F32 far[ACTOR_MAX], touch = a->touch ? 1.1f : 1; name_count = 0; { const Actor *q = hold_on(a) ? hold_lamp(a) : NULL; lamp = q ? q->id : 0; }
    for (i = 0; i < ACTOR_MAX; i++) { Actor *q = &a->actors[i]; F32 d; if (!q->id || (q->id == a->frame.self && q->say_time <= 0) || q->t.kind == KIND_WARNING || q->t.kind == KIND_PATCH || q->t.kind == KIND_NODE || q->t.kind == KIND_LOOT || q->t.kind == KIND_CHEST) continue; d = distance(q->x, q->z, a->gfx.v.eye.x, a->gfx.v.eye.z); if (d > (q->t.kind == KIND_MOB ? 36 : q->t.kind == KIND_BEACON ? 90 : 48) && q->id != a->target) continue; for (k = n++; k > 0 && far[k - 1u] < d; k--) { far[k] = far[k - 1u]; order[k] = order[k - 1u]; } far[k] = d; order[k] = i; }
    for (i = n; i-- > 0;)
    {   /* the nearest first; a name that would lie on another is left out */
        Actor *q = &a->actors[order[i]]; F32 sx, sy, fade = clampf((40 - far[i]) / 8, 0.35f, 1), y; int chosen = q->id == a->target; if (!on_screen(a, q->x, q->top + 0.25f, q->z, &sx, &sy)) continue; if (chosen) fade = 1; y = sy;
        if (q->say_time > 0) { F32 w = minf(text_width(u, FONT_TEXT, q->say), 190), h = text_wrap(u, FONT_TEXT, 0, 0, 192, rgba(0, 0, 0, 0), q->say), s = clampf(q->say_time * 3, 0, 1); box_round(u, sx - w / 2 - 9, y - h - 34, w + 18, h + 8, 8, rgba(240, 232, 214, 0.94f * s)); text_wrap(u, FONT_TEXT, sx - w / 2, y - h - 31, 192, rgba(40, 30, 40, s), q->say); }
        if (q->id == a->frame.self) continue;
        switch (q->t.kind)
        {
        case KIND_MOB:
        {
            int busy = q->state & ES_FIGHT || q->life < 0.995f || chosen; F32 w = (q->t.flags & TF_ELITE ? 84.0f : 62.0f) * touch; if (q->state & ES_DEAD || (!busy && far[i] > 22)) break; if (chosen && y < 86 && fabsf(sx - u->w / 2) < 170) break;     /* the frame up there says it already */
            if (busy) { bar(u, sx - w / 2, y - 6, w, chosen ? 7 : 5, q->life, 0, life_color(q)); if (chosen) box_line(u, sx - w / 2 - 2.5f, y - 8.5f, w + 5, 12, 3, 1.2f, rgba(255, 226, 170, 0.95f)); if (lamp && q->t.target == lamp) { disc(u, sx - w / 2 - 9, y - 3.5f, 5.5f, INK); disc(u, sx - w / 2 - 9, y - 3.5f, 4, EMBER); }       /* goes for the light, not for one of us */ y -= 9; }
            if (q->state & ES_CAST && q->progress > 0.01f) { bar(u, sx - w / 2, sy + 5, w, 4, q->progress, 0, rgba(255, 190, 80, 1)); }
            if (chosen || q->t.flags & (TF_ELITE | TF_GLEAM) || far[i] < 16) { const char *t = TextFormat("%s%s", q->t.flags & TF_GLEAM ? "Gleaming " : "", actor_name(q)); Color c = q->t.flags & TF_USED ? FAINT : q->t.flags & TF_GLEAM ? rgba(255, 226, 120, 1) : q->t.flags & TF_HOSTILE ? rgba(255, 190, 176, 1) : rgba(250, 230, 176, 1); c.a = (U8)(255 * fade); if (name_free(u, FONT_BOLD, sx, y - 15, t) || chosen) { U32 font = chosen || q->t.flags & TF_ELITE ? FONT_BOLD : FONT_SMALL; text_mid(u, font, sx, y - 15, c, t); if (quest_wants(&a->frame, q)) { F32 bx = sx - text_width(u, font, t) / 2 - 7; disc(u, bx, y - 7, 3.6f, rgba(40, 24, 8, 0.9f * fade)); disc(u, bx, y - 7, 2.5f, rgba(255, 214, 90, fade)); } } }
            break;
        }
        case KIND_PLAYER: { Color c = q->t.flags & TF_HOSTILE ? BAD : q->t.flags & TF_COMPANION ? rgba(176, 226, 190, 1) : rgba(160, 210, 255, 1); const char *t = q->t.title && q->t.title <= DEED_COUNT ? DEEDS[q->t.title - 1u].title : q->t.flags & TF_USED ? "traveller" : ""; c.a = (U8)(255 * fade); if (q->state & ES_DEAD) c = FAINT; if (q->life < 0.995f || q->t.flags & TF_HOSTILE) { bar(u, sx - 28, y - 5, 56, 5, q->life, 0, life_color(q)); y -= 8; } if (!name_free(u, FONT_BOLD, sx, y - 16, q->t.name)) break; if (t[0]) { Color e = c; e.a = (U8)(e.a * 0.8f); text_mid(u, FONT_SMALL, sx, y - 13, e, t); y -= 12; } if (q->t.lodge[0] && far[i] < 24) { Color e = !strcmp(q->t.lodge, a->frame.lodge.name) ? rgba(240, 200, 120, 0.9f * fade) : c; e.a = (U8)(e.a * 0.8f); text_mid(u, FONT_SMALL, sx, y - 13, e, q->t.lodge); y -= 12; } text_mid(u, FONT_BOLD, sx, y - 16, c, q->t.name); break; }
        case KIND_PERSON: { const PersonInfo *p = &PEOPLE[q->t.type % PERSON_COUNT]; U32 mark = person_mark(&a->frame, q->t.type % PERSON_COUNT); Color c = rgba(190, 240, 170, fade), e = rgba(200, 200, 180, fade * 0.85f); if (far[i] < 34 && name_free(u, FONT_BOLD, sx, y - 20, p->name)) { text_mid(u, FONT_SMALL, sx, y - 13, e, p->title); text_mid(u, FONT_BOLD, sx, y - 28, c, p->name); y -= 30; } if (mark) quest_glyph(u, sx, y - 16 - 2 * sinf(a->time * 3), clampf(26 / far[i], 0.9f, 1.7f), mark); break; }
        case KIND_BEACON: if (!a->space && (a->frame.tide == TIDE_HIGH || q->life < 0.99f)) { bar(u, sx - 60, y - 6, 120, 8, q->life, 0, EMBER); text_mid(u, FONT_BOLD, sx, y - 24, EMBER, TextFormat("Beacon %d%%", (int)(q->life * 100 + 0.5f))); } break;
        case KIND_STAIR: text_mid(u, FONT_BOLD, sx, y - 16, EMBER, "The way up"); break;
        default: break;
        }
    }
    for (i = 0; i < COUNT_OF(a->fx.floaters); i++)
    {
        Floater *t = &a->fx.floaters[i]; Actor *q; F32 sx, sy, p, pop, al; Color c; U32 f; if (t->life <= 0) continue; q = actor_find(a, t->of); if (q && q->t.kind != KIND_WARNING) { t->x += (q->x - t->x) * 0.1f; t->z += (q->z - t->z) * 0.1f; }
        p = t->age / t->life; if (!on_screen(a, t->x, t->y + 0.6f, t->z, &sx, &sy)) continue; pop = t->age < 0.12f ? 1.6f - 0.6f * t->age / 0.12f : 1; al = 1 - smooth01((p - 0.6f) / 0.4f); c = rgb3(t->color, al); f = t->size * pop > 1.45f ? FONT_TITLE : t->size > 0.95f ? FONT_LARGE : FONT_BOLD; text_mid(u, f, sx + t->vx * 34 * p, sy - 44 * (1 - (1 - p) * (1 - p)) - 10, c, t->text);
    }
}

static void frame_round(const Ui *u, F32 x, F32 y, F32 r, U32 level, Color edge, Color ink) { disc(u, x, y, r + 1.5f, rgba(12, 9, 20, 0.9f)); disc(u, x, y, r, rgba(46, 36, 52, 1)); ring(u, x, y, r - 1.6f, r, 0, 360, edge); text_mid(u, FONT_BOLD, x, y - 9, ink, TextFormat("%u", level)); }

static void hud_self(App *a)
{
    Ui *u = &a->ui; const WireFrame *f = &a->frame; const ClassInfo *c = &CLASSES[f->class_id % CLASS_COUNT]; F32 x = 14, y = 12, w = 190, life = (F32)f->health / maxf(1, (F32)f->health_max), shield = (F32)f->shield / maxf(1, (F32)f->health_max); U32 i;
    a->life_ghost = life > a->life_ghost ? life : maxf(life, a->life_ghost - a->dt * 0.35f);
    box_round(u, x, y, w + 52, 54, 8, rgba(24, 19, 32, 0.78f)); frame_round(u, x + 24, y + 27, 19, f->level, rgb3(c->color, 1), PAPER);
    text_shadow(u, FONT_BOLD, x + 50, y + 3, PAPER, self_of(a) ? self_of(a)->t.name : ""); if (inside(u, x, y, w + 52, 54) && u->pressed) { a->target = f->self; u->taken = 1; }
    bar(u, x + 50, y + 22, w - 6, 13, life, a->life_ghost, life < 0.3f ? rgba(226, 66, 52, 1) : rgba(86, 178, 92, 1)); if (shield > 0) box(u, x + 50, y + 22, (w - 6) * minf(1, shield), 4, rgba(170, 214, 255, 0.95f)); text_mid(u, FONT_SMALL, x + 50 + (w - 6) / 2, y + 21, WHITE, TextFormat("%u / %u", f->health, f->health_max));
    bar(u, x + 50, y + 39, w - 6, 9, (F32)f->resource / 1000, 0, rgb3(c->color, 1)); text_mid(u, FONT_SMALL, x + 50 + (w - 6) / 2, y + 36, WHITE, TextFormat("%u %s", f->resource / 10, c->resource));
    { WireAura shown[8]; U32 n = 0; for (i = 0; i < 8u; i++) if (f->auras[i].kind) shown[n++] = f->auras[i]; aura_row(a, x + 2, y + 60, 24, NULL, n, shown); }
    /* the company */
    y = 104; for (i = 0; i < PARTY_MAX - 1u; i++) if (f->mates[i].id)
    {
        const WireMate *m = &f->mates[i]; int over = inside(u, x, y, 150, 34); box_round(u, x, y, 150, 34, 6, a->target == m->id ? rgba(70, 60, 60, 0.9f) : rgba(24, 19, 32, over ? 0.9f : 0.7f)); text_shadow(u, FONT_SMALL, x + 8, y + 2, rgb3(CLASSES[m->class_id % CLASS_COUNT].color, 1), TextFormat("%s  %u", m->name, m->level)); if (m->life) { bar(u, x + 8, y + 19, 134, 8, (F32)m->life / 255, 0, m->life < 80 ? rgba(226, 66, 52, 1) : rgba(86, 178, 92, 1)); if (!m->space_same) text_right(u, FONT_SMALL, x + 143, y + 2, FAINT, "elsewhere"); } else text_shadow(u, FONT_SMALL, x + 8, y + 16, BAD, "Fallen"); if (over) { u->taken = 1; if (u->pressed) a->target = m->id; } y += 38;
    }
}
static void hud_target(App *a)
{
    Ui *u = &a->ui; Actor *t = actor_find(a, a->target); F32 w = a->touch ? 196 : 236, x = u->w / 2 - w / 2, y = a->touch ? 50 : 12; const char *name; Color c; if (!t || t->id == a->frame.self) return;
    if (a->foe_ghost_id != t->id) { a->foe_ghost_id = t->id; a->foe_ghost = t->life; } a->foe_ghost = t->life > a->foe_ghost ? t->life : maxf(t->life, a->foe_ghost - a->dt * 0.4f);
    name = actor_name(t); c = foe_is(t) ? rgba(255, 196, 180, 1) : rgba(190, 236, 190, 1);
    box_round(u, x, y, w, 46, 8, rgba(24, 19, 32, 0.8f)); if (t->t.flags & (TF_ELITE | TF_BOSS | TF_WORLD)) box_line(u, x, y, w, 46, 8, 1.6f, t->t.flags & (TF_BOSS | TF_WORLD) ? EMBER : rgba(200, 204, 220, 1));
    text_shadow(u, FONT_BOLD, x + 12, y + 3, c, name); text_right(u, FONT_BOLD, x + w - 10, y + 3, level_color(a->frame.level, t->t.level), TextFormat("%u", t->t.level));
    bar(u, x + 10, y + 23, w - 20, 13, t->life, a->foe_ghost, life_color(t)); text_mid(u, FONT_SMALL, x + w / 2, y + 22, WHITE, t->state & ES_DEAD ? "Fallen" : TextFormat("%u / %u", t->t.health, t->t.health_max));
    if (t->state & ES_CAST && t->progress > 0.01f) { bar(u, x + 10, y + 41, w - 20, 5, t->progress, 0, rgba(255, 190, 80, 1)); }
    { U8 k[6]; U32 i, n = 0; for (i = 0; i < 6u; i++) if (t->t.auras[i]) k[n++] = t->t.auras[i]; aura_row(a, x + 8, y + 51, 20, k, n, NULL); }
    if (a->frame.target_of_target) { const WireTraits *o = frame_traits(a, a->frame.target_of_target); if (o && foe_is(t)) { int me = a->frame.target_of_target == a->frame.self; text_right(u, FONT_SMALL, x + w - 10, y + 50, me ? BAD : FAINT, me ? "after you" : TextFormat("after %s", o->kind == KIND_PLAYER ? o->name : o->kind == KIND_BEACON ? a->space ? "the lamp" : "the beacon" : MOBS[o->type % MOB_COUNT].name)); } }
    if (t->t.kind == KIND_PLAYER && !(t->t.flags & (TF_COMPANION | TF_HOSTILE)) && !(t->state & ES_DEAD)) { U32 i; int mate = 0; for (i = 0; i < PARTY_MAX - 1u; i++) if (a->frame.mates[i].id == t->id) mate = 1; if (!mate && button(u, x, y + 50, 74, 22, "Invite", 1)) play_order(a, ACT_INVITE, 0, t->id); if (button(u, x + 80, y + 50, 60, 22, "Duel", 1)) play_order(a, ACT_DUEL, 0, t->id);
      if (button(u, x + 146, y + 50, 60, 22, "Trade", 1)) play_order(a, ACT_TRADE, 0, t->id); if (a->frame.lodge.name[0] && !t->t.lodge[0] && button(u, x + 212, y + 50, 60, 22, "Lodge", 1)) play_order(a, ACT_LODGE_INVITE, 0, t->id);
      for (i = 0; i < FRIEND_MAX; i++) if (a->frame.friends[i].id == t->id) break; if (i == FRIEND_MAX && button(u, x, y + 76, 74, 22, "Friend", 1)) play_order(a, ACT_FRIEND, 0, t->id); }
}

static void sweep(const Ui *u, F32 x, F32 y, F32 s, F32 part)
{   /* a dark clock hand over a slot */
    U32 i; F32 cx = x + s / 2, cy = y + s / 2, px = cx, py = y; Color c = rgba(10, 8, 18, 0.72f); part = clampf(part, 0, 1);
    for (i = 1; i <= 24u; i++) { F32 t = 1 - part + part * (F32)i / 24, ang = t * TAU_F, dx = sinf(ang), dy = -cosf(ang), k = 0.5f * s / (u->round ? 1 : maxf(fabsf(dx), fabsf(dy))), qx = cx + dx * k, qy = cy + dy * k; if (i == 1u) { F32 t0 = 1 - part, a0 = t0 * TAU_F, ex = sinf(a0), ey = -cosf(a0), k0 = 0.5f * s / (u->round ? 1 : maxf(fabsf(ex), fabsf(ey))); px = cx + ex * k0; py = cy + ey * k0; } DrawTriangle((Vector2){ cx * u->scale, cy * u->scale }, (Vector2){ qx * u->scale, qy * u->scale }, (Vector2){ px * u->scale, py * u->scale }, c); DrawTriangle((Vector2){ cx * u->scale, cy * u->scale }, (Vector2){ px * u->scale, py * u->scale }, (Vector2){ qx * u->scale, qy * u->scale }, c); px = qx; py = qy; }
}
static const char *ability_text(const App *a, U32 index)
{
    const AbilityInfo *q = &ABILITIES[index]; static char t[400]; U32 n = 0; const ClassInfo *c = &CLASSES[q->class_id]; F32 might = a->has_frame ? (F32)a->frame.stats[STAT_MIGHT] : 10;
    n += (U32)snprintf(t + n, sizeof t - n, "%s\n", q->text); if (q->power > 0) n += (U32)snprintf(t + n, sizeof t - n, "\nAbout %d damage%s", (int)(q->power * might + 0.5f), q->flags & AF_SPEND ? TextFormat(" for each of your %s", c->charge) : ""); if (q->heal > 0) n += (U32)snprintf(t + n, sizeof t - n, "\nHeals about %d%s", (int)(q->heal * might + 0.5f), q->flags & AF_SPEND ? TextFormat(" for each of your %s", c->charge) : "");
    if (q->cost > 0) n += (U32)snprintf(t + n, sizeof t - n, "\nCosts %d %s", (int)q->cost, c->resource); if (q->cooldown > 0) n += (U32)snprintf(t + n, sizeof t - n, "\nReady again after %d seconds", (int)q->cooldown); if (q->cast > 0) n += (U32)snprintf(t + n, sizeof t - n, "\nTakes %.1f seconds to cast", q->cast); if (q->level > a->frame.level) snprintf(t + n, sizeof t - n, "\nLearned at level %u", q->level); return t;
}
/* One slot of the bar. Returns 1 when pressed. */
static int ability_slot(App *a, U32 slot, F32 x, F32 y, F32 s, const char *key)
{
    Ui *u = &a->ui; const WireFrame *f = &a->frame; U32 index = f->class_id * ABILITY_SLOTS + slot; const AbilityInfo *q = &ABILITIES[index]; int known = f->level >= q->level, poor = (F32)f->resource / 10 < q->cost || (q->flags & AF_SPEND && !f->charges), over = inside(u, x, y, s, s); F32 cd = a->cooldown_shown[slot], gcd = q->flags & AF_NO_GCD ? 0 : a->wait_shown, light = known ? (poor ? 0.45f : 1) : 0.25f; Color edge = rgba(120, 96, 76, 1);
    Actor *t = actor_find(a, a->target); int far = known && t && foe_is(t) && (q->shape == SHAPE_FOE || q->shape == SHAPE_BOLT || q->shape == SHAPE_LEAP) && distance(a->px, a->pz, t->x, t->z) > q->range + (F32)t->t.size * 0.07f + 0.9f;
    icon_draw(u, index, x, y, s, light, 1); if (far) { if (u->round) disc(u, x + s / 2, y + s / 2, s / 2, rgba(150, 20, 16, 0.38f)); else box(u, x, y, s, s, rgba(150, 20, 16, 0.38f)); } if (known) { if (cd > 0.05f && cd >= gcd) { sweep(u, x, y, s, cd / maxf(q->cooldown, cd)); if (cd > 1) text_mid(u, FONT_LARGE, x + s / 2, y + s / 2 - 12, WHITE, TextFormat("%d", (int)ceilf(cd))); } else if (gcd > 0.02f) sweep(u, x, y, s, gcd); }
    if (known && q->flags & AF_SPEND && f->charges >= 4u && !poor) edge = rgba(255, (U32)(200 + 50 * sinf(a->time * 8)), 110, 1); if (over) edge = PAPER; if (slot == 0 && a->auto_attack) edge = rgba(255, 90, 70, 1); slot_frame(u, x, y, s, edge);
    if (!known) text_mid(u, FONT_BOLD, x + s / 2, y + s / 2 - 9, FAINT, TextFormat("%u", q->level)); if (key) text_shadow(u, FONT_SMALL, x + 4, y + 1, PAPER, key);
    if (over && !a->touch) { u->taken = 1; tip_set(u, x + s / 2, y - 6, q->name, CLASSES[f->class_id].color, ability_text(a, index)); if (u->pressed) return 1; } return 0;
}
static void hud_bar(App *a)
{
    static const char *const KEYS[ABILITY_SLOTS] = { "1", "2", "3", "4", "5", "6", "7", "8" }, *const PADS[ABILITY_SLOTS] = { "X", "Y", "RB", "RT", "LB X", "LB Y", "LB RB", "LB RT" }; Ui *u = &a->ui; const WireFrame *f = &a->frame; const ClassInfo *c = &CLASSES[f->class_id % CLASS_COUNT]; F32 s = 46, gap = 5, w = 8 * s + 7 * gap, x = u->w / 2 - (w + 2 * (s + gap) + 8) / 2, y = u->h - s - 22; U32 i, tonics = 0; F32 cx;
    box_round(u, x - 9, y - 8, w + 2 * (s + gap) + 26, s + 16, 9, rgba(24, 19, 32, 0.74f));
    for (i = 0; i < ABILITY_SLOTS; i++) if (ability_slot(a, i, x + (F32)i * (s + gap), y, s, a->pad ? PADS[i] : KEYS[i])) play_cast(a, i, 1);
    /* tonic and stag */
    cx = x + w + gap + 8; for (i = 0; i < BAG_MAX; i++) if (f->bag[i].kind == ITEM_TONIC) tonics += f->bag[i].count;
    icon_draw(u, ICON_GOODS, cx, y, s, tonics ? 1 : 0.35f, 1); if (f->tonic_wait) sweep(u, cx, y, s, (F32)f->tonic_wait / 200); slot_frame(u, cx, y, s, rgba(120, 96, 76, 1)); text_shadow(u, FONT_SMALL, cx + 4, y + 1, PAPER, a->pad ? "LB A" : "Q"); text_right(u, FONT_BOLD, cx + s - 4, y + s - 18, PAPER, TextFormat("%u", tonics));
    if (inside(u, cx, y, s, s)) { u->taken = 1; tip_set(u, cx + s / 2, y - 6, "Rosehip Tonic", GOODS[0].color, GOODS[0].text); if (u->pressed) for (i = 0; i < BAG_MAX; i++) if (f->bag[i].kind == ITEM_TONIC) { play_order(a, ACT_USE, i, 0); break; } }
    cx += s + gap; icon_draw(u, ICON_MISC + MISC_STAG, cx, y, s, f->rides ? 1 : 0.35f, 1); slot_frame(u, cx, y, s, f->self_state & ES_RIDE ? EMBER : rgba(120, 96, 76, 1)); text_shadow(u, FONT_SMALL, cx + 4, y + 1, PAPER, a->pad ? "LB B" : "H"); if (inside(u, cx, y, s, s)) { u->taken = 1; tip_set(u, cx + s / 2, y - 6, "Lantern Stag", NULL, f->rides ? "Carries you almost twice as fast. Not in fights, water or descents." : "A quest at Briarhold leads to one, at level 6."); if (u->pressed) play_order(a, ACT_RIDE, 0, 0); }
    /* charges */
    for (i = 0; i < 5u; i++) { F32 px = u->w / 2 + ((F32)i - 2) * 21, py = y - 20, on = i < f->charges ? 1.0f : 0, r = 6.5f + (f->charges >= 5u ? 1.2f * sinf(a->time * 7) : 0); disc(u, px, py, 8.5f, rgba(12, 9, 20, 0.85f)); if (on > 0) { disc(u, px, py, r, rgb3(c->color, 1)); disc(u, px - 1.5f, py - 2, r * 0.4f, rgba(255, 255, 255, 0.75f)); } else ring(u, px, py, 5.5f, 6.8f, 0, 360, rgba(130, 120, 120, 0.7f)); }
    /* experience */
    { F32 v = (F32)f->xp / maxf(1, (F32)f->xp_next), bw = w + 2 * (s + gap) + 8; box(u, x, u->h - 10, bw, 5, rgba(12, 9, 20, 0.85f)); if (f->rested) box(u, x + bw * v, u->h - 10, bw * minf(1 - v, 2 * (F32)f->rested / maxf(1, (F32)f->xp_next)), 5, rgba(120, 170, 240, 0.75f)); box(u, x, u->h - 10, bw * v, 5, rgba(176, 130, 240, 1)); for (i = 1; i < 10u; i++) box(u, x + bw * (F32)i / 10, u->h - 10, 1, 5, rgba(12, 9, 20, 0.8f)); if (inside(u, x, u->h - 14, bw, 14)) tip_set(u, u->mx, u->h - 16, "Experience", NULL, f->level >= LEVEL_MAX ? TextFormat("%u of %u to afterglow %u", f->xp, f->xp_next, f->afterglow + 1u) : TextFormat(f->rested ? "%u of %u to level %u. Rested: foes give twice as much" : "%u of %u to level %u", f->xp, f->xp_next, f->level + 1u)); }
}
static void hud_cast(App *a)
{
    Ui *u = &a->ui; const WireFrame *f = &a->frame; F32 w = 210, x = u->w / 2 - w / 2, y = u->h - (a->touch ? 150 : 134), left; if (!f->cast_left || !f->cast_total) return; left = (F32)f->cast_left / (F32)f->cast_total; box_round(u, x - 5, y - 4, w + 10, 24, 6, rgba(24, 19, 32, 0.8f)); bar(u, x, y, w, 15, 1 - left, 0, rgba(255, 178, 84, 1)); text_mid(u, FONT_BOLD, u->w / 2, y - 1, WHITE, ABILITIES[f->class_id * ABILITY_SLOTS + f->cast_ability % ABILITY_SLOTS].name);
}

static void round_map(const App *a, F32 cx, F32 cy, F32 r, F32 meters)
{   /* a disc of the map, north up */
    const Ui *u = &a->ui; U32 i; F32 k = 1.0f / ISLAND_SIZE; rlDrawRenderBatchActive(); rlSetTexture(u->map.id); rlBegin(RL_QUADS); rlColor4ub(255, 255, 255, 255); rlNormal3f(0, 0, 1);
    for (i = 0; i < 48u; i++) { F32 a0 = TAU_F * (F32)i / 48, a1 = TAU_F * (F32)(i + 1u) / 48; F32 q[4][2] = { { 0, 0 }, { cosf(a1), sinf(a1) }, { cosf(a0), sinf(a0) }, { 0, 0 } }; U32 n; for (n = 0; n < 4u; n++) { rlTexCoord2f((a->px + q[3 - n][0] * meters) * k, (a->pz + q[3 - n][1] * meters) * k); rlVertex2f((cx + q[3 - n][0] * r) * u->scale, (cy + q[3 - n][1] * r) * u->scale); } }
    rlEnd(); rlSetTexture(0);
}
static void map_arrow(const Ui *u, F32 x, F32 y, F32 face, F32 s, Color c) { F32 dx = sinf(face), dy = cosf(face); Vector2 p = { (x + dx * s) * u->scale, (y + dy * s) * u->scale }, l = { (x - dx * s * 0.7f + dy * s * 0.7f) * u->scale, (y - dy * s * 0.7f - dx * s * 0.7f) * u->scale }, r = { (x - dx * s * 0.7f - dy * s * 0.7f) * u->scale, (y - dy * s * 0.7f + dx * s * 0.7f) * u->scale }; DrawTriangle(p, r, l, c); DrawTriangle(p, l, r, c); }

/* rooms seen so far, in a descent */
static void dig_look(App *a)
{
    const Dig *d = &a->scene.dig; S32 x, z, cx = (S32)(a->px / DIG_CELL), cz = (S32)(a->pz / DIG_CELL), all = !d->depth || d->depth == DIG_HOLD, reach = all ? (S32)DIG_N : 5; if (a->seen_seed != d->seed + a->space) { memset(a->seen, 0, sizeof a->seen); a->seen_seed = d->seed + a->space; }
    for (z = cz - reach; z <= cz + reach; z++) for (x = cx - reach; x <= cx + reach; x++) if (x >= 0 && z >= 0 && x < (S32)DIG_N && z < (S32)DIG_N && ((x - cx) * (x - cx) + (z - cz) * (z - cz) < 28 || all)) a->seen[z][x] = 1;
}
static void dig_map(App *a, F32 cx, F32 cy, F32 r, F32 cell)
{
    const Ui *u = &a->ui; const Dig *d = &a->scene.dig; S32 x, z; Color floor = rgba(150, 134, 124, 0.95f); U32 i;
    for (z = 0; z < (S32)DIG_N; z++) for (x = 0; x < (S32)DIG_N; x++) if (d->open[z][x] && a->seen[z][x]) { F32 px = cx + ((F32)x + 0.5f - a->px / DIG_CELL) * cell, py = cy + ((F32)z + 0.5f - a->pz / DIG_CELL) * cell; if ((px - cx) * (px - cx) + (py - cy) * (py - cy) > r * r) continue; box(u, px - cell / 2, py - cell / 2, cell + 0.3f, cell + 0.3f, floor); }
    for (i = 0; i < d->room_count; i++) if ((d->rooms[i].kind == ROOM_LEADER || d->rooms[i].kind == ROOM_END) && a->seen[d->rooms[i].z + d->rooms[i].h / 2u][d->rooms[i].x + d->rooms[i].w / 2u]) { F32 px = cx + (room_x(&d->rooms[i]) - a->px) / DIG_CELL * cell, py = cy + (room_z(&d->rooms[i]) - a->pz) / DIG_CELL * cell; if ((px - cx) * (px - cx) + (py - cy) * (py - cy) < r * r) { disc(u, px, py, 5, a->frame.watch.side ? rgb3(WATCH_COLORS[a->frame.watch.owner[(i + WATCH_LAMPS - WATCH_ROOM) % WATCH_LAMPS]], 1) : rgba(200, 50, 40, 1)); disc(u, px, py, 2, PAPER); } }
}

static void watch_side_list(App *a, F32 x, F32 y);
static void watch_bar(App *a);
/* The small arrow at the left of a line, with how far it is. */
static void spot_arrow(App *a, F32 wx, F32 wz, F32 x, F32 y, int ready)
{
    Ui *u = &a->ui;
    F32 d = distance(wx, wz, a->px, a->pz), way = atan2f(wx - a->px, wz - a->pz); if (d > 24) { F32 rel = angle_wrap(way - a->cam_yaw), dx = -sinf(rel), dy = -cosf(rel); Color c = ready ? rgba(255, 220, 110, 1) : EMBER; Vector2 p, l, e; F32 ax = x + 11, ay = y + 13; p = (Vector2){ (ax + dx * 9) * u->scale, (ay + dy * 9) * u->scale }; l = (Vector2){ (ax - dx * 6 - dy * 6) * u->scale, (ay - dy * 6 + dx * 6) * u->scale }; e = (Vector2){ (ax - dx * 6 + dy * 6) * u->scale, (ay - dy * 6 - dx * 6) * u->scale }; DrawTriangle(p, l, e, c); DrawTriangle(p, e, l, c); text_mid(u, FONT_SMALL, ax, y + 22, FAINT, TextFormat("%d", (int)d)); } else ring(u, x + 11, y + 13, 5, 7.5f, 0, 360, GOOD);
}
static void hud_map(App *a)
{
    static const char *const SIDES[8] = { "S", "SE", "E", "NE", "N", "NW", "W", "SW" }; Ui *u = &a->ui; const WireFrame *f = &a->frame; F32 r = a->touch ? 52 : 68, cx = u->w - r - 16, cy = r + 16, reach = 130, edge = u->w; U32 i, shown = 0; F32 y; F32 hours = (F32)f->day / 65536 * 24; (void)SIDES;
    disc(u, cx, cy, r + 5, rgba(16, 12, 24, 0.9f)); if (a->space) { disc(u, cx, cy, r, rgba(30, 24, 38, 1)); dig_map(a, cx, cy, r - 3, 7); } else round_map(a, cx, cy, r, reach); ring(u, cx, cy, r, r + 3.5f, 0, 360, BRASS); ring(u, cx, cy, r + 3.5f, r + 4.6f, 0, 360, rgba(70, 50, 30, 1));
    #define SPOT(wx, wz) F32 qx = ((wx) - a->px) / (a->space ? DIG_CELL / 7 : reach / r), qy = ((wz) - a->pz) / (a->space ? DIG_CELL / 7 : reach / r), ql = sqrtf(qx * qx + qy * qy); int out = ql > r - 7; if (out) { qx *= (r - 7) / ql; qy *= (r - 7) / ql; } qx += cx; qy += cy;
    if (!a->space)
    {
        for (i = 0; i < PLACE_COUNT; i++) { SPOT(PLACES[i].x, PLACES[i].z); if (out) continue; if (PLACES[i].kind == PLACE_BEACON) { disc(u, qx, qy, 4.5f, INK); disc(u, qx, qy, 3.2f, f->flames[PLACES[i].zone] ? EMBER : FAINT); } else if (PLACES[i].kind == PLACE_DESCENT || PLACES[i].kind == PLACE_TOWER) { box(u, qx - 4, qy - 4, 8, 8, INK); box(u, qx - 2.6f, qy - 2.6f, 5.2f, 5.2f, rgba(190, 150, 240, 1)); } }
        for (i = 0; i < ZONE_COUNT; i++) if (f->terrors[i].alive) { SPOT(place_unwire(f->terrors[i].x), place_unwire(f->terrors[i].z)); if (!out) { disc(u, qx, qy, 6, rgba(120, 20, 30, 0.9f)); disc(u, qx, qy, 2.4f, PAPER); } }
    }
    for (i = 0; i < ACTOR_MAX; i++) { Actor *q = &a->actors[i]; if (!q->id || q->id == f->self) continue; { SPOT(q->x, q->z); if (out) continue; if (quest_wants(f, q)) { disc(u, qx, qy, 4, INK); disc(u, qx, qy, 2.9f, rgba(255, 210, 90, 1)); } else if (q->t.kind == KIND_MOB && !(q->state & ES_DEAD)) { if (q->t.flags & TF_HOSTILE || q->state & ES_FIGHT) disc(u, qx, qy, q->t.flags & (TF_BOSS | TF_WORLD) ? 4.5f : 2, rgba(240, 80, 66, 1)); } else if (q->t.kind == KIND_PLAYER) { if (!(q->state & ES_DEAD)) disc(u, qx, qy, 2.5f, q->t.flags & TF_HOSTILE ? rgba(240, 80, 66, 1) : rgba(130, 200, 255, 1)); } else if (q->t.kind == KIND_CHEST && !(q->t.flags & TF_USED)) disc(u, qx, qy, 3, rgba(255, 210, 90, 1)); else if (q->t.kind == KIND_NODE) disc(u, qx, qy, 2, q->t.type == NODE_BLOOM ? rgba(255, 140, 120, 1) : rgba(150, 230, 250, 1)); else if (q->t.kind == KIND_STAIR) disc(u, qx, qy, 4, EMBER); } }
    if (!a->space) { for (i = 0; i < PERSON_COUNT; i++) { U32 m = person_mark(f, i); F32 wx, wz; if (!m) continue; person_place(i, &wx, &wz); { SPOT(wx, wz); if (!out) quest_glyph(u, qx, qy, 0.62f, m); } }
        for (i = 0; i < QUEST_SLOTS; i++) if (f->quests[i].id) { F32 wx, wz; if (quest_spot(a, f->quests[i].id - 1u, &wx, &wz)) { SPOT(wx, wz); ring(u, qx, qy, 3.5f, 5.5f, 0, 360, f->quests[i].state & QS_READY ? rgba(255, 214, 90, 1) : rgba(255, 240, 200, 1)); } } }
    if (a->letter_slot && !a->space) { SPOT(a->circle_x, a->circle_z); F32 k = out ? 4 : LETTER_CIRCLE / reach * r; ring(u, qx, qy, k - 1.8f, k, 0, 360, rgba(250, 226, 160, 0.9f)); }
    #undef SPOT
    map_arrow(u, cx, cy, a->face, 8, INK); map_arrow(u, cx, cy, a->face, 6, rgba(255, 240, 210, 1)); text_mid(u, FONT_SMALL, cx, cy - r - 1, EMBER, "N");
    if (inside(u, cx - r, cy - r, 2 * r, 2 * r)) { u->taken = 1; if (u->pressed) panel_toggle(a, PANEL_MAP); }
    y = cy + r + 9; box_round(u, cx - 62, y - 1, 124, 34, 7, rgba(24, 19, 32, 0.6f)); text_mid(u, FONT_BOLD, cx, y, PAPER, f->watch.side ? "The long watch" : hold_on(a) ? "The last lamp" : a->space ? DESCENTS[f->descent % DESCENT_COUNT].name : ZONES[island_zone(a->px, a->pz)].name); y += 17;
    if (a->space) { text_mid(u, FONT_SMALL, cx, y, EMBER, f->watch.side ? clock_text(f->descent_seconds) : f->depth == DIG_HOLD ? TextFormat("Kept for %s", clock_text(f->descent_seconds)) : TextFormat("Depth %u", f->depth)); y += 15; } else { text_mid(u, FONT_SMALL, cx, y, FAINT, TextFormat("%02d:%02d%s", (int)hours, (int)(hours * 60) % 60, a->net == NET_SOLO ? "" : TextFormat("  ·  %u awake", f->online))); y += 15; }
    /* what one is here to do */
    y += 8; if (a->touch) { edge -= 124; y = 52; }       /* beside the small map: the pads are below it */
    if (f->watch.side) { watch_side_list(a, edge - 178, y); return; }
    if (a->space)
    {
        F32 x = edge - 178; const char *t; U32 left = f->descent_par > f->descent_seconds ? f->descent_par - f->descent_seconds : 0;
        if (hold_on(a)) y += hold_tracker(a, x, y);
        else
        {
        box_round(u, x - 10, y, 178, f->dig_done ? 30 : 62, 7, rgba(24, 19, 32, 0.7f));
        if (f->dig_done) text_shadow(u, FONT_BOLD, x, y + 6, GOOD, "Done. Find the stair"); else { text_shadow(u, FONT_BOLD, x, y + 4, PAPER, TextFormat("Leaders left: %u", f->leaders_left)); text_shadow(u, FONT_TEXT, x, y + 21, FAINT, TextFormat("Foes left: %u", f->foes_left)); t = left ? TextFormat("Swift reward: %s", clock_text(left)) : "Swift reward: too late"; text_shadow(u, FONT_TEXT, x, y + 38, left > 60 ? EMBER : left ? BAD : FAINT, t); } y += f->dig_done ? 36 : 68;
        for (i = 0; i < 3u; i++) if (f->omens[i]) { const OmenInfo *o = &OMENS[f->omens[i] - 1u]; F32 h; h = 21 + text_wrap(u, FONT_SMALL, 0, 0, 160, rgba(0, 0, 0, 0), o->text); box_round(u, x - 10, y, 178, h, 7, rgba(44, 22, 40, 0.72f)); text_shadow(u, FONT_BOLD, x, y + 2, rgba(236, 150, 200, 1), o->name); text_wrap(u, FONT_SMALL, x, y + 18, 160, FAINT, o->text); y += h + 4; }
        }
        for (i = 0, shown = 0; i < SPARK_COUNT; i++) if (f->sparks[i])
        {   /* the sparks one carries */
            F32 px = x - 10 + (F32)(shown % 6u) * 30, py = y + 2 + (F32)(shown / 6u) * 30; icon_draw(u, ICON_SPARK + i, px, py, 25, 1, 1); slot_frame(u, px, py, 25, rgba(255, 190, 90, 0.9f)); if (f->sparks[i] > 1u) text_shadow(u, FONT_BOLD, px + 16, py + 10, PAPER, TextFormat("%u", f->sparks[i]));
            if (inside(u, px, py, 25, 25)) tip_set(u, px, py, SPARKS[i].name, NULL, SPARKS[i].text); shown++;
        }
        return;
    }
    for (i = 0; i < QUEST_SLOTS && shown < (a->touch ? 2u : 5u); i++) if (f->quests[i].id)
    {
        const QuestInfo *q = &QUESTS[(f->quests[i].id - 1u) % QUEST_COUNT]; int ready = f->quests[i].state & QS_READY; F32 wx, wz, w = 200, x = edge - w - 14, h; const char *t = ready ? TextFormat("Go to %s", PEOPLE[q->taker].name) : q->count > 1 ? TextFormat("%s: %u/%u", q->task, f->quests[i].count, q->count) : q->task; int over; h = 19 + text_wrap(u, FONT_SMALL, 0, 0, w - 58, rgba(0, 0, 0, 0), t); over = inside(u, x - 6, y - 2, w + 8, h + 4);
        box_round(u, x - 6, y - 3, w + 12, h + 6, 7, rgba(24, 19, 32, over ? 0.92f : 0.66f)); text_shadow(u, FONT_BOLD, x + 28, y, ready ? rgba(255, 220, 110, 1) : PAPER, q->name); text_wrap(u, FONT_SMALL, x + 28, y + 17, w - 58, ready ? GOOD : rgba(222, 211, 197, 1), t);
        if (quest_spot(a, f->quests[i].id - 1u, &wx, &wz)) spot_arrow(a, wx, wz, x, y, ready);
        if (over) { u->taken = 1; if (!a->touch) tip_set(u, x - 150, y + h, q->name, NULL, "Click to walk there (G). L opens your errands"); if (u->pressed) trip_begin(a, TRIP_QUEST, (f->quests[i].id - 1u) % QUEST_COUNT, 0, 0); } if (a->trip == TRIP_QUEST && a->trip_what + 1u == f->quests[i].id) box_line(u, x - 6, y - 3, w + 12, h + 6, 7, 1.4f, EMBER); y += h + 9; shown++;
    }
    if (!shown)
    {   /* nobody asked for anything yet: point at whoever would */
        F32 best = 1e9f, wx = 0, wz = 0; U32 who = 0; for (i = 0; i < PERSON_COUNT; i++) if (person_mark(f, i) == 1) { F32 x, z, d; person_place(i, &x, &z); d = distance(x, z, a->px, a->pz); if (d < best) { best = d; wx = x; wz = z; who = i; } }
        if (best < 1e8f && best > 9) { F32 rel = angle_wrap(atan2f(wx - a->px, wz - a->pz) - a->cam_yaw), dx = -sinf(rel), dy = -cosf(rel), ax = edge - 176, ay = y + 14; Vector2 p = { (ax + dx * 9) * u->scale, (ay + dy * 9) * u->scale }, l = { (ax - dx * 6 - dy * 6) * u->scale, (ay - dy * 6 + dx * 6) * u->scale }, e = { (ax - dx * 6 + dy * 6) * u->scale, (ay - dy * 6 - dx * 6) * u->scale }; box_round(u, edge - 194, y - 3, 186, 38, 7, rgba(24, 19, 32, 0.66f)); DrawTriangle(p, l, e, EMBER); DrawTriangle(p, e, l, EMBER); text_shadow(u, FONT_BOLD, ax + 20, y, PAPER, PEOPLE[who].name); text_shadow(u, FONT_SMALL, ax + 20, y + 17, rgba(222, 211, 197, 1), TextFormat("has work for you, %d m", (int)best)); if (a->trip == TRIP_PERSON && a->trip_what == who) box_line(u, edge - 194, y - 3, 186, 38, 7, 1.4f, EMBER); if (inside(u, edge - 194, y - 3, 186, 38)) { u->taken = 1; if (u->pressed) trip_begin(a, TRIP_PERSON, who, 0, 0); } }
        if (best < 1e8f && best > 9) y += 46;
    }
    if (a->letter_slot)
    {   /* a letter to follow */
        F32 w = 200, x = edge - w - 14, h, d = letter_far(a); const char *t = letter_feel(d); int over; if (!t) t = letter_text(a->island, a->letter); h = 19 + text_wrap(u, FONT_SMALL, 0, 0, w - 34, rgba(0, 0, 0, 0), t); over = inside(u, x - 6, y - 2, w + 8, h + 4);
        box_round(u, x - 6, y - 3, w + 12, h + 6, 7, rgba(24, 19, 32, over ? 0.92f : 0.66f)); text_shadow(u, FONT_BOLD, x + 28, y, rgba(244, 226, 184, 1), a->letter.rarity >= 2u ? "The last letter" : a->letter.rarity ? "Another letter" : "A keeper's letter"); text_wrap(u, FONT_SMALL, x + 28, y + 17, w - 34, d < 70 ? EMBER : rgba(222, 211, 197, 1), t);
        spot_arrow(a, a->circle_x, a->circle_z, x, y, 0);
        if (over) { u->taken = 1; if (!a->touch) tip_set(u, x - 150, y + h, "A keeper's letter", NULL, "Something is buried in the circle on your map. Look for a glint on the ground, and be ready when you dig. Click to walk there"); if (u->pressed) trip_begin(a, TRIP_POINT, 0, a->circle_x, a->circle_z); } y += h + 9; shown++;
    }
    if (f->level >= 3u) for (i = 0; i < BOUNTY_SLOTS && shown < (a->touch ? 1u : 3u); i++) if (f->bounties[i].need)
    {   /* names from the board fill what is empty */
        const Bounty *b = &f->bounties[i]; F32 wx, wz, w = 200, x = edge - w - 14, h = 34; int over = inside(u, x - 6, y - 2, w + 8, h + 4);
        box_round(u, x - 6, y - 3, w + 12, h + 6, 7, rgba(24, 19, 32, over ? 0.92f : 0.55f)); text_shadow(u, FONT_BOLD, x + 28, y, rgba(226, 200, 160, 1), "Bounty"); text_right(u, FONT_SMALL, x + w, y + 2, FAINT, TextFormat("%u/%u", b->count, b->need)); text_shadow(u, FONT_SMALL, x + 28, y + 17, rgba(222, 211, 197, 1), bounty_text(b));
        if (quest_spot(a, QUEST_COUNT + i, &wx, &wz)) spot_arrow(a, wx, wz, x, y, 0);
        if (a->trip == TRIP_QUEST && a->trip_what == QUEST_COUNT + i) box_line(u, x - 6, y - 3, w + 12, h + 6, 7, 1.4f, EMBER); if (over) { u->taken = 1; if (u->pressed) trip_begin(a, TRIP_QUEST, QUEST_COUNT + i, 0, 0); } y += h + 9; shown++;
    }
}

/* What E does here, and a thing to press. A finger has no E to look for. */
static int prompt_press(App *a, const char *t, F32 yy, F32 dx, Color fill, Color line)
{
    Ui *u = &a->ui; int key = !a->touch || a->pad; F32 w = text_width(u, FONT_LARGE, t) + (key ? 62 : 40), x = u->w / 2 - w / 2 + dx;
    box_round(u, x, yy, w, 32, 8, fill); box_line(u, x, yy, w, 32, 8, 1.2f, line);
    if (key) { box_round(u, x + 8, yy + 5, 24, 22, 5, rgba(238, 226, 204, 1)); text_at(u, FONT_BOLD, x + 15.5f, yy + 7, INK, a->pad ? "A" : "E"); }
    text_shadow(u, FONT_LARGE, x + (key ? 42 : 20), yy + 5, PAPER, t);
    if (!inside(u, x, yy, w, 32)) return 0;
    u->taken = 1; return u->pressed;
}

static void hud_middle(App *a)
{
    Ui *u = &a->ui; const WireFrame *f = &a->frame; U32 i, n; F32 y = 76; 
    /* the tide */
    if (!a->space && f->tide != TIDE_CALM) { F32 w = 250, x = u->w / 2 - w / 2; U32 z = island_zone(a->px, a->pz); int near = distance(a->px, a->pz, PLACES[BEACON_PLACE[z]].x, PLACES[BEACON_PLACE[z]].z) < 45; { F32 bx = PLACES[BEACON_PLACE[z]].x, bz = PLACES[BEACON_PLACE[z]].z, rel = atan2f(bx - a->px, bz - a->pz) - a->cam_yaw; int high = f->tide == TIDE_HIGH; box_round(u, x, y, w, high ? 58 : 42, 8, rgba(30, 38, 54, 0.85f)); if (high && !near) { F32 dx = -sinf(rel), dy = -cosf(rel), ax = x + 20, ay = y + 45; Vector2 p = { (ax + dx * 8) * u->scale, (ay + dy * 8) * u->scale }, l = { (ax - dx * 5 - dy * 5) * u->scale, (ay - dy * 5 + dx * 5) * u->scale }, e = { (ax - dx * 5 + dy * 5) * u->scale, (ay - dy * 5 - dx * 5) * u->scale }; DrawTriangle(p, l, e, EMBER); DrawTriangle(p, e, l, EMBER); } if (high) text_mid(u, FONT_SMALL, u->w / 2 + (near ? 0 : 8), y + 38, near ? EMBER : rgba(222, 211, 197, 1), !f->beacon_life[z] ? "The beacon has gone out" : near ? "Keep them off the beacon" : TextFormat("Hold %s, %d m", PLACES[BEACON_PLACE[z]].name, (int)distance(a->px, a->pz, bx, bz))); } text_mid(u, FONT_BOLD, u->w / 2, y + 3, rgba(226, 234, 250, 1), f->tide == TIDE_WARNING ? TextFormat("The Hush arrives in %s", clock_text(f->tide_seconds)) : TextFormat("Hushtide  %s", clock_text(f->tide_seconds))); if (f->tide == TIDE_HIGH) { bar(u, x + 14, y + 25, w - 28, 8, (F32)f->beacon_life[z] / 1000, 0, near ? EMBER : rgba(150, 130, 110, 1)); } else text_mid(u, FONT_SMALL, u->w / 2, y + 22, FAINT, TextFormat("%s is %d m away", PLACES[BEACON_PLACE[z]].name, (int)distance(a->px, a->pz, PLACES[BEACON_PLACE[z]].x, PLACES[BEACON_PLACE[z]].z))); y += f->tide == TIDE_HIGH ? 66 : 50; }
    watch_bar(a);
    /* short notes */
    y = u->h * (a->touch ? 0.30f : 0.25f);
    if (a->big_time > 0) y = maxf(y, u->h * 0.145f + (a->touch ? a->target ? 36 : 12 : 0) + (f->watch.side ? 58 : 0) + (a->small[0] ? 76 : 50)); /* clear of the large words */
    for (n = 0; n < COUNT_OF(a->notes); n++) { i = (a->note_next + n) % COUNT_OF(a->notes); if (!a->notes[i].text[0] || a->notes[i].age > 3 || !f->health) continue; text_mid(u, FONT_LARGE, u->w / 2, y, rgb3(a->notes[i].color, clampf((3 - a->notes[i].age) * 2, 0, 1)), a->notes[i].text); y += 22; }
    /* the large words */
    if (a->big_time > 0) { F32 t = 4.2f - a->big_time, al = smooth01(t * 3) * smooth01(a->big_time * 1.4f), by = u->h * 0.145f + (a->touch ? a->target ? 36 : 12 : 0) + (f->watch.side ? 58 : 0), w = maxf(text_width(u, FONT_HUGE, a->big), 200) + 160, cx = a->touch ? minf(u->w / 2, u->w - 320 - maxf(w - 160, text_width(u, FONT_LARGE, a->small)) / 2) : u->w / 2; /* beside the errands on a small screen */ box_side(u, cx - w / 2, by + 6, w / 2, 40, rgba(20, 14, 28, 0), rgba(20, 14, 28, 0.55f * al)); box_side(u, cx, by + 6, w / 2, 40, rgba(20, 14, 28, 0.55f * al), rgba(20, 14, 28, 0)); text_mid(u, FONT_HUGE, cx, by, rgb3(a->big_color, al), a->big); if (a->small[0]) text_mid(u, FONT_LARGE, cx, by + 49, rgba(240, 230, 210, al), a->small); }
    /* what was found */
    y = u->h - (a->touch ? 44 : 104); for (n = 0; n < (a->touch ? 2u : COUNT_OF(a->loot)); n++) { char name[48]; F32 t, al, x, w; Item it; i = (a->loot_next + COUNT_OF(a->loot) - 1u - n) % COUNT_OF(a->loot); it = a->loot[i].item; t = a->loot[i].age; if (!it.kind || t > 5) continue; al = clampf((5 - t) * 2, 0, 1); item_name(it, f->class_id, name, sizeof name); w = text_width(u, FONT_BOLD, name) + 50; if (item_is_gear(it) && item_score(it) > item_score(f->worn[it.kind - ITEM_GEAR])) w = maxf(w, text_width(u, FONT_SMALL, "Better than what you wear") + 50); x = (a->touch ? u->w / 2 - w / 2 - 20 : u->w - w - 14) + 60 * (1 - smooth01(t * 5)); box_round(u, x, y, w, 36, 6, rgba(24, 19, 32, 0.8f * al)); if (al > 0.9f) item_draw(u, it, f->class_id, x + 4, y + 3, 30, 1); text_shadow(u, FONT_BOLD, x + 41, y + 1, rgb3(item_is_gear(it) ? RARITY_COLORS[it.rarity % RARE_COUNT] : C_PLAIN, al), name); text_shadow(u, FONT_SMALL, x + 41, y + 18, rgba(190, 180, 170, al), item_is_gear(it) ? (item_score(it) > item_score(f->worn[it.kind - ITEM_GEAR]) ? "Better than what you wear" : RARITY_NAMES[it.rarity % RARE_COUNT]) : it.count > 1 ? TextFormat("x%u", it.count) : ""); y -= 41; }
    /* what E does */
    if (!a->near_id && letter_here(a) && !a->panel) { if (prompt_press(a, "Dig here", u->h - (a->touch ? 118 : 172), 0, rgba(24, 19, 32, 0.85f), EMBER)) play_dig(a); }
    else if (!a->near_id && (a->shore || f->fish_state) && !a->panel)
    {
        int bite = f->fish_state == FISH_BITING; F32 yy = u->h - (a->touch ? 118 : 172);
        if (a->scene.rain > 0.5f && !bite) text_mid(u, FONT_SMALL, u->w / 2, yy - 18, rgba(196, 214, 236, 1), "They bite sooner in the rain");
        if (prompt_press(a, bite ? "Pull!" : f->fish_state ? "Reel it in" : "Cast a line", yy, bite ? 2 * sinf(a->time * 40) : 0, bite ? rgba(150, 60, 34, 0.95f) : rgba(24, 19, 32, 0.85f), bite ? EMBER : BRASS)) play_fish(a);
    }
    if (a->near_id && a->panel != PANEL_PERSON) { Actor *q = actor_find(a, a->near_id); if (q) { const char *t = q->t.kind == KIND_PERSON ? TextFormat("Talk to %s", actor_name(q)) : q->t.kind == KIND_CHEST ? q->t.type == CHEST_LAMP ? "Light it: a spark for all, and company" : q->t.type == CHEST_WELL ? TextFormat("Drop %u gold into it", WELL_PRICE * q->t.level) : q->t.type == CHEST_BELL ? "Ring it: everybody whole again" : "Open" : q->t.kind == KIND_STAIR ? "Climb back up" : TextFormat("Gather %s", actor_name(q)); if (prompt_press(a, t, u->h - (a->touch ? 118 : 172) - (f->cast_left ? 34 : 0), 0, rgba(24, 19, 32, 0.85f), BRASS)) play_touch_thing(a, a->near_id); } }
    /* an invitation */
    if (f->invite_from) { static const char *const INVITE_TEXT[4] = { "%s invites you to join", "%s challenges you to a duel", "%s would like to trade", "%s invites you to their lodge" }; F32 w = 340, x = u->w / 2 - w / 2, yy = u->h * 0.4f; board(u, x, yy, w, 92, NULL); text_mid(u, FONT_LARGE, u->w / 2, yy + 14, PAPER, TextFormat(INVITE_TEXT[f->invite_kind & 3u], f->invite)); if (button(u, x + 24, yy + 48, 138, 30, "Accept", 1)) play_order(a, ACT_ACCEPT, 0, 0); if (button(u, x + 178, yy + 48, 138, 30, "Decline", 1)) play_order(a, ACT_DECLINE, 0, 0); }
    /* the end of a descent */
    if (a->result.on && a->result.swift == 2)
    {   /* the last lamp went out */
        F32 w = 340, x = u->w / 2 - w / 2, yy = u->h * 0.3f; U32 held = a->result.depth, best = a->result.par; if (a->result.age > 14) a->result.on = 0; board(u, x, yy, w, 134, NULL); text_mid(u, FONT_TITLE, u->w / 2, yy + 12, EMBER, "The last lamp is out");
        text_mid(u, FONT_LARGE, u->w / 2, yy + 44, PAPER, TextFormat("It stood %u wave%s, %s", held, held == 1u ? "" : "s", clock_text(a->result.seconds))); text_mid(u, FONT_TEXT, u->w / 2, yy + 69, held > best ? GOOD : FAINT, held > best ? best ? TextFormat("Longer than ever: it was %u", best) : "Your first. Now you know how it goes" : best ? TextFormat("Your best stands at %u", best) : "It goes out fast when nobody stands by it");
        text_mid(u, FONT_TEXT, u->w / 2, yy + 90, FAINT, held ? "Open the chest, then climb the stair" : "Climb the stair, and try again"); if (close_button(u, x + w - 34, yy + 4)) a->result.on = 0;
    }
    else if (a->result.on) { F32 w = 340, x = u->w / 2 - w / 2, yy = u->h * 0.3f, t = a->result.age; if (t > 14) a->result.on = 0; board(u, x, yy, w, 134, NULL); text_mid(u, FONT_TITLE, u->w / 2, yy + 12, EMBER, DESCENTS[a->result.descent % DESCENT_COUNT].name); text_mid(u, FONT_LARGE, u->w / 2, yy + 44, PAPER, TextFormat("Depth %u in %s", a->result.depth, clock_text(a->result.seconds))); text_mid(u, FONT_TEXT, u->w / 2, yy + 69, a->result.swift ? GOOD : FAINT, a->result.swift ? TextFormat("Faster than %s: a richer chest", clock_text(a->result.par)) : TextFormat("Under %s earns a richer chest", clock_text(a->result.par))); text_mid(u, FONT_TEXT, u->w / 2, yy + 90, FAINT, "Open the chest, then climb the stair"); if (close_button(u, x + w - 34, yy + 4)) a->result.on = 0; }
    if (!f->health) { Actor *m = self_of(a); F32 t = m ? m->dead : 0; text_mid(u, FONT_HUGE, u->w / 2, u->h * 0.32f, rgba(255, 150, 130, clampf(t, 0, 1)), "You have fallen"); text_mid(u, FONT_LARGE, u->w / 2, u->h * 0.32f + 50, rgba(230, 215, 205, clampf(t - 0.5f, 0, 1)), "Nothing is lost but a little time"); if (f->watch.side) text_mid(u, FONT_LARGE, u->w / 2, u->h * 0.32f + 84, EMBER, TextFormat("Up again in %u", f->watch.rise)); else if (t > 2 && button(u, u->w / 2 - 110, u->h * 0.32f + 88, 220, 40, hold_on(a) ? "Rise. It costs the lamp light" : a->space ? "Rise at the stair" : "Rise at the nearest lamp", 1)) play_order(a, ACT_RELEASE, 0, 0); }
}

static void hud_chat(App *a)
{
    Ui *u = &a->ui; F32 x = 14, y = u->h - 40, al = clampf(a->chat_wake, 0, 1), w = a->touch ? 250 : 330; U32 i, n, lines = a->chatting ? 11 : a->touch ? 4 : 7; if (a->touch) y = u->h * 0.5f; if (!a->touch && u->w < 1150) y -= 74;
    if (a->chatting) { static const char *const TO[6] = { "Everyone", "", "Near", "Everyone", "Company", "Lodge" }; F32 tw; al = 1; if (inside(u, x, y, 62, 24)) { u->taken = 1; if (u->pressed) a->chat_kind = a->chat_kind == SAY_NEAR ? SAY_ALL : a->chat_kind == SAY_ALL || !a->chat_kind ? SAY_PARTY : a->chat_kind == SAY_PARTY && a->frame.lodge.name[0] ? SAY_LODGE : SAY_NEAR; } box_round(u, x, y, w, 24, 5, rgba(20, 16, 28, 0.95f)); box_line(u, x, y, w, 24, 5, 1, BRASS); text_at(u, FONT_SMALL, x + 8, y + 5, EMBER, TO[a->chat_kind ? a->chat_kind : SAY_ALL]); tw = text_width(u, FONT_TEXT, a->chat_text); { const char *p = a->chat_text; while (tw > w - 86 && *p) { p++; tw = text_width(u, FONT_TEXT, p); } text_at(u, FONT_TEXT, x + 70, y + 3, PAPER, p); } if ((int)(a->time * 2) & 1) box(u, x + 72 + tw, y + 4, 1.5f, 16, PAPER); }
    else
    {   /* a bubble: gestures, ready words and friends */
        int over = inside(u, x, y, 38, 26); Color c = over || a->panel == PANEL_PEOPLE ? EMBER : rgba(222, 211, 196, 0.8f); U32 k; box_round(u, x, y, 38, 24, 9, rgba(24, 19, 32, 0.7f)); box_line(u, x, y, 38, 24, 9, 1.2f, c); for (k = 0; k < 3u; k++) disc(u, x + 11 + (F32)k * 8, y + 12, 2, c);
        if (over) { u->taken = 1; if (!a->touch) tip_set(u, x + 60, y - 4, "Talk and friends (O)", NULL, ""); if (u->pressed) panel_toggle(a, PANEL_PEOPLE); }
    }
    if (al <= 0) return;
    y -= 4; if (a->touch) for (i = 0; i < PARTY_MAX - 1u; i++) if (a->frame.mates[i].id) { x += 158; break; }       /* beside the company, not over it */
    for (n = 0; n < lines && n < a->chat_count && n < COUNT_OF(a->chat); n++) { F32 h; const char *t; F32 k; i = (a->chat_count - 1u - n) % COUNT_OF(a->chat); k = a->chatting ? 1 : clampf((26 - a->chat[i].age) / 2, 0, 1) * al; if (k <= 0) continue; t = a->chat[i].who[0] ? TextFormat("%s: %s", a->chat[i].who, a->chat[i].text) : a->chat[i].text; h = text_wrap(u, FONT_TEXT, 0, 0, w - 10, rgba(0, 0, 0, 0), t); y -= h; text_wrap(u, FONT_TEXT, x + 7, y + 1.2f, w - 10, rgba(10, 6, 18, 0.85f * k), t); text_wrap(u, FONT_TEXT, x + 6, y, w - 10, rgb3(a->chat[i].color, k), t); }
}

/* small teachers: each shows until done once */
static void hud_hint(App *a)
{
    static const char *const WORDS[3][9] = {
        { "Hold W to walk. A, S and D work too", "Drag with the mouse to look around. The wheel zooms", "Click Maret Voss, under the golden mark, to walk up and talk", "Click the errand at the right, and you walk to the boars", "Click a boar and press 1. You walk up and strike by yourself", "Red ground is about to hurt. Walk out of it, or roll with Shift", "%u spends the marks above your bar. Build with 1, finish with %u", "Better gear lands in your bag. Press B and click it", "" },
        { "Drag the left side to walk", "Drag the right side to look around", "Tap Maret Voss, under the golden mark, to walk up and talk", "Tap the errand at the right, and you walk to the boars", "Tap a boar, then tap the big button", "Red ground is about to hurt. Walk out of it, or roll", "Button %u spends the marks. Build with the big one, then finish", "Better gear lands in your bag. Tap the bag, then the item", "" },
        { "The left stick walks", "The right stick looks around", "Find Maret Voss, under the golden mark, and press A", "Press the cross down, and you walk to the boars", "Left trigger chooses a foe, X walks up and strikes", "Red ground is about to hurt. Walk out of it, or roll with B", "Button %u spends the marks above your bar. Build with X, then finish", "Better gear lands in your bag. Press the cross left, point and press A", "" } };
    Ui *u = &a->ui; const WireFrame *f = &a->frame; U32 i, h = a->hint, better = 0; const char *t; F32 w; U32 spend = 0; int next = 0; Actor *tg = actor_find(a, a->target); if (h >= 8u || f->level > 4u) return;
    for (i = 0; i < BAG_MAX; i++) if (item_is_gear(f->bag[i]) && item_score(f->bag[i]) > item_score(f->worn[f->bag[i].kind - ITEM_GEAR])) better = 1;
    for (i = 0; i < ABILITY_SLOTS && !spend; i++) if (ABILITIES[f->class_id * ABILITY_SLOTS + i].flags & AF_SPEND) spend = i;
    if (h == 6u && f->class_id != CLASS_CHIMEWRIGHT && f->level < ABILITIES[f->class_id * ABILITY_SLOTS + spend].level) return;
    a->hint_time += a->dt;
    switch (h) { case 0: next = (a->moving && a->hint_time > 1.2f) || a->trip || quest_held(f, 0); break; case 1: next = a->looked > 0 || a->hint_time > 9 || quest_held(f, 0); break; case 2: next = quest_held(f, 0) || quest_was_done(f, 0); break; case 3: next = distance(a->px, a->pz, QUARRY[0][0], QUARRY[0][1]) < 55 || quest_was_done(f, 0) || (foe_is(tg) && quest_wants(f, tg)); break; case 4: next = f->charges > 1u || f->xp > 0 || f->level > 1u; break; case 5: next = a->hint_time > 9; break; case 6: next = a->hint_time > 10; break; case 7: if (!better && a->hint_time > 1) { if (f->level > 1u && quest_was_done(f, 0)) next = 1; else return; } break; default: break; }
    if (next) { a->hint++; a->hint_time = 0; return; } t = WORDS[a->touch ? 1 : a->pad ? 2 : 0][h]; if (h == 6u) t = f->class_id == CLASS_CHIMEWRIGHT ? a->pad ? "Y mends you, or the friend you have chosen" : "2 mends you, or the friend you have chosen" : TextFormat(t, spend + 1u, spend + 1u); w = text_width(u, FONT_LARGE, t) + 40; { F32 y = u->h - (a->touch ? 178 : 216), al = smooth01(a->hint_time * 2); if (a->panel) return; box_round(u, u->w / 2 - w / 2, y, w, 34, 9, rgba(60, 40, 34, 0.88f * al)); box_line(u, u->w / 2 - w / 2, y, w, 34, 9, 1.2f, rgba(255, 190, 100, 0.8f * al)); text_mid(u, FONT_LARGE, u->w / 2, y + 6, rgba(255, 236, 200, al), t); }
}

static void hud_buttons(App *a)
{
    static const U8 WHAT[6][2] = { { PANEL_HERO, MISC_BAG }, { PANEL_TALENTS, MISC_TALENT }, { PANEL_QUESTS, MISC_QUEST }, { PANEL_MAP, MISC_MAP }, { PANEL_DEEDS, MISC_DEED }, { PANEL_MENU, MISC_MENU } }; static const char *const NAMES[6] = { "Bag and gear (B)", "Abilities and talents (N)", "Quests (L)", "Map (M)", "Deeds (P)", "Menu (Esc)" };
    Ui *u = &a->ui; const WireFrame *f = &a->frame; F32 s = a->touch ? 38 : 34, x = u->w - 6 * (s + 5) - 10, y = a->touch ? 8 : u->h - s - 12; U32 i, k; if (a->touch) x = u->w - 6 * (s + 5) - 130;
    for (i = 0; i < 6u; i++) { int over = inside(u, x, y, s, s), mark = 0; if (i == 0) for (k = 0; k < BAG_MAX; k++) if (item_is_gear(f->bag[k]) && item_score(f->bag[k]) > item_score(f->worn[f->bag[k].kind - ITEM_GEAR])) mark = 1; if (i == 1) for (k = 0; k < TALENT_ROWS; k++) if (f->level >= TALENT_LEVEL[k] && !f->talents[k]) mark = 1; if (i == 1 && glow_left(f)) mark = 1; icon_draw(u, ICON_MISC + WHAT[i][1], x, y, s, over ? 1 : 0.85f, 1); slot_frame(u, x, y, s, a->panel == WHAT[i][0] ? EMBER : over ? PAPER : rgba(120, 96, 76, 1)); if (mark) { disc(u, x + s - 4, y + 4, 6 + sinf(a->time * 5), rgba(20, 60, 24, 1)); disc(u, x + s - 4, y + 4, 4.5f, GOOD); } if (over) { u->taken = 1; if (!a->touch) tip_set(u, x + s / 2, y - 4, NAMES[i], NULL, ""); if (u->pressed) panel_toggle(a, WHAT[i][0]); } x += s + 5; }
}

/* ---- thumbs ---- */
typedef struct { F32 x, y, r; U32 what; } Pad;      /* what: 0..7 ability, 8 roll, 9 jump, 10 tonic, 11 next foe, 12 stag */
#define PADS 13u
static void pads_place(const App *a, Pad p[PADS])
{
    F32 w = a->ui.w, h = a->ui.h; static const F32 at[PADS][3] = { { 68, 74, 40 }, { 146, 52, 27 }, { 137, 116, 25 }, { 86, 152, 25 }, { 206, 46, 23 }, { 194, 100, 23 }, { 170, 162, 23 }, { 30, 168, 23 }, { 262, 40, 21 }, { 252, 90, 21 }, { 122, 208, 20 }, { 74, 212, 20 }, { 26, 220, 20 } }; U32 i;
    for (i = 0; i < PADS; i++) { p[i].x = w - at[i][0]; p[i].y = h - at[i][1]; p[i].r = at[i][2]; p[i].what = i; }
}
static void hud_pads(App *a)
{
    Pad p[PADS]; Ui *u = &a->ui; U32 i, k; const WireFrame *f = &a->frame; pads_place(a, p); u->round = 1;
    for (i = 0; i < PADS; i++)
    {
        F32 s = p[i].r * 2.0f, x = p[i].x - s / 2, y = p[i].y - s / 2; int held = 0; for (k = 0; k < 8u; k++) if (a->fingers[k].live && a->fingers[k].role == 10 + (int)i) held = 1; if (i < 8u && f->level < ABILITIES[f->class_id * ABILITY_SLOTS + i].level && i > 3u) continue; if (i == 12u && !f->rides) continue;
        disc(u, p[i].x, p[i].y, p[i].r + 3, rgba(20, 15, 28, 0.55f)); if (i < 8u) ability_slot(a, i, x, y, s, NULL); else if (i == 10u) { U32 n = 0; for (k = 0; k < BAG_MAX; k++) if (f->bag[k].kind == ITEM_TONIC) n += f->bag[k].count; icon_draw(u, ICON_GOODS, x, y, s, n ? 1 : 0.4f, 1); if (f->tonic_wait) sweep(u, x, y, s, (F32)f->tonic_wait / 200); text_right(u, FONT_SMALL, x + s, y + s - 14, PAPER, TextFormat("%u", n)); } else if (i == 11u) { icon_draw(u, ICON_AURA + AURA_MARK, x, y, s, 1, 1); } else { icon_draw(u, ICON_MISC + (i == 8u ? MISC_ROLL : i == 9u ? MISC_JUMP : MISC_STAG), x, y, s, 1, 1); if (i == 8u && a->motion.roll_wait > 0) sweep(u, x, y, s, a->motion.roll_wait / ROLL_WAIT); }
        ring(u, p[i].x, p[i].y, p[i].r + 1, p[i].r + 3, 0, 360, held ? EMBER : rgba(170, 140, 110, 0.8f));
    }
    u->round = 0;
    for (k = 0; k < 8u; k++) if (a->fingers[k].live && a->fingers[k].role == 1) { Finger *q = &a->fingers[k]; ring(u, q->start_x, q->start_y, 46, 49, 0, 360, rgba(240, 226, 200, 0.5f)); disc(u, q->start_x + a->stick_x * 40, q->start_y - a->stick_y * 40, 21, rgba(240, 226, 200, 0.45f)); }
    for (k = 0; k < 8u; k++) if (a->fingers[k].live && a->fingers[k].role == 1) return; ring(u, 86, u->h - 86, 46, 48, 0, 360, rgba(240, 226, 200, 0.25f)); disc(u, 86, u->h - 86, 18, rgba(240, 226, 200, 0.18f));
}
static void play_fingers(App *a)
{
    Ui *u = &a->ui; int n = a->touches, i; U32 k; Pad p[PADS]; F32 look = 0.0085f * a->tune.look_speed * (0.4f + 1.2f * a->settings.turn);
    if (n > 0 && !a->touch) a->touch = 1; if (!a->touch) return; pads_place(a, p); a->stick_x = a->stick_y = 0;
    for (k = 0; k < 8u; k++) if (a->fingers[k].live) { int here = 0; for (i = 0; i < n; i++) if (a->touch_id[i] == a->fingers[k].id) here = 1; if (!here) { Finger *q = &a->fingers[k]; if (q->role == 2 && q->age < 0.3f && fabsf(q->x - q->start_x) + fabsf(q->y - q->start_y) < 12 && !a->panel) { U32 id = actor_under(a, q->x, q->y); Actor *t = actor_find(a, id); if (t && (t->t.kind == KIND_MOB || t->t.kind == KIND_PLAYER)) a->target = id; else if (t) play_touch_thing(a, id); } q->live = 0; } }
    for (i = 0; i < n; i++)
    {
        Vector2 at = a->touch_at[i]; int id = a->touch_id[i]; F32 x = at.x / u->scale, y = at.y / u->scale; Finger *q = NULL; for (k = 0; k < 8u; k++) if (a->fingers[k].live && a->fingers[k].id == id) q = &a->fingers[k];
        if (!q) { for (k = 0; k < 8u; k++) if (!a->fingers[k].live) { q = &a->fingers[k]; break; } if (!q) continue; memset(q, 0, sizeof *q); q->live = 1; q->id = id; q->x = q->start_x = x; q->y = q->start_y = y; q->role = 9; if (!a->panel && !u->taken_last && y > 50) { for (k = 0; k < PADS; k++) if ((x - p[k].x) * (x - p[k].x) + (y - p[k].y) * (y - p[k].y) < (p[k].r + 5) * (p[k].r + 5)) { q->role = 10 + (int)k; if (k < 8u) play_cast(a, k, 1); else if (k == 8u) a->roll_wish = 4; else if (k == 9u) a->jump_held = 1; else if (k == 11u) target_next(a, 0); else if (k == 12u) play_order(a, ACT_RIDE, 0, 0); else { U32 b; for (b = 0; b < BAG_MAX; b++) if (a->frame.bag[b].kind == ITEM_TONIC) { play_order(a, ACT_USE, b, 0); break; } } } if (q->role == 9) q->role = x < u->w * 0.4f && y > u->h * 0.3f ? 1 : 2; } continue; }
        q->age += a->dt; if (q->role == 1) { F32 dx = (x - q->start_x) / 44, dy = -(y - q->start_y) / 44, l = sqrtf(dx * dx + dy * dy); if (l > 1) { if (l > 1.35f) { q->start_x += (x - q->start_x) * (1 - 1.35f / l); q->start_y += (y - q->start_y) * (1 - 1.35f / l); } dx /= l; dy /= l; } a->stick_x = l > 0.18f ? dx : 0; a->stick_y = l > 0.18f ? dy : 0; }
        else if (q->role == 2) { a->cam_yaw = angle_wrap(a->cam_yaw - (x - q->x) * look); a->cam_pitch = clampf(a->cam_pitch + (y - q->y) * look * 0.8f, -0.25f, 1.35f); if (fabsf(x - q->x) + fabsf(y - q->y) > 0.5f) a->looked = 2.0f; } else if (q->role >= 10 && q->role < 18) play_cast(a, (U32)(q->role - 10), 0); q->x = x; q->y = y;
    }
}

/* Three sparks to choose from. They wait quietly until the fight is over. */
static void hud_sparks(App *a)
{
    Ui *u = &a->ui; const WireFrame *f = &a->frame; U32 i; F32 w = a->touch ? 168 : 192, h = 74, x, y = a->touch ? 104 : u->h - (a->near_id ? 262 : 192); static const char *const KEY[SPARK_CHOICES] = { "Z", "X", "C" }, *const CROSS[SPARK_CHOICES] = { "<", "^", ">" };
    a->spark_wait = maxf(0, a->spark_wait - a->dt);
    if (f->spark_waiting > a->spark_seen) sound_play(&a->sound, S_CHIME, 0.7f, 0);
    a->spark_seen = f->spark_waiting; a->spark_open = 0;
    if (!f->spark_waiting || !f->space || f->self_state & ES_DEAD || a->panel) return;
    if (a->touch && a->big_time > 0.4f && !(f->self_state & ES_FIGHT)) return;       /* a small screen has one place for both: the large words first */
    if (f->self_state & ES_FIGHT)
    {
        const char *t = f->spark_waiting > 1u ? TextFormat("%u sparks wait for the end of the fight", f->spark_waiting) : "A spark waits for the end of the fight"; w = text_width(u, FONT_BOLD, t) + 24; x = u->w / 2 - w / 2; y = a->touch ? 104 : u->h - 206;
        box_round(u, x, y, w, 24, 7, rgba(24, 19, 32, 0.75f)); text_mid(u, FONT_BOLD, u->w / 2, y + 3, EMBER, t); return;
    }
    a->spark_open = 1; x = u->w / 2 - (w * 3 + 20) / 2; if (a->touch) x = maxf(8, minf(x, u->w - 320 - (w * 3 + 20))); /* beside what one is here to do */ text_mid(u, FONT_LARGE, x + (w * 3 + 20) / 2, y - 24, EMBER, f->spark_waiting > 1u ? TextFormat("Pick a spark (%u)", f->spark_waiting) : "Pick a spark");
    for (i = 0; i < SPARK_CHOICES; i++, x += w + 10) if (f->spark_offer[i])
    {
        U32 s = (f->spark_offer[i] - 1u) % SPARK_COUNT; int over = inside(u, x, y, w, h); F32 dim = a->spark_wait > 0 ? 0.5f : 1;
        box_round(u, x - 2, y - 1, w + 4, h + 5, 10, rgba(0, 0, 0, 0.3f)); box_round(u, x, y, w, h, 8, over ? rgba(78, 54, 58, 0.97f) : rgba(31, 26, 42, 0.95f)); box_line(u, x + 1, y + 1, w - 2, h - 2, 7, 1.3f, over ? EMBER : BRASS);
        icon_draw(u, ICON_SPARK + s, x + 9, y + 9, 34, dim, 1); slot_frame(u, x + 9, y + 9, 34, rgba(255, 190, 90, 0.9f)); text_shadow(u, FONT_BOLD, x + 52, y + 8, EMBER, SPARKS[s].name); text_wrap(u, FONT_SMALL, x + 52, y + 27, w - 60, PAPER, SPARKS[s].text);
        if (f->sparks[s]) text_shadow(u, FONT_SMALL, x + 10, y + 52, FAINT, TextFormat("have %u", f->sparks[s])); if (!a->touch) { box_round(u, x + w - 24, y - 8, 20, 20, 5, rgba(238, 226, 204, 1)); text_mid(u, FONT_BOLD, x + w - 14, y - 6, INK, a->pad ? CROSS[i] : KEY[i]); }
        if (over) { u->taken = 1; if (u->pressed) play_spark(a, i); }
    }
}

static void hud_draw(App *a)
{
    if (a->space) dig_look(a);
    hud_heads(a); hud_self(a); hud_target(a); hud_map(a); if (a->touch) hud_pads(a); else hud_bar(a); hud_buttons(a); hud_cast(a); hud_chat(a); hud_hint(a); hud_sparks(a); hud_middle(a);
}
