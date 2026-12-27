/* together.h - the boards for what people do with each other: trade, the lodge, the dark of the day. */

/* ---- trade ----
   The board is open exactly as long as the trade is: opening and closing follow the world, and
   putting the board away ends the trade. */
static void trade_follow(App *a)
{
    int on = a->frame.trade.who[0] != 0;
    if (on && !a->trading) { a->panel = PANEL_TRADE; a->panel_time = 0; a->bag_pick = -1; a->trade_end_sent = 0; sound_play(&a->sound, S_OPEN, 0.5f, 0); }
    else if (on && a->panel != PANEL_TRADE && !a->trade_end_sent) { play_order(a, ACT_TRADE_END, 0, 0); a->trade_end_sent = 1; }
    else if (!on && a->panel == PANEL_TRADE) a->panel = PANEL_NONE;
    a->trading = on;
}

static void trade_side(App *a, F32 x, F32 y, const char *who, const Item *items, const U8 *mine, U32 gold, int agreed)
{
    static const Item none;
    Ui *u = &a->ui;
    const WireFrame *f = &a->frame;
    U32 i;
    box_round(u, x, y, 340, 136, 7, agreed ? rgba(40, 62, 42, 0.8f) : rgba(20, 16, 28, 0.65f));
    box_line(u, x, y, 340, 136, 7, 1, agreed ? GOOD : rgba(120, 96, 76, 1));
    text_shadow(u, FONT_BOLD, x + 12, y + 7, PAPER, who);
    text_right(u, FONT_BOLD, x + 328, y + 7, agreed ? GOOD : FAINT, agreed ? "Agrees" : "Thinking");
    for (i = 0; i < TRADE_SLOTS; i++)
    {
        Item it = mine ? (mine[i] ? f->bag[(mine[i] - 1u) % BAG_MAX] : none) : items[i];
        F32 px = x + 12 + (F32)i * 53, py = y + 34;
        box_round(u, px, py, 48, 48, 5, rgba(16, 13, 24, 0.95f));
        slot_frame(u, px, py, 48, item_is_gear(it) ? rgb3(RARITY_COLORS[it.rarity % RARE_COUNT], 0.9f) : rgba(84, 70, 70, 1));
        if (!it.kind) continue;
        item_draw(u, it, f->class_id, px + 2, py + 2, 44, 1);
        if (!inside(u, px, py, 48, 48)) continue;
        item_tip(a, it, item_is_gear(it) ? f->worn[it.kind - ITEM_GEAR] : none, px + 24, py, mine ? "Click to take it back" : NULL);
        if (mine && u->pressed) { play_order(a, ACT_OFFER, mine[i] - 1u, 0); sound_play(&a->sound, S_ITEM, 0.5f, 0); }
    }
    text_shadow(u, FONT_LARGE, x + 12, y + 98, gold ? rgba(255, 212, 120, 1) : FAINT, TextFormat("%u gold", gold));
}

static void panel_trade(App *a)
{
    static const Item none;
    static const U32 STEP[3] = { 10, 100, 1000 };
    Ui *u = &a->ui;
    const WireFrame *f = &a->frame;
    const WireTrade *t = &f->trade;
    F32 w = 740, x = panel_x(a, w), y = panel_y(a), gx = x + 142, gy = y + 154;
    U32 i, k;
    board(u, x, y, w, PANEL_H, TextFormat("Trade with %s", t->who));
    if (close_button(u, x + w - 38, y + 8)) { panel_close(a); return; }
    trade_side(a, x + 20, y + 54, "You give", NULL, t->mine, t->gold_mine, t->agreed_mine);
    trade_side(a, x + 380, y + 54, TextFormat("%s gives", t->who), t->theirs, NULL, t->gold_theirs, t->agreed_theirs);
    for (i = 0; i < 3u; i++) if (button(u, gx + (F32)i * 54, gy - 4, 50, 26, TextFormat("+%u", STEP[i]), f->gold > t->gold_mine)) play_order(a, ACT_OFFER_GOLD, 0, minu(f->gold, t->gold_mine + STEP[i]));
    if (button(u, gx + 162, gy - 4, 46, 26, "None", t->gold_mine != 0)) play_order(a, ACT_OFFER_GOLD, 0, 0);

    text_shadow(u, FONT_BOLD, x + 22, y + 204, PAPER, "Your bag");
    text_shadow(u, FONT_TEXT, x + 96, y + 203, FAINT, TextFormat("%u gold. Click a thing to offer it.", f->gold));
    for (i = 0; i < BAG_MAX; i++)
    {
        Item it = f->bag[i];
        F32 px = x + 20 + (F32)(i % 9u) * 46, py = y + 228 + (F32)(i / 9u) * 46;
        int over = inside(u, px, py, 42, 42), offered = 0;
        for (k = 0; k < TRADE_SLOTS; k++) offered |= t->mine[k] == i + 1u;
        box_round(u, px, py, 42, 42, 4, rgba(16, 13, 24, 0.9f));
        item_draw(u, it, f->class_id, px + 1, py + 1, 40, offered ? 0.3f : 1);
        slot_frame(u, px, py, 42, offered ? GOOD : over ? PAPER : item_is_gear(it) ? rgb3(RARITY_COLORS[it.rarity % RARE_COUNT], 0.8f) : rgba(84, 70, 70, 1));
        if (!it.kind || !over) continue;
        item_tip(a, it, none, px + 21, py, offered ? "Click to take it back" : "Click to offer it");
        if (u->pressed) { play_order(a, ACT_OFFER, i, 0); sound_play(&a->sound, S_ITEM, 0.5f, 0); }
    }
    text_wrap(u, FONT_TEXT, x + 456, y + 230, 262, FAINT, "Things change hands only when both of you agree to exactly what is on this board. If anything changes, both have to agree again.");
    if (button(u, x + 456, y + 330, 262, 44, t->agreed_mine ? "Wait, not yet" : "Agree", 1)) { play_order(a, ACT_AGREE, 0, t->version); sound_play(&a->sound, S_COIN, 0.5f, 0); }
    if (button(u, x + 456, y + 382, 262, 34, "Walk away", 1)) panel_close(a);
}

/* ---- the lodge ---- */
static void chat_begin(App *a, const char *text) { a->chatting = 1; text_copy(a->chat_text, sizeof a->chat_text, text); a->chat_wake = 8; }

static void lodge_board(App *a, F32 x, F32 y, F32 w)
{
    Ui *u = &a->ui;
    const WireLodge *l = &a->frame.lodge;
    U32 i, from, to;
    if (!l->name[0])
    {
        text_shadow(u, FONT_TITLE, x, y + 8, EMBER, "You keep your own fire");
        y += 48; y += text_wrap(u, FONT_LARGE, x, y, w, PAPER, "A lodge is a circle of friends with a name, a chat of its own and one light they all feed.");
        y += 14; y += text_wrap(u, FONT_TEXT, x, y, w, FAINT, "Bounties, terrors, leaders of the deep, held beacons and the dark of the day all add to the light. Each level of the lodge gives every member one in a hundred more experience, up to ten.\n\nTo join one, let a member invite you. Click on somebody and choose Lodge to invite them to yours.");
        y += 18;
        if (button(u, x, y, 240, 42, TextFormat("Found a lodge (%u gold)", LODGE_PRICE), a->frame.gold >= LODGE_PRICE)) { if (!words_ask(a, WORDS_LODGE, "The name of your lodge", "", NAME_MAX_LR)) chat_begin(a, "/lodge "); a->panel = PANEL_NONE; }
        text_wrap(u, FONT_TEXT, x + 258, y + 4, w - 260, FAINT, "Then type its name, for example: /lodge The Low Door");
        return;
    }
    from = l->level > 1u ? LODGE_LIGHT * (l->level - 1u) * (l->level - 1u) : 0; to = LODGE_LIGHT * l->level * l->level;
    text_shadow(u, FONT_TITLE, x, y + 4, EMBER, l->name);
    text_right(u, FONT_LARGE, x + w, y + 8, PAPER, TextFormat("Level %u", l->level));
    if (l->level < LODGE_LEVELS) { bar(u, x, y + 42, w, 12, (F32)(l->light - from) / (F32)maxu(1, to - from), 0, EMBER); text_shadow(u, FONT_TEXT, x, y + 60, FAINT, TextFormat("Light %u of %u", l->light, to)); }
    else text_shadow(u, FONT_TEXT, x, y + 60, FAINT, TextFormat("Light %u. It cannot burn brighter", l->light));
    text_right(u, FONT_TEXT, x + w, y + 60, GOOD, TextFormat("%u in a hundred more experience for everybody", l->level));
    y += 92;
    text_shadow(u, FONT_BOLD, x, y, PAPER, "Awake now"); text_right(u, FONT_TEXT, x + w, y, FAINT, TextFormat("%u of %u members", l->online + 1u, l->members));
    y += 24;
    if (!l->online) text_shadow(u, FONT_TEXT, x, y + 6, FAINT, "Only you. The others are asleep, or in some other world.");
    for (i = 0; i < LODGE_SHOWN; i++) if (l->present[i].id)
    {
        const WireMember *m = &l->present[i];
        F32 px = x + (F32)(i % 2u) * (w / 2 + 4), py = y + (F32)(i / 2u) * 40, bw = w / 2 - 4;
        box_round(u, px, py, bw, 36, 6, rgba(20, 16, 28, 0.65f));
        text_shadow(u, FONT_BOLD, px + 12, py + 2, rgb3(CLASSES[m->class_id % CLASS_COUNT].color, 1), TextFormat("%s  %u", m->name, m->level));
        text_shadow(u, FONT_SMALL, px + 12, py + 19, FAINT, TextFormat("%s%s", m->rank == 2u ? "Keeps the key. " : "", m->zone == 255 ? "Below ground" : ZONES[m->zone % ZONE_COUNT].name));
        if (l->rank == 2u && button(u, px + bw - 104, py + 6, 96, 24, a->send_away == m->id ? "Really?" : "Send away", 1)) { if (a->send_away == m->id) { play_order(a, ACT_LODGE_LEAVE, 0, m->id); a->send_away = 0; } else a->send_away = m->id; }
    }
    y += 172;
    text_shadow(u, FONT_TEXT, x, y + 8, FAINT, a->touch ? "Behind the three dots, choose Lodge to speak to all of it." : "/l and some words speak to the whole lodge.");
    if (button(u, x + w - 150, y, 150, 32, a->send_away == 1u ? "Really leave?" : "Leave the lodge", 1)) { if (a->send_away == 1u) { play_order(a, ACT_LODGE_LEAVE, 0, 0); a->send_away = 0; } else a->send_away = 1; }
}

/* ---- the dark of the day ---- */
static void daily_board(App *a, F32 x, F32 y, F32 w)
{
    Ui *u = &a->ui;
    const WireFrame *f = &a->frame;
    const DescentInfo *d = &DESCENTS[f->daily_descent % DESCENT_COUNT];
    int done = f->daily_done >> 15;
    F32 rx = x + 420, ry = y;
    U32 i, times = f->daily_done & 0x7fffu;
    text_shadow(u, FONT_TITLE, x, y + 2, EMBER, d->name);
    text_shadow(u, FONT_TEXT, x, y + 34, FAINT, TextFormat("A new one in %u h %02u min", f->daily_minutes / 60u, f->daily_minutes % 60u));
    y += 62;
    y += text_wrap(u, FONT_TEXT, x, y, 396, PAPER, "Once a day the lanterns point down one stair, and everybody finds the same halls behind it. What lives there is as strong as you are, whatever your level.") + 12;
    for (i = 0; i < 2u; i++) if (f->daily_omens[i])
    {
        const OmenInfo *o = &OMENS[(f->daily_omens[i] - 1u) % OMEN_COUNT];
        box_round(u, x, y, 396, 42, 6, rgba(20, 16, 28, 0.65f));
        text_shadow(u, FONT_BOLD, x + 12, y + 4, rgb3(C_VIOLET, 1), o->name); text_shadow(u, FONT_SMALL, x + 12, y + 23, FAINT, o->text);
        y += 47;
    }
    y += 8;
    text_shadow(u, FONT_BOLD, x, y, done ? GOOD : PAPER, done ? "You have been through today" : "The first time today pays"); y += 20;
    y += text_wrap(u, FONT_TEXT, x, y, 396, FAINT, done ? "Go again as often as you like to better your time." : "Half a level of experience, radiant gear, glim and gold. Every fifth day the gear is kindled.") + 8;
    text_shadow(u, FONT_TEXT, x, y, FAINT, TextFormat("Finished on %u day%s", times, times == 1u ? "" : "s")); y += 26;
    if (f->level < DAILY_LEVEL) text_shadow(u, FONT_BOLD, x, y, BAD, TextFormat("Come back at level %u", DAILY_LEVEL));
    else text_wrap(u, FONT_TEXT, x, y, 396, EMBER, "Anybody who guards a stair can send you down: Descend, then The dark of the day.");

    text_shadow(u, FONT_BOLD, rx, ry + 6, PAPER, "Best times today");
    for (i = 0; i < RECORDS_MAX; i++)
    {
        const WireRecord *r = &f->daily_records[i];
        F32 py = ry + 30 + (F32)i * 38;
        box_round(u, rx, py, w - 420, 34, 6, rgba(20, 16, 28, 0.6f));
        text_shadow(u, FONT_LARGE, rx + 12, py + 7, i < 3u ? EMBER : FAINT, TextFormat("%u", i + 1u));
        if (!r->name[0]) { text_shadow(u, FONT_TEXT, rx + 46, py + 8, FAINT, "Nobody yet"); continue; }
        text_shadow(u, FONT_BOLD, rx + 46, py + 8, rgb3(CLASSES[r->class_id % CLASS_COUNT].color, 1), r->name);
        text_right(u, FONT_BOLD, x + w - 14, py + 8, PAPER, clock_text(r->seconds));
    }
}

/* ---- what has been pulled out of the water ---- */
static void creel_board(App *a, F32 x, F32 y, F32 w)
{
    Ui *u = &a->ui;
    U32 i;
    text_wrap(u, FONT_TEXT, x, y, w, FAINT, a->touch ? "Stand at any shore, look at the water and tap Cast a line. When the float goes under, tap Pull. The heaviest of each kind stays in the book." : "Stand at any shore, look at the water and cast with E. When the float goes under, pull with E. The heaviest of each kind stays in the book.");
    for (i = 0; i < FISH_COUNT; i++)
    {
        const GoodsInfo *g = goods_find(ITEM_FISH + i);
        U32 best = a->frame.fish_best[i];
        F32 bw = w / 2 - 6, px = x + (F32)(i % 2u) * (bw + 12), py = y + 46 + (F32)(i / 2u) * 65;
        box_round(u, px, py, bw, 59, 7, best ? rgba(44, 38, 56, 0.9f) : rgba(20, 16, 28, 0.6f));
        icon_draw(u, ICON_GOODS + 8u + i, px + 7, py + 7, 45, best ? 1 : 0.12f, 1);
        text_shadow(u, FONT_LARGE, px + 64, py + 6, best ? rgb3(g->color, 1) : FAINT, best ? g->name : "Not caught yet");
        text_shadow(u, FONT_TEXT, px + 64, py + 31, FAINT, TextFormat("%s. %s", ZONES[i / 2u].name, FISH[i].hours));
        if (best) text_right(u, FONT_LARGE, px + bw - 12, py + 6, PAPER, TextFormat("%.1f kg", (F32)best / 100));
    }
}

/* ---- talk and friends ---- */
static void people_talk(App *a, F32 x, F32 y, F32 w)
{
    static const char *const GESTURES[6] = { "Wave", "Bow", "Dance", "Cheer", "Sit", "Laugh" };
    static const char *const WORDS[10] = { "Hello!", "Farewell!", "Thank you!", "Well fought!", "Shall we go together?", "Follow me", "Wait a moment", "I need mending", "Over here!", "Yes, gladly" };
    static const struct { const char *name; U32 kind; } TO[4] = { { "Near", SAY_NEAR }, { "Company", SAY_PARTY }, { "Lodge", SAY_LODGE }, { "Everyone", SAY_ALL } };
    Ui *u = &a->ui;
    U32 i, kind = a->chat_kind ? a->chat_kind : SAY_ALL;
    text_shadow(u, FONT_BOLD, x, y, PAPER, "Show it"); y += 24;
    for (i = 0; i < 6u; i++) if (button(u, x + (F32)(i % 3u) * (w + 8) / 3, y + (F32)(i / 3u) * 38, (w - 16) / 3, 32, GESTURES[i], 1)) { play_order(a, ACT_EMOTE, ACTION_WAVE + i, 0); panel_close(a); }
    y += 88;
    text_shadow(u, FONT_BOLD, x, y, PAPER, "Say it to"); y += 23;
    for (i = 0; i < 4u; i++) if (tab(u, x + (F32)i * (w + 6) / 4, y, (w - 18) / 4, TO[i].name, kind == TO[i].kind)) { a->chat_kind = TO[i].kind; sound_play(&a->sound, S_CLICK, 0.3f, 0); }
    y += 34;
    for (i = 0; i < 10u; i++) if (button(u, x + (F32)(i % 2u) * (w + 8) / 2, y + (F32)(i / 2u) * 34, (w - 8) / 2, 29, WORDS[i], 1)) { link_say(&a->link, kind, WORDS[i]); panel_close(a); }
    y += 176;
    if (button(u, x, y, w, 36, "Something else", 1)) { if (!words_ask(a, WORDS_CHAT, "Say", "", sizeof a->chat_text)) chat_begin(a, ""); a->panel = PANEL_NONE; }
}
static void people_friends(App *a, F32 x, F32 y, F32 w)
{
    Ui *u = &a->ui;
    const WireFrame *f = &a->frame;
    U32 i, k, known = 0, awake = 0;
    for (i = 0; i < FRIEND_MAX; i++) { known += f->friends[i].name[0] != 0; awake += f->friends[i].id != 0; }
    text_shadow(u, FONT_BOLD, x, y, PAPER, "Friends"); if (known) text_right(u, FONT_TEXT, x + w, y, FAINT, TextFormat("%u of %u awake", awake, known));
    y += 26;
    if (!known) text_wrap(u, FONT_TEXT, x, y, w, FAINT, a->touch ? "Tap somebody you like and choose Friend. Their name stays here: you will know when they are awake and where, and can whisper to them or call them into your company from anywhere." : "Click somebody you like and choose Friend. Their name stays here: you will know when they are awake and where, and can whisper to them or call them into your company from anywhere.");
    for (i = 0; i < known; i++)
    {
        const WireMember *m = &f->friends[i];
        F32 py = y + (F32)i * 30;
        int mate = 0;
        for (k = 0; k < PARTY_MAX - 1u; k++) if (m->id && f->mates[k].id == m->id) mate = 1;
        box_round(u, x, py, w, 27, 5, rgba(20, 16, 28, m->id ? 0.7f : 0.4f));
        text_shadow(u, FONT_BOLD, x + 10, py + 4, m->id ? rgb3(CLASSES[m->class_id % CLASS_COUNT].color, 1) : FAINT, m->id ? TextFormat("%s  %u", m->name, m->level) : m->name);
        text_shadow(u, FONT_SMALL, x + 128, py + 5, FAINT, !m->id ? "Asleep" : m->zone == 255 ? "Below ground" : ZONES[m->zone % ZONE_COUNT].name);
        if (m->id)
        {
            if (button(u, x + w - 184, py + 2, 74, 23, "Whisper", 1))
            {
                text_copy(a->whisper_to, sizeof a->whisper_to, m->name); a->panel = PANEL_NONE;
                if (!words_ask(a, WORDS_WHISPER, TextFormat("To %s", m->name), "", SAY_MAX_LR - 1u - (U32)strlen(m->name))) chat_begin(a, TextFormat("/w %s ", m->name));
            }
            if (mate) text_shadow(u, FONT_SMALL, x + w - 102, py + 5, GOOD, "With you"); else if (button(u, x + w - 106, py + 2, 60, 23, "Invite", !m->rank)) play_order(a, ACT_INVITE, 0, m->id);
        }
        if (a->send_away == i + 2u ? button(u, x + w - 42, py + 2, 38, 23, "Sure?", 1) : close_button(u, x + w - 36, py - 2)) { if (a->send_away == i + 2u) { play_order(a, ACT_FRIEND, 1, i); a->send_away = 0; } else a->send_away = i + 2u; }
    }
}
static void panel_people(App *a)
{
    Ui *u = &a->ui;
    F32 w = 850, x = panel_x(a, w), y = panel_y(a);
    if (a->panel_time <= a->dt) a->send_away = 0;
    board(u, x, y, w, PANEL_H, "Talk and friends");
    if (close_button(u, x + w - 38, y + 8)) { panel_close(a); return; }
    people_talk(a, x + 24, y + 56, 366); people_friends(a, x + 416, y + 56, w - 440);
}
