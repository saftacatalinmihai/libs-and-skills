/* panels.h - the larger screens: gear, talents, quests, people, map, deeds, menu, help.
   All of them fit in 860 by 452 points, so they also fit a phone held sideways. */

#define PANEL_H 452.0f
static void panel_trade(App *a);                               /* in together.h */
static void trade_follow(App *a);
static void creel_board(App *a, F32 x, F32 y, F32 w);
static void lampling_board(App *a, F32 x, F32 y, F32 w);
static void watch_board(App *a, F32 x, F32 y, F32 w);
static void lodge_board(App *a, F32 x, F32 y, F32 w);
static void daily_board(App *a, F32 x, F32 y, F32 w);
static void panel_people(App *a);
static F32 panel_x(const App *a, F32 w) { return floorf((a->ui.w - w) / 2); }
static F32 panel_y(const App *a) { return floorf(maxf(8, (a->ui.h - PANEL_H) * 0.42f)); }
static void panel_close(App *a) { a->panel = PANEL_NONE; a->bag_pick = -1; sound_play(&a->sound, S_CLOSE, 0.4f, 0); }

static const char *stat_text(U32 stat, F32 v) { return stat == STAT_MIGHT ? TextFormat("%d Might", (int)(v + 0.5f)) : stat == STAT_VIGOR ? TextFormat("%d Vigor", (int)(v + 0.5f)) : TextFormat("%d %s", (int)(v + 0.5f), STAT_NAMES[stat]); }
/* The words for an item. worn: compare with this one, or an empty item. */
static void item_tip(App *a, Item it, Item worn, F32 x, F32 y, const char *hint)
{
    char name[48], t[512]; U32 n = 0, i; F32 s[STAT_COUNT], o[STAT_COUNT]; const GoodsInfo *g = goods_find(it.kind); U32 class_id = a->frame.class_id; if (!it.kind) return;
    item_name(it, class_id, name, sizeof name); t[0] = 0;
    if (g) { n += (U32)snprintf(t + n, sizeof t - n, "%s", g->text); if (it.kind == ITEM_LETTER) n += (U32)snprintf(t + n, sizeof t - n, "\n\n\"%s\"", letter_text(a->island, it)); }
    else
    {
        item_stats(it, s); item_stats(worn, o); if (it.plus) { char q[48]; text_copy(q, sizeof q, name); snprintf(name, sizeof name, "%.42s +%u", q, it.plus); }
        n += (U32)snprintf(t + n, sizeof t - n, "%s %s, level %u\n", RARITY_NAMES[it.rarity % RARE_COUNT], SLOT_NAMES[it.kind - ITEM_GEAR], it.level);
        for (i = 0; i < STAT_COUNT; i++) { int d = (int)(s[i] + 0.5f) - (int)(o[i] + 0.5f); if (s[i] < 0.5f && (!worn.kind || o[i] < 0.5f)) continue; n += (U32)snprintf(t + n, sizeof t - n, worn.kind && d ? "\n%s  (%+d)" : "\n%s", stat_text(i, s[i]), d); }
        if (item_kindle(it)) n += (U32)snprintf(t + n, sizeof t - n, "\n\n%s: %s", KINDLES[item_kindle(it)].name, KINDLES[item_kindle(it)].text);
        if (worn.kind) { S32 d = (S32)item_score(it) - (S32)item_score(worn); n += (U32)snprintf(t + n, sizeof t - n, d > 0 ? "\n\nBetter than yours by %d" : d < 0 ? "\n\nWorse than yours by %d" : "\n\nAs good as yours", d < 0 ? -d : d); }
    }
    n += (U32)snprintf(t + n, sizeof t - n, "\n\nWorth %u gold", item_price(it) * maxu(1, it.count)); if (hint && n < sizeof t) snprintf(t + n, sizeof t - n, "\n%s", hint);
    tip_set(&a->ui, x, y, name, g ? g->color : RARITY_COLORS[it.rarity % RARE_COUNT], t);
}

/* The bag. mode: 0 wear and use, 1 sell, 2 break. */
static void bag_grid(App *a, F32 x, F32 y, U32 columns, F32 s, U32 mode)
{
    static const Item none; Ui *u = &a->ui; const WireFrame *f = &a->frame; U32 i; F32 step = s + 4; static const char *const HINT[4] = { "Click to use", "Click to sell", "Click to break into glim", "Click to offer it" };
    for (i = 0; i < BAG_MAX; i++)
    {
        F32 px = x + (F32)(i % columns) * step, py = y + (F32)(i / columns) * step; Item it = f->bag[i]; int over = inside(u, px, py, s, s), gear = item_is_gear(it), better = gear && item_score(it) > item_score(f->worn[it.kind - ITEM_GEAR]); int can = mode == 0 ? it.kind && (gear || it.kind < ITEM_BLOOM) : mode == 1 || mode == 3 ? it.kind != 0 : gear;
        box_round(u, px, py, s, s, 4, rgba(16, 13, 24, 0.9f)); item_draw(u, it, f->class_id, px + 1, py + 1, s - 2, can || !it.kind ? 1 : 0.4f); slot_frame(u, px, py, s, a->bag_pick == (int)i ? WHITE : over ? PAPER : gear ? rgb3(RARITY_COLORS[it.rarity % RARE_COUNT], 0.8f) : rgba(84, 70, 70, 1));
        if (better) { Vector2 p = { (px + 10) * u->scale, (py + 3) * u->scale }, l = { (px + 4) * u->scale, (py + 12) * u->scale }, r = { (px + 16) * u->scale, (py + 12) * u->scale }; DrawTriangle(p, l, r, GOOD); }
        if (!it.kind) continue;
        if (over || (a->touch && a->bag_pick == (int)i)) item_tip(a, it, gear ? f->worn[it.kind - ITEM_GEAR] : none, px + s / 2, py, can ? (a->touch ? "Tap again" : gear && mode == 0 ? "Click to wear" : HINT[mode]) : NULL);
        if (over && u->pressed)
        {
            if (a->touch && a->bag_pick != (int)i) { a->bag_pick = (int)i; sound_play(&a->sound, S_CLICK, 0.3f, 0); continue; }
            if (!can) continue; if (mode == 3) { a->market_pick = i + 1u; a->market_price = maxu(1, item_price(it) * it.count * 5u / 2u); a->bag_pick = -1; sound_play(&a->sound, S_CLICK, 0.3f, 0); continue; } if (mode == 0) play_order(a, gear ? ACT_WEAR : ACT_USE, i, 0); else if (mode == 1) play_order(a, ACT_SELL, i, 0); else play_order(a, ACT_BREAK, i, 0); sound_play(&a->sound, mode == 1 ? S_COIN : S_ITEM, 0.6f, 0); a->bag_pick = -1;
        }
    }
}

static void panel_hero(App *a)
{
    static const Item none; Ui *u = &a->ui; const WireFrame *f = &a->frame; F32 w = 800, x = panel_x(a, w), y = panel_y(a), sx, sy; U32 i; const ClassInfo *c = &CLASSES[f->class_id % CLASS_COUNT]; Actor *m = self_of(a);
    board(u, x, y, w, PANEL_H, m ? m->t.name : "Hero"); if (close_button(u, x + w - 38, y + 8)) { panel_close(a); return; }
    text_shadow(u, FONT_TEXT, x + 20, y + 50, rgb3(c->color, 1), TextFormat("Level %u %s", f->level, c->name)); if (f->title && f->title <= DEED_COUNT) text_shadow(u, FONT_TEXT, x + 160, y + 50, FAINT, DEEDS[f->title - 1u].title);
    for (i = 0; i < SLOT_COUNT; i++)
    {
        Item it = f->worn[i]; char name[48]; F32 px = x + 20, py = y + 78 + (F32)i * 46; int over = inside(u, px, py, 330, 42); box_round(u, px, py, 330, 42, 6, rgba(20, 16, 28, over ? 0.95f : 0.6f)); if (it.kind) item_draw(u, it, f->class_id, px + 2, py + 2, 38, 1); else text_mid(u, FONT_SMALL, px + 21, py + 13, FAINT, "-"); slot_frame(u, px + 1, py + 1, 40, it.kind ? rgb3(RARITY_COLORS[it.rarity % RARE_COUNT], 0.9f) : rgba(84, 70, 70, 1));
        item_name(it, f->class_id, name, sizeof name); text_shadow(u, FONT_BOLD, px + 52, py + 3, it.kind ? rgb3(RARITY_COLORS[it.rarity % RARE_COUNT], 1) : FAINT, it.kind ? name : "Nothing"); text_shadow(u, FONT_SMALL, px + 52, py + 22, FAINT, it.kind ? TextFormat("%s, level %u, worth %u", SLOT_NAMES[i], it.level, item_score(it)) : SLOT_NAMES[i]); if (over) { item_tip(a, it, none, px + 165, py, "Click to take off"); if (u->pressed && it.kind) { play_order(a, ACT_UNWEAR, i, 0); sound_play(&a->sound, S_ITEM, 0.5f, 0); } }
    }
    { static const char *const WHY[STAT_COUNT] = { "Raises everything you deal and mend.", "Your health.", "How often a blow lands half again as hard or more.", "Shortens casts, cooldowns and the pause between abilities.", "How much of every blow is turned away.", "How much of the damage you deal returns as health." };
      for (i = 0; i < STAT_COUNT; i++) { F32 px = x + 20 + (F32)(i % 3u) * 112, py = y + 362 + (F32)(i / 3u) * 38; text_shadow(u, FONT_SMALL, px, py, FAINT, i == STAT_VIGOR ? "Health" : STAT_NAMES[i]); text_shadow(u, FONT_LARGE, px, py + 13, PAPER, i < 2u ? TextFormat("%u", f->stats[i]) : TextFormat("%.1f%%", (F32)f->stats[i] / 10)); if (inside(u, px, py, 104, 34)) tip_set(u, px + 50, py, i == STAT_VIGOR ? "Health" : STAT_NAMES[i], NULL, WHY[i]); } }
    sx = x + 372; sy = y + 52; text_shadow(u, FONT_BOLD, sx, sy, PAPER, "Bag"); text_right(u, FONT_BOLD, x + w - 24, sy, rgba(255, 212, 120, 1), TextFormat("%u gold", f->gold)); bag_grid(a, sx, sy + 26, 9, 41, 0);
    { S32 best[SLOT_COUNT]; U32 slot, better = 0; for (slot = 0; slot < SLOT_COUNT; slot++) { U32 top = item_score(f->worn[slot]); for (best[slot] = -1, i = 0; i < BAG_MAX; i++) if (f->bag[i].kind == ITEM_GEAR + slot && item_score(f->bag[i]) > top) { top = item_score(f->bag[i]); best[slot] = (S32)i; } better += best[slot] >= 0; }
      a->wear_wait = maxf(0, a->wear_wait - a->dt);      /* the bag must have answered before the same places are asked for again */
      if (better) { if (button(u, sx, y + 270, 190, 34, better == 1u ? "Wear the better one" : TextFormat("Wear the %u better ones", better), a->wear_wait <= 0)) { for (slot = 0; slot < SLOT_COUNT; slot++) if (best[slot] >= 0) play_order(a, ACT_WEAR, (U32)best[slot], 0); a->wear_wait = 0.8f; a->bag_pick = -1; sound_play(&a->sound, S_ITEM, 0.6f, 0); } text_wrap(u, FONT_SMALL, sx + 202, y + 271, 196, FAINT, "Green arrows mark them. Look first: a kindled power may be worth more than numbers."); }
      else text_wrap(u, FONT_SMALL, sx, y + 274, 400, FAINT, "A green arrow marks what is better than what you wear. Grocers buy the rest, and lampsmiths break it into glim to strengthen what you keep."); }
    { U32 glim = 0, ore = 0, bloom = 0; for (i = 0; i < BAG_MAX; i++) { if (f->bag[i].kind == ITEM_GLIM) glim += f->bag[i].count; if (f->bag[i].kind == ITEM_ORE) ore += f->bag[i].count; if (f->bag[i].kind == ITEM_BLOOM) bloom += f->bag[i].count; } text_shadow(u, FONT_TEXT, sx, y + 322, PAPER, TextFormat("Glim %u     Glass Ore %u     Emberbloom %u", glim, ore, bloom)); }
    text_shadow(u, FONT_BOLD, sx, y + 352, PAPER, "Gear worth"); text_shadow(u, FONT_TITLE, sx, y + 368, EMBER, TextFormat("%u", f->score)); text_wrap(u, FONT_SMALL, sx + 110, y + 356, 290, FAINT, "Deeper descents want more of it. Better gear drops from leaders, chests, beacons and the terrors that roam each land.");
}

/* The light that goes on growing after the last level. */
static void glow_board(App *a, F32 x, F32 y)
{
    static const char *const WHAT[STAT_COUNT] = { "might", "health", "critical", "haste", "ward", "leech" }; Ui *u = &a->ui; const WireFrame *f = &a->frame; U32 i, left = glow_left(f), spent = f->afterglow - left;
    text_shadow(u, FONT_TITLE, x, y, EMBER, TextFormat("Afterglow %u", f->afterglow)); text_right(u, FONT_BOLD, x + 398, y + 10, left ? GOOD : FAINT, left ? TextFormat("%u step%s to spend", left, left == 1u ? "" : "s") : "Every step is spent");
    bar(u, x, y + 38, 398, 7, (F32)f->xp / maxf(1, (F32)f->xp_next), 0, rgba(176, 130, 240, 1));
    for (i = 0; i < STAT_COUNT; i++)
    {
        F32 py = y + 54 + (F32)i * 42; U32 n = f->glow[i]; box_round(u, x, py, 398, 38, 6, rgba(20, 16, 28, 0.65f)); text_shadow(u, FONT_BOLD, x + 10, py + 3, PAPER, STAT_NAMES[i]);
        text_shadow(u, FONT_SMALL, x + 10, py + 20, FAINT, TextFormat("+%.1f%% %s", (double)(GLOW_WORTH[i] * (F32)n * 100), WHAT[i])); bar(u, x + 130, py + 15, 120, 8, (F32)n / GLOW_CAP, 0, EMBER); text_mid(u, FONT_BOLD, x + 274, py + 9, n ? PAPER : FAINT, TextFormat("%u", n));
        if (button(u, x + 300, py + 5, 40, 28, "+1", left && n < GLOW_CAP)) { play_order(a, ACT_GLOW, i, 1); sound_play(&a->sound, S_CLICK, 0.5f, 0); } if (button(u, x + 346, py + 5, 46, 28, "+10", left && n < GLOW_CAP)) { play_order(a, ACT_GLOW, i, 10); sound_play(&a->sound, S_CLICK, 0.5f, 0); }
    }
    text_wrap(u, FONT_SMALL, x, y + 312, 270, FAINT, "All that taught you before still does. Each step wants a little more, and leaves four glim behind."); if (button(u, x + 288, y + 314, 110, 28, "Take all back", spent > 0)) play_order(a, ACT_GLOW, 255, 0);
}
static void panel_talents(App *a)
{
    Ui *u = &a->ui; const WireFrame *f = &a->frame; F32 w = 850, x = panel_x(a, w), y = panel_y(a); U32 i, k; const ClassInfo *c = &CLASSES[f->class_id % CLASS_COUNT];
    board(u, x, y, w, PANEL_H, "Abilities and talents"); if (close_button(u, x + w - 38, y + 8)) { panel_close(a); return; }
    text_wrap(u, FONT_SMALL, x + 20, y + 50, 380, FAINT, TextFormat("Builders give %s, up to five. Finishers spend them all, so save up.", c->charge));
    for (i = 0; i < ABILITY_SLOTS; i++) { U32 q = f->class_id * ABILITY_SLOTS + i; const AbilityInfo *b = &ABILITIES[q]; F32 py = y + 84 + (F32)i * 45; int known = f->level >= b->level, over = inside(u, x + 18, py, 390, 42); box_round(u, x + 18, py, 390, 42, 6, rgba(20, 16, 28, over ? 0.95f : 0.55f)); icon_draw(u, q, x + 21, py + 3, 36, known ? 1 : 0.3f, 1); slot_frame(u, x + 21, py + 3, 36, rgba(120, 96, 76, 1)); text_shadow(u, FONT_BOLD, x + 68, py + 3, known ? PAPER : FAINT, TextFormat("%u  %s", i + 1u, b->name)); text_right(u, FONT_SMALL, x + 400, py + 5, known ? FAINT : EMBER, known ? (b->flags & AF_BUILD ? "builds" : b->flags & AF_SPEND ? "finishes" : "") : TextFormat("level %u", b->level)); text_shadow(u, FONT_SMALL, x + 68, py + 22, rgba(190, 180, 170, known ? 1 : 0.6f), b->text); if (over && !a->touch) tip_set(u, x + 420, py + 60, b->name, c->color, ability_text(a, q)); }
    if (f->level >= LEVEL_MAX) { if (tab(u, x + 430, y + 13, 90, "Talents", !a->show_glow)) a->show_glow = 0; if (tab(u, x + 526, y + 13, 100, "Afterglow", a->show_glow)) a->show_glow = 1; if (a->show_glow) { glow_board(a, x + 430, y + 56); return; } }
    for (i = 0; i < TALENT_ROWS; i++)
    {
        F32 py = y + 54 + (F32)i * 93; int open = f->level >= TALENT_LEVEL[i]; text_shadow(u, FONT_BOLD, x + 430, py, open ? EMBER : FAINT, open ? (f->talents[i] ? TextFormat("Level %u", TALENT_LEVEL[i]) : TextFormat("Level %u: choose one", TALENT_LEVEL[i])) : TextFormat("Opens at level %u", TALENT_LEVEL[i]));
        for (k = 0; k < TALENT_CHOICES; k++) { const TalentInfo *t = &TALENTS[f->class_id % CLASS_COUNT][i][k]; F32 px = x + 426 + (F32)k * 137, ph = 70, pw = 133; int on = f->talents[i] == k + 1u, over = open && inside(u, px, py + 20, pw, ph); box_round(u, px, py + 20, pw, ph, 7, on ? rgba(112, 72, 50, 1) : over ? rgba(70, 54, 62, 1) : rgba(24, 19, 32, 0.8f)); box_line(u, px, py + 20, pw, ph, 7, on ? 2 : 1, on ? EMBER : rgba(120, 96, 76, open ? 1 : 0.4f)); text_shadow(u, FONT_BOLD, px + 8, py + 24, open ? PAPER : FAINT, t->name); text_wrap(u, FONT_SMALL, px + 8, py + 43, pw - 13, rgba(190, 180, 170, open ? 1 : 0.6f), t->text); if (over && u->pressed && !on) { play_order(a, ACT_TALENT, i, k); } }
    }
    text_shadow(u, FONT_SMALL, x + 430, y + PANEL_H - 26, FAINT, "Change your mind whenever you are not fighting.");
}

static void quest_reward(App *a, U32 id, F32 x, F32 y)
{
    Ui *u = &a->ui; const QuestInfo *q = &QUESTS[id]; U32 xp = level_xp(minu(q->level, a->frame.level)) * q->xp_percent / 100u; text_shadow(u, FONT_BOLD, x, y, EMBER, "Reward"); text_shadow(u, FONT_TEXT, x + 66, y, PAPER, q->gold ? TextFormat("%u experience, %u gold", xp, q->gold) : TextFormat("%u experience", xp)); if (q->reward_slot != NO_ITEM) text_shadow(u, FONT_TEXT, x + 66, y + 19, rgb3(RARITY_COLORS[q->reward_rarity], 1), TextFormat("%s %s", RARITY_NAMES[q->reward_rarity], SLOT_NAMES[q->reward_slot])); if (id == QUEST_STAG) text_shadow(u, FONT_TEXT, x + 66, y + 19, GOOD, "A lantern stag of your own");
}
static const char *bounty_text(const Bounty *b)
{
    switch (b->kind) { case GOAL_KILL: return TextFormat("Defeat %s", MOBS[b->target % MOB_COUNT].name); case GOAL_GATHER: return b->target == ITEM_BLOOM ? "Pick Emberbloom" : "Mine Glass Ore"; case GOAL_BEACON: return "Hold any beacon in a Hushtide"; default: return "Finish any descent"; }
}
static void panel_quests(App *a)
{
    Ui *u = &a->ui; const WireFrame *f = &a->frame; F32 w = 780, x = panel_x(a, w), y = panel_y(a), py = y + 54; U32 i, n = 0, done = 0; board(u, x, y, w, PANEL_H, "Quests"); if (close_button(u, x + w - 38, y + 8)) { panel_close(a); return; }
    for (i = 0; i < QUEST_COUNT; i++) done += (U32)quest_was_done(f, i); text_right(u, FONT_SMALL, x + w - 48, y + 18, FAINT, TextFormat("%u of %u done", done, QUEST_COUNT));
    for (i = 0; i < QUEST_SLOTS; i++) if (f->quests[i].id) { const QuestInfo *q = &QUESTS[(f->quests[i].id - 1u) % QUEST_COUNT]; int on, over = inside(u, x + 16, py, 270, 30); if (!a->quest_open || !quest_held(f, a->quest_open - 1u)) a->quest_open = f->quests[i].id; on = a->quest_open == f->quests[i].id; box_round(u, x + 16, py, 270, 30, 5, on ? rgba(104, 72, 56, 1) : over ? rgba(66, 52, 60, 1) : rgba(24, 19, 32, 0.6f)); text_shadow(u, FONT_BOLD, x + 26, py + 6, f->quests[i].state & QS_READY ? rgba(255, 220, 110, 1) : PAPER, q->name); if (q->count > 1) text_right(u, FONT_SMALL, x + 278, py + 8, FAINT, TextFormat("%u/%u", f->quests[i].count, q->count)); if (over && u->pressed) { a->quest_open = f->quests[i].id; sound_play(&a->sound, S_CLICK, 0.3f, 0); } py += 33; n++; }
    if (!n) text_wrap(u, FONT_TEXT, x + 20, py, 260, FAINT, "Nothing yet. Look for a golden mark over somebody's head, or on the small map.");
    if (n && a->quest_open)
    {
        U32 id = a->quest_open - 1u; const QuestInfo *q = &QUESTS[id]; const WireQuest *h = quest_held(f, id); F32 px = x + 310, py2 = y + 56; if (h) { text_shadow(u, FONT_TITLE, px, py2, EMBER, q->name); py2 += 36; py2 += text_wrap(u, FONT_TEXT, px, py2, 440, PAPER, q->offer) + 10; text_shadow(u, FONT_BOLD, px, py2, EMBER, "To do"); py2 += 20; py2 += text_wrap(u, FONT_TEXT, px, py2, 440, h->state & QS_READY ? GOOD : PAPER, h->state & QS_READY ? TextFormat("Go to %s, %s", PEOPLE[q->taker].name, PLACES[PEOPLE[q->taker].place].name) : TextFormat("%s: %u/%u", q->task, h->count, q->count)) + 10; quest_reward(a, id, px, py2); if (button(u, px, y + PANEL_H - 50, 120, 30, a->leave_ask ? "Really?" : "Give it up", 1)) { if (a->leave_ask) { play_order(a, ACT_QUEST_DROP, id, 0); a->quest_open = 0; a->leave_ask = 0; } else a->leave_ask = 1; } if (button(u, px + 132, y + PANEL_H - 50, 120, 30, "Show on map", 1)) panel_toggle(a, PANEL_MAP); if (button(u, px + 264, y + PANEL_H - 50, 110, 30, "Walk there", !a->space)) { trip_begin(a, TRIP_QUEST, id, 0, 0); panel_close(a); } }
    }
    for (i = 0, n = 0; i < BOUNTY_SLOTS; i++) if (f->bounties[i].need) { const Bounty *b = &f->bounties[i]; F32 by = y + PANEL_H - 20 - 24 * (F32)(BOUNTY_SLOTS - i); if (!n++) text_shadow(u, FONT_BOLD, x + 20, by - 22, EMBER, "Bounties"); text_shadow(u, FONT_SMALL, x + 20, by, PAPER, bounty_text(b)); text_right(u, FONT_SMALL, x + 280, by, FAINT, TextFormat("%u/%u", b->count, b->need)); }
}

static void panel_map(App *a)
{
    Ui *u = &a->ui; const WireFrame *f = &a->frame; F32 s = 424, w = s + 300, x = panel_x(a, w), y = panel_y(a), mx = x + 14, my = y + 14, k = s / ISLAND_SIZE, py; U32 i; board(u, x, y, w, PANEL_H, NULL); if (close_button(u, x + w - 38, y + 8)) { panel_close(a); return; }
    if (a->space)
    {
        const Dig *d = &a->scene.dig; F32 c = s / DIG_N; U32 z, q; box(u, mx, my, s, s, rgba(20, 16, 28, 1)); for (z = 0; z < DIG_N; z++) for (q = 0; q < DIG_N; q++) if (d->open[z][q] && (a->seen[z][q] || !f->depth)) box(u, mx + (F32)q * c, my + (F32)z * c, c + 0.3f, c + 0.3f, rgba(150, 134, 124, 1)); for (i = 0; i < d->room_count; i++) if (a->seen[d->rooms[i].z + d->rooms[i].h / 2u][d->rooms[i].x + d->rooms[i].w / 2u]) { F32 px = mx + room_x(&d->rooms[i]) / DIG_CELL * c, pz = my + room_z(&d->rooms[i]) / DIG_CELL * c; if (d->rooms[i].kind == ROOM_LEADER || d->rooms[i].kind == ROOM_END) { disc(u, px, pz, 7, f->depth ? rgba(200, 50, 40, 1) : rgb3(WATCH_COLORS[f->watch.owner[(i + WATCH_LAMPS - WATCH_ROOM) % WATCH_LAMPS] % 3u], 1)); disc(u, px, pz, 3, f->depth ? PAPER : INK); } }
        map_arrow(u, mx + a->px / DIG_CELL * c, my + a->pz / DIG_CELL * c, a->face, 9, INK); map_arrow(u, mx + a->px / DIG_CELL * c, my + a->pz / DIG_CELL * c, a->face, 7, EMBER); text_shadow(u, FONT_TITLE, mx + s + 16, y + 40, EMBER, f->depth == DIG_HOLD ? "The last lamp" : f->depth ? TextFormat("Depth %u", f->depth) : "The long watch"); if (f->depth == DIG_HOLD) { disc(u, mx + 24 * c, my + 24 * c, 7, INK); disc(u, mx + 24 * c, my + 24 * c, 5, EMBER); text_wrap(u, FONT_TEXT, mx + s + 16, y + 74, 250, PAPER, TextFormat("The lamp stands in the middle. This wave comes %s.\n\nThey walk to the lamp and turn on whoever hurts them. A small light beside a foe says that it wants the lamp. A beaten wave gives some light back, every second one gives a spark, and every fifth has a leader. From the fourth on, omens bend some of them. A Bulwark who stands close shields the lamp. Rising again costs the lamp an eighth of its light.", hold_gates_text(f->omens[0]))); return; } if (!f->depth) { text_wrap(u, FONT_TEXT, mx + s + 16, y + 74, 250, PAPER, "Three lamps, a camp at either end. A lamp shows the colour of the side that has it."); return; } text_wrap(u, FONT_TEXT, mx + s + 16, y + 74, 250, PAPER, "Red marks are leaders. The last of them seals the chest. The map only knows the rooms you have seen."); return;
    }
    DrawTexturePro(u->map, (Rectangle){ 0, 0, MAP_SIZE, MAP_SIZE }, (Rectangle){ mx * u->scale, my * u->scale, s * u->scale, s * u->scale }, (Vector2){ 0, 0 }, 0, WHITE); box_line(u, mx - 1, my - 1, s + 2, s + 2, 2, 1.5f, BRASS);
    for (i = 0; i < ZONE_COUNT; i++) { static const F32 aside[ZONE_COUNT][2] = { { 110, 10 }, { -60, 60 }, { -30, 80 }, { 20, 150 }, { -10, 40 } }; F32 px = mx + (ZONES[i].x + aside[i][0]) * k, pz = my + (ZONES[i].z + aside[i][1]) * k; Color c = ZONES[i].level_lo > f->level + 2u ? rgba(255, 160, 140, 0.95f) : rgba(255, 240, 210, 0.95f); text_mid(u, FONT_BOLD, px, pz - 30, c, ZONES[i].name); text_mid(u, FONT_SMALL, px, pz - 13, c, TextFormat("%u to %u", ZONES[i].level_lo, ZONES[i].level_hi)); }
    for (i = 0; i < PLACE_COUNT; i++)
    {
        const PlaceInfo *p = &PLACES[i]; F32 px = mx + p->x * k, pz = my + p->z * k; Color c = p->kind == PLACE_BEACON ? (f->flames[p->zone] ? EMBER : rgba(130, 126, 136, 1)) : p->kind == PLACE_TOWN || p->kind == PLACE_CAMP ? rgba(240, 226, 200, 1) : p->kind == PLACE_DESCENT || p->kind == PLACE_TOWER ? rgba(196, 150, 250, 1) : rgba(190, 110, 96, 1); if (p->kind == PLACE_BEACON) { disc(u, px, pz, 5.5f, INK); disc(u, px, pz, 4, c); } else { box(u, px - 5, pz - 5, 10, 10, INK); box(u, px - 3.5f, pz - 3.5f, 7, 7, c); }
        if (inside(u, px - 8, pz - 8, 16, 16)) tip_set(u, px, pz - 6, p->name, NULL, p->kind == PLACE_BEACON ? (f->flames[p->zone] ? "Burning. Its land gives a quarter more experience." : "Out. Hold it through the next Hushtide to light it.") : p->kind == PLACE_TOWN ? "Everything you need, and Pell" : p->kind == PLACE_CAMP ? "A camp with a smith and a grocer" : p->kind == PLACE_DESCENT || p->kind == PLACE_TOWER ? "A descent: a dungeon dug anew each time" : "Somebody unpleasant lives here");
    }
    for (i = 0; i < PERSON_COUNT; i++) { U32 m = person_mark(f, i); F32 wx, wz; if (!m) continue; person_place(i, &wx, &wz); quest_glyph(u, mx + wx * k, my + wz * k - 9, 0.75f, m); if (inside(u, mx + wx * k - 8, my + wz * k - 18, 16, 18)) tip_set(u, mx + wx * k, my + wz * k - 14, PEOPLE[i].name, NULL, m == 3 ? "Waits for your report" : m == 2 ? "Has work, a little above you" : "Has work for you"); }
    for (i = 0; i < QUEST_SLOTS; i++) if (f->quests[i].id && !(f->quests[i].state & QS_READY)) { F32 wx, wz; if (quest_spot(a, f->quests[i].id - 1u, &wx, &wz)) { F32 r = 8 + sinf(a->time * 3); ring(u, mx + wx * k, my + wz * k, r - 2.2f, r, 0, 360, rgba(255, 236, 170, 1)); if (inside(u, mx + wx * k - 9, my + wz * k - 9, 18, 18)) tip_set(u, mx + wx * k, my + wz * k - 8, QUESTS[f->quests[i].id - 1u].name, NULL, QUESTS[f->quests[i].id - 1u].task); } }
    for (i = 0; i < ZONE_COUNT; i++) if (f->terrors[i].alive) { static const U8 WHO[ZONE_COUNT] = { MOB_OLD_BRISTLE, MOB_QUEEN_MOTH, MOB_CAPTAIN, MOB_SEXTON, MOB_KILN }; F32 px = mx + place_unwire(f->terrors[i].x) * k, pz = my + place_unwire(f->terrors[i].z) * k; disc(u, px, pz, 8, rgba(130, 20, 30, 0.95f)); disc(u, px - 2.6f, pz - 1, 1.6f, PAPER); disc(u, px + 2.6f, pz - 1, 1.6f, PAPER); box(u, px - 2.5f, pz + 2.5f, 5, 1.4f, PAPER); if (inside(u, px - 9, pz - 9, 18, 18)) tip_set(u, px, pz - 8, MOBS[WHO[i]].name, RARITY_COLORS[RARE_RADIANT], "A roaming terror. Bring friends, or a lot of patience. Everyone who helps is rewarded."); }
    for (i = 0; i < PARTY_MAX - 1u; i++) if (f->mates[i].id && f->mates[i].space_same) disc(u, mx + place_unwire(f->mates[i].x) * k, my + place_unwire(f->mates[i].z) * k, 3.5f, rgba(130, 200, 255, 1));
    if (a->letter_slot) { F32 r = LETTER_CIRCLE * k, lx = mx + a->circle_x * k, ly = my + a->circle_z * k; disc(u, lx, ly, r, rgba(250, 226, 160, 0.25f)); ring(u, lx, ly, r - 1.8f, r, 0, 360, rgba(250, 226, 160, 1)); if (inside(u, lx - r, ly - r, r * 2, r * 2)) tip_set(u, lx, ly - r, "A keeper's letter", NULL, "Something is buried in this circle"); }
    if (inside(u, mx, my, s, s)) { u->taken = 1; if (u->pressed) { trip_begin(a, TRIP_POINT, 0, clampf((u->mx - mx) / k, 20, ISLAND_SIZE - 20), clampf((u->my - my) / k, 20, ISLAND_SIZE - 20)); panel_close(a); } }
    if (a->trip) { F32 wx, wz, near; if (trip_spot(a, &wx, &wz, &near)) { ring(u, mx + wx * k, my + wz * k, 3, 5, 0, 360, GOOD); ring(u, mx + wx * k, my + wz * k, 8, 9.5f, 0, 360, GOOD); } }
    map_arrow(u, mx + a->px * k, my + a->pz * k, a->face, 10, INK); map_arrow(u, mx + a->px * k, my + a->pz * k, a->face, 7.5f, WHITE);
    py = y + 40; { F32 qx = mx + s + 18; text_shadow(u, FONT_TITLE, qx, py, EMBER, "The Island"); text_right(u, FONT_SMALL, qx + 246, py + 14, FAINT, a->touch ? "Tap to walk there" : "Click to walk there"); py += 36;
        for (i = 0; i < ZONE_COUNT; i++) { disc(u, qx + 6, py + 9, 5, f->flames[i] ? EMBER : rgba(100, 96, 106, 1)); text_shadow(u, FONT_BOLD, qx + 20, py, PAPER, ZONES[i].name); text_shadow(u, FONT_SMALL, qx + 20, py + 17, FAINT, f->flames[i] ? "Beacon burning: +25% experience" : "Beacon out"); py += 37; }
        py += 4; text_shadow(u, FONT_BOLD, qx, py, rgba(226, 234, 250, 1), f->tide == TIDE_CALM ? TextFormat("Next Hushtide in %s", clock_text(f->tide_seconds)) : f->tide == TIDE_WARNING ? "The Hush is coming" : "Hushtide"); py += 20; py += text_wrap(u, FONT_SMALL, qx, py, 252, FAINT, "Fog walks in from the sea and tries to put the beacons out. Stand by one and keep it alive: glim, experience and a chance at bright gear.") + 8;
        disc(u, qx + 6, py + 8, 6, rgba(130, 20, 30, 1)); text_shadow(u, FONT_SMALL, qx + 20, py, FAINT, "a terror, seen from afar"); py += 18; box(u, qx + 2, py + 4, 8, 8, rgba(196, 150, 250, 1)); text_shadow(u, FONT_SMALL, qx + 20, py, FAINT, "a descent"); py += 18; quest_glyph(u, qx + 6, py + 9, 0.6f, 1); text_shadow(u, FONT_SMALL, qx + 20, py, FAINT, "somebody with work"); }
}

static void panel_deeds(App *a)
{
    Ui *u = &a->ui; const WireFrame *f = &a->frame; F32 w = 850, x = panel_x(a, w), y = panel_y(a); U32 i; static const char *const TITLES[7] = { "Deeds", "The deepest", "Dark of the day", "Lodge", "Creel", "Watch", "Lamplings" }, *const TABS[7] = { "Deeds", "Records", "Today", "Lodge", "Creel", "Watch", "Lamplings" }; if (a->tab > 6u) a->tab = 0; board(u, x, y, w, PANEL_H, TITLES[a->tab]); if (close_button(u, x + w - 38, y + 8)) { panel_close(a); return; }
    for (i = 0; i < 7u; i++) if (tab(u, x + 246 + (F32)i * 80, y + 13, 76, TABS[i], a->tab == i)) { a->tab = i; a->send_away = 0; a->leave_ask = 0; sound_play(&a->sound, S_CLICK, 0.3f, 0); }
    if (a->tab == 2u) { daily_board(a, x + 24, y + 56, w - 48); return; }
    if (a->tab == 4u) { creel_board(a, x + 24, y + 56, w - 48); return; }
    if (a->tab == 6u) { lampling_board(a, x + 24, y + 56, w - 48); return; }
    if (a->tab == 5u) { watch_board(a, x + 24, y + 56, w - 48); return; }
    if (a->tab == 3u) { lodge_board(a, x + 24, y + 56, w - 48); return; }
    if (a->tab)
    {
        if (tab(u, x + w - 262, y + 48, 116, "Descents", !a->records_of)) a->records_of = 0; if (tab(u, x + w - 142, y + 48, 122, "The last lamp", a->records_of)) a->records_of = 1; text_shadow(u, FONT_TEXT, x + 22, y + 52, FAINT, a->records_of ? "Who kept the last lamp burning longest on this world" : "Who has been furthest down on this world, and how fast"); for (i = 0; i < RECORDS_MAX; i++) { const WireRecord *r = a->records_of ? &f->hold_records[i] : &f->records[i]; F32 py = y + 82 + (F32)i * 42; box_round(u, x + 20, py, w - 40, 38, 6, rgba(20, 16, 28, 0.6f)); text_shadow(u, FONT_TITLE, x + 34, py + 4, i < 3u ? EMBER : FAINT, TextFormat("%u", i + 1u)); if (!r->name[0]) { text_shadow(u, FONT_TEXT, x + 80, py + 9, FAINT, "Nobody yet"); continue; } text_shadow(u, FONT_LARGE, x + 80, py + 7, rgb3(CLASSES[r->class_id % CLASS_COUNT].color, 1), r->name); text_shadow(u, FONT_TEXT, x + 280, py + 9, PAPER, a->records_of ? CLASSES[r->class_id % CLASS_COUNT].name : DESCENTS[r->descent % DESCENT_COUNT].name); text_shadow(u, FONT_LARGE, x + 520, py + 7, EMBER, a->records_of ? TextFormat("%u wave%s", r->depth, r->depth == 1u ? "" : "s") : TextFormat("Depth %u", r->depth)); text_right(u, FONT_TEXT, x + w - 40, py + 9, PAPER, clock_text(r->seconds)); } return;
    }
    for (i = 0; i < DEED_COUNT; i++)
    {
        const DeedInfo *d = &DEEDS[i]; F32 px = x + 18 + (F32)(i % 3u) * 273, py = y + 52 + (F32)(i / 3u) * 35.8f; int have = (int)(f->deeds >> i & 1u), over = inside(u, px, py, 268, 34), worn = f->title == i + 1u; box_round(u, px, py, 268, 34, 6, worn ? rgba(112, 72, 50, 1) : have ? rgba(58, 44, 56, 0.95f) : rgba(20, 16, 28, 0.5f)); icon_draw(u, ICON_MISC + MISC_DEED, px + 5, py + 3, 28, have ? 1 : 0.25f, 1); text_shadow(u, FONT_BOLD, px + 42, py - 1, have ? rgba(255, 220, 150, 1) : FAINT, d->name); text_shadow(u, FONT_SMALL, px + 42, py + 16, rgba(190, 180, 170, have ? 1 : 0.6f), d->text);
        if (d->title[0] && over) { tip_set(u, px + 134, py, d->name, C_VIOLET, have ? (worn ? TextFormat("You are known as \"%s\". Click to drop it", d->title) : TextFormat("Click to be known as \"%s\"", d->title)) : TextFormat("Earns the title \"%s\"", d->title)); if (have && u->pressed) play_order(a, ACT_TITLE, worn ? 0 : i + 1u, 0); }
    }
}

static void panel_help(App *a)
{
    static const char *const ROWS[][2] = { { "W A S D", "Walk" }, { "Mouse drag, wheel", "Look around, zoom" }, { "Space, Shift", "Jump, roll out of trouble" }, { "1 to 8", "Abilities. Hold to repeat" }, { "R, or right click a foe", "Keep striking with 1" }, { "Tab, click", "Choose a foe" }, { "E, or click it", "Talk, gather, open, climb" }, { "Q", "Drink a tonic" }, { "G, or click an errand", "Walk there by yourself" }, { "H", "Ride your stag" }, { "B  N  L  M  P", "Bag, talents, quests, map, deeds" }, { "Enter, O", "Talk. /p to your company. Friends" }, { "V", "Hide everything on the glass" } },
        *const PAD[][2] = { { "Left stick", "Walk. In panels: point" }, { "Right stick", "Look around. Press: closer, further" }, { "X  Y  RB  RT", "Abilities 1 to 4" }, { "with LB held", "Abilities 5 to 8" }, { "LT", "Choose a foe" }, { "A", "Talk, gather, open, or jump" }, { "B", "Roll out of trouble. Close a panel" }, { "LB and A", "Drink a tonic" }, { "LB and B", "Ride your stag" }, { "Cross down", "Walk to your errand" }, { "Cross left, up, right", "Bag, talents, quests" }, { "Back, Start", "Map, menu" }, { "Press left stick", "Keep walking" } },
        *const TOUCH[][2] = { { "Drag on the left", "Walk" }, { "Drag on the right", "Look around" }, { "The big button", "Strike. Walks up to the foe" }, { "The rings around it", "Other abilities. Hold to repeat" }, { "Curled arrow", "Roll out of trouble" }, { "Arrow up", "Jump" }, { "Tap a foe", "Choose it. The violet ring: the next" }, { "Tap a person, a thing", "Walk up, talk, gather, open" }, { "Tap an errand", "Walk there by yourself" }, { "Red flask", "Drink a tonic" }, { "Stag", "Ride, once you have one" }, { "Three dots", "Talk, gestures, friends" }, { "Buttons at the top", "Bag, talents, quests, map, deeds" } };
    CHECK_SIZE(help_rows_match, COUNT_OF(ROWS) == COUNT_OF(PAD) && COUNT_OF(ROWS) == COUNT_OF(TOUCH));
    const char *const (*rows)[2] = a->pad ? PAD : a->touch ? TOUCH : ROWS;
    Ui *u = &a->ui; F32 w = 760, x = panel_x(a, w), y = panel_y(a), py; U32 i; board(u, x, y, w, PANEL_H, "How it goes"); if (close_button(u, x + w - 38, y + 8)) { panel_close(a); return; }
    for (i = 0; i < COUNT_OF(ROWS); i++) { text_shadow(u, FONT_BOLD, x + 22, y + 54 + (F32)i * 29, EMBER, rows[i][0]); text_shadow(u, FONT_TEXT, x + 196, y + 54 + (F32)i * 29, PAPER, rows[i][1]); }
    py = y + 56; { static const char *const TALK[] = { "Red ground is a warning. It fills, then it hurts. Walk out or roll: rolling dodges everything for a moment.", "Fight with a rhythm: build with some abilities, then finish with others when the five marks above the bar are lit.", "Every ten minutes or so the Hush comes in from the sea. Beacons that stay lit make their whole land give more experience.", "Descents are dug anew each time and go deeper for as long as you do. Keepers will lend you companions, so you need nobody else, though somebody else is more fun.", "Falling costs nothing but the walk." }; for (i = 0; i < COUNT_OF(TALK); i++) py += text_wrap(u, FONT_TEXT, x + 456, py, 284, PAPER, TALK[i]) + 11; }
}

static void panel_menu(App *a)
{
    Ui *u = &a->ui; F32 w = 420, x = panel_x(a, w), y = panel_y(a), py = y + 58; Settings *s = &a->settings; F32 v; board(u, x, y, w, 400, "Menu"); if (close_button(u, x + w - 38, y + 8)) { panel_close(a); return; }
    #define ROW(label, field, lo, hi) text_shadow(u, FONT_BOLD, x + 24, py, PAPER, label); v = slider(u, x + 180, py + 3, 210, (s->field - lo) / (hi - lo)); if (fabsf(v - (s->field - lo) / (hi - lo)) > 0.001f) { s->field = lo + v * (hi - lo); a->save_settings = 1; } py += 34;
    ROW("Sound", sound, 0, 1) ROW("Music", music, 0, 1) ROW("Turning speed", turn, 0, 1)
    #undef ROW
    text_shadow(u, FONT_BOLD, x + 24, py, PAPER, "Size of the letters"); { static const F32 SIZE[4] = { 0.85f, 1.0f, 1.15f, 1.3f }; static const char *const NAME[4] = { "Small", "Normal", "Large", "Huge" }; U32 i; for (i = 0; i < 4u; i++) if (tab(u, x + 180 + (F32)i * 54, py - 3, 51, NAME[i], fabsf(s->scale - SIZE[i]) < 0.02f)) { s->scale = SIZE[i]; a->save_settings = 1; } } py += 34;
    text_shadow(u, FONT_BOLD, x + 24, py, PAPER, "Pictures"); { static const char *const NAME[3] = { "Fast", "Good", "Finest" }; U32 i, now = s->flags & 3u; for (i = 0; i < 3u; i++) if (tab(u, x + 180 + (F32)i * 72, py - 3, 69, NAME[i], now == i)) { s->flags = (s->flags & ~3u) | i; a->unchosen = 0; a->save_settings = 1; } } py += 34;
    text_shadow(u, FONT_BOLD, x + 24, py, PAPER, "Blows shake the view"); if (tab(u, x + 180, py - 3, 105, "Yes", !(s->flags & SET_STEADY))) { s->flags &= ~SET_STEADY; a->save_settings = 1; } if (tab(u, x + 288, py - 3, 105, "No", (s->flags & SET_STEADY) != 0)) { s->flags |= SET_STEADY; a->save_settings = 1; } py += 42;
    if (button(u, x + 24, py, w / 2 - 28, 36, "How it goes", 1)) panel_toggle(a, PANEL_HELP); if (button(u, x + w / 2 + 4, py, w / 2 - 28, 36, "Talk and friends", 1)) panel_toggle(a, PANEL_PEOPLE); py += 44; if (button(u, x + 24, py, w / 2 - 28, 36, "Back to the island", 1)) panel_close(a); if (button(u, x + w / 2 + 4, py, w / 2 - 28, 36, "Leave the island", 1)) a->quit = 1; py += 44;
    text_mid(u, FONT_SMALL, x + w / 2, py + 2, FAINT, TextFormat("%s. %u pictures a second, %u x %u of %d x %d", a->net == NET_SOLO ? "Saved on this device" : TextFormat("%s, %.0f ms", a->settings.server, a->lag * 1000), a->frame_ms > 0 ? (U32)(1000 / a->frame_ms + 0.5f) : 0, a->gfx.scene_w, a->gfx.scene_h, GetScreenWidth(), GetScreenHeight()));
}

/* ---- somebody to talk to ---- */
static void person_talk(App *a, F32 x, F32 y, F32 w)
{
    Ui *u = &a->ui; const WireFrame *f = &a->frame; const PersonInfo *p = &PEOPLE[a->person_type]; U32 q, n = 0; F32 py = y;
    if (a->quest_open)
    {
        U32 id = a->quest_open - 1u; const QuestInfo *i = &QUESTS[id]; const WireQuest *h = quest_held(f, id); int ready = h && h->state & QS_READY && i->taker == a->person_type, offered = quest_offered(f, id) && i->giver == a->person_type; if (!h && !offered) { a->quest_open = 0; return; }
        text_shadow(u, FONT_TITLE, x, py, EMBER, i->name); text_right(u, FONT_BOLD, x + w, py + 6, level_color(f->level, i->level), TextFormat("Level %u", i->level)); py += 38; py += text_wrap(u, FONT_LARGE, x, py, w, PAPER, ready ? i->thanks : i->offer) + 14;
        if (!ready) { text_shadow(u, FONT_BOLD, x, py, EMBER, "To do"); text_wrap(u, FONT_TEXT, x + 66, py, w - 66, PAPER, i->count > 1 ? TextFormat("%s (%u)", i->task, i->count) : i->task); py += 34; } quest_reward(a, id, x, py);
        if (ready) { if (button(u, x, y + 270, 200, 40, a->touch || a->pad ? "Take the reward" : "Take the reward (E)", 1) || ((IsKeyPressed(KEY_E) || a->pad_use) && a->panel_time > 0.2f)) { play_order(a, ACT_QUEST_DONE, id, 0); a->quest_open = 0; a->panel_time = 0; } } else if (offered) { if (button(u, x, y + 270, 200, 40, a->touch || a->pad ? "I will do it" : "I will do it (E)", 1) || ((IsKeyPressed(KEY_E) || a->pad_use) && a->panel_time > 0.2f)) { play_order(a, ACT_QUEST_TAKE, id, 0); a->quest_open = 0; a->panel_time = 0; } } if (button(u, x + 212, y + 270, 120, 40, offered && !ready ? "Not now" : "Back", 1)) a->quest_open = 0; return;
    }
    py += text_wrap(u, FONT_LARGE, x, py, w, PAPER, TextFormat("\"%s\"", p->hello)) + 16;
    for (q = 0; q < QUEST_COUNT; q++)
    {
        const WireQuest *h = quest_held(f, q); int ready = h && h->state & QS_READY && QUESTS[q].taker == a->person_type, offered = QUESTS[q].giver == a->person_type && quest_offered(f, q), busy = h && !ready && (QUESTS[q].giver == a->person_type); int over; if (!ready && !offered && !busy) continue; over = inside(u, x, py, w, 36); box_round(u, x, py, w, 36, 6, over ? rgba(104, 72, 56, 1) : rgba(24, 19, 32, 0.75f)); box_line(u, x, py, w, 36, 6, 1, ready || offered ? BRASS : rgba(90, 76, 74, 1)); if (busy) disc(u, x + 20, py + 18, 4, FAINT); else quest_glyph(u, x + 20, py + 18, 0.95f, ready ? 3 : QUESTS[q].level > f->level ? 2 : 1); text_shadow(u, FONT_LARGE, x + 40, py + 7, busy ? FAINT : PAPER, QUESTS[q].name); text_right(u, FONT_TEXT, x + w - 12, py + 9, FAINT, ready ? "done" : busy ? TextFormat("%u/%u", h->count, QUESTS[q].count) : TextFormat("level %u", QUESTS[q].level));
        if ((over && u->pressed) || (!busy && !n && (IsKeyPressed(KEY_E) || a->pad_use) && a->panel_time > 0.2f)) { a->quest_open = q + 1u; a->panel_time = 0; sound_play(&a->sound, S_CLICK, 0.4f, 0); } py += 41; if (!busy) n++;
    }
    if (n == 1 && a->panel_time <= a->dt) for (q = 0; q < QUEST_COUNT; q++)
    {   /* one matter only: straight to it */
        const WireQuest *h = quest_held(f, q); if ((h && h->state & QS_READY && QUESTS[q].taker == a->person_type) || (QUESTS[q].giver == a->person_type && quest_offered(f, q))) { a->quest_open = q + 1u; break; }
    }
    if (!n && (IsKeyPressed(KEY_E) || a->pad_use) && a->panel_time > 0.2f) { panel_close(a); return; }
    if (a->person_type == WHO_IVY) text_wrap(u, FONT_TEXT, x, py + 4, w, FAINT, f->rides ? a->touch ? "Your stag comes when you tap her button. She is faster than bad news." : "Your stag comes when you press H. She is faster than bad news." : "The stags choose for themselves. Help at Briarhold first, around level 6.");
}
static void person_shop(App *a, F32 x, F32 y)
{
    static const U16 SELLS[4] = { ITEM_TONIC, ITEM_STEW, ITEM_FLARE, ITEM_RECALL }; Ui *u = &a->ui; const WireFrame *f = &a->frame; U32 i; text_shadow(u, FONT_BOLD, x, y, PAPER, "For sale");
    for (i = 0; i < 4u; i++) { const GoodsInfo *g = goods_find(SELLS[i]); F32 py = y + 24 + (F32)i * 58; Item it; memset(&it, 0, sizeof it); it.kind = SELLS[i]; it.count = 1; box_round(u, x, py, 330, 53, 6, rgba(20, 16, 28, 0.65f)); item_draw(u, it, 0, x + 6, py + 6, 41, 1); text_shadow(u, FONT_BOLD, x + 56, py + 2, rgb3(g->color, 1), g->name); text_wrap(u, FONT_SMALL, x + 56, py + 20, 172, FAINT, g->text); if (button(u, x + 236, py + 4, 88, 21, TextFormat("1 for %u", g->price), f->gold >= g->price)) { play_order(a, ACT_BUY, it.kind, 1); sound_play(&a->sound, S_COIN, 0.5f, 0); } if (button(u, x + 236, py + 28, 88, 21, TextFormat("5 for %u", g->price * 5u), f->gold >= g->price * 5u)) { play_order(a, ACT_BUY, it.kind, 5); sound_play(&a->sound, S_COIN, 0.5f, 0); } }
    {   /* the pot */
        const GoodsInfo *g = goods_find(ITEM_SUPPER); F32 py = y + 24 + 4 * 58; U32 fish = 0, bloom = 0; Item it; memset(&it, 0, sizeof it); it.kind = ITEM_SUPPER; it.count = 1;
        for (i = 0; i < BAG_MAX; i++) { if (f->bag[i].kind >= ITEM_FISH && f->bag[i].kind < ITEM_FISH + FISH_COUNT) fish += f->bag[i].count; if (f->bag[i].kind == ITEM_BLOOM) bloom += f->bag[i].count; }
        box_round(u, x, py, 330, 53, 6, rgba(52, 34, 26, 0.75f)); item_draw(u, it, 0, x + 6, py + 6, 41, 1); text_shadow(u, FONT_BOLD, x + 56, py + 2, rgb3(g->color, 1), g->name);
        text_wrap(u, FONT_SMALL, x + 56, py + 20, 172, FAINT, TextFormat("%u of %u fish, %u of %u emberbloom", minu(fish, SUPPER_FISH), SUPPER_FISH, minu(bloom, SUPPER_BLOOM), SUPPER_BLOOM));
        if (inside(u, x, py, 230, 53)) tip_set(u, x + 160, py - 4, g->name, g->color, g->text);
        if (button(u, x + 236, py + 12, 88, 28, "Cook", fish >= SUPPER_FISH && bloom >= SUPPER_BLOOM)) { play_order(a, ACT_COOK, 0, 0); sound_play(&a->sound, S_CLICK, 0.5f, 0); }
    }
    text_shadow(u, FONT_BOLD, x + 352, y, PAPER, "Sell from your bag"); text_right(u, FONT_BOLD, x + 352 + 9 * 45 - 4, y, rgba(255, 212, 120, 1), TextFormat("%u gold", f->gold)); bag_grid(a, x + 352, y + 24, 9, 41, 1); if (button(u, x + 352, y + 212, 196, 32, "Sell plain and fine gear", 1)) { play_order(a, ACT_SELL_JUNK, RARE_FINE, 0); sound_play(&a->sound, S_COIN, 0.6f, 0); } if (button(u, x + 556, y + 212, 196, 32, "Sell up to bright", 1)) { play_order(a, ACT_SELL_JUNK, RARE_BRIGHT, 0); sound_play(&a->sound, S_COIN, 0.6f, 0); } text_wrap(u, FONT_SMALL, x + 352, y + 252, 400, FAINT, "Both also sell curios, and both keep anything better than what you wear.");
}
static void person_smith(App *a, F32 x, F32 y)
{
    Ui *u = &a->ui; const WireFrame *f = &a->frame; U32 i, glim = 0, ore = 0, bloom = 0; static const Item none; for (i = 0; i < BAG_MAX; i++) { if (f->bag[i].kind == ITEM_GLIM) glim += f->bag[i].count; if (f->bag[i].kind == ITEM_ORE) ore += f->bag[i].count; if (f->bag[i].kind == ITEM_BLOOM) bloom += f->bag[i].count; }
    text_shadow(u, FONT_BOLD, x, y, PAPER, "What you wear"); text_right(u, FONT_SMALL, x + 390, y + 2, FAINT, TextFormat("Glim %u   Ore %u   Bloom %u", glim, ore, bloom));
    for (i = 0; i < SLOT_COUNT; i++)
    {
        Item it = f->worn[i]; F32 py = y + 22 + (F32)i * 48; char name[48]; U32 g = 2u + it.plus * 2u, gold = 10u + it.level * 3u * (1u + it.plus), o = it.plus >= 3u ? it.plus - 2u : 0u, rg = 4u + it.rarity * 3u; box_round(u, x, py, 392, 44, 6, rgba(20, 16, 28, 0.65f)); if (!it.kind) { text_shadow(u, FONT_TEXT, x + 52, py + 12, FAINT, SLOT_NAMES[i]); continue; } item_draw(u, it, f->class_id, x + 3, py + 3, 38, 1); slot_frame(u, x + 3, py + 3, 38, rgb3(RARITY_COLORS[it.rarity % RARE_COUNT], 0.9f)); item_name(it, f->class_id, name, sizeof name); text_shadow(u, FONT_BOLD, x + 50, py + 3, rgb3(RARITY_COLORS[it.rarity % RARE_COUNT], 1), it.plus ? TextFormat("%s +%u", name, it.plus) : name); text_shadow(u, FONT_SMALL, x + 50, py + 23, FAINT, it.plus >= 10u ? "Cannot be bettered" : o ? TextFormat("%u glim, %u ore, %u gold", g, o, gold) : TextFormat("%u glim, %u gold", g, gold)); if (inside(u, x, py, 230, 44)) item_tip(a, it, none, x + 115, py, NULL);
        if (button(u, x + 236, py + 8, 88, 28, "Strengthen", it.plus < 10u && glim >= g && ore >= o && f->gold >= gold)) play_order(a, ACT_STRENGTHEN, i, 0); if (button(u, x + 328, py + 8, 60, 28, "Reforge", glim >= rg && bloom >= 3u)) play_order(a, ACT_REFORGE, i, 0); if (inside(u, x + 328, py + 8, 60, 28)) tip_set(u, x + 358, py + 4, "Reforge", NULL, TextFormat("New statistics, and up to two levels higher. %u glim and 3 emberbloom.", rg));
    }
    text_shadow(u, FONT_BOLD, x + 412, y, PAPER, "Break gear into glim"); bag_grid(a, x + 412, y + 24, 8, 41, 2); text_wrap(u, FONT_SMALL, x + 412, y + 262, 350, FAINT, "Brighter gear gives much more glim. Each + adds six in a hundred to an item, up to +10.");
}
static void person_descend(App *a, F32 x, F32 y)
{
    Ui *u = &a->ui; const WireFrame *f = &a->frame; U32 i, k = a->descend_kind % DESCENT_COUNT, open; const DescentInfo *d; F32 w = 352; int allowed;
    for (i = 0; i < DESCENT_COUNT; i++) if (tab(u, x + (F32)(i % 2u) * 178, y + (F32)(i / 2u) * 30, 174, DESCENTS[i].name, k == i)) { a->descend_kind = i; a->descend_depth = 0; } k = a->descend_kind % DESCENT_COUNT; d = &DESCENTS[k]; open = f->best_depth[k] + 1u; if (!a->descend_depth || a->descend_depth > open) a->descend_depth = open; allowed = f->level + 1u >= d->level;
    y += 70; text_shadow(u, FONT_TITLE, x, y, EMBER, d->name); text_shadow(u, FONT_TEXT, x, y + 32, allowed ? FAINT : BAD, allowed ? TextFormat("Level %u and up. Deepest so far: %u", d->level, f->best_depth[k]) : TextFormat("Come back at level %u", d->level - 1u));
    text_shadow(u, FONT_LARGE, x, y + 66, PAPER, "Depth"); if (button(u, x + 70, y + 62, 34, 30, "-", a->descend_depth > 1u)) a->descend_depth--; text_mid(u, FONT_TITLE, x + 134, y + 62, EMBER, TextFormat("%u", a->descend_depth)); if (button(u, x + 164, y + 62, 34, 30, "+", a->descend_depth < open)) a->descend_depth++;
    { U32 omens = a->descend_depth >= 9u ? 3u : a->descend_depth >= 5u ? 2u : a->descend_depth >= 2u ? 1u : 0u; text_wrap(u, FONT_TEXT, x, y + 102, w, PAPER, omens ? TextFormat("%u omen%s will bend it. Foes grow with each depth, and so does what they drop.", omens, omens > 1u ? "s" : "") : "No omens yet. Rooms, foes and leaders are new each time."); } text_wrap(u, FONT_SMALL, x, y + 146, w, FAINT, "Leaders drop bright gear or better. Be quick and the last chest holds more. If you fall, you rise at the stair.");
    if (button(u, x, y + 186, 170, 40, "Go down", allowed)) { play_order(a, ACT_DESCEND, k, a->descend_depth); panel_close(a); }
    if (button(u, x + 180, y + 186, 172, 40, f->seek ? "Stop asking" : "With strangers", allowed && (f->seek || !f->mates[0].id || f->is_leader))) { play_order(a, ACT_SEEK, f->seek ? 0 : k + 1u, a->descend_depth); panel_close(a); }
    if (button(u, x, y + 233, 122, 30, "Dark of the day", f->level >= DAILY_LEVEL)) { play_order(a, ACT_DAILY, 0, 0); panel_close(a); }
    if (button(u, x + 130, y + 233, 104, 30, "The last lamp", f->level >= HOLD_LEVEL)) { play_order(a, ACT_HOLD, 0, 0); panel_close(a); }
    if (button(u, x + 238, y + 233, 114, 30, "with strangers", f->level >= HOLD_LEVEL && !f->seek && (!f->mates[0].id || f->is_leader))) { play_order(a, ACT_SEEK, SEEK_HOLD, 1); panel_close(a); }
    text_mid(u, FONT_SMALL, x + 61, y + 265, f->daily_done >> 15 ? FAINT : EMBER, f->level < DAILY_LEVEL ? TextFormat("From level %u on", DAILY_LEVEL) : f->daily_done >> 15 ? "Done today" : "One for all, daily");
    text_mid(u, FONT_SMALL, x + 241, y + 265, EMBER, f->level < HOLD_LEVEL ? TextFormat("From level %u on", HOLD_LEVEL) : f->hold_best ? TextFormat("Wave after wave. Your best: %u", f->hold_best) : "Wave after wave. Hold it");
    /* company */
    x += 392; y -= 70; text_shadow(u, FONT_BOLD, x, y, PAPER, "Your company"); { U32 n = 1; for (i = 0; i < PARTY_MAX - 1u; i++) if (f->mates[i].id) n++; text_right(u, FONT_BOLD, x + 370, y, FAINT, TextFormat("%u of %u", n, PARTY_MAX)); y += 24; for (i = 0; i < PARTY_MAX - 1u; i++) { const WireMate *m = &f->mates[i]; box_round(u, x, y, 370, 32, 6, rgba(20, 16, 28, 0.6f)); if (!m->id) { text_shadow(u, FONT_TEXT, x + 12, y + 7, FAINT, "An empty place"); y += 36; continue; } text_shadow(u, FONT_BOLD, x + 12, y + 6, rgb3(CLASSES[m->class_id % CLASS_COUNT].color, 1), m->name); text_shadow(u, FONT_TEXT, x + 130, y + 7, FAINT, TextFormat("%s, level %u", CLASSES[m->class_id % CLASS_COUNT].name, m->level)); if (m->flags & TF_COMPANION && button(u, x + 282, y + 4, 80, 24, "Dismiss", 1)) play_order(a, ACT_LEAVE, 0, m->id); y += 36; }
      y += 8; text_shadow(u, FONT_BOLD, x, y, PAPER, "Ask somebody along"); y += 22; for (i = 0; i < CLASS_COUNT; i++) { static const char *const ROLE[3] = { "holds foes", "strikes", "mends" }; F32 px = x + (F32)(i % 2u) * 188, py = y + (F32)(i / 2u) * 52; int over = n < PARTY_MAX && inside(u, px, py, 182, 47); box_round(u, px, py, 182, 47, 6, over ? rgba(104, 72, 56, 1) : rgba(24, 19, 32, 0.8f)); box_line(u, px, py, 182, 47, 6, 1, n < PARTY_MAX ? BRASS : rgba(90, 76, 74, 1)); icon_draw(u, i * ABILITY_SLOTS, px + 5, py + 6, 35, n < PARTY_MAX ? 1 : 0.4f, 1); text_shadow(u, FONT_BOLD, px + 48, py + 5, rgb3(CLASSES[i].color, 1), CLASSES[i].name); text_shadow(u, FONT_SMALL, px + 48, py + 25, FAINT, ROLE[CLASSES[i].role]); if (over && u->pressed) { play_order(a, ACT_HIRE, i, 0); sound_play(&a->sound, S_CLICK, 0.5f, 0); } } text_wrap(u, FONT_SMALL, x, y + 110, 370, FAINT, "Companions are free and follow you anywhere. A Bulwark and a Chimewright are a good start."); }
}
static void person_bounties(App *a, F32 x, F32 y, F32 w)
{
    Ui *u = &a->ui; const WireFrame *f = &a->frame; U32 i; text_wrap(u, FONT_TEXT, x, y, w, FAINT, "Three names, always three. Finished ones pay by themselves, wherever you are, and a new name goes up at once.");
    for (i = 0; i < BOUNTY_SLOTS; i++) { const Bounty *b = &f->bounties[i]; F32 py = y + 48 + (F32)i * 74; U32 worth = b->kind == GOAL_DESCEND ? 3u : b->kind == GOAL_BEACON ? 2u : 1u; box_round(u, x, py, w, 68, 7, rgba(20, 16, 28, 0.7f)); box_line(u, x, py, w, 68, 7, 1, BRASS); if (!b->need) { text_shadow(u, FONT_LARGE, x + 16, py + 20, FAINT, "The ink is still wet"); continue; } text_shadow(u, FONT_LARGE, x + 16, py + 7, PAPER, bounty_text(b)); bar(u, x + 16, py + 34, 220, 9, (F32)b->count / b->need, 0, EMBER); text_shadow(u, FONT_BOLD, x + 246, py + 29, FAINT, TextFormat("%u/%u", b->count, b->need)); text_shadow(u, FONT_SMALL, x + 16, py + 48, rgba(255, 212, 120, 1), TextFormat("%u gold, %u glim, experience, maybe gear", worth * (15u + f->level * 6u), 1u + worth)); if (button(u, x + w - 150, py + 18, 134, 30, "Another (10 gold)", f->gold >= 10u)) play_order(a, ACT_BOUNTY, i, 0); }
}
/* Skin, hair, cloth and build: when somebody new comes ashore, and at the stable. */
static void look_rows(App *a, F32 x, F32 y, U8 look[4], U32 class_id)
{
    static const char *const ROWS[4] = { "Skin", "Hair", "Colour of hair", "Cloth" }; Ui *u = &a->ui; U32 i, k;
    for (i = 0; i < 4u; i++) { F32 py = y + (F32)i * 44; const U8 (*pal)[3] = i == 0 ? SKINS : i == 2 ? HAIRS : CLOTHS; text_shadow(u, FONT_BOLD, x + 18, py, PAPER, ROWS[i]); if (i == 1u) { static const char *const H[6] = { "Short", "Long", "Bun", "Wild", "Beard", "Hat" }; for (k = 0; k < 6u; k++) { int on = k < 4u ? (look[1] & 3u) == k : k == 4u ? look[1] >> 2 & 1u : !(look[1] & 8u); if (tab(u, x + 14 + (F32)(k % 6u) * 41, py + 18, 40, H[k], on)) look[1] = (U8)(k < 4u ? (look[1] & ~3u) | k : look[1] ^ (k == 4u ? 4u : 8u)); } continue; }
        for (k = 0; k < 8u; k++) { F32 px = x + 30 + (F32)k * 29.5f; U32 v = i == 3u ? look[3] & 7u : look[i]; Color col = i == 3u && !k ? rgb3(CLASSES[class_id % CLASS_COUNT].color, 1) : rgb3(pal[k], 1); int over = inside(u, px - 14, py + 18, 28, 26); disc(u, px, py + 30, over ? 12.5f : 11, col); if (v == k) ring(u, px, py + 30, 12, 14, 0, 360, EMBER); if (over && u->pressed) { if (i == 3u) look[3] = (U8)((look[3] & 8u) | k); else look[i] = (U8)k; sound_play(&a->sound, S_CLICK, 0.3f, 0); } } }
    if (tab(u, x + 18, y + 180, 112, "Slender", !(look[3] & 8u))) look[3] &= 7u; if (tab(u, x + 138, y + 180, 112, "Broad", look[3] & 8u)) look[3] |= 8u;
}
static void look_done(App *a) { if (a->look_open) { a->look_open = 0; a->cam_dist = a->look_far; } }
static void person_look(App *a, F32 x, F32 y, F32 w)
{
    const WireFrame *f = &a->frame; Ui *u = &a->ui; U32 price = LOOK_PRICE * f->level; int same;
    if (!a->look_open) { memcpy(a->look_try, f->look, 4); a->look_open = 1; a->cam_pitch = 0.16f; a->look_far = a->cam_dist; a->cam_dist = minf(a->cam_dist, 4.5f); }
    text_wrap(u, FONT_SMALL, x, y, w, FAINT, "\"I cut their coats all day. Yours cannot be worse.\""); look_rows(a, x - 18, y + 40, a->look_try, f->class_id);
    same = !memcmp(a->look_try, f->look, 4);
    if (button(u, x, y + 264, w, 36, same ? "This is you" : TextFormat("Take it for %u gold", price), !same && f->gold >= price)) { play_order(a, ACT_LOOK, 0, (U32)a->look_try[0] | (U32)a->look_try[1] << 8 | (U32)a->look_try[2] << 16 | (U32)a->look_try[3] << 24); sound_play(&a->sound, S_COIN, 0.6f, 0); }
    if (f->gold < price) text_mid(u, FONT_SMALL, x + w / 2, y + 304, BAD, TextFormat("It costs %u gold", price));
}
/* ---- the market board ---- */
static void market_look(App *a, U32 view, U32 page) { a->market_view = view; a->market_page = page; a->market_ask = 0.6f; play_order(a, ACT_MARKET_LOOK, view, page); }
static U32 market_step(U32 price) { return price < 20u ? 1u : price < 100u ? 5u : price < 500u ? 25u : price < 5000u ? 100u : 1000u; }
static void person_market(App *a, F32 x, F32 y)
{
    static const char *const VIEWS[MARKET_VIEWS] = { "Everything", "Gear", "Goods", "Yours" }; static const Item none;
    Ui *u = &a->ui; const WireFrame *f = &a->frame; const WireMarket *m = &f->market; U32 i, pages = maxu(1, (m->count + MARKET_SHOWN - 1u) / MARKET_SHOWN); F32 w = 432, bx = x + 450;
    a->market_ask -= a->dt; if (!a->market_view) a->market_view = MARKET_ALL; if ((!m->view || m->view != a->market_view) && a->market_ask <= 0) market_look(a, a->market_view, a->market_page);
    for (i = 0; i < MARKET_VIEWS; i++) if (tab(u, x + (F32)i * 108, y - 4, 104, i + 1u == MARKET_OWN && m->mine ? TextFormat("Yours (%u)", m->mine) : VIEWS[i], a->market_view == i + 1u)) { market_look(a, i + 1u, 0); sound_play(&a->sound, S_CLICK, 0.3f, 0); }
    if (m->view && !m->count) text_wrap(u, FONT_TEXT, x + 8, y + 44, w - 20, FAINT, a->market_view == MARKET_OWN ? "Nothing of yours is on the board. Choose something from your bag, name a price, and go on with what you do. The gold finds you, even if you are away when it sells." : "The board is empty. Somebody has to be first.");
    for (i = 0; i < MARKET_SHOWN && i < m->count; i++)
    {
        const WireLot *l = &m->lots[i]; F32 py = y + 30 + (F32)i * 35; char name[48]; int gear = item_is_gear(l->item), over = inside(u, x, py, w - 92, 32); Item worn = gear ? f->worn[l->item.kind - ITEM_GEAR] : none; const GoodsInfo *g = goods_find(l->item.kind); if (!l->serial) continue;
        box_round(u, x, py, w, 32, 6, rgba(over ? 40 : 20, over ? 32 : 16, over ? 44 : 28, 0.7f)); item_draw(u, l->item, f->class_id, x + 3, py + 2, 28, 1); item_name(l->item, f->class_id, name, sizeof name);
        text_shadow(u, FONT_BOLD, x + 38, py, g ? rgb3(g->color, 1) : rgb3(RARITY_COLORS[l->item.rarity % RARE_COUNT], 1), l->item.count > 1u ? TextFormat("%s x%u", name, l->item.count) : name);
        text_shadow(u, FONT_SMALL, x + 38, py + 16, FAINT, gear ? TextFormat("Level %u, from %s", l->item.level, l->who) : TextFormat("From %s", l->who)); if (gear && item_score(l->item) > item_score(worn)) text_shadow(u, FONT_SMALL, x + 190, py + 16, GOOD, "Better than yours");
        text_right(u, FONT_BOLD, x + w - 80, py + 7, f->gold >= l->price || l->mine ? rgba(255, 212, 120, 1) : BAD, TextFormat("%u", l->price));
        if (over) item_tip(a, l->item, worn, x + 180, py, NULL);
        if (button(u, x + w - 72, py + 3, 68, 26, l->mine ? "Take back" : "Buy", l->mine || f->gold >= l->price)) { play_order(a, l->mine ? ACT_MARKET_BACK : ACT_MARKET_BUY, 0, l->serial); sound_play(&a->sound, S_COIN, 0.6f, 0); }
    }
    if (pages > 1u) { if (button(u, x, y + 314, 40, 26, "<", m->page > 0)) market_look(a, a->market_view, m->page - 1u); text_mid(u, FONT_TEXT, x + 90, y + 318, FAINT, TextFormat("%u of %u", m->page + 1u, pages)); if (button(u, x + 140, y + 314, 40, 26, ">", m->page + 1u < pages)) market_look(a, a->market_view, m->page + 1u); }
    text_right(u, FONT_BOLD, x + w, y + 318, rgba(255, 212, 120, 1), TextFormat("%u gold", f->gold));
    /* offering */
    text_shadow(u, FONT_BOLD, bx, y, PAPER, "Offer something"); text_right(u, FONT_SMALL, bx + 316, y + 2, FAINT, TextFormat("%u of 6 places", m->mine)); bag_grid(a, bx, y + 24, 8, 35, 3);
    if (a->market_pick && !f->bag[a->market_pick - 1u].kind) a->market_pick = 0;
    if (a->market_pick)
    {
        Item it = f->bag[a->market_pick - 1u]; char name[48]; F32 py = y + 228; const GoodsInfo *g = goods_find(it.kind); U32 step = market_step(a->market_price); item_name(it, f->class_id, name, sizeof name);
        box_round(u, bx, py, 316, 112, 7, rgba(20, 16, 28, 0.7f)); item_draw(u, it, f->class_id, bx + 8, py + 8, 38, 1); text_shadow(u, FONT_BOLD, bx + 54, py + 8, g ? rgb3(g->color, 1) : rgb3(RARITY_COLORS[it.rarity % RARE_COUNT], 1), it.count > 1u ? TextFormat("%s x%u", name, it.count) : name); text_shadow(u, FONT_SMALL, bx + 54, py + 27, FAINT, TextFormat("A shop gives %u", item_price(it) * maxu(1, it.count)));
        if (button(u, bx + 8, py + 54, 34, 26, "-", a->market_price > 1u)) a->market_price -= minu(a->market_price - 1u, market_step(a->market_price - 1u)); text_mid(u, FONT_LARGE, bx + 88, py + 56, rgba(255, 212, 120, 1), TextFormat("%u gold", a->market_price)); if (button(u, bx + 136, py + 54, 34, 26, "+", a->market_price + step <= MARKET_PRICE_MAX)) a->market_price += step;
        if (button(u, bx + 180, py + 50, 128, 34, "Put it up", m->mine < 6u)) { play_order(a, ACT_MARKET_OFFER, a->market_pick - 1u, a->market_price); a->market_pick = 0; sound_play(&a->sound, S_CLICK, 0.6f, 0); }
        text_shadow(u, FONT_SMALL, bx + 10, py + 90, FAINT, "The board keeps a twentieth. After two days it comes back");
    }
    else text_wrap(u, FONT_SMALL, bx, y + 232, 310, FAINT, "Every shop shows the same board. Whatever is priced fairly finds somebody, sooner or later.");
}
static void panel_person(App *a)
{
    static const char *const NAMES[7] = { "Talk", "Shop", "Smith", "Descend", "Bounties", "Looks", "Market" }; static const U32 NEED[7] = { 0, NF_SHOP, NF_SMITH, NF_DESCENT, NF_BOUNTY, NF_STABLE, NF_SHOP }; Ui *u = &a->ui; const PersonInfo *p = &PEOPLE[a->person_type]; U32 i, n = 0; F32 w, x, y, tx; int wide;
    if (a->panel_time <= a->dt && a->tab == TAB_TALK && !person_mark(&a->frame, a->person_type)) for (i = 1; i < 7u; i++) if (p->flags & NEED[i]) { a->tab = i; break; } if (a->panel_time <= a->dt && p->flags & NF_DESCENT) { for (i = 0; i < DESCENT_COUNT; i++) if (DESCENTS[i].place == p->place) { a->descend_kind = i; a->descend_depth = 0; } }
    wide = a->tab == TAB_SHOP || a->tab == TAB_SMITH || a->tab == TAB_DESCEND || a->tab == TAB_MARKET; w = wide ? 812 : a->tab == TAB_LOOK ? 294 : 560; x = a->tab == TAB_LOOK ? u->w - w - 26 : panel_x(a, w); if (a->tab != TAB_LOOK) look_done(a); y = panel_y(a) + (wide ? 0 : 20); board(u, x, y, w, wide ? PANEL_H : 430, p->name); text_shadow(u, FONT_TEXT, x + 32 + text_width(u, FONT_TITLE, p->name), y + 19, FAINT, p->title); if (close_button(u, x + w - 38, y + 8)) { panel_close(a); return; }
    for (i = 1; i < 7u; i++) if (p->flags & NEED[i]) n++; tx = x + 22; if (n) for (i = 0; i < 7u; i++) if (!i || p->flags & NEED[i]) { if (tab(u, tx, y + 52, 92, NAMES[i], a->tab == i)) { a->tab = i; a->quest_open = 0; sound_play(&a->sound, S_CLICK, 0.3f, 0); } tx += 98; }
    { F32 cx = x + 22, cy = y + (n ? 94 : 62); switch (a->tab) { case TAB_SHOP: person_shop(a, cx, cy); break; case TAB_SMITH: person_smith(a, cx, cy); break; case TAB_DESCEND: person_descend(a, cx, cy); break; case TAB_BOUNTY: person_bounties(a, cx, cy, w - 44); break; case TAB_MARKET: person_market(a, cx, cy); break; case TAB_LOOK: person_look(a, cx, cy, w - 44); break; default: person_talk(a, cx, cy, w - 44); break; } }
}
static void panels_draw(App *a)
{
    a->panel_time += a->dt; trade_follow(a); if (a->panel != PANEL_PERSON) look_done(a);
    switch (a->panel) { case PANEL_HERO: panel_hero(a); break; case PANEL_TALENTS: panel_talents(a); break; case PANEL_QUESTS: panel_quests(a); break; case PANEL_MAP: panel_map(a); break; case PANEL_DEEDS: panel_deeds(a); break; case PANEL_MENU: panel_menu(a); break; case PANEL_PERSON: panel_person(a); break; case PANEL_HELP: panel_help(a); break; case PANEL_TRADE: panel_trade(a); break; case PANEL_PEOPLE: panel_people(a); break; default: break; }
}
