/* ui.h - drawing on glass: letters, panels, buttons, and icons painted from a table of shapes. */

static Color rgba(U32 r, U32 g, U32 b, F32 a) { Color c; c.r = (U8)r; c.g = (U8)g; c.b = (U8)b; c.a = (U8)(clampf(a, 0, 1) * 255); return c; }
static Color rgb3(const U8 c[3], F32 a) { return rgba(c[0], c[1], c[2], a); }
#define INK    rgba(24, 20, 34, 1)
#define PAPER  rgba(238, 226, 204, 1)
#define FAINT  rgba(178, 166, 158, 1)
#define BRASS  rgba(214, 170, 96, 1)
#define EMBER  rgba(255, 178, 84, 1)
#define GOOD   rgba(150, 224, 140, 1)
#define BAD    rgba(255, 112, 92, 1)

static const char *asset_path(const char *name)
{
#if defined(PLATFORM_WEB)
    return TextFormat("assets/%s", name);
#else
    const char *p = TextFormat("%sassets/%s", GetApplicationDirectory(), name); if (FileExists(p)) return p; p = TextFormat("%s../assets/%s", GetApplicationDirectory(), name); return FileExists(p) ? p : TextFormat("assets/%s", name);
#endif
}

static void ui_fonts(Ui *u)
{
    static const F32 size[FONT_COUNT] = { 14, 16, 16, 20, 25, 42 }; static const char *const file[FONT_COUNT] = { "body.ttf", "body.ttf", "bold.ttf", "bold.ttf", "title.ttf", "title.ttf" }; U32 i; int letters[110], n = 0;
    F32 px = u->scale;
    if (fabsf(u->built_scale - px) < 0.01f) return;
    for (i = 32; i < 127u; i++) letters[n++] = (int)i;
    letters[n++] = 0x2019; letters[n++] = 0xd7; letters[n++] = 0x2026; letters[n++] = 0xb7; letters[n++] = 0x2013;
    for (i = 0; i < FONT_COUNT; i++) { if (u->font[i].glyphCount) UnloadFont(u->font[i]); u->font_size[i] = size[i]; u->font[i] = LoadFontEx(asset_path(file[i]), (int)(size[i] * px + 0.5f), letters, n); SetTextureFilter(u->font[i].texture, TEXTURE_FILTER_BILINEAR); }
    u->built_scale = px;
}
/* The body font has very narrow spaces and whole-pixel advances, so words are set here instead of by raylib. */
static F32 text_run(const Ui *u, U32 font, F32 x, F32 y, const Color *c, const char *text)
{
    const Font *f = &u->font[font]; F32 size = (F32)f->baseSize, step = font >= FONT_TITLE ? 0 : size * 0.012f, start = x; const char *p = text; int bytes;
    while (*p) { int code = GetCodepointNext(p, &bytes); p += bytes; if (code == ' ') { x += size * 0.235f; continue; } if (c) DrawTextCodepoint(*f, code, (Vector2){ floorf(x + 0.5f), y }, size, *c); { const GlyphInfo *g = &f->glyphs[GetGlyphIndex(*f, code)]; x += (g->advanceX ? (F32)g->advanceX : f->recs[GetGlyphIndex(*f, code)].width) + step; } }
    return x - start;
}
static F32 text_width(const Ui *u, U32 font, const char *text) { return text_run(u, font, 0, 0, NULL, text) / u->scale; }
static void text_at(const Ui *u, U32 font, F32 x, F32 y, Color c, const char *text) { text_run(u, font, floorf(x * u->scale + 0.5f), floorf(y * u->scale + 0.5f), &c, text); }
static void text_shadow(const Ui *u, U32 font, F32 x, F32 y, Color c, const char *text) { Color k = rgba(12, 8, 20, 0.8f * c.a / 255.0f); text_at(u, font, x + 1, y + 1.2f, k, text); text_at(u, font, x, y, c, text); }
static void text_mid(const Ui *u, U32 font, F32 x, F32 y, Color c, const char *text) { text_shadow(u, font, x - text_width(u, font, text) / 2, y, c, text); }
static void text_right(const Ui *u, U32 font, F32 x, F32 y, Color c, const char *text) { text_shadow(u, font, x - text_width(u, font, text), y, c, text); }
/* Breaks lines at spaces. Returns the height used; draws nothing when c.a is 0. */
static F32 text_wrap(const Ui *u, U32 font, F32 x, F32 y, F32 width, Color c, const char *text)
{
    char line[200]; U32 n = 0; F32 top = y, step = u->font_size[font] * 1.17f; const char *p = text;
    line[0] = 0;
    while (*p || n)
    {
        char word[80]; U32 k = 0; const char *q = p; char trial[290]; int feed = 0;
        while (*q == ' ') q++; if (*q == '\n') { feed = 1; p = q + 1; } else { while (*q && *q != ' ' && *q != '\n' && k + 1u < sizeof word) word[k++] = *q++; } word[k] = 0;
        if (!feed && k) snprintf(trial, sizeof trial, "%s%s%s", line, n ? " " : "", word); else trial[0] = 0;
        if (feed || !k || (n && text_width(u, font, trial) > width)) { if (c.a) text_at(u, font, x, y, c, line); y += step; n = 0; line[0] = 0; if (feed) continue; if (!k) break; snprintf(line, sizeof line, "%s", word); n = k; p = q; continue; }
        text_copy(line, sizeof line, trial); n = (U32)strlen(line); p = q;
    }
    return y - top;
}

static void box(const Ui *u, F32 x, F32 y, F32 w, F32 h, Color c) { DrawRectangleRec((Rectangle){ x * u->scale, y * u->scale, w * u->scale, h * u->scale }, c); }
static void box_round(const Ui *u, F32 x, F32 y, F32 w, F32 h, F32 r, Color c) { DrawRectangleRounded((Rectangle){ x * u->scale, y * u->scale, w * u->scale, h * u->scale }, clampf(2 * r / minf(w, h), 0, 1), 6, c); }
static void box_line(const Ui *u, F32 x, F32 y, F32 w, F32 h, F32 r, F32 thick, Color c) { DrawRectangleRoundedLinesEx((Rectangle){ x * u->scale, y * u->scale, w * u->scale, h * u->scale }, clampf(2 * r / minf(w, h), 0, 1), 6, thick * u->scale, c); }
static void box_fade(const Ui *u, F32 x, F32 y, F32 w, F32 h, Color top, Color low) { DrawRectangleGradientV((int)(x * u->scale), (int)(y * u->scale), (int)(w * u->scale), (int)(h * u->scale), top, low); }
static void box_side(const Ui *u, F32 x, F32 y, F32 w, F32 h, Color l, Color r) { DrawRectangleGradientH((int)(x * u->scale), (int)(y * u->scale), (int)(w * u->scale), (int)(h * u->scale), l, r); }
static void line_at(const Ui *u, F32 x0, F32 y0, F32 x1, F32 y1, F32 w, Color c) { DrawLineEx((Vector2){ x0 * u->scale, y0 * u->scale }, (Vector2){ x1 * u->scale, y1 * u->scale }, w * u->scale, c); }
static void disc(const Ui *u, F32 x, F32 y, F32 r, Color c) { DrawCircleV((Vector2){ x * u->scale, y * u->scale }, r * u->scale, c); }
static void ring(const Ui *u, F32 x, F32 y, F32 r0, F32 r1, F32 a0, F32 a1, Color c) { DrawRing((Vector2){ x * u->scale, y * u->scale }, r0 * u->scale, r1 * u->scale, a0, a1, 40, c); }

static int inside(const Ui *u, F32 x, F32 y, F32 w, F32 h) { return u->mx >= x && u->mx < x + w && u->my >= y && u->my < y + h; }

/* A dark wooden board with a brass edge. Takes the pointer. */
static void board(Ui *u, F32 x, F32 y, F32 w, F32 h, const char *title)
{
    if (inside(u, x, y, w, h)) u->taken = 1;
    u->cover[0] = x; u->cover[1] = y; u->cover[2] = w; u->cover[3] = h;
    box_round(u, x - 3, y - 2, w + 6, h + 7, 11, rgba(0, 0, 0, 0.32f));
    box_round(u, x, y, w, h, 9, rgba(31, 26, 42, 0.965f)); box_fade(u, x + 5, y + 5, w - 10, minf(120, h - 10), rgba(74, 56, 70, 0.55f), rgba(31, 26, 42, 0));
    box_line(u, x + 2, y + 2, w - 4, h - 4, 8, 1.2f, rgba(214, 170, 96, 0.75f)); box_line(u, x + 5, y + 5, w - 10, h - 10, 6, 0.8f, rgba(214, 170, 96, 0.22f));
    if (title) { text_shadow(u, FONT_TITLE, x + 20, y + 12, EMBER, title); box_side(u, x + 18, y + 43, w - 36, 1.2f, rgba(214, 170, 96, 0.8f), rgba(214, 170, 96, 0)); }
}
static int close_button(Ui *u, F32 x, F32 y)
{
    int over = inside(u, x, y, 30, 30); Color c = over ? EMBER : FAINT; line_at(u, x + 9, y + 9, x + 21, y + 21, 2, c); line_at(u, x + 21, y + 9, x + 9, y + 21, 2, c); if (over) u->taken = 1; return over && u->pressed;
}
static int button(Ui *u, F32 x, F32 y, F32 w, F32 h, const char *label, int enabled)
{
    int over = enabled && inside(u, x, y, w, h); Color edge = enabled ? BRASS : rgba(110, 100, 104, 1); F32 press = over && u->down ? 1.0f : 0;
    if (inside(u, x, y, w, h)) u->taken = 1;
    box_round(u, x, y + press, w, h, 6, over ? rgba(116, 78, 58, 1) : enabled ? rgba(80, 58, 60, 1) : rgba(48, 42, 54, 1)); if (enabled) box_fade(u, x + 4, y + 2 + press, w - 8, h * 0.45f, rgba(255, 224, 170, over ? 0.24f : 0.13f), rgba(255, 224, 170, 0)); box_line(u, x, y + press, w, h, 6, 1.2f, edge);
    { U32 f = h > 34 ? FONT_LARGE : FONT_BOLD; text_mid(u, f, x + w / 2, y + press + (h - u->font_size[f]) / 2, enabled ? (over ? rgba(255, 238, 206, 1) : PAPER) : rgba(140, 130, 134, 1), label); }
    return over && u->pressed;
}
static int tab(Ui *u, F32 x, F32 y, F32 w, const char *label, int on)
{
    int over = inside(u, x, y, w, 26); if (over) u->taken = 1; box_round(u, x, y, w, 26, 5, on ? rgba(120, 82, 60, 1) : over ? rgba(76, 58, 66, 1) : rgba(50, 42, 58, 1)); if (on) box(u, x + 6, y + 24, w - 12, 2, EMBER); text_mid(u, FONT_BOLD, x + w / 2, y + 4.5f, on ? rgba(255, 238, 206, 1) : FAINT, label); return over && u->pressed;
}
static F32 slider(Ui *u, F32 x, F32 y, F32 w, F32 value)
{
    int over = inside(u, x - 8, y - 6, w + 16, 24); box_round(u, x, y + 4, w, 5, 2.5f, rgba(18, 14, 26, 1)); box_round(u, x, y + 4, maxf(5, w * value), 5, 2.5f, BRASS); disc(u, x + w * value, y + 6.5f, over ? 8.5f : 7.5f, EMBER); disc(u, x + w * value, y + 6.5f, 4, INK); if (over) { u->taken = 1; if (u->down) return clampf((u->mx - x) / w, 0, 1); } return value;
}
static void bar(const Ui *u, F32 x, F32 y, F32 w, F32 h, F32 value, F32 ghost, Color c)
{
    box_round(u, x - 1.5f, y - 1.5f, w + 3, h + 3, 3, rgba(12, 9, 20, 0.88f)); value = clampf(value, 0, 1); if (ghost > value) box(u, x, y, w * clampf(ghost, 0, 1), h, rgba(255, 236, 200, 0.55f));
    if (value > 0) { box(u, x, y, w * value, h, c); box_fade(u, x, y, w * value, h * 0.5f, rgba(255, 255, 255, 0.28f), rgba(255, 255, 255, 0.04f)); box_fade(u, x, y + h * 0.55f, w * value, h * 0.45f, rgba(0, 0, 0, 0), rgba(0, 0, 0, 0.25f)); }
}
static void tip_set(Ui *u, F32 x, F32 y, const char *title, const U8 color[3], const char *text) { u->tip_on = 1; u->tip_x = x; u->tip_y = y; text_copy(u->tip_title, sizeof u->tip_title, title); text_copy(u->tip, sizeof u->tip, text); if (color) memcpy(u->tip_color, color, 3); else { u->tip_color[0] = 255; u->tip_color[1] = 214; u->tip_color[2] = 140; } }
static void tip_draw(Ui *u)
{
    F32 w = 268, h, x, y, tw; if (!u->tip_on) return;
    tw = text_width(u, FONT_LARGE, u->tip_title) + 28; w = maxf(minf(w, maxf(tw, text_width(u, FONT_TEXT, u->tip) + 28)), tw); if (strchr(u->tip, '\n')) w = maxf(w, 236);
    h = 38 + (u->tip[0] ? text_wrap(u, FONT_TEXT, 0, 0, w - 26, rgba(0, 0, 0, 0), u->tip) + 6 : 0); x = clampf(u->tip_x - w / 2, 6, u->w - w - 6); y = u->tip_y - h - 10; if (y < 6) y = minf(u->tip_y + 40, u->h - h - 6);
    box_round(u, x, y, w, h, 7, rgba(20, 16, 30, 0.97f)); box_line(u, x + 1, y + 1, w - 2, h - 2, 6, 1.1f, rgb3(u->tip_color, 0.7f)); text_shadow(u, FONT_LARGE, x + 13, y + 9, rgb3(u->tip_color, 1), u->tip_title); if (u->tip[0]) text_wrap(u, FONT_TEXT, x + 13, y + 34, w - 26, PAPER, u->tip);
}

/* ---- icons: each is a ground colour and a few shapes on a square from -1 to 1 ---- */
enum { I_DISC = 1, I_RING, I_LINE, I_STAR, I_MOON, I_BLADE, I_FLAME, I_BELL, I_SHIELD, I_WAVE, I_BOLT, I_DROP, I_ARROW, I_BOX, I_FOOT, I_FANG, I_EYE, I_CROSS };
typedef struct { signed char op, x, y, a, b, turn, tone; } Stroke;  /* hundredths; turn in 1/64 turns; tone: 0 light, 1 colour, 2 dark, 3 white */
typedef struct { U8 back[3], front[3]; Stroke s[6]; } IconInfo;
#define ICON_AURA   ABILITY_COUNT
#define ICON_GOODS  (ICON_AURA + AURA_COUNT)
#define ICON_MISC   (ICON_GOODS + 10u + FISH_COUNT)
enum { MISC_BAG, MISC_HERO, MISC_MAP, MISC_QUEST, MISC_TALENT, MISC_DEED, MISC_MENU, MISC_STAG, MISC_FIST, MISC_ROLL, MISC_JUMP, MISC_CHAT, MISC_COUNT };
#define ICON_SPARK  (ICON_MISC + MISC_COUNT)
#define ICON_COUNT  (ICON_SPARK + SPARK_COUNT)
static const IconInfo ICONS[ICON_COUNT] = {
    /* Bulwark */
    { { 44, 62, 96 }, { 196, 218, 246 }, { { I_SHIELD, 10, 0, 62, 74, 0, 1 }, { I_BOX, 10, -5, 8, 60, 0, 2 }, { I_STAR, -58, -8, 34, 0, 0, 0 } } },
    { { 52, 64, 92 }, { 220, 230, 250 }, { { I_MOON, -8, 4, 84, 30, 8, 1 }, { I_MOON, 6, -2, 58, 22, 8, 0 } } },
    { { 36, 62, 110 }, { 150, 200, 255 }, { { I_RING, 0, 0, 84, 9, 0, 1 }, { I_SHIELD, 0, 0, 52, 62, 0, 0 }, { I_BOX, 0, 0, 44, 7, 0, 2 } } },
    { { 96, 66, 36 }, { 255, 210, 120 }, { { I_ARROW, 14, 0, 74, 40, 16, 1 }, { I_LINE, -60, 30, 40, 7, 16, 0 }, { I_LINE, -60, -30, 40, 7, 16, 0 } } },
    { { 110, 38, 36 }, { 255, 170, 130 }, { { I_WAVE, 0, 0, 84, 12, 0, 1 }, { I_DISC, -30, 0, 26, 0, 0, 0 }, { I_FANG, 24, 0, 40, 40, 0, 0 } } },
    { { 76, 58, 48 }, { 226, 200, 160 }, { { I_DISC, 0, 12, 56, 0, 0, 1 }, { I_DISC, 0, 12, 16, 0, 0, 2 }, { I_LINE, -50, 72, 40, 6, 14, 0 }, { I_LINE, 50, 72, 40, 6, 18, 0 } } },
    { { 104, 76, 34 }, { 255, 236, 180 }, { { I_BLADE, 0, 0, 86, 20, 32, 1 }, { I_STAR, 0, 54, 44, 0, 0, 0 } } },
    { { 92, 62, 30 }, { 255, 216, 120 }, { { I_DISC, 0, 0, 86, 0, 0, 2 }, { I_FLAME, 0, 0, 58, 70, 0, 1 }, { I_FLAME, 0, 20, 28, 40, 0, 3 } } },
    /* Ashblade */
    { { 92, 34, 40 }, { 250, 214, 206 }, { { I_BLADE, -18, 0, 84, 13, 5, 1 }, { I_BLADE, 22, 0, 84, 13, 9, 0 } } },
    { { 110, 26, 32 }, { 255, 120, 100 }, { { I_BLADE, 0, 0, 92, 18, 40, 0 }, { I_DROP, -34, 30, 30, 0, 0, 1 }, { I_STAR, 40, -42, 30, 0, 0, 3 } } },
    { { 84, 18, 34 }, { 240, 60, 80 }, { { I_DROP, 0, 6, 66, 0, 0, 1 }, { I_DROP, -46, -36, 26, 0, 0, 1 }, { I_DROP, 48, -30, 22, 0, 0, 1 }, { I_DISC, -18, 24, 12, 0, 0, 3 } } },
    { { 52, 46, 70 }, { 196, 186, 220 }, { { I_WAVE, 0, 44, 80, 14, 0, 1 }, { I_FOOT, 0, -10, 52, 0, 4, 0 } } },
    { { 86, 44, 34 }, { 255, 180, 140 }, { { I_BLADE, 0, 10, 84, 11, 58, 1 }, { I_BLADE, 0, 10, 88, 11, 0, 0 }, { I_BLADE, 0, 10, 84, 11, 6, 1 } } },
    { { 60, 32, 82 }, { 214, 160, 250 }, { { I_RING, 0, 0, 72, 10, 0, 1 }, { I_BLADE, 0, 0, 84, 12, 8, 0 }, { I_LINE, 0, 0, 70, 7, 24, 2 } } },
    { { 50, 46, 58 }, { 176, 170, 196 }, { { I_WAVE, 0, -30, 80, 16, 0, 1 }, { I_WAVE, 0, 10, 80, 16, 32, 0 }, { I_WAVE, 0, 50, 80, 16, 0, 1 } } },
    { { 120, 24, 40 }, { 255, 130, 130 }, { { I_STAR, 0, 0, 92, 0, 0, 1 }, { I_BLADE, 0, 0, 70, 10, 8, 3 }, { I_BLADE, 0, 0, 70, 10, 24, 3 } } },
    /* Emberwright */
    { { 110, 56, 20 }, { 255, 200, 90 }, { { I_BOLT, 0, 0, 80, 0, 0, 1 }, { I_DISC, 0, 0, 16, 0, 0, 3 } } },
    { { 126, 48, 16 }, { 255, 150, 50 }, { { I_DISC, 16, -16, 44, 0, 0, 1 }, { I_DISC, 16, -16, 24, 0, 0, 3 }, { I_LINE, -44, 44, 44, 18, 8, 1 } } },
    { { 104, 44, 30 }, { 255, 170, 90 }, { { I_DROP, -40, -20, 34, 0, 0, 1 }, { I_DROP, 40, -30, 34, 0, 0, 1 }, { I_DROP, 0, 20, 44, 0, 0, 0 }, { I_WAVE, 0, 74, 80, 10, 0, 1 } } },
    { { 96, 72, 30 }, { 255, 226, 150 }, { { I_ARROW, 26, 0, 60, 34, 16, 0 }, { I_FLAME, -40, 0, 34, 48, 0, 1 } } },
    { { 116, 34, 18 }, { 255, 110, 40 }, { { I_FLAME, 0, 0, 70, 84, 0, 1 }, { I_FLAME, 0, 26, 36, 48, 0, 0 } } },
    { { 34, 74, 104 }, { 160, 226, 255 }, { { I_LINE, 0, 0, 82, 8, 0, 1 }, { I_LINE, 0, 0, 82, 8, 21, 1 }, { I_LINE, 0, 0, 82, 8, 43, 1 }, { I_DISC, 0, 0, 20, 0, 0, 3 } } },
    { { 104, 58, 24 }, { 255, 180, 90 }, { { I_RING, 0, 0, 80, 14, 0, 1 }, { I_FLAME, 0, 0, 40, 50, 0, 0 } } },
    { { 130, 80, 20 }, { 255, 226, 110 }, { { I_STAR, 0, -20, 96, 0, 4, 1 }, { I_DISC, 0, -20, 44, 0, 0, 0 }, { I_DISC, 0, -20, 26, 0, 0, 3 }, { I_BOX, 0, 80, 80, 9, 0, 1 } } },
    /* Chimewright */
    { { 28, 84, 78 }, { 170, 250, 220 }, { { I_BELL, -10, 0, 58, 0, 60, 1 }, { I_WAVE, 60, 0, 26, 9, 16, 0 } } },
    { { 36, 92, 58 }, { 180, 255, 190 }, { { I_CROSS, 0, 0, 62, 22, 0, 1 }, { I_RING, 0, 0, 86, 6, 0, 0 } } },
    { { 24, 86, 72 }, { 130, 240, 190 }, { { I_RING, 0, 0, 84, 7, 0, 1 }, { I_RING, 0, 0, 58, 7, 0, 1 }, { I_DROP, 0, 0, 34, 0, 32, 0 } } },
    { { 60, 44, 96 }, { 190, 160, 255 }, { { I_WAVE, 0, -40, 84, 10, 0, 1 }, { I_WAVE, 0, 0, 84, 10, 32, 0 }, { I_WAVE, 0, 40, 84, 10, 0, 1 } } },
    { { 100, 82, 34 }, { 255, 234, 150 }, { { I_RING, 0, 0, 88, 6, 0, 0 }, { I_BELL, 0, 0, 64, 0, 0, 1 } } },
    { { 56, 38, 78 }, { 190, 150, 240 }, { { I_BELL, 0, 0, 56, 0, 0, 1 }, { I_LINE, 0, 0, 88, 10, 8, 3 } } },
    { { 104, 80, 26 }, { 255, 226, 110 }, { { I_ARROW, -30, 0, 46, 26, 16, 1 }, { I_ARROW, 10, 0, 46, 26, 16, 1 }, { I_ARROW, 50, 0, 46, 26, 16, 0 } } },
    { { 96, 84, 50 }, { 255, 242, 196 }, { { I_BELL, -44, 14, 34, 0, 0, 1 }, { I_BELL, 44, 14, 34, 0, 0, 1 }, { I_BELL, 0, -14, 44, 0, 0, 0 } } },
    /* conditions */
    { { 40, 40, 50 }, { 200, 200, 200 }, { { I_DISC, 0, 0, 40, 0, 0, 1 } } }, { { 92, 80, 30 }, { 255, 230, 120 }, { { I_STAR, -34, -20, 44, 0, 0, 1 }, { I_STAR, 36, 0, 38, 0, 4, 1 }, { I_STAR, -10, 46, 30, 0, 0, 0 } } },
    { { 36, 60, 96 }, { 140, 190, 250 }, { { I_FOOT, 0, -14, 52, 0, 0, 1 }, { I_WAVE, 0, 60, 80, 10, 0, 0 } } }, { { 40, 74, 96 }, { 160, 220, 250 }, { { I_LINE, 0, 0, 80, 8, 0, 1 }, { I_LINE, 0, 0, 80, 8, 21, 1 }, { I_LINE, 0, 0, 80, 8, 43, 1 } } },
    { { 90, 18, 30 }, { 240, 60, 76 }, { { I_DROP, 0, 0, 70, 0, 0, 1 } } }, { { 110, 44, 16 }, { 255, 140, 50 }, { { I_FLAME, 0, 0, 66, 80, 0, 1 }, { I_FLAME, 0, 26, 32, 44, 0, 0 } } },
    { { 24, 80, 60 }, { 140, 240, 180 }, { { I_CROSS, 0, 0, 62, 22, 0, 1 } } }, { { 36, 60, 100 }, { 170, 210, 255 }, { { I_SHIELD, 0, 0, 66, 78, 0, 1 } } }, { { 96, 72, 26 }, { 255, 224, 130 }, { { I_FLAME, 0, 0, 56, 74, 0, 1 }, { I_RING, 0, 0, 88, 7, 0, 0 } } },
    { { 96, 76, 24 }, { 250, 214, 100 }, { { I_ARROW, -20, 0, 50, 30, 16, 1 }, { I_ARROW, 30, 0, 50, 30, 16, 1 } } }, { { 50, 46, 60 }, { 180, 172, 200 }, { { I_WAVE, 0, -26, 80, 16, 0, 1 }, { I_WAVE, 0, 26, 80, 16, 32, 1 } } }, { { 110, 26, 36 }, { 250, 110, 110 }, { { I_STAR, 0, 0, 90, 0, 0, 1 } } },
    { { 56, 40, 76 }, { 190, 140, 230 }, { { I_BELL, 0, 0, 54, 0, 0, 1 }, { I_LINE, 0, 0, 88, 9, 8, 3 } } }, { { 90, 84, 56 }, { 255, 246, 200 }, { { I_BLADE, 0, 0, 88, 14, 8, 1 }, { I_STAR, 40, -42, 34, 0, 0, 3 } } }, { { 96, 62, 34 }, { 240, 190, 120 }, { { I_DISC, 0, 24, 60, 0, 0, 1 }, { I_WAVE, 0, -44, 46, 9, 16, 0 } } },
    { { 100, 74, 26 }, { 255, 216, 110 }, { { I_DISC, 0, 0, 40, 0, 0, 3 }, { I_STAR, 0, 0, 92, 0, 4, 1 }, { I_DISC, 0, 0, 34, 0, 0, 3 } } }, { { 70, 78, 96 }, { 210, 220, 240 }, { { I_WAVE, 0, -36, 84, 14, 0, 1 }, { I_WAVE, 0, 4, 84, 14, 32, 0 }, { I_WAVE, 0, 44, 84, 14, 0, 1 } } }, { { 56, 46, 60 }, { 176, 150, 176 }, { { I_BLADE, -10, 0, 80, 14, 8, 1 }, { I_LINE, 10, 10, 60, 8, 24, 2 } } },
    { { 120, 24, 18 }, { 255, 90, 60 }, { { I_FANG, 0, 0, 70, 70, 0, 1 }, { I_DISC, -30, -52, 12, 0, 0, 3 }, { I_DISC, 30, -52, 12, 0, 0, 3 } } }, { { 90, 36, 80 }, { 240, 130, 215 }, { { I_RING, 0, 0, 66, 9, 0, 1 }, { I_LINE, 0, 0, 90, 6, 0, 1 }, { I_LINE, 0, 0, 90, 6, 16, 1 } } },
    /* goods: tonic, stew, flare, candle, bloom, ore, glim, curio */
    { { 74, 32, 44 }, { 240, 90, 116 }, { { I_BOX, 0, -56, 15, 30, 0, 0 }, { I_DISC, 0, 18, 56, 0, 0, 0 }, { I_DISC, 0, 22, 45, 0, 0, 1 }, { I_DISC, -18, 6, 11, 0, 0, 3 } } }, { { 70, 48, 34 }, { 220, 160, 90 }, { { I_WAVE, 0, -52, 50, 9, 16, 3 }, { I_DISC, 0, 16, 60, 0, 0, 1 }, { I_BOX, 0, -6, 68, 13, 0, 0 } } },
    { { 82, 56, 26 }, { 255, 200, 90 }, { { I_BLADE, -6, 34, 56, 12, 6, 1 }, { I_STAR, 30, -42, 56, 0, 0, 0 }, { I_DISC, 30, -42, 14, 0, 0, 3 } } }, { { 60, 54, 48 }, { 250, 236, 190 }, { { I_BOX, 0, 34, 24, 46, 0, 1 }, { I_FLAME, 0, -42, 26, 40, 0, 0 }, { I_DISC, 0, -34, 9, 0, 0, 3 } } },
    { { 40, 66, 50 }, { 255, 130, 100 }, { { I_LINE, 0, 50, 42, 7, 0, 2 }, { I_STAR, 0, -14, 78, 0, 0, 1 }, { I_DISC, 0, -14, 20, 0, 0, 0 } } }, { { 40, 58, 70 }, { 150, 220, 240 }, { { I_BLADE, -30, 20, 56, 20, 58, 1 }, { I_BLADE, 6, 6, 78, 22, 1, 0 }, { I_BLADE, 38, 26, 48, 18, 7, 1 } } },
    { { 60, 44, 84 }, { 210, 170, 255 }, { { I_STAR, 0, 0, 84, 0, 0, 1 }, { I_STAR, 0, 0, 44, 0, 8, 3 } } }, { { 62, 58, 50 }, { 200, 186, 150 }, { { I_RING, 0, 0, 58, 15, 0, 1 }, { I_DISC, 0, -58, 19, 0, 0, 0 }, { I_DISC, 0, 0, 14, 0, 0, 2 } } },
    /* fish, in the order of FISH */
    { { 28, 52, 72 }, { 240, 180, 90 }, { { I_SHIELD, -14, 0, 40, 66, 48, 1 }, { I_FANG, 62, 0, 40, 34, 48, 1 }, { I_FANG, -8, -44, 26, 24, 0, 0 }, { I_DISC, -48, -8, 9, 0, 0, 3 } } },
    { { 24, 32, 62 }, { 190, 210, 250 }, { { I_SHIELD, -14, 0, 34, 66, 48, 1 }, { I_FANG, 62, 0, 40, 34, 48, 1 }, { I_FANG, -8, -44, 26, 24, 0, 0 }, { I_DISC, -48, -8, 9, 0, 0, 3 }, { I_STAR, 44, -56, 26, 0, 0, 3 } } },
    { { 36, 58, 50 }, { 200, 130, 220 }, { { I_SHIELD, -14, 0, 44, 66, 48, 1 }, { I_FANG, 62, 0, 40, 34, 48, 1 }, { I_FANG, -8, -44, 26, 24, 0, 0 }, { I_DISC, -48, -8, 9, 0, 0, 3 } } },
    { { 24, 44, 56 }, { 120, 240, 220 }, { { I_WAVE, 4, 0, 78, 17, 0, 1 }, { I_DISC, -62, 6, 17, 0, 0, 1 }, { I_DISC, -66, 2, 6, 0, 0, 3 }, { I_STAR, 48, -50, 26, 0, 0, 3 } } },
    { { 60, 84, 92 }, { 180, 230, 240 }, { { I_SHIELD, -14, 0, 26, 66, 48, 1 }, { I_FANG, 62, 0, 40, 34, 48, 1 }, { I_FANG, -8, -44, 26, 24, 0, 0 }, { I_DISC, -48, -8, 9, 0, 0, 3 } } },
    { { 44, 54, 78 }, { 160, 180, 220 }, { { I_FANG, 0, -6, 84, 52, 16, 1 }, { I_LINE, 52, 40, 44, 6, 6, 0 }, { I_DISC, -30, -14, 7, 0, 0, 3 }, { I_DISC, -30, 8, 7, 0, 0, 3 }, { I_WAVE, 20, 66, 40, 6, 0, 0 } } },
    { { 40, 52, 46 }, { 210, 170, 90 }, { { I_SHIELD, -14, 0, 52, 66, 48, 1 }, { I_FANG, 62, 0, 40, 34, 48, 1 }, { I_FANG, -8, -44, 26, 24, 0, 0 }, { I_DISC, -48, -8, 9, 0, 0, 3 } } },
    { { 34, 40, 38 }, { 130, 150, 130 }, { { I_SHIELD, -14, 0, 46, 66, 48, 1 }, { I_FANG, 62, 0, 40, 34, 48, 1 }, { I_FANG, -8, -44, 26, 24, 0, 0 }, { I_DISC, -48, -8, 9, 0, 0, 3 }, { I_STAR, 44, -56, 26, 0, 0, 3 } } },
    { { 56, 32, 28 }, { 250, 130, 70 }, { { I_SHIELD, -14, 0, 44, 66, 48, 1 }, { I_FANG, 62, 0, 40, 34, 48, 1 }, { I_FANG, -8, -44, 26, 24, 0, 0 }, { I_DISC, -48, -8, 9, 0, 0, 3 } } },
    { { 60, 48, 66 }, { 255, 210, 130 }, { { I_SHIELD, -14, 0, 36, 66, 48, 1 }, { I_FANG, 62, 0, 40, 34, 48, 1 }, { I_FANG, -8, -44, 26, 24, 0, 0 }, { I_DISC, -48, -8, 9, 0, 0, 3 }, { I_STAR, 44, -56, 26, 0, 0, 3 } } },
    /* a supper for everybody */
    { { 84, 44, 32 }, { 226, 150, 84 }, { { I_DISC, 0, 18, 58, 0, 0, 1 }, { I_BOX, 0, -14, 70, 9, 0, 0 }, { I_LINE, -26, -58, 24, 6, 16, 3 }, { I_LINE, 0, -66, 24, 6, 16, 3 }, { I_LINE, 26, -58, 24, 6, 16, 3 }, { I_STAR, 0, 24, 30, 0, 0, 0 } } },
    /* a keeper's letter */
    { { 70, 48, 40 }, { 244, 226, 184 }, { { I_BOX, 0, 0, 72, 50, 0, 1 }, { I_LINE, -34, -22, 44, 5, 20, 2 }, { I_LINE, 34, -22, 44, 5, 12, 2 }, { I_DISC, 0, 8, 20, 0, 0, 2 }, { I_DISC, 0, 8, 14, 0, 0, 0 }, { I_FLAME, 0, 8, 8, 13, 0, 3 } } },
    /* buttons: bag, hero, map, quests, talents, deeds, menu, stag, fist, roll, jump, chat */
    { { 58, 44, 50 }, { 206, 150, 96 }, { { I_RING, 0, -38, 34, 8, 0, 0 }, { I_DISC, 0, 20, 60, 0, 0, 1 }, { I_BOX, 0, 8, 58, 8, 0, 2 }, { I_DISC, 0, 24, 11, 0, 0, 0 } } }, { { 50, 48, 64 }, { 220, 200, 170 }, { { I_DISC, 0, -30, 34, 0, 0, 1 }, { I_SHIELD, 0, 58, 66, 54, 32, 1 } } },
    { { 60, 54, 44 }, { 226, 206, 160 }, { { I_BOX, 0, 0, 68, 56, 0, 1 }, { I_LINE, -24, 0, 54, 4, 0, 2 }, { I_LINE, 24, 0, 54, 4, 0, 2 }, { I_CROSS, 40, -20, 15, 5, 8, 2 } } }, { { 60, 50, 40 }, { 236, 216, 170 }, { { I_BOX, 0, 0, 48, 70, 0, 1 }, { I_BOX, 0, -30, 32, 5, 0, 2 }, { I_BOX, 0, -4, 32, 5, 0, 2 }, { I_BOX, -10, 22, 22, 5, 0, 2 } } },
    { { 50, 52, 74 }, { 170, 200, 255 }, { { I_STAR, 0, 0, 80, 0, 0, 1 }, { I_RING, 0, 0, 84, 6, 0, 0 } } }, { { 70, 56, 34 }, { 255, 206, 110 }, { { I_DISC, 0, -16, 48, 0, 0, 1 }, { I_BLADE, -22, 50, 40, 14, 36, 1 }, { I_BLADE, 22, 50, 40, 14, 28, 1 }, { I_STAR, 0, -16, 38, 0, 0, 2 } } },
    { { 52, 48, 58 }, { 210, 200, 200 }, { { I_BOX, 0, -40, 58, 9, 0, 1 }, { I_BOX, 0, 0, 58, 9, 0, 1 }, { I_BOX, 0, 40, 58, 9, 0, 1 } } }, { { 52, 62, 52 }, { 214, 186, 140 }, { { I_FANG, 0, 46, 30, 50, 32, 1 }, { I_LINE, -34, -36, 48, 7, 58, 0 }, { I_LINE, 34, -36, 48, 7, 6, 0 }, { I_LINE, -56, -40, 24, 6, 8, 0 }, { I_LINE, 56, -40, 24, 6, 56, 0 } } },
    { { 70, 50, 50 }, { 236, 200, 170 }, { { I_DISC, 0, 0, 56, 0, 0, 1 } } }, { { 48, 58, 70 }, { 190, 220, 240 }, { { I_RING, 0, 0, 62, 13, 0, 1 }, { I_ARROW, 40, -40, 40, 28, 26, 0 } } }, { { 48, 60, 64 }, { 190, 230, 220 }, { { I_ARROW, 0, -10, 72, 44, 0, 1 }, { I_WAVE, 0, 74, 70, 9, 0, 0 } } }, { { 52, 50, 64 }, { 216, 210, 200 }, { { I_DISC, 0, -8, 62, 0, 0, 1 }, { I_FANG, -30, 56, 24, 30, 0, 1 }, { I_DISC, -28, -8, 9, 0, 0, 2 }, { I_DISC, 0, -8, 9, 0, 0, 2 }, { I_DISC, 28, -8, 9, 0, 0, 2 } } },
    /* sparks */
    { { 96, 44, 26 }, { 255, 176, 84 }, { { I_FLAME, 0, -10, 50, 74, 0, 1 }, { I_FLAME, 0, 8, 24, 42, 0, 3 }, { I_LINE, 0, 66, 60, 8, 16, 2 } } },
    { { 54, 74, 52 }, { 190, 226, 170 }, { { I_SHIELD, 0, 4, 62, 74, 0, 1 }, { I_WAVE, 0, -20, 48, 9, 0, 2 }, { I_WAVE, 0, 8, 46, 9, 0, 2 }, { I_WAVE, 0, 34, 34, 9, 0, 2 } } },
    { { 44, 66, 96 }, { 150, 210, 255 }, { { I_ARROW, -34, 0, 56, 34, 16, 1 }, { I_ARROW, 6, 0, 56, 34, 16, 1 }, { I_ARROW, 46, 0, 50, 34, 16, 3 } } },
    { { 84, 62, 28 }, { 255, 226, 130 }, { { I_RING, 0, 0, 66, 11, 0, 1 }, { I_CROSS, 0, 0, 92, 6, 0, 0 }, { I_DISC, 0, 0, 30, 0, 0, 1 }, { I_STAR, 0, 0, 22, 0, 0, 3 } } },
    { { 60, 58, 72 }, { 196, 200, 220 }, { { I_BOX, -30, -44, 26, 18, 0, 1 }, { I_BOX, 32, -44, 26, 18, 0, 0 }, { I_BOX, 0, 0, 40, 18, 0, 1 }, { I_BOX, -34, 44, 26, 18, 0, 0 }, { I_BOX, 30, 44, 26, 18, 0, 1 } } },
    { { 88, 26, 40 }, { 255, 110, 120 }, { { I_DROP, 0, -6, 74, 0, 0, 1 }, { I_DISC, -14, 28, 12, 0, 0, 3 } } },
    { { 86, 48, 36 }, { 240, 180, 120 }, { { I_FANG, -24, 0, 50, 58, 48, 1 }, { I_FLAME, 50, 0, 26, 40, 0, 3 }, { I_LINE, -66, 26, 22, 7, 12, 0 } } },
    { { 104, 46, 24 }, { 255, 160, 70 }, { { I_RING, 0, 6, 48, 13, 0, 0 }, { I_FLAME, -46, 40, 26, 36, 0, 1 }, { I_FLAME, 0, 54, 26, 34, 0, 1 }, { I_FLAME, 46, 40, 26, 36, 0, 1 } } },
    { { 92, 36, 48 }, { 255, 190, 110 }, { { I_STAR, 0, 0, 92, 0, 0, 1 }, { I_STAR, 0, 0, 74, 0, 8, 0 }, { I_DISC, 0, 0, 22, 0, 0, 2 } } },
    { { 40, 78, 80 }, { 170, 250, 232 }, { { I_CROSS, 0, 0, 62, 17, 0, 1 }, { I_RING, 0, 0, 82, 7, 0, 3 } } },
    { { 34, 66, 104 }, { 180, 232, 255 }, { { I_LINE, 0, 0, 78, 8, 0, 1 }, { I_LINE, 0, 0, 78, 8, 11, 1 }, { I_LINE, 0, 0, 78, 8, 21, 1 }, { I_DISC, 0, 0, 16, 0, 0, 3 } } },
    { { 74, 40, 70 }, { 255, 180, 120 }, { { I_BOX, 0, 0, 12, 42, 0, 0 }, { I_FLAME, 0, -62, 20, 32, 0, 1 }, { I_FLAME, 0, 62, 20, 32, 32, 1 } } },
    { { 50, 72, 52 }, { 206, 236, 170 }, { { I_FOOT, -24, 20, 50, 0, 0, 1 }, { I_FOOT, 34, -14, 44, 0, 0, 0 } } },
    { { 98, 74, 24 }, { 255, 224, 110 }, { { I_DISC, 0, 0, 34, 0, 0, 3 }, { I_RING, 0, 0, 58, 5, 0, 1 }, { I_STAR, 0, 0, 94, 0, 0, 1 } } },
    { { 60, 50, 92 }, { 214, 196, 255 }, { { I_BLADE, 0, 0, 84, 17, 24, 1 }, { I_DISC, 44, 44, 22, 0, 0, 3 } } },
    { { 70, 34, 44 }, { 240, 150, 130 }, { { I_MOON, 0, 0, 78, 30, 8, 1 }, { I_FANG, 22, 10, 24, 40, 0, 3 } } },
};

/* How far (x, y) is outside a stroke; negative inside. */
static F32 stroke_distance(const Stroke *s, F32 x, F32 y)
{
    F32 a = (F32)s->a / 100, b = (F32)s->b / 100, t = (F32)s->turn * TAU_F / 64, c = cosf(t), k = sinf(t), px = x - (F32)s->x / 100, py = y - (F32)s->y / 100, qx = px * c + py * k, qy = -px * k + py * c, d = sqrtf(px * px + py * py), w;
    switch (s->op)
    {
    case I_DISC: return d - a; case I_RING: return fabsf(d - a) - b; case I_BOX: return maxf(fabsf(qx) - a, fabsf(qy) - b); case I_LINE: { F32 h = clampf(qy, -a, a); return sqrtf(qx * qx + (qy - h) * (qy - h)) - b; }
    case I_STAR: w = atan2f(qx, qy) / TAU_F * 4; w = fabsf(w - floorf(w + 0.5f)) * 2; return (d - a * (0.16f + 0.84f * powf(1 - w, 2.4f))) * 0.6f;
    case I_MOON: return maxf(d - a, a - b * 0.2f - sqrtf((qx + b * 1.6f) * (qx + b * 1.6f) + (qy + b * 1.2f) * (qy + b * 1.2f)));
    case I_BLADE: w = (qy + a) / (2 * a); return maxf(fabsf(qy) - a, fabsf(qx) - (w > 0.74f ? (w < 0.80f ? b * 2.1f : b * 0.5f) : b * minf(1, w * 3.2f))) * 0.8f;
    case I_FLAME: w = (qy + b) / (2 * b); { F32 bend = 0.18f * a * sinf(w * 6.5f), r = a * sinf(PI_F * powf(clampf(w, 0, 1), 1.5f)); return maxf(fabsf(qx - bend * (1 - w)) - r, fabsf(qy) - b) * 0.8f; }
    case I_BELL: w = (qy + a) / (2 * a); { F32 r = w < 0.12f ? a * 0.16f : w < 0.8f ? a * (0.42f + 0.38f * w * w) : a * 0.95f; F32 body = maxf(fabsf(qx) - r, maxf(-qy - a, qy - a * 0.72f)), tongue = sqrtf(qx * qx + (qy - a * 0.86f) * (qy - a * 0.86f)) - a * 0.17f; return minf(body, tongue); }
    case I_SHIELD: w = (qy + b) / (2 * b); return maxf(fabsf(qx) - a * (w < 0.45f ? 1 : sqrtf(maxf(0, 1 - (w - 0.45f) * (w - 0.45f) / 0.3025f))), fabsf(qy) - b);
    case I_WAVE: return maxf(fabsf(qy - 0.13f * sinf(qx * 6.0f)) - b * (1 - 0.6f * fabsf(qx) / a), fabsf(qx) - a);
    case I_BOLT: { F32 e = qy < 0 ? 0.18f : -0.18f; F32 m = qx - e - qy * -0.42f + (qy < 0 ? 0.02f : 0); return maxf(fabsf(m) - 0.26f * (1 - fabsf(qy) / a) - 0.03f, fabsf(qy) - a); }
    case I_DROP: { F32 r = a * 0.62f; F32 low = sqrtf(qx * qx + (qy - a * 0.38f) * (qy - a * 0.38f)) - r; w = clampf((qy + a) / (a * 1.2f), 0, 1); return qy > a * 0.2f ? low : minf(low, maxf(fabsf(qx) - r * w * 0.95f, -qy - a)); }
    case I_ARROW: w = clampf((qy + a) / (a * 1.1f), 0, 1); return qy < a * 0.1f ? maxf(fabsf(qx) - b * w, -qy - a) : maxf(fabsf(qx) - b * 0.36f, qy - a);
    case I_FOOT: return minf(sqrtf((qx * 1.7f) * (qx * 1.7f) + (qy + 0.12f) * (qy + 0.12f)) - a * 0.8f, minf(sqrtf((qx - a * 0.3f) * (qx - a * 0.3f) + (qy + a * 1.05f) * (qy + a * 1.05f)) - a * 0.2f, sqrtf((qx + a * 0.1f) * (qx + a * 0.1f) + (qy + a * 1.15f) * (qy + a * 1.15f)) - a * 0.2f));
    case I_FANG: w = clampf((qy + b) / (2 * b), 0, 1); return maxf(fabsf(qx) - a * (1 - w), fabsf(qy) - b) * 0.8f;
    case I_CROSS: return minf(maxf(fabsf(qx) - a, fabsf(qy) - b), maxf(fabsf(qy) - a, fabsf(qx) - b));
    default: return 1;
    }
}
#define ICON_SIZE 128u
#define ICON_COLUMNS 12u
static void icons_paint(Ui *u)
{
    U32 rows = (ICON_COUNT + ICON_COLUMNS - 1u) / ICON_COLUMNS, w = ICON_COLUMNS * ICON_SIZE, h = rows * ICON_SIZE, i, x, y, k; U8 *px = calloc(w * h, 4); Image im;
    for (i = 0; i < ICON_COUNT; i++)
    {
        const IconInfo *q = &ICONS[i]; U8 *at = px + ((i / ICON_COLUMNS) * ICON_SIZE * w + (i % ICON_COLUMNS) * ICON_SIZE) * 4u;
        for (y = 0; y < ICON_SIZE; y++) for (x = 0; x < ICON_SIZE; x++)
        {
            F32 fx = ((F32)x + 0.5f) / (ICON_SIZE / 2) - 1, fy = ((F32)y + 0.5f) / (ICON_SIZE / 2) - 1, d = sqrtf(fx * fx + fy * fy), light = 1.25f - 0.55f * d - 0.22f * fy, c[3], glow = 0; U8 *p = at + (y * w + x) * 4u;
            for (k = 0; k < 3u; k++) c[k] = (F32)q->back[k] * light;
            for (k = 0; k < 6u && q->s[k].op; k++) glow = maxf(glow, 1 - clampf(stroke_distance(&q->s[k], fx, fy) * 2.6f, 0, 1));
            for (k = 0; k < 3u; k++) c[k] += (F32)q->front[k] * glow * glow * 0.26f;
            for (k = 0; k < 6u && q->s[k].op; k++)
            {
                const Stroke *s = &q->s[k]; F32 e = stroke_distance(s, fx, fy), dark = clampf(0.5f - (e - 0.055f) * 22, 0, 1), a = clampf(0.5f - e * 30, 0, 1), shade = 1.1f - 0.30f * fy + clampf(-e * 1.2f, 0, 0.12f), tone[3]; U32 n;
                for (n = 0; n < 3u; n++) tone[n] = s->tone == 1 ? q->front[n] : s->tone == 0 ? mixf(q->front[n], 255, 0.45f) : s->tone == 2 ? q->back[n] * 0.7f : 255; for (n = 0; n < 3u; n++) { c[n] = mixf(c[n], q->back[n] * 0.35f, dark * 0.8f); c[n] = mixf(c[n], tone[n] * shade, a); }
            }
            for (k = 0; k < 3u; k++) p[k] = (U8)clampf(c[k], 0, 255); p[3] = 255;
        }
    }
    im.data = px; im.width = (int)w; im.height = (int)h; im.mipmaps = 1; im.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    u->icons = LoadTextureFromImage(im); GenTextureMipmaps(&u->icons); SetTextureFilter(u->icons, TEXTURE_FILTER_TRILINEAR); free(px);
}
static void icon_draw(const Ui *u, U32 icon, F32 x, F32 y, F32 size, F32 light, F32 alpha)
{
    U8 l = (U8)(clampf(light, 0, 1) * 255); Color c = { l, l, l, (U8)(alpha * 255) };
    if (u->round)
    {
        F32 tx = (F32)(icon % ICON_COLUMNS) * ICON_SIZE, ty = (F32)(icon / ICON_COLUMNS) * ICON_SIZE, tw = (F32)u->icons.width, th = (F32)u->icons.height, r = size / 2; U32 i, k;
        rlSetTexture(u->icons.id); rlBegin(RL_QUADS); rlColor4ub(c.r, c.g, c.b, c.a);
        for (i = 0; i < 32u; i++)
        {
            F32 a0 = (F32)i / 32 * TAU_F, a1 = (F32)(i + 1u) / 32 * TAU_F, at[4][2] = { { 0, 0 }, { sinf(a0), cosf(a0) }, { sinf(a1), cosf(a1) }, { sinf(a1), cosf(a1) } };
            for (k = 0; k < 4u; k++) { rlTexCoord2f((tx + ICON_SIZE * (0.5f + 0.47f * at[k][0])) / tw, (ty + ICON_SIZE * (0.5f + 0.47f * at[k][1])) / th); rlVertex2f((x + r + at[k][0] * r) * u->scale, (y + r + at[k][1] * r) * u->scale); }
        }
        rlEnd(); rlSetTexture(0); return;
    }
    DrawTexturePro(u->icons, (Rectangle){ (F32)(icon % ICON_COLUMNS) * ICON_SIZE + 1, (F32)(icon / ICON_COLUMNS) * ICON_SIZE + 1, ICON_SIZE - 2, ICON_SIZE - 2 }, (Rectangle){ x * u->scale, y * u->scale, size * u->scale, size * u->scale }, (Vector2){ 0, 0 }, 0, c);
}
/* A square well with a frame. */
static void slot_frame(const Ui *u, F32 x, F32 y, F32 size, Color edge) { if (u->round) ring(u, x + size / 2, y + size / 2, size / 2 - 0.5f, size / 2 + 1.5f, 0, 360, edge); else box_line(u, x, y, size, size, 4, 1.6f, edge); }

/* ---- equipment is photographed once from its own model ---- */
#define ITEM_PICTURES (CLASS_COUNT + (SLOT_COUNT - 1u) * RARE_COUNT)
#define ALL_PICTURES (ITEM_PICTURES + LAMPLING_COUNT)
#define PICTURE 96u
static U32 item_picture(Item it, U32 class_id) { U32 slot = it.kind - ITEM_GEAR; return slot == SLOT_WEAPON ? class_id : CLASS_COUNT + (slot - 1u) * RARE_COUNT + it.rarity % RARE_COUNT; }
static void items_photograph(App *a)
{
    Ui *u = &a->ui; Gfx *g = &a->gfx; Stage *s = &a->stage; U32 i, k, columns = 8; View keep = g->v; F32 cell = 2.0f / (F32)columns; Matrix flat;
    u->items = LoadRenderTexture((int)(PICTURE * columns), (int)(PICTURE * columns)); SetTextureFilter(u->items.texture, TEXTURE_FILTER_BILINEAR);
    s->count = s->bodies = 0; s->eye = v3(0, 0, 0); s->hurt = s->shine = s->rim = s->aside = 0;
    for (i = 0; i < ITEM_PICTURES; i++)
    {
        M34 m = m34_scale(m34_move(m34_one(), -1 + cell * ((F32)(i % columns) + 0.5f), 1 - cell * ((F32)(i / columns) + 0.5f), 0), cell * 0.5f, cell * 0.5f, cell * 0.5f), q; U32 rare = (i - CLASS_COUNT) % RARE_COUNT; Tint c = tint_of(RARITY_COLORS[rare]), dark = tint_mix(c, tint(70, 60, 74), 0.55f), body = tint_mix(c, tint(150, 120, 96), 0.55f); s->shine = 0.6f;
        if (i < CLASS_COUNT)
        {
            static const U8 hold[CLASS_COUNT] = { HOLD_MAUL, HOLD_KNIFE, HOLD_STAFF, HOLD_BELL }; Outfit o = outfit_blank(); static const F32 GROW[CLASS_COUNT] = { 1.5f, 2.2f, 0.95f, 2.1f }, DOWN[CLASS_COUNT] = { -0.21f, -0.23f, 0, -0.23f }; F32 k2 = GROW[i]; o.metal = i == 3 ? tint(222, 184, 104) : tint(178, 186, 206); o.glow = tint(255, 150, 60); q = m34_turn_z(m, -0.75f); q = m34_scale(q, k2, k2, k2); weapon_put(s, hold[i], m34_move(m34_turn_y(q, i == 1 ? 1.3f : 0.6f), i == 1 ? 0.06f : 0, DOWN[i], 0), &o, 0); if (i == 1) weapon_put(s, hold[i], m34_move(m34_turn_y(m34_scale(m34_turn_z(m, 0.75f), k2, k2, k2), 1.3f), 0, DOWN[1], 0.2f), &o, 0);
        }
        else switch ((i - CLASS_COUNT) / RARE_COUNT)
        {
        case 0: q = m34_turn_y(m34_turn_x(m, 0.25f), 0.5f); put(s, rare >= RARE_RADIANT ? P_HELM : rare == RARE_BRIGHT ? P_HAT : P_HOOD, m34_move(q, 0, rare == RARE_BRIGHT ? -0.55f : -0.1f, 0), rare == RARE_BRIGHT ? 0.4f : 0.56f, rare == RARE_BRIGHT ? 0.44f : 0.56f, rare == RARE_BRIGHT ? 0.4f : 0.56f, body, 0); break;
        case 1: q = m34_move(m34_turn_y(m34_turn_x(m, 0.15f), 0.4f), 0, 0.02f, 0); put(s, P_TORSO, m34_move(q, 0, -0.2f, 0), 0.62f, 0.86f, 0.7f, body, 0); put(s, P_COAT, m34_move(q, 0, -0.12f, 0), 0.62f, 0.62f, 0.5f, dark, 0); put(s, P_BELT, m34_move(q, 0, -0.16f, 0), 0.40f, 0.12f, 0.42f, tint(110, 76, 56), 0); for (k = 0; k < 2u; k++) put(s, P_PAULDRON, m34_turn_z(m34_move(q, k ? 0.5f : -0.5f, 0.52f, 0), k ? -0.5f : 0.5f), 0.26f, 0.26f, 0.28f, rare >= RARE_BRIGHT ? c : body, 0); break;
        case 2: for (k = 0; k < 2u; k++) { q = m34_turn_z(m34_turn_y(m34_move(m, k ? 0.32f : -0.32f, k ? 0.12f : -0.1f, k ? -0.2f : 0.1f), k ? -0.4f : 0.4f), k ? -0.25f : 0.2f); put(s, P_BOOT, m34_turn_x(m34_move(q, 0, -0.1f, 0), 3.14f), 0.001f, 0.001f, 0.001f, c, 0); put(s, P_BALL, m34_move(q, 0, 0.26f, 0), 0.26f, 0.36f, 0.18f, body, 0); put(s, P_BALL, m34_move(q, k ? -0.26f : 0.26f, 0.12f, 0.05f), 0.1f, 0.22f, 0.12f, body, 0); put(s, P_BELT, m34_move(q, 0, -0.22f, 0), 0.23f, 0.34f, 0.26f, dark, 0); } break;
        case 3: for (k = 0; k < 2u; k++) put(s, P_BOOT, m34_turn_y(m34_move(m, k ? 0.3f : -0.26f, k ? 0.2f : -0.02f, k ? -0.3f : 0.2f), 0.9f), 0.31f, 0.44f, 0.33f, k ? dark : body, 0); break;
        default: s->shine = 1; put(s, P_GEM, m34_turn_y(m34_move(m, 0, -0.14f, 0), 0.4f), 0.42f, 0.42f, 0.42f, c, 0.35f + 0.12f * (F32)rare); put(s, P_RING, m34_turn_x(m34_move(m, 0, 0.48f, 0), 1.5708f), 0.22f, 0.4f, 0.22f, tint(214, 170, 96), 0); break;
        }
    }
    s->shine = 0;
    for (i = 0; i < LAMPLING_COUNT; i++)
    {
        static const F32 FIT[RIG_COUNT][2] = { [RIG_BIPED] = { 1.05f, 1.15f }, [RIG_QUAD] = { 0.68f, 0.95f }, [RIG_FLOATER] = { 1.05f, 1.05f }, [RIG_GIANT] = { 1.15f, 1.5f }, [RIG_CRAWLER] = { 0.55f, 0.95f }, [RIG_MOTH] = { 1.5f, 1.35f } };       /* middle and half height */
        U32 at = ITEM_PICTURES + i, rig = MOBS[LAMPLINGS[i].mob].rig;
        F32 k2 = cell * 0.46f / FIT[rig][1] / LAMPLINGS[i].size;
        M34 m = m34_turn_y(m34_turn_x(m34_scale(m34_move(m34_one(), -1 + cell * ((F32)(at % columns) + 0.5f), 1 - cell * ((F32)(at / columns) + 0.5f), 0), k2, k2, k2), 0.22f), 0.55f);
        Moves v; memset(&v, 0, sizeof v); v.time = 0.6f;
        lampling_put(s, m34_move(m, 0, -FIT[rig][0] * LAMPLINGS[i].size, 0), i, &v);
    }
    stage_sort(s);
    flat = MatrixOrtho(-1, 1, -1, 1, -10, 10); g->v.view = flat; g->v.shadow_matrix = MatrixScale(100, 100, 100); g->v.lamp_count = 0; g->v.eye = v3(0, 0, 60); g->v.fog[0] = g->v.fog[1] = g->v.fog[2] = g->v.fog[3] = 0;
    { F32 v[7][3] = { { 0.45f, 0.62f, 0.64f }, { 1.7f, 1.55f, 1.35f }, { 0.62f, 0.64f, 0.78f }, { 0.36f, 0.32f, 0.34f }, { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 } }; memcpy(g->v.sun, v[0], 12); memcpy(g->v.sun_color, v[1], 12); memcpy(g->v.sky_color, v[2], 12); memcpy(g->v.earth_color, v[3], 12); }
    BeginTextureMode(u->items); ClearBackground((Color){ 0, 0, 0, 0 }); rlEnableDepthTest(); rlEnableDepthMask(); rlDisableBackfaceCulling();
    rlSetBlendFactorsSeparate(RL_ONE, RL_ZERO, RL_ZERO, RL_ONE, RL_FUNC_ADD, RL_FUNC_ADD); rlEnableColorBlend(); rlSetBlendFactors(RL_ONE, RL_ZERO, RL_FUNC_ADD); rlSetBlendMode(RL_BLEND_CUSTOM);
    draw_parts(&a->scene, g, s, SH_PART); shade_use(g, SH_SKIN); shade_vec4(g, SH_SKIN, UN_A, 0, 0, 0, 0); draw_bodies(g, s, SH_SKIN, 0, 0, -1); rlDisableShader(); rlDisableDepthTest(); rlSetBlendMode(RL_BLEND_ALPHA); EndTextureMode();
    s->count = s->bodies = 0; g->v = keep;
}
/* The parts shader leaves glow in alpha, so pictures are laid down with their own colours added onto a dark well. */
static void item_draw(const Ui *u, Item it, U32 class_id, F32 x, F32 y, F32 size, F32 light)
{
    static const F32 back = 0.30f; const U8 *c = RARITY_COLORS[it.rarity % RARE_COUNT];
    if (!it.kind) return;
    if (it.kind >= ITEM_BLOOM || it.kind >= ITEM_TONIC) { U32 i; for (i = 0; i < COUNT_OF(GOODS); i++) if (GOODS[i].kind == it.kind) icon_draw(u, ICON_GOODS + i, x, y, size, light, 1); if (it.count > 1) text_right(u, FONT_BOLD, x + size - 3, y + size - 18, PAPER, TextFormat("%u", it.count)); return; }
    { U32 p = item_picture(it, class_id); U8 l = (U8)(light * 255);
      box_fade(u, x, y, size, size, rgba((U32)(c[0] * back), (U32)(c[1] * back), (U32)(c[2] * back), 1), rgba((U32)(c[0] * back * 0.45f), (U32)(c[1] * back * 0.45f), (U32)(c[2] * back * 0.45f), 1));
      rlDrawRenderBatchActive(); rlSetBlendFactors(RL_ONE, RL_ONE, RL_FUNC_ADD); BeginBlendMode(BLEND_CUSTOM);
      DrawTexturePro(u->items.texture, (Rectangle){ (F32)(p % 8u) * PICTURE, (F32)(7u - p / 8u) * PICTURE, PICTURE, -(F32)PICTURE }, (Rectangle){ x * u->scale, y * u->scale, size * u->scale, size * u->scale }, (Vector2){ 0, 0 }, 0, (Color){ l, l, l, 255 }); EndBlendMode(); }
    if (it.plus) text_right(u, FONT_BOLD, x + size - 3, y + size - 18, EMBER, TextFormat("+%u", it.plus));
}

static void lampling_picture(const Ui *u, U32 kind, F32 x, F32 y, F32 size, F32 light)
{
    U32 p = ITEM_PICTURES + kind; U8 l = (U8)(light * 255);
    rlDrawRenderBatchActive(); rlSetBlendFactors(RL_ONE, RL_ONE, RL_FUNC_ADD); BeginBlendMode(BLEND_CUSTOM);
    DrawTexturePro(u->items.texture, (Rectangle){ (F32)(p % 8u) * PICTURE, (F32)(7u - p / 8u) * PICTURE, PICTURE, -(F32)PICTURE }, (Rectangle){ x * u->scale, y * u->scale, size * u->scale, size * u->scale }, (Vector2){ 0, 0 }, 0, (Color){ l, l, l, 255 }); EndBlendMode();
}

/* ---- the map: the island seen from straight above ---- */
#define MAP_SIZE 768u
static void map_paint(Ui *u, const Island *is)
{
    U8 *px = malloc(MAP_SIZE * MAP_SIZE * 4u); U32 x, z, i; Image im;
    for (z = 0; z < MAP_SIZE; z++) for (x = 0; x < MAP_SIZE; x++)
    {
        U8 c[4], *p = px + (z * MAP_SIZE + x) * 4u; F32 h = island_grid_height(is, x, z), r = island_grid_height(is, minu(x + 1u, GRID_N - 1u), z), d = island_grid_height(is, x, minu(z + 1u, GRID_N - 1u)), light = clampf(1.02f + (h - r) * 0.16f + (h - d) * 0.16f, 0.5f, 1.5f), o[3]; { Vert q; ground_color(is, x, z, h, &q); memcpy(c, q.c, 4); }
        for (i = 0; i < 3u; i++) o[i] = (F32)c[i] * light * 1.08f; { F32 road = stepf(90, 190, is->road[z * GRID_N + x]); static const F32 path[3] = { 222, 204, 164 }; for (i = 0; i < 3u; i++) o[i] = mixf(o[i], path[i], road * 0.9f); }
        if (h < 0) { static const F32 shallow[3] = { 112, 172, 178 }, deep[3] = { 44, 74, 104 }; F32 t = clampf(-h / 9, 0, 1); for (i = 0; i < 3u; i++) o[i] = mixf(shallow[i], deep[i], sqrtf(t)); if (h > -0.5f) for (i = 0; i < 3u; i++) o[i] = 214; }
        for (i = 0; i < 3u; i++) p[i] = (U8)clampf(o[i], 0, 255); p[3] = 255;
    }
    for (i = 0; i < is->prop_count; i++) { const Prop *q = &is->props[i]; U32 ax = (U32)(q->x / 2), az = (U32)(q->z / 2), k; U8 *p; if (ax >= MAP_SIZE || az >= MAP_SIZE) continue; p = px + (az * MAP_SIZE + ax) * 4u; if (q->kind == PROP_PINE || q->kind == PROP_BIRCH || q->kind == PROP_THISTLE) for (k = 0; k < 3u; k++) p[k] = (U8)(p[k] * 0.68f); if (q->kind == PROP_HOUSE || q->kind == PROP_TENT) { S32 a, b; for (a = -2; a <= 2; a++) for (b = -2; b <= 2; b++) if (az + (U32)a < MAP_SIZE && ax + (U32)b < MAP_SIZE) { p = px + ((az + (U32)a) * MAP_SIZE + ax + (U32)b) * 4u; p[0] = 150; p[1] = 76; p[2] = 62; } } }
    im.data = px; im.width = im.height = MAP_SIZE; im.mipmaps = 1; im.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8; u->map = LoadTextureFromImage(im); SetTextureFilter(u->map, TEXTURE_FILTER_BILINEAR); SetTextureWrap(u->map, TEXTURE_WRAP_CLAMP); free(px);
}
