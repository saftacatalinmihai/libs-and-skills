/* lamp.h - the last lamp as one sees it: the lamp itself, its gates, and what the screen says of the waves.
   The rules are in sim_hold.h; everything here is read from the frame. */
static const char *const GATE_SIDES[4] = { "north", "south", "west", "east" };
static int hold_on(const App *a) { return a->space && a->frame.depth == DIG_HOLD; }
static const Actor *hold_lamp(const App *a) { U32 i; for (i = 0; i < ACTOR_MAX; i++) if (a->actors[i].id && a->actors[i].t.kind == KIND_BEACON) return &a->actors[i]; return NULL; }

static const char *hold_gates_text(U32 bits)
{
    static char out[64]; U32 i, n = 0, left = 0; for (i = 0; i < 4u; i++) left += bits >> i & 1u;
    out[0] = 0; if (left == 4u) return "from everywhere"; snprintf(out, sizeof out, "from the "); n = (U32)strlen(out);
    for (i = 0; i < 4u; i++) if (bits >> i & 1u) { left--; n += (U32)snprintf(out + n, sizeof out - n, "%s%s", GATE_SIDES[i], left > 1u ? ", " : left ? " and " : ""); }
    return out;
}
static void hold_follow(App *a, const WireFrame *f)
{   /* what the new frame says that the last one did not */
    const Actor *lamp = hold_lamp(a); U32 low = lamp ? lamp->life < 0.25f ? 2u : lamp->life < 0.5f ? 1u : 0u : 0u;
    if (f->depth != DIG_HOLD || !f->space) { a->hold_wave = a->hold_low = 0; return; }
    if (f->leaders_left != a->hold_wave) { a->hold_wave = f->leaders_left; if (a->hold_wave > 1u && !f->dig_done) { big_show(a, C_GOLD, TextFormat("Wave %u", a->hold_wave), TextFormat("They come %s%s%s%s", hold_gates_text(f->omens[0]), a->hold_wave % 5u ? "" : ", and somebody leads them", f->omens[1] ? ". " : "", f->omens[1] ? OMENS[(f->omens[1] - 1u) % OMEN_COUNT].name : "")); sound_play(&a->sound, a->hold_wave % 5u ? S_CHIME : S_TIDE, 0.8f, 0); } }
    if (low > a->hold_low && !f->dig_done) { big_show(a, C_RED, low == 2u ? "The lamp is nearly out" : "The lamp gutters", "Turn them away from it"); sound_play(&a->sound, S_WARN, 0.9f, 0); }
    a->hold_low = low;
}
static void hold_draw_lamp(App *a, Actor *q, F32 seed)
{
    Fx *f = &a->fx; int lit = !(q->state & ES_DEAD) && q->life > 0; F32 k = 0.55f + 0.45f * q->life, beat = q->life < 0.5f ? 0.8f + 0.2f * sinf(a->time * 9) : 1, ex = a->gfx.v.eye.x - q->x, ez = a->gfx.v.eye.z - q->z, near = 1.15f / maxf(0.1f, sqrtf(ex * ex + ez * ez)); Tint c = tint(255, 196, 104);
    scene_put_simple(&a->scene, MORE_COLD_LAMP, q->x, q->y, q->z, 0, 1.9f); q->top = q->y + 5.6f;
    if (!lit) return;
    fx_fire(f, q->x + ex * near, q->y + 2.6f, q->z + ez * near, 1.25f * k * beat, seed, a->time, c); fx_sprite(f, q->x + ex * near, q->y + 3.4f, q->z + ez * near, 7 * k * beat, c, 0.4f, SPRITE_DOT, 0.6f, 0);
    scene_lamp(&a->scene, q->x, q->y + 4, q->z, 14 + 16 * q->life, 1.7f * beat, 1.2f * beat, 0.62f * beat);
}
static void hold_draw_gates(App *a)
{   /* a cold light over each way the next ones will come */
    static const F32 AT[4][2] = { { 96, 70 }, { 96, 122 }, { 70, 96 }, { 122, 96 } }; U32 i, k; Tint c = tint(150, 170, 255);
    if (!hold_on(a) || a->frame.dig_done) return;
    for (i = 0; i < 4u; i++) if (a->frame.omens[0] >> i & 1u)
    {
        for (k = 0; k < 3u; k++) { F32 o = ((F32)k - 1) * 2.4f, x = AT[i][0] + (i < 2u ? o : 0), z = AT[i][1] + (i < 2u ? 0 : o); fx_sprite(&a->fx, x, 1.7f + 0.3f * sinf(a->time * 1.3f + (F32)k * 2), z, 4.2f, c, 0.2f + 0.05f * sinf(a->time * 2 + (F32)k), SPRITE_DOT, 0.5f, 0); }
        scene_lamp(&a->scene, AT[i][0], 2.6f, AT[i][1], 13, 0.4f, 0.55f, 1.3f);
        if (rng01(&a->fx.rng) < a->dt * 9) { Particle *p = fx_particle(&a->fx, AT[i][0] + fx_rand(&a->fx, -3, 3), 0.3f, AT[i][1] + fx_rand(&a->fx, -3, 3), c, SPRITE_DOT, 0.14f, 1.6f); p->vy = 1.1f; }
    }
}
/* Beside the small map: the wave, how many, and the lamp. Returns how high it was. */
static F32 hold_tracker(App *a, F32 x, F32 y)
{
    Ui *u = &a->ui; const WireFrame *f = &a->frame; const Actor *lamp = hold_lamp(a); F32 life = lamp && !f->dig_done ? lamp->life : 0;
    box_round(u, x - 10, y, 178, f->dig_done ? 30 : 74, 7, rgba(24, 19, 32, 0.7f));
    if (f->dig_done) { text_shadow(u, FONT_BOLD, x, y + 6, GOOD, "It is dark. Find the stair"); return 36; }
    text_shadow(u, FONT_BOLD, x, y + 4, PAPER, TextFormat("Wave %u", f->leaders_left)); if (f->hold_best) text_right(u, FONT_SMALL, x + 160, y + 6, FAINT, TextFormat("best %u", f->hold_best));
    text_shadow(u, FONT_TEXT, x, y + 21, f->descent_par ? EMBER : FAINT, f->descent_par ? TextFormat("They come in %u", f->descent_par) : TextFormat("Foes left: %u", f->foes_left));
    text_shadow(u, FONT_TEXT, x, y + 39, life < 0.25f ? BAD : EMBER, TextFormat("The lamp: %d%%", (int)(life * 100 + 0.5f))); if (f->omens[2]) text_right(u, FONT_SMALL, x + 160, y + 41, rgb3(CLASSES[CLASS_BULWARK].color, 1), "shielded"); bar(u, x, y + 59, 158, 8, life, 0, life < 0.25f ? BAD : EMBER);
    if (f->omens[1]) { const OmenInfo *o = &OMENS[(f->omens[1] - 1u) % OMEN_COUNT]; F32 h = 21 + text_wrap(u, FONT_SMALL, 0, 0, 160, rgba(0, 0, 0, 0), o->text); box_round(u, x - 10, y + 80, 178, h, 7, rgba(44, 22, 40, 0.72f)); text_shadow(u, FONT_BOLD, x, y + 82, rgba(236, 150, 200, 1), o->name); text_wrap(u, FONT_SMALL, x, y + 98, 160, FAINT, o->text); return 84 + h; }
    return 80;
}
