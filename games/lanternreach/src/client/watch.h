/* watch.h - what the long watch looks like: lamps with rings, the score above, the page in the book. Part of client.c. */
/* ---- in the world ---- */
static void watch_world(App *a, F32 dt)
{
    const WireWatch *m = &a->frame.watch;
    U32 i;
    if (!a->space || !m->side) return;
    for (i = 0; i < WATCH_LAMPS; i++)
    {
        const Room *r = &a->scene.dig.rooms[WATCH_ROOM + i];
        F32 x = room_x(r), z = room_z(r), part, lit = m->owner[i] ? 1.0f : 0.35f;
        U32 lean = m->hold[i] > 0 ? 1u : m->hold[i] < 0 ? 2u : 0u;
        Tint c = watch_tint(m->owner[i]), t = watch_tint(lean);
        U8 edge[4], fill[4];
        a->watch_hold[i] += clampf((F32)m->hold[i] / 100 - a->watch_hold[i], -dt * 0.8f, dt * 0.8f);
        part = fabsf(a->watch_hold[i]);
        edge[0] = c.r; edge[1] = c.g; edge[2] = c.b; edge[3] = m->fought[i] && sinf(a->time * 9) > 0 ? 90 : 190;
        fill[0] = t.r; fill[1] = t.g; fill[2] = t.b; fill[3] = 105;
        decal_ring(a, x, z, WATCH_REACH - 0.28f, WATCH_REACH, 0, PI_F, 0, 0.5f, edge, 0);
        if (part > 0.02f) decal_ring(a, x, z, 1.0f, 1.0f + (WATCH_REACH - 1.6f) * part, 0, PI_F, 0, 0.5f, fill, 0);
        scene_put_simple(&a->scene, PROP_COLUMN, x, 0, z, 0.4f, 0.32f);
        scene_lamp(&a->scene, x, 3, z, 15, (F32)c.r / 150 * lit, (F32)c.g / 150 * lit, (F32)c.b / 150 * lit);
        if (distance(x, z, a->eye.x, a->eye.z) < 4) continue;       /* not into the eye */
        fx_fire(&a->fx, x, 2.1f, z, m->owner[i] ? 1.5f : 0.55f, (F32)i * 3.1f, a->time, c);
        fx_streak(&a->fx, v3(x, 2, z), v3(x, 9, z), 0.7f, c, 0.35f * lit, SPRITE_BEAM, 0.6f);
    }
}

/* ---- on the glass ---- */
static void watch_bar(App *a)
{
    Ui *u = &a->ui;
    const WireWatch *m = &a->frame.watch;
    F32 w = a->touch ? 300 : 380, x = u->w / 2 - w / 2, y = a->touch ? 52 : 72, half = w / 2 - 52;
    U32 i;
    if (!m->side)
    {   /* waiting for one, or for company on the way down */
        const WireFrame *f = &a->frame;
        if (f->seek)
        {
            w = 344; x = u->w / 2 - w / 2;
            box_round(u, x, y, w, 34, 8, rgba(24, 19, 32, 0.88f)); box_line(u, x, y, w, 34, 8, 1.2f, BRASS);
            text_shadow(u, FONT_BOLD, x + 14, y + 8, PAPER, f->seek == SEEK_HOLD ? TextFormat("The last lamp: %u of %u. %s", maxu(1, f->seek_near), PARTY_MAX, clock_text(f->seek_seconds)) : TextFormat("%s, depth %u: %u of %u. %s", DESCENTS[(f->seek - 1u) % DESCENT_COUNT].name, f->seek_depth, maxu(1, f->seek_near), PARTY_MAX, clock_text(f->seek_seconds)));
            if (close_button(u, x + w - 31, y + 4)) play_order(a, ACT_SEEK, 0, 0);
            y += 40;
        }
        if (!m->waiting) return;
        w = 236; x = u->w / 2 - w / 2;
        box_round(u, x, y, w, 34, 8, rgba(24, 19, 32, 0.88f)); box_line(u, x, y, w, 34, 8, 1.2f, BRASS);
        text_shadow(u, FONT_BOLD, x + 14, y + 8, PAPER, TextFormat("Long watch: %u waiting%.*s", m->waiting, 1 + (int)(a->time * 2) % 3, "..."));
        if (close_button(u, x + w - 31, y + 4)) play_order(a, ACT_WATCH, 0, 0);
        return;
    }
    box_round(u, x - 10, y - 6, w + 20, 62, 9, rgba(20, 15, 28, 0.82f)); box_line(u, x - 10, y - 6, w + 20, 62, 9, 1.2f, BRASS);
    for (i = 0; i < 2u; i++)
    {
        const U8 *c = WATCH_COLORS[i + 1u];
        F32 part = clampf((F32)m->score[i] / WATCH_GOAL, 0, 1), bx = i ? x + w - half : x;
        box_round(u, bx, y + 17, half, 11, 4, rgba(46, 38, 56, 1));
        if (part > 0.01f) box_round(u, i ? bx : bx + half * (1 - part), y + 17, half * part, 11, 4, rgb3(c, 1));
        if (i) text_shadow(u, FONT_BOLD, bx, y - 2, rgb3(c, 1), m->side == 2u ? "Glass, your side" : "Glass"); else text_right(u, FONT_BOLD, bx + half, y - 2, rgb3(c, 1), m->side == 1u ? "Ember, your side" : "Ember");
        if (i) text_right(u, FONT_BOLD, bx + half, y - 2, PAPER, TextFormat("%u", m->score[i])); else text_shadow(u, FONT_BOLD, bx, y - 2, PAPER, TextFormat("%u", m->score[i]));
    }
    text_mid(u, FONT_SMALL, u->w / 2, y - 1, FAINT, "to"); text_mid(u, FONT_LARGE, u->w / 2, y + 9, PAPER, TextFormat("%u", (U32)WATCH_GOAL));
    for (i = 0; i < WATCH_LAMPS; i++)
    {
        const U8 *c = WATCH_COLORS[m->owner[i]], *t = WATCH_COLORS[m->hold[i] > 0 ? 1 : 2];
        F32 px = u->w / 2 + ((F32)i - 1) * w / 3, py = y + 42, tw = text_width(u, FONT_SMALL, WATCH_LAMP_NAMES[i]);
        int near = distance(a->px, a->pz, room_x(&a->scene.dig.rooms[WATCH_ROOM + i]), room_z(&a->scene.dig.rooms[WATCH_ROOM + i])) < WATCH_REACH;
        px -= tw / 2 - 8;
        disc(u, px - 12, py, 7, INK); if (m->hold[i]) ring(u, px - 12, py, 4.6f, 7, -90, -90 + 3.6f * fabsf((F32)m->hold[i]), rgb3(t, 1)); disc(u, px - 12, py, 3.6f, rgb3(c, m->owner[i] ? 1 : 0.45f));
        text_shadow(u, FONT_SMALL, px, py - 8, m->fought[i] && sinf(a->time * 9) > 0 ? BAD : near ? PAPER : FAINT, WATCH_LAMP_NAMES[i]);
    }
    if (m->begin) { text_mid(u, FONT_HUGE, u->w / 2, u->h * 0.36f, EMBER, TextFormat("%u", m->begin)); text_mid(u, FONT_LARGE, u->w / 2, u->h * 0.36f + 52, PAPER, "Stand inside a lamp's ring to turn it. Two lamps win"); }
    if (m->winner)
    {
        int won = m->winner == m->side;
        F32 bw = 350, bx = u->w / 2 - bw / 2, by = u->h * 0.32f;
        board(u, bx, by, bw, 128, NULL);
        text_mid(u, FONT_TITLE, u->w / 2, by + 14, won ? EMBER : PAPER, m->winner == 3u ? "Nobody blinked" : won ? "The night is yours" : "They outlasted you");
        text_mid(u, FONT_LARGE, u->w / 2, by + 48, PAPER, TextFormat("Ember %u, Glass %u", m->score[0], m->score[1]));
        text_mid(u, FONT_TEXT, u->w / 2, by + 74, FAINT, TextFormat("You brought down %u and fell %u time%s", m->kills, m->deaths, m->deaths == 1u ? "" : "s"));
        text_mid(u, FONT_TEXT, u->w / 2, by + 96, won ? GOOD : FAINT, won && m->streak > 1u ? TextFormat("%u in a row. Every third brings radiant gear", m->streak) : "Going home in a moment");
    }
}
static void watch_side_list(App *a, F32 x, F32 y)
{
    Ui *u = &a->ui;
    const WireWatch *m = &a->frame.watch;
    box_round(u, x - 10, y, 178, 62, 7, rgba(24, 19, 32, 0.7f));
    text_shadow(u, FONT_BOLD, x, y + 4, rgb3(WATCH_COLORS[m->side & 3u], 1), TextFormat("You stand for %s", WATCH_SIDES[m->side < 3u ? m->side : 0]));
    text_shadow(u, FONT_TEXT, x, y + 21, FAINT, TextFormat("Brought down: %u", m->kills));
    text_shadow(u, FONT_TEXT, x, y + 38, FAINT, TextFormat("Fell: %u", m->deaths));
}

/* ---- in the book ---- */
static void watch_board(App *a, F32 x, F32 y, F32 w)
{
    Ui *u = &a->ui;
    const WireFrame *f = &a->frame;
    const WireWatch *m = &f->watch;
    static const char *const TELL[4][2] = {
        { "Three lamps", "Stand in a ring without a foe in it and the lamp turns to your side. More friends turn it faster." },
        { "First to 350", "A lamp gives a point a second, all three give five. Turning one gives 5, bringing somebody down 3." },
        { "Everyone stands equal", "Health and might are the same for all. Your abilities, talents and hands decide." },
        { "Nobody stands alone", "Hired fighters take the empty places. Your company fights on your side." },
    };
    F32 rx = x + 480;
    U32 i;
    text_shadow(u, FONT_TITLE, x, y + 2, EMBER, "The long watch");
    y += 40; y += text_wrap(u, FONT_TEXT, x, y, 450, PAPER, "Four against four, somewhere under the island, until morning or until one side has had enough. It takes three or four minutes, and you come back to where you stand now.") + 14;
    for (i = 0; i < 4u; i++)
    {
        F32 h = 28 + text_wrap(u, FONT_SMALL, 0, 0, 424, rgba(0, 0, 0, 0), TELL[i][1]);
        box_round(u, x, y, 450, h, 6, rgba(20, 16, 28, 0.65f)); text_shadow(u, FONT_BOLD, x + 12, y + 4, rgb3(WATCH_COLORS[1u + i % 2u], 1), TELL[i][0]); text_wrap(u, FONT_SMALL, x + 12, y + 22, 424, FAINT, TELL[i][1]);
        y += h + 6;
    }
    { F32 ry = panel_y(a) + 58, bw = w - 480;
      static const char *const ROW[3] = { "Won", "Stood", "In a row now" }; const U32 value[3] = { m->won, m->stood, m->streak };
      for (i = 0; i < 3u; i++) { box_round(u, rx, ry, bw, 44, 6, rgba(20, 16, 28, 0.6f)); text_shadow(u, FONT_LARGE, rx + 16, ry + 11, FAINT, ROW[i]); text_right(u, FONT_TITLE, rx + bw - 16, ry + 6, i == 2u && value[i] ? EMBER : PAPER, TextFormat("%u", value[i])); ry += 50; }
      ry += 6; ry += text_wrap(u, FONT_TEXT, rx, ry, bw, FAINT, "Winning pays experience, gold and glim, more with each win in a row. Every third brings radiant gear, from the sixth on kindled.") + 16;
      if (m->side) { if (button(u, rx, ry, bw, 40, a->leave_ask ? "Really leave them?" : "Leave the watch", 1)) { if (a->leave_ask) { play_order(a, ACT_EXIT, 0, 0); panel_close(a); } a->leave_ask = !a->leave_ask; } }
      else if (f->level < WATCH_LEVEL) text_shadow(u, FONT_BOLD, rx, ry, BAD, TextFormat("Come back at level %u", WATCH_LEVEL));
      else if (f->space) text_shadow(u, FONT_BOLD, rx, ry, FAINT, "Not from inside a descent");
      else if (m->waiting) { if (button(u, rx, ry, bw, 40, "Do not wait any longer", 1)) play_order(a, ACT_WATCH, 0, 0); text_mid(u, FONT_TEXT, rx + bw / 2, ry + 48, EMBER, TextFormat("Waiting for others: %u s", m->wait_seconds)); }
      else if (button(u, rx, ry, bw, 40, "Stand a watch", 1)) { play_order(a, ACT_WATCH, 1, 0); panel_close(a); sound_play(&a->sound, S_QUEST, 0.7f, 0); } }
}
