/* title.h - before the island: who one is, and where. Tallowmere at first light behind it. */

static const char *const NAME_HEAD[] = { "Al", "Bram", "Cor", "Del", "Ed", "Fen", "Gar", "Hal", "Is", "Jor", "Kes", "Lor", "Mar", "Nes", "Or", "Per", "Quill", "Ros", "Sel", "Tam", "Ul", "Ves", "Wil", "Yar" };
static const char *const NAME_TAIL[] = { "a", "ber", "win", "dric", "en", "ora", "is", "mund", "ley", "na", "ric", "sey", "ta", "wyn", "ella", "o" };
static void name_invent(App *a) { U32 r = (U32)random_seed(); snprintf(a->create_name, sizeof a->create_name, "%s%s", NAME_HEAD[r % COUNT_OF(NAME_HEAD)], NAME_TAIL[(r >> 8) % COUNT_OF(NAME_TAIL)]); }
static U32 characters_count(const App *a) { U32 i, n = 0; for (i = 0; i < CHARACTER_MAX; i++) n += a->settings.characters[i].name[0] != 0; return n; }

static void settings_save(App *a) { store_settings_write(save_path("settings.marshal"), &a->settings); save_flush(); a->save_settings = 0; }

static void title_enter(App *a, U32 slot, int shared)
{
    const Character *c = &a->settings.characters[slot]; if (!c->name[0]) return;
    if (!net_open(a, shared ? a->settings.server : "")) return;
    memcpy(a->link.me.token, c->token, 16); memcpy(a->link.me.name, c->name, NAME_MAX_LR); a->link.me.class_id = c->class_id; memcpy(a->link.me.look, c->look, 4);
    a->slot = slot; a->mode = MODE_PLAY; a->panel = PANEL_NONE; a->hint = 0; a->hint_time = 0; a->chat_count = 0; a->big_time = 0; a->fade = 1; a->has_frame = 0; memset(a->notes, 0, sizeof a->notes); memset(a->loot, 0, sizeof a->loot);
    chat_add(a, "", C_GREY, a->touch ? "Welcome. Help lies behind the button with three lines." : a->pad ? "Welcome. Start opens the menu, where How it goes lists the buttons." : "Welcome. Press F5 for the keys, Enter to talk."); sound_play(&a->sound, S_DONE, 0.6f, 0);
}
/* Did this page come from a world that is awake? The page asks its server now and then. */
static void title_world(App *a)
{
    a->awake = -1;
#if defined(PLATFORM_WEB)
    a->awake = EM_ASM_INT({
        var now = Date.now();
        if (Module.server && !(Module.asked > now - 10000)) { Module.asked = now; fetch('/health', { cache: 'no-store' }).then(function(r) { return r.json(); }).then(function(j) { Module.awake = j.online | 0; }).catch(function() { Module.awake = -1; if (!Module.found) Module.asked = Infinity; }); }
        if (Module.awake >= 0) Module.found = 1;
        return Module.awake === undefined ? -1 : Module.awake; });
#endif
}
static int text_field(App *a, F32 x, F32 y, F32 w, char *text, U32 capacity, int active)
{
    Ui *u = &a->ui; U32 n = (U32)strlen(text); int c, over = inside(u, x, y, w, 34); box_round(u, x, y, w, 34, 6, rgba(14, 11, 22, 0.95f)); box_line(u, x, y, w, 34, 6, 1.3f, active ? EMBER : rgba(120, 96, 76, 1)); text_at(u, FONT_LARGE, x + 12, y + 6, PAPER, text); if (active && (int)(a->time * 2) & 1) box(u, x + 14 + text_width(u, FONT_LARGE, text), y + 7, 1.6f, 20, PAPER);
    if (active) { while ((c = GetCharPressed()) != 0) if (n + 1u < capacity && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (capacity > 20 && c > 32 && c < 127))) { text[n++] = (char)c; text[n] = 0; } if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && n) text[n - 1u] = 0; } return over && u->pressed;
}
#if defined(PLATFORM_WEB)
/* A phone has no keys: ask the browser for the words instead. */
EM_JS(void, web_ask, (const char *title, char *out, int capacity), { var v = window.prompt(UTF8ToString(title), UTF8ToString(out)); if (v !== null) stringToUTF8(v, out, capacity); });
#endif
static void name_clean(char *t) { U32 i, n = 0; for (i = 0; t[i] && n < 12u; i++) if ((t[i] >= 'a' && t[i] <= 'z') || (t[i] >= 'A' && t[i] <= 'Z')) { t[n] = t[i]; n++; } t[n] = 0; if (n && t[0] >= 'a') t[0] = (char)(t[0] - 32); }

/* The server this page came from, whatever was typed before. */
static void web_home(App *a)
{
#if defined(PLATFORM_WEB)
    EM_ASM({ stringToUTF8(Module.server, $0, $1); }, a->settings.server, (int)sizeof a->settings.server);
#else
    (void)a;
#endif
}
static void title_pick(App *a)
{
    Ui *u = &a->ui; F32 x = 40, y = maxf(16, u->h / 2 - 190), w = 300; U32 i, n = characters_count(a); int here = 0; Settings *s = &a->settings;
    text_mid(u, FONT_HUGE, u->w * 0.62f, u->h * 0.07f, EMBER, "Lanternreach"); text_mid(u, FONT_LARGE, u->w * 0.62f, u->h * 0.07f + 50, PAPER, "One night every lamp on the island went out but one town's.");
    board(u, x, y, w, 380, "Who are you?");
    for (i = 0; i < CHARACTER_MAX; i++) if (s->characters[i].name[0])
    {
        const Character *c = &s->characters[i]; F32 py = y + 54 + (F32)here * 44; int over = inside(u, x + 14, py, w - 28, 40), on = a->slot == i; here++; box_round(u, x + 14, py, w - 28, 40, 6, on ? rgba(112, 76, 56, 1) : over ? rgba(70, 54, 62, 1) : rgba(24, 19, 32, 0.7f)); if (on) box_line(u, x + 14, py, w - 28, 40, 6, 1.4f, EMBER);
        icon_draw(u, c->class_id * ABILITY_SLOTS, x + 19, py + 5, 30, 1, 1); text_shadow(u, FONT_LARGE, x + 58, py + 1, PAPER, c->name); text_shadow(u, FONT_SMALL, x + 58, py + 21, rgb3(CLASSES[c->class_id % CLASS_COUNT].color, 1), TextFormat("Level %u %s", maxu(1, c->level), CLASSES[c->class_id % CLASS_COUNT].name)); if (over && u->pressed) { a->slot = i; a->leave_ask = 0; sound_play(&a->sound, S_CLICK, 0.4f, 0); }
    }
    if (n < CHARACTER_MAX && button(u, x + 14, y + 54 + (F32)here * 44, w - 28, 36, "Somebody new", 1)) { a->mode = MODE_CREATE; a->create_look[0] = 1; a->create_look[1] = 8; a->create_look[2] = 2; a->create_look[3] = 0; a->naming = 0; name_invent(a); sound_play(&a->sound, S_OPEN, 0.4f, 0); }
    if (n && s->characters[a->slot % CHARACTER_MAX].name[0] && tab(u, x + 14, y + 344, 86, a->leave_ask ? "Sure?" : "Forget", 0)) { if (a->leave_ask) { memset(&s->characters[a->slot], 0, sizeof s->characters[0]); for (i = 0; i < CHARACTER_MAX; i++) if (s->characters[i].name[0]) { a->slot = i; break; } a->leave_ask = 0; a->save_settings = 1; } else a->leave_ask = 1; }
    if (n && s->characters[a->slot % CHARACTER_MAX].name[0])
    {
        F32 cx = u->w * 0.62f; if (button(u, cx - 130, u->h - 74, 260, 48, a->pad ? "Light the lamp (Start)" : "Light the lamp", 1) || ((IsKeyPressed(KEY_ENTER) || a->pad_use) && !a->edit_server)) { if (a->awake >= 0) web_home(a); title_enter(a, a->slot, a->awake >= 0); }
        if (a->awake < 0) text_mid(u, FONT_SMALL, cx, u->h - 22, FAINT, "Your own island, with seven travellers the game itself plays"); else { text_mid(u, FONT_BOLD, cx, u->h - 98, GOOD, a->awake ? TextFormat("%d awake on the shared island", a->awake) : "The shared island is quiet. Be the first"); if (tab(u, cx - 60, u->h - 24, 120, "Alone instead", 0)) title_enter(a, a->slot, 0); }
        cx = u->w - 170; { F32 by = u->w > 1000 ? u->h - 150 : 112; board(u, cx - 140, by, 290, 124, NULL); text_shadow(u, FONT_BOLD, cx - 124, by + 10, PAPER, "Play with others"); if (text_field(a, cx - 124, by + 34, 258, s->server, sizeof s->server, a->edit_server)) {
#if defined(PLATFORM_WEB)
            if (a->touch) web_ask("Server address", s->server, sizeof s->server); else
#endif
            a->edit_server = 1; } else if (u->pressed) a->edit_server = 0; if (!s->server[0] && !a->edit_server) text_shadow(u, FONT_TEXT, cx - 112, by + 41, FAINT, "server address"); if (button(u, cx - 124, by + 78, 258, 32, "Join", s->server[0] != 0)) { a->save_settings = 1; title_enter(a, a->slot, 1); } }
    }
    if (a->net_text[0]) text_mid(u, FONT_LARGE, u->w * 0.62f, u->h - 112, BAD, a->net_text);
}

static void title_create(App *a)
{
    static const char *const ROLE[3] = { "Holds the line", "Deals the harm", "Mends the rest" }; static const char *const ROWS[4] = { "Skin", "Hair", "Colour of hair", "Cloth" }; Ui *u = &a->ui; U32 i, k; F32 w = 356, x = 26, y = maxf(8, u->h / 2 - 225), rx = u->w - 296; const ClassInfo *c = &CLASSES[a->create_class % CLASS_COUNT];
    board(u, x, y, w, 450, "Somebody new"); if (close_button(u, x + w - 38, y + 8)) { a->mode = MODE_TITLE; return; }
    for (i = 0; i < CLASS_COUNT; i++) { F32 py = y + 54 + (F32)i * 76; int over = inside(u, x + 14, py, w - 28, 71), on = a->create_class == i; box_round(u, x + 14, py, w - 28, 71, 7, on ? rgba(112, 76, 56, 1) : over ? rgba(70, 54, 62, 1) : rgba(24, 19, 32, 0.7f)); if (on) box_line(u, x + 14, py, w - 28, 71, 7, 1.5f, EMBER); icon_draw(u, i * ABILITY_SLOTS, x + 22, py + 10, 50, 1, 1); text_shadow(u, FONT_LARGE, x + 84, py + 3, rgb3(CLASSES[i].color, 1), CLASSES[i].name); text_right(u, FONT_SMALL, x + w - 24, py + 7, FAINT, ROLE[CLASSES[i].role]); text_wrap(u, FONT_SMALL, x + 84, py + 27, w - 116, PAPER, CLASSES[i].pitch); if (over && u->pressed) { a->create_class = i; sound_play(&a->sound, S_CLICK, 0.5f, 0); } }
    for (i = 0; i < 6u; i++) { U32 q = a->create_class * ABILITY_SLOTS + (i < 3u ? i : i + 1u + (i == 5u)); F32 px = x + 18 + (F32)i * 55; icon_draw(u, q, px, y + 372, 48, 1, 1); slot_frame(u, px, y + 372, 48, rgba(120, 96, 76, 1)); if (inside(u, px, y + 372, 48, 48)) tip_set(u, px + 24, y + 366, ABILITIES[q].name, c->color, ABILITIES[q].text); } text_mid(u, FONT_SMALL, x + w / 2, y + 424, FAINT, "A few of what you will learn");
    board(u, rx, y + 40, 270, 370, NULL); text_shadow(u, FONT_BOLD, rx + 18, y + 54, PAPER, "Name");
    if (text_field(a, rx + 18, y + 76, 170, a->create_name, 13, a->naming)) {
#if defined(PLATFORM_WEB)
        if (a->touch) { web_ask("Your name", a->create_name, sizeof a->create_name); name_clean(a->create_name); } else
#endif
        a->naming = 1; } else if (u->pressed) a->naming = 0; if (button(u, rx + 196, y + 77, 58, 32, "Other", 1)) name_invent(a);
    for (i = 0; i < 4u; i++) { F32 py = y + 126 + (F32)i * 44; const U8 (*pal)[3] = i == 0 ? SKINS : i == 2 ? HAIRS : CLOTHS; text_shadow(u, FONT_BOLD, rx + 18, py, PAPER, ROWS[i]); if (i == 1u) { static const char *const H[6] = { "Short", "Long", "Bun", "Wild", "Beard", "Hat" }; for (k = 0; k < 6u; k++) { int on = k < 4u ? (a->create_look[1] & 3u) == k : k == 4u ? a->create_look[1] >> 2 & 1u : !(a->create_look[1] & 8u); if (tab(u, rx + 14 + (F32)(k % 6u) * 41, py + 18, 40, H[k], on)) a->create_look[1] = (U8)(k < 4u ? (a->create_look[1] & ~3u) | k : a->create_look[1] ^ (k == 4u ? 4u : 8u)); } continue; }
        for (k = 0; k < 8u; k++) { F32 px = rx + 30 + (F32)k * 29.5f; U32 v = i == 3u ? a->create_look[3] & 7u : a->create_look[i]; Color col = i == 3u && !k ? rgb3(c->color, 1) : rgb3(pal[k], 1); int over = inside(u, px - 14, py + 18, 28, 26); disc(u, px, py + 30, over ? 12.5f : 11, col); if (v == k) ring(u, px, py + 30, 12, 14, 0, 360, EMBER); if (over && u->pressed) { if (i == 3u) a->create_look[3] = (U8)((a->create_look[3] & 8u) | k); else a->create_look[i] = (U8)k; sound_play(&a->sound, S_CLICK, 0.3f, 0); } } }
    if (tab(u, rx + 18, y + 306, 112, "Slender", !(a->create_look[3] & 8u))) a->create_look[3] &= 7u; if (tab(u, rx + 138, y + 306, 112, "Broad", a->create_look[3] & 8u)) a->create_look[3] |= 8u;
    { U32 len = (U32)strlen(a->create_name); int here = a->awake >= 0, go = button(u, rx + 18, y + (here ? 340 : 348), 234, here ? 36 : 44, a->pad ? "Come ashore (Start)" : "Come ashore", len >= 2u) || ((IsKeyPressed(KEY_ENTER) || a->pad_use) && len >= 2u) ? 1 : here && tab(u, rx + 18, y + 380, 234, "Alone instead", 0) && len >= 2u ? 2 : 0; if (go) { for (i = 0; i < CHARACTER_MAX; i++) if (!a->settings.characters[i].name[0]) { Character *h = &a->settings.characters[i]; U64 r0 = random_seed(), r1; r1 = random_seed() ^ (r0 << 7) ^ (U64)(GetTime() * 1e6); memset(h, 0, sizeof *h); name_clean(a->create_name); memcpy(h->token, &r0, 8); memcpy(h->token + 8, &r1, 8); text_copy(h->name, NAME_MAX_LR, a->create_name); h->class_id = (U8)a->create_class; h->level = 1; memcpy(h->look, a->create_look, 4); a->naming = 0; if (here && go == 1) web_home(a); settings_save(a); title_enter(a, i, here && go == 1); break; } } }
}

/* the hero stands by the lamp while one decides */
static void title_stage(App *a, F32 *sx, F32 *sz)
{
    Stage *s = &a->stage; const Character *c = &a->settings.characters[a->slot % CHARACTER_MAX]; F32 x = PLACES[AT_TALLOWMERE].x + 6, z = PLACES[AT_TALLOWMERE].z + 9, y = island_height(a->island, x, z); Moves m; int create = a->mode == MODE_CREATE; U32 class_id = create ? a->create_class : c->class_id; Outfit o;
    s->count = 0; *sx = x; *sz = z; if (!create && !c->name[0]) return; o = outfit_player(class_id % CLASS_COUNT, create ? a->create_look : c->look, create ? 0 : c->level > 14u ? 3u : c->level > 6u ? 2u : 0, create ? 0 : c->level > 14u ? 3u : c->level > 6u ? 2u : 0); memset(&m, 0, sizeof m); m.time = a->time; m.seed = 2; a->create_turn += a->dt * (create ? 0.35f : 0); biped_draw(s, m34_turn_y(m34_move(m34_one(), x, y, z), PI_F + (class_id == CLASS_BULWARK ? 1.15f : -0.35f) + (create ? 0.4f * sinf(a->create_turn) : 0.3f * sinf(a->time * 0.2f))), &o, &m); scene_lamp(&a->scene, x + 1, y + 2, z - 1.6f, 9, 1.0f, 0.68f, 0.38f);
}
