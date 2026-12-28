/* play.h - from frames to a living picture: prediction, playback, hands, camera, and what each event looks like. */

static void sound_at(App *a, U32 kind, F32 volume, F32 x, F32 z)
{
    F32 dx = x - a->px, dz = z - a->pz, d = sqrtf(dx * dx + dz * dz), right = -dx * cosf(a->cam_yaw) + dz * sinf(a->cam_yaw);
    volume *= clampf(1.15f - d / 42.0f, 0, 1); if (volume > 0.02f) sound_play(&a->sound, kind, volume, d > 1 ? clampf(right / (d + 6), -0.8f, 0.8f) : 0);
}
static int trip_step(App *a, const Space *s);       /* trip.h */
static void trip_next(App *a);
static void trip_begin(App *a, U32 kind, U32 what, F32 x, F32 z);
static void note_show(App *a, const U8 color[3], const char *text)
{
    U32 i; for (i = 0; i < COUNT_OF(a->notes); i++) if (a->notes[i].age < 2.0f && !strcmp(a->notes[i].text, text)) { a->notes[i].age = minf(a->notes[i].age, 0.2f); return; }
    i = a->note_next++ % COUNT_OF(a->notes); text_copy(a->notes[i].text, sizeof a->notes[i].text, text); a->notes[i].age = 0; memcpy(a->notes[i].color, color, 3);
}
static void big_show(App *a, const U8 color[3], const char *big, const char *small) { text_copy(a->big, sizeof a->big, big); text_copy(a->small, sizeof a->small, small); memcpy(a->big_color, color, 3); a->big_time = 4.2f; }
static void chat_add(App *a, const char *who, const U8 color[3], const char *text)
{
    U32 i = a->chat_count++ % COUNT_OF(a->chat); text_copy(a->chat[i].who, sizeof a->chat[i].who, who); text_copy(a->chat[i].text, sizeof a->chat[i].text, text); memcpy(a->chat[i].color, color, 3); a->chat[i].age = 0; a->chat_wake = maxf(a->chat_wake, 7);
}
static const U8 C_PLAIN[3] = { 222, 214, 200 }, C_GOLD[3] = { 255, 212, 120 }, C_RED[3] = { 255, 118, 98 }, C_GREEN[3] = { 160, 232, 150 }, C_BLUE[3] = { 150, 206, 255 }, C_FOG[3] = { 214, 224, 240 }, C_VIOLET[3] = { 206, 176, 255 }, C_GREY[3] = { 164, 156, 150 };

static int foe_is(const Actor *q) { return q && !(q->state & ES_DEAD) && (q->t.kind == KIND_MOB || (q->t.kind == KIND_PLAYER && q->t.flags & TF_HOSTILE)); }
static Actor *self_of(App *a) { return actor_find(a, a->frame.self); }
static Space play_space(const App *a) { Space s; s.island = a->island; s.dig = a->space ? &a->scene.dig : NULL; return s; }
static F32 actor_size(const Actor *q) { return q->t.kind == KIND_MOB ? maxf(0.4f, (F32)q->t.size / 10) : 1; }

static const U8 WATCH_COLORS[3][3] = { { 214, 206, 196 }, { 255, 146, 62 }, { 96, 190, 255 } };
static Tint watch_tint(U32 side) { const U8 *c = WATCH_COLORS[side < 3u ? side : 0]; return tint(c[0], c[1], c[2]); }
static void watch_world(App *a, F32 dt);
static void lamplings_world(App *a, F32 dt);

/* ---- words for the server's short notices ---- */
static void notice(App *a, U32 what, S32 v)
{
    const char *t = NULL; const U8 *c = C_RED; U32 s = S_ERROR;
    switch (what)
    {
    case NOTE_NO_TARGET: t = "No target"; break; case NOTE_TOO_FAR: t = "Too far away"; break; case NOTE_NOT_READY: t = "Not ready yet"; break; case NOTE_NO_SIGHT: t = "Something is in the way"; break;
    case NOTE_NO_RESOURCE: t = TextFormat("Not enough %s", CLASSES[a->frame.class_id % CLASS_COUNT].resource); break; case NOTE_NO_CHARGE: t = TextFormat("Needs %s first", CLASSES[a->frame.class_id % CLASS_COUNT].charge); break;
    case NOTE_BAG_FULL: t = "Your bag is full"; break; case NOTE_NO_GOLD: t = "Not enough gold"; break; case NOTE_LEVEL: t = TextFormat("Needs level %d", v); break; case NOTE_IN_FIGHT: t = "Not while fighting"; break;
    case NOTE_PARTY_FULL: t = v ? "Every stair is taken. Try again soon" : "The company is full"; break; case NOTE_LEADER_ONLY: t = "Only the leader can do that"; break; case NOTE_NO_GLIM: t = "Not enough materials"; break;
    case NOTE_SEALED: t = "Sealed until the leaders here fall"; break; case NOTE_NO_STAG: t = "You have no stag yet. A quest at level 6 leads to one"; break; case NOTE_FACING: t = "Face your target"; break;
    case NOTE_INVITED: s = S_READY; { static const char *const TEXT[4] = { "%s invites you to a company", "%s challenges you", "%s would like to trade", "%s invites you to a lodge" }; t = TextFormat(TEXT[a->frame.invite_kind & 3u], a->frame.invite[0] ? a->frame.invite : "Somebody"); } c = C_BLUE; break;
    case NOTE_JOINED: s = S_READY; t = "The company grows"; c = C_BLUE; break; case NOTE_LEFT: s = S_CLOSE; t = "Somebody left the company"; c = C_BLUE; break;
    case NOTE_LEARNED: s = S_DONE; t = "Talent chosen"; c = C_GREEN; break; case NOTE_LAMP: s = S_CHIME; t = TextFormat("Your candle now leads to %s", PLACES[(U32)v % PLACE_COUNT].name); c = C_GOLD; break;
    case NOTE_STRONGER: s = S_RARE; t = v ? TextFormat("Strengthened to +%d", v) : "Reforged"; c = C_GREEN; break;
    case NOTE_DUEL: s = S_WARN; big_show(a, C_RED, "Duel!", "First to fall loses. Nobody dies"); sound_play(&a->sound, s, 0.7f, 0); return;
    case NOTE_DUEL_WON: s = v ? S_LOST : S_DONE; big_show(a, v ? C_RED : C_GOLD, v ? "You yield" : "You win the duel", ""); sound_play(&a->sound, s, 0.7f, 0); return;
    case NOTE_TIDE_SOON: if (a->space) { chat_add(a, "", C_FOG, "Up above the Hush is coming in"); return; } big_show(a, C_FOG, "The Hush is coming in", TextFormat("Fog reaches the beacons in %d seconds. Stand by one and hold it", v)); sound_play(&a->sound, S_TIDE, 0.8f, 0); return;
    case NOTE_TIDE_NOW: if (a->space) return; big_show(a, C_FOG, "Hushtide", "Keep the beacons burning"); sound_play(&a->sound, S_TIDE, 1, 0); return;
    case NOTE_TIDE_HELD: big_show(a, C_GOLD, "The beacon holds", TextFormat("%s stays lit", ZONES[(U32)v % ZONE_COUNT].name)); sound_play(&a->sound, S_HELD, 1, 0); return;
    case NOTE_TIDE_LOST: big_show(a, C_FOG, "The beacon goes out", TextFormat("%s is darker tonight", ZONES[(U32)v % ZONE_COUNT].name)); sound_play(&a->sound, S_LOST, 1, 0); return;
    case NOTE_TIDE_OVER: s = S_HELD; t = "The Hush draws back"; c = C_FOG; break;
    case NOTE_TERROR: if (a->space) return; s = S_WARN; t = TextFormat("Something large walks in %s", ZONES[(U32)v % ZONE_COUNT].name); c = C_VIOLET; break;
    case NOTE_ZONE: { U32 z = (U32)v % ZONE_COUNT; big_show(a, C_GOLD, ZONES[z].name, ZONES[z].motto); a->zone_shown = z; sound_play(&a->sound, S_CHIME, 0.5f, 0); return; }
    case NOTE_NEW_DEPTH: s = S_RARE; t = TextFormat("Deepest yet. Depth %d is open to you", v + 1); c = C_GOLD; break;
    case NOTE_LODGE: s = v ? S_DONE : S_CLOSE; c = C_GREEN; t = v == 0 ? "You are no longer in a lodge" : v == 1 ? TextFormat("You belong to %s now", a->frame.lodge.name[0] ? a->frame.lodge.name : "a lodge") : "Your lodge has a new member"; break;
    case NOTE_LODGE_LEVEL: big_show(a, C_GREEN, "The lodge burns brighter", TextFormat("Level %d: %d in a hundred more experience for everybody in it", v, v)); sound_play(&a->sound, S_LEVEL, 0.7f, 0); return;
    case NOTE_FRIEND: t = v == 0 ? "You will know when they are awake" : v == 1 ? "You know that name already" : v == 2 ? "You keep twelve names, and no more" : "Nobody of that name is awake"; break;
    case NOTE_LODGE_NAME: t = v == 0 ? "A lodge needs a name of at least three letters, and you can be in one only" : v == 1 ? "There is a lodge of that name already" : v == 2 ? "There is no room for another lodge" : "They already have a lodge"; break;
    case NOTE_TRADE: if (v == 2) return; s = v ? S_COIN : S_CLOSE; c = C_BLUE; t = v ? "A fair trade" : "The trade is off"; break;
    case NOTE_WATCH:
        switch (v)
        {
        case 0: s = S_CLICK; t = "You no longer wait for a watch"; break;
        case 1: s = S_CLICK; c = C_GOLD; t = "You wait for a long watch. Go on with what you do"; break;
        case 2: sound_play(&a->sound, S_HELD, 1, 0); return;
        case 3: case 4: sound_play(&a->sound, S_LOST, 0.9f, 0); return;
        default: big_show(a, C_GOLD, "Hold the lamps", "Two of the three win the night"); sound_play(&a->sound, S_PEAL, 0.9f, 0); return;
        }
        break;
    case NOTE_WATCH_LAMP: { int ours = v & 256; s = ours ? S_HELD : S_LOST; c = ours ? C_GREEN : C_RED; t = TextFormat(ours ? "The %s is yours" : "They have the %s", WATCH_LAMP_NAMES[((U32)v & 255u) % WATCH_LAMPS]); } break;
    case NOTE_FISH:
    {
        U32 kind = (U32)v & 255u, grams = ((U32)v >> 8) * 10u; const GoodsInfo *g = goods_find(ITEM_FISH + kind - 1u); sound_play(&a->sound, S_SPLASH, 0.5f, 0); if (!kind || !g) { s = S_TAKE; c = C_BLUE; t = "Not a fish, but not nothing"; break; }
        s = kind % 2u ? S_TAKE : S_RARE; c = kind % 2u ? C_BLUE : C_GOLD; t = TextFormat(grams / 10u >= a->frame.fish_best[kind - 1u] ? "%s, %.1f kg. Your heaviest" : "%s, %.1f kg", g->name, (F32)grams / 1000); break;
    }
    case NOTE_SEEK: s = S_CLICK; c = v ? C_GOLD : c; t = v ? TextFormat("%s: asking around. Go on with what you do", (U32)v == SEEK_HOLD ? "The last lamp" : DESCENTS[((U32)v - 1u) % DESCENT_COUNT].name) : "You no longer ask for company"; break;
    case NOTE_SUPPER: s = S_TAKE; c = v ? C_GOLD : C_RED; t = v > 1 ? TextFormat("Supper for %u. They look better already", (U32)v) : v ? "Supper for one. It would have done for everybody near" : TextFormat("A supper takes %u fish and %u emberbloom", SUPPER_FISH, SUPPER_BLOOM); break;
    case NOTE_REST: big_show(a, C_BLUE, "Welcome back", "You are rested. For a while foes teach you twice as much"); chat_add(a, "", C_BLUE, "Rested: foes give twice the experience, as far as the pale part of your bar"); return;
    case NOTE_GLOW: big_show(a, C_GOLD, TextFormat("Afterglow %d", v), a->touch ? "A step to spend, behind the second button above" : a->pad ? "A step to spend. Press the cross up" : "A step to spend. Press N"); chat_add(a, "", C_GOLD, TextFormat("Your light grows. Afterglow %d", v)); sound_play(&a->sound, S_LEVEL, 0.9f, 0); a->level_flash = 1; a->show_glow = 1; return;
    case NOTE_LAMPLING: { const LamplingInfo *l = &LAMPLINGS[((U32)v - 1u) % LAMPLING_COUNT]; big_show(a, C_GOLD, l->name, "A lampling has taken to you. P shows them all"); chat_add(a, "", C_GOLD, TextFormat("%s follows you now", l->name)); sound_play(&a->sound, S_RARE, 0.9f, 0); return; }
    case NOTE_DAILY: big_show(a, C_GOLD, "The dark of the day is behind you", v % 5 == 0 ? TextFormat("%d days. Something kindled lies there for you", v) : TextFormat("%d day%s so far. Every fifth pays more", v, v == 1 ? "" : "s")); sound_play(&a->sound, S_HELD, 0.9f, 0); return;
    case NOTE_MARKET:
        if (v > 0) { note_show(a, C_GOLD, TextFormat("Something of yours was sold: %d gold", v)); chat_add(a, "", C_GOLD, TextFormat("Something of yours was sold on the board: %d gold", v)); sound_play(&a->sound, S_COIN, 0.7f, 0); return; }
        t = v == -1 ? "The board is full" : v == -2 ? "You have six things on the board already" : v == -3 ? "It is on the board" : v == -4 ? "Somebody was quicker" : v == -5 ? "Back in your bag" : "Nobody wanted it. It is back in your bag"; if (v == -3 || v < -4) { s = S_ITEM; c = C_GOLD; }
        break;
    case NOTE_LETTER: switch (v)
        {
        case 0: t = "Not here. The map shows roughly where"; break;
        case 1: s = S_WARN; c = C_GOLD; t = "Something was sitting on it"; break;
        case 2: t = "Its keepers are still about"; break;
        case 3: t = "Somebody else dug this up"; break;
        default: big_show(a, C_GOLD, v == 4 ? "Another letter" : "The last letter", v == 4 ? "It was under the lid. The hand is the same" : "Whatever this was about, it is there"); sound_play(&a->sound, S_QUEST, 0.8f, 0); return;
        }
        break;
    default: return;
    }
    note_show(a, c, t); sound_play(&a->sound, s, s == S_ERROR ? 0.35f : 0.6f, 0); if (s != S_ERROR) chat_add(a, "", c, t);
}

/* ---- one event ---- */
static U32 ability_action(U32 index) { const AbilityInfo *q = &ABILITIES[index]; return q->shape == SHAPE_LEAP ? ACTION_LEAP : q->shape == SHAPE_BOLT || q->shape == SHAPE_GROUND ? ACTION_CAST : q->shape == SHAPE_AROUND || q->shape == SHAPE_PARTY || q->shape == SHAPE_SELF || q->shape == SHAPE_FRIEND ? ACTION_RAISE : index % 2u ? ACTION_THRUST : ACTION_SWING; }
static U32 ability_sound(U32 index)
{
    static const U8 S[ABILITY_COUNT] = { S_SWING, S_SWING, S_SHIELD, S_LEAP, S_WARN, S_BOOM, S_CRIT, S_SHIELD, S_SWING, S_SWING, S_SWING, S_LEAP, S_SWING, S_SWING, S_LEAP, S_WARN, S_FIRE, S_FIRE, S_FIRE, S_LEAP, S_FIRE, S_ICE, S_SHIELD, S_BOOM, S_BOLT, S_HEAL, S_HEAL, S_PEAL, S_PEAL, S_CHIME, S_CHIME, S_PEAL };
    return S[index % ABILITY_COUNT];
}
static int mine_is(App *a, U32 id) { const WireTraits *t; if (id == a->frame.self) return 1; t = frame_traits(a, id); return t && t->flags & TF_COMPANION && t->flags & TF_MINE; }

static void play_event(App *a, const WireEvent *e)
{
    Actor *s = actor_find(a, e->source), *t = actor_find(a, e->target); Fx *f = &a->fx; U32 me = a->frame.self; Vector3 v;
    switch (e->kind)
    {
    case EV_HIT:
    {
        int own = e->source == me, hurt = e->target == me; if (!t) break; v = actor_chest(t); if (t->hurt <= 0) t->hurt = 1;
        if (own || hurt || mine_is(a, e->source))
        {
            char n[24]; Tint c = hurt ? tint(255, 90, 76) : e->flags & HIT_CRIT ? tint(255, 214, 90) : own ? tint(255, 248, 232) : tint(190, 184, 176); F32 size = hurt ? 1.05f : e->flags & HIT_CRIT ? 1.55f : e->flags & HIT_TICK || !own ? 0.8f : 1.1f;
            if (e->flags & HIT_ABSORB) { snprintf(n, sizeof n, "absorbed"); c = tint(170, 210, 255); size = 0.85f; } else snprintf(n, sizeof n, e->flags & HIT_CRIT ? "%d!" : "%d", e->value);
            fx_text(f, e->target, v.x, t->top + (t->t.kind == KIND_MOB ? 0.6f : 0.2f), v.z, n, c, size);
        }
        if (hurt) { F32 part = (F32)e->value / maxf(1, (F32)a->frame.health_max); if (!(e->flags & HIT_ABSORB)) { a->hurt = clampf(a->hurt + 0.25f + part * 3, 0, 1); a->shake = maxf(a->shake, clampf(part * 1.6f, 0.03f, 0.5f)); } sound_play(&a->sound, S_HURT, e->flags & HIT_TICK ? 0.3f : 0.7f, 0); }
        else if (!(e->flags & HIT_TICK)) { fx_burst(f, v.x, v.y, v.z, e->flags & HIT_CRIT ? 14 : 6, e->flags & HIT_CRIT ? 8 : 5, e->a < ABILITY_COUNT ? ability_tint(e->a) : tint(255, 230, 200), SPRITE_SPARK, 0.2f, 0.3f, -8); sound_at(a, e->flags & HIT_CRIT ? S_CRIT : S_HIT, own ? 0.75f : 0.3f, t->x, t->z); if (own && e->flags & HIT_CRIT) a->shake = maxf(a->shake, 0.07f); }
        break;
    }
    case EV_HEAL: if (!t) break; if ((e->source == me || e->target == me) && e->value > 0) fx_text(f, e->target, t->x, t->top + 0.2f, t->z, TextFormat("+%d", e->value), tint(130, 240, 140), e->flags & HIT_CRIT ? 1.35f : 0.9f); if (!(e->flags & HIT_TICK)) { fx_heal(f, t, tint(150, 255, 170), 8); sound_at(a, S_HEAL, 0.4f, t->x, t->z); } else fx_heal(f, t, tint(150, 255, 170), 2); break;
    case EV_MISS: if (t && (e->source == me || e->target == me)) fx_text(f, e->target, t->x, t->top + 0.2f, t->z, e->a ? "immune" : e->target == me ? "dodged" : "miss", tint(200, 200, 210), 0.9f); break;
    case EV_BOLT: fx_bolt(a, e->a, e->flags, e->source, e->target, (F32)e->value / 1000); if (s) sound_at(a, S_BOLT, e->source == me ? 0.4f : 0.25f, s->x, s->z); break;
    case EV_CAST: if (s) { if (e->source == me && t) { s->face = atan2f(t->x - s->x, t->z - s->z); if (t != s) { a->face = s->face; a->turned = 0.45f; } } fx_cast(a, e->a, e->source, e->target, place_unwire((U16)((U32)e->value & 65535u)), place_unwire((U16)((U32)e->value >> 16))); sound_at(a, ability_sound(e->a), e->source == me ? 0.65f : 0.35f, s->x, s->z); } break;
    case EV_KILL: if (t) { sound_at(a, e->a ? S_DIE : S_KILL, e->source == me ? 0.7f : 0.4f, t->x, t->z); v = actor_chest(t); if (!e->a) { fx_burst(f, v.x, v.y, v.z, 16, 4, tint_of(MOBS[t->t.type % MOB_COUNT].accent), SPRITE_DOT, 0.16f, 1.1f, 1.5f); if (t->t.flags & (TF_BOSS | TF_WORLD)) { a->shake = 0.8f; fx_burst(f, v.x, v.y, v.z, 90, 14, tint_of(MOBS[t->t.type % MOB_COUNT].accent), SPRITE_STAR, 0.5f, 1.6f, -3); big_show(a, C_GOLD, TextFormat("%s falls", MOBS[t->t.type % MOB_COUNT].name), ""); sound_play(&a->sound, S_BIG, 1, 0); } } } if (e->target == a->target) a->act_wait = maxf(a->act_wait, 0); break;
    case EV_XP: { Actor *m = self_of(a); if (m) fx_text(f, me, m->x - 1.6f * cosf(a->cam_yaw), m->top - 0.2f, m->z + 1.6f * sinf(a->cam_yaw), TextFormat("+%d experience", e->value), tint(206, 170, 255), 0.85f); break; }
    case EV_GOLD: if (e->value > 0) { chat_add(a, "", C_GOLD, TextFormat("%d gold", e->value)); sound_play(&a->sound, S_COIN, 0.5f, 0); } break;
    case EV_ITEM:
    {
        Item it; char name[48]; U32 i; memcpy(&it, &e->source, 4); memcpy((U8 *)&it + 4, &e->target, 4); item_name(it, a->frame.class_id, name, sizeof name); i = a->loot_next++ % COUNT_OF(a->loot); a->loot[i].item = it; a->loot[i].age = 0;
        chat_add(a, "", item_is_gear(it) ? RARITY_COLORS[it.rarity % RARE_COUNT] : C_PLAIN, it.count > 1 ? TextFormat("Got %s x%u", name, it.count) : TextFormat("Got %s", name)); sound_play(&a->sound, item_is_gear(it) && it.rarity >= RARE_RADIANT ? S_RARE : S_ITEM, 0.6f, 0);
        if (item_is_gear(it) && it.rarity == RARE_KINDLED) { big_show(a, RARITY_COLORS[RARE_KINDLED], name, KINDLES[item_kindle(it)].text); }
        break;
    }
    case EV_LEVEL: if (t) { U32 i; for (i = 0; i < 60u; i++) { F32 w = TAU_F * (F32)i / 20, r = 0.9f; Particle *p = fx_particle(f, t->x + sinf(w) * r, t->y + 0.05f * (F32)i, t->z + cosf(w) * r, tint(255, 220, 130), i & 1u ? SPRITE_STAR : SPRITE_SPARK, 0.35f, 1.4f); p->vy = 3.2f; p->vx = cosf(w) * 2.5f; p->vz = -sinf(w) * 2.5f; } fx_beam(f, v3(t->x, t->y + 26, t->z), v3(t->x, t->y, t->z), 1.8f, 1.5f, tint(255, 226, 150)); fx_mark(f, t->x, t->y, t->z, 0.3f, 7, 0.9f, tint(255, 220, 130), 1); }
        if (e->target == me && e->value)
        {
            U32 lv = e->a, i; const char *more = ""; for (i = 0; i < ABILITY_SLOTS; i++) if (ABILITIES[a->frame.class_id * ABILITY_SLOTS + i].level == lv) more = a->touch || a->pad ? TextFormat("New: %s", ABILITIES[a->frame.class_id * ABILITY_SLOTS + i].name) : TextFormat("New: %s, on key %u", ABILITIES[a->frame.class_id * ABILITY_SLOTS + i].name, i + 1u); for (i = 0; i < TALENT_ROWS; i++) if (TALENT_LEVEL[i] == lv) more = a->touch ? "A talent waits behind the second button above" : a->pad ? "A talent waits for you. Press the cross up" : "A talent waits for you. Press N";
            big_show(a, C_GOLD, TextFormat("Level %u", lv), lv == WATCH_LEVEL ? a->touch || a->pad ? "You may stand a long watch now. Look among the deeds" : "You may stand a long watch now. Press P, then Watch" : more[0] ? more : "Stronger, and fully healed"); if (lv == HOLD_LEVEL) chat_add(a, "", C_GOLD, "Any keeper of descents will let you keep the last lamp now: wave after wave, and one light"); a->level_flash = 1; sound_play(&a->sound, S_LEVEL, 1, 0);
        }
        break;
    case EV_QUEST: { const QuestInfo *q = &QUESTS[e->a % QUEST_COUNT]; if (e->flags) { note_show(a, C_GOLD, TextFormat("Taken up: %s", q->name)); sound_play(&a->sound, S_QUEST, 0.7f, 0); } else note_show(a, C_PLAIN, TextFormat("%s  %u/%u", q->task, e->source, e->target)); break; }
    case EV_QUEST_READY: note_show(a, C_GREEN, TextFormat("%s: go to %s", QUESTS[e->a % QUEST_COUNT].name, PEOPLE[QUESTS[e->a % QUEST_COUNT].taker].name)); sound_play(&a->sound, S_READY, 0.8f, 0); break;
    case EV_QUEST_DONE: { const QuestInfo *q = &QUESTS[e->a % QUEST_COUNT]; big_show(a, C_GOLD, q->name, e->a == QUEST_STAG ? a->touch ? "You can ride now. Tap the stag" : a->pad ? "You can ride now. Hold LB and press B" : "You can ride now. Press H" : "Done"); sound_play(&a->sound, S_DONE, 0.9f, 0); break; }
    case EV_DEED: { const DeedInfo *d = &DEEDS[e->a % DEED_COUNT]; note_show(a, C_VIOLET, TextFormat("Deed: %s", d->name)); chat_add(a, "", C_VIOLET, TextFormat("Deed: %s. %s", d->name, d->text)); if (d->title[0]) chat_add(a, "", C_VIOLET, TextFormat("You may call yourself \"%s\" (press P)", d->title)); sound_play(&a->sound, S_DEED, 0.8f, 0); break; }
    case EV_NOTICE: notice(a, e->a, e->value); break;
    case EV_BLAST: { F32 x = place_unwire((U16)(e->target & 65535u)), z = place_unwire((U16)(e->target >> 16)); fx_blast(a, e->a, x, z, (F32)e->value / 100); sound_at(a, e->a == 21 ? S_ICE : e->a >= 232 && e->a <= 235 ? S_CHIME : S_BOOM, e->a == 23 ? 1 : 0.55f, x, z); break; }
    case EV_BOUNTY: note_show(a, e->source >= e->target ? C_GREEN : C_PLAIN, e->source >= e->target ? "Bounty done" : TextFormat("Bounty  %u/%u", e->source, e->target)); if (e->source >= e->target) sound_play(&a->sound, S_READY, 0.7f, 0); break;
    case EV_RESULT: a->result.on = 1; a->result.age = 0; a->result.descent = e->a; a->result.swift = e->flags; a->result.depth = e->source; a->result.seconds = e->target; a->result.par = (U32)e->value; if (a->result.swift == 2) a->records_of = 1; sound_play(&a->sound, a->result.swift == 2 ? S_LOST : S_HELD, 1, 0); break;
    case EV_TAKE: if (e->a > 100) { if (s) { Tint c = e->a == 102 ? tint(130, 210, 255) : e->a == 103 ? tint(200, 255, 210) : tint(255, 190, 100); fx_burst(f, s->x, s->y + 1.6f, s->z, 60, 6, c, SPRITE_STAR, 0.35f, 1.1f, -5); fx_mark(f, s->x, s->y, s->z, 0.5f, 11, 1.0f, c, 0); sound_at(a, e->a == 103 ? S_BIG : e->a == 102 ? S_SPLASH : S_FIRE, 0.9f, s->x, s->z); } } else if (e->a == 100) { if (s) { fx_burst(f, s->x, s->y + 0.8f, s->z, 40, 7, tint(255, 214, 120), SPRITE_STAR, 0.35f, 0.9f, -8); sound_at(a, S_CHEST, 0.9f, s->x, s->z); } } else { if (s) fx_burst(f, s->x, s->y + 0.6f, s->z, 14, 3.5f, e->a == ITEM_BLOOM ? tint(255, 130, 110) : tint(150, 230, 255), SPRITE_STAR, 0.22f, 0.7f, -4); sound_play(&a->sound, S_TAKE, 0.7f, 0); } break;
    default: break;
    }
}

/* ---- frames in ---- */
static void actor_put(App *a, const WireBody *b, const WireTraits *t, U32 tick)
{
    Actor *q = actor_find(a, b->id); Sample *s; U32 i;
    if (!q)
    {
        Actor *old = NULL; for (i = 0; i < ACTOR_MAX; i++) { if (!a->actors[i].id) { q = &a->actors[i]; break; } if (a->actors[i].gone > 0 && (!old || a->actors[i].gone > old->gone)) old = &a->actors[i]; }
        if (!q) q = old; if (!q) return;
        memset(q, 0, sizeof *q); q->id = b->id; q->x = place_unwire(b->x); q->z = place_unwire(b->z); q->y = (F32)b->y * 0.025f; q->face = (F32)b->face * TAU_F / 256; q->action_seen = b->action_count; q->fresh = 1; q->life = (F32)b->life / 255; q->top = q->y + 2; q->state = b->state; if (b->state & ES_DEAD) q->dead = 9; q->action_time = 9;
    }
    q->t = *t; q->gone = 0;
    if (q->count && q->s[q->newest].tick >= tick) return;
    q->newest = q->count ? (q->newest + 1u) % SAMPLES : 0; if (q->count < SAMPLES) q->count++;
    s = &q->s[q->newest]; s->tick = tick; s->x = place_unwire(b->x); s->y = (F32)b->y * 0.025f; s->z = place_unwire(b->z); s->face = (F32)b->face * TAU_F / 256; s->state = b->state; s->life = b->life; s->progress = b->progress; s->action = b->action; s->action_count = b->action_count;
}
#include "lamp.h"
static void play_arrive(App *a, U32 space)
{   /* a new place: nothing from the old one stays */
    const WireFrame *f = &a->frame; memset(a->actors, 0, sizeof a->actors); memset(a->fx.p, 0, sizeof a->fx.p); memset(a->fx.marks, 0, sizeof a->fx.marks); memset(a->fx.bolts, 0, sizeof a->fx.bolts);
    a->space = space; a->scene.inside = space != 0; if (space) scene_dig(&a->scene, f->dig_seed, f->descent, f->depth);
    a->offset[0] = a->offset[1] = a->offset[2] = 0; a->motion = a->before = f->motion; a->cam_y = f->motion.y; a->target = 0; a->fade = 1; a->panel = a->panel == PANEL_PERSON ? PANEL_NONE : a->panel; a->play_tick = f->tick;
    if (space && f->watch.side)
    {
        const Room *r = &a->scene.dig.rooms[f->watch.side == 1u ? 1 : 0]; a->cam_yaw = atan2f(room_x(r) - f->motion.x, room_z(r) - f->motion.z); a->face = a->cam_yaw; a->cam_pitch = 0.42f; memset(a->watch_hold, 0, sizeof a->watch_hold); a->panel = PANEL_NONE;
        big_show(a, WATCH_COLORS[f->watch.side % 3u], "The long watch", TextFormat("You stand for %s", WATCH_SIDES[f->watch.side % 3u])); sound_play(&a->sound, S_TIDE, 0.7f, 0); return;
    }
    if (space && f->depth == DIG_HOLD) { a->cam_yaw = PI_F; a->face = PI_F; a->cam_pitch = 0.42f; big_show(a, C_GOLD, "The last lamp", TextFormat("Keep it burning. They come %s", hold_gates_text(f->omens[0]))); sound_play(&a->sound, S_PEAL, 0.8f, 0); return; }
    if (space) { const Room *r = &a->scene.dig.rooms[1]; a->cam_yaw = atan2f(room_x(r) - f->motion.x, room_z(r) - f->motion.z); a->cam_pitch = 0.42f; big_show(a, C_GOLD, DESCENTS[f->descent % DESCENT_COUNT].name, TextFormat("Depth %u", f->depth)); sound_play(&a->sound, S_TIDE, 0.7f, 0); }
}
/* Who of the friends has come, and who went to sleep */
static void friends_look(App *a, const WireFrame *f, int first)
{
    U32 i, k;
    for (i = 0; i < FRIEND_MAX && !first; i++) for (k = 0; k < FRIEND_MAX; k++) if (f->friends[i].name[0] && !strcmp(f->friends[i].name, a->friends[k].name) && !f->friends[i].id != !a->friends[k].id)
    {
        int here = f->friends[i].id != 0;
        chat_add(a, "", C_VIOLET, TextFormat(here ? "%s is awake" : "%s went to sleep", f->friends[i].name)); if (here) sound_play(&a->sound, S_CHIME, 0.35f, 0);
    }
    memcpy(a->friends, f->friends, sizeof a->friends);
}
static void play_frame(App *a, const WireFrame *f)
{
    U32 i; int first = !a->has_frame || a->frame.self != f->self, moved = a->has_frame && a->space != f->space;
    a->frame = *f; a->frame_tick = f->tick; a->silence = 0;
    if (!f->self) { a->has_frame = 0; return; }
    a->has_frame = 1;
    friends_look(a, f, first); hold_follow(a, f);
    if (first) { a->event_seen = f->event_count; a->said_seen = f->said_count; a->cam_yaw = PI_F; a->cam_pitch = 0.32f; a->face = PI_F; play_arrive(a, f->space); a->zone_shown = f->space ? 99 : island_zone(f->motion.x, f->motion.z); if (!f->space) big_show(a, C_GOLD, ZONES[a->zone_shown].name, ZONES[a->zone_shown].motto); }
    else if (moved) play_arrive(a, f->space);
    for (i = 0; i < BODY_MAX; i++) if (f->bodies[i].id) actor_put(a, &f->bodies[i], &f->traits[i], f->tick);
    if (!first)
    {
        U32 from = f->event_count - a->event_seen > EVENT_RING ? f->event_count - EVENT_RING : a->event_seen; for (i = from; i != f->event_count; i++) play_event(a, &f->events[i % EVENT_RING]); a->event_seen = f->event_count;
        from = f->said_count - a->said_seen > SAID_RING ? f->said_count - SAID_RING : a->said_seen;
        for (i = from; i != f->said_count; i++) { const WireSaid *s = &f->said[i % SAID_RING]; U32 k; const U8 *c = s->kind == SAY_PARTY ? C_BLUE : s->kind == SAY_ALL ? C_GOLD : s->kind == SAY_LODGE ? C_GREEN : s->kind == SAY_WHISPER ? C_VIOLET : C_PLAIN; if (s->kind == SAY_WHISPER && strncmp(s->who, "To ", 3)) { text_copy(a->whisper_from, sizeof a->whisper_from, s->who); chat_add(a, TextFormat("%s, to you", s->who), c, s->text); } else chat_add(a, s->who, c, s->text); a->chat_wake = 12; sound_play(&a->sound, S_TALK, 0.3f, 0); if (s->kind == SAY_NEAR) for (k = 0; k < ACTOR_MAX; k++) if (a->actors[k].id && a->actors[k].t.kind == KIND_PLAYER && !strcmp(a->actors[k].t.name, s->who)) { text_copy(a->actors[k].say, SAY_MAX_LR, s->text); a->actors[k].say_time = 5; } }
        a->said_seen = f->said_count;
    }
    /* our own steps the server has not seen yet are taken again from where it says we are */
    {
        Motion m = f->motion; Space s = play_space(a); F32 dx, dy, dz; U32 k;
        for (k = f->move_ack + 1u; a->sequence >= k && a->sequence - k < STEPS_KEPT; k++) if (a->step_sequence[k % STEPS_KEPT] == k) motion_step(&s, &m, a->steps[k % STEPS_KEPT], f->speed);
        dx = a->motion.x - m.x; dy = a->motion.y - m.y; dz = a->motion.z - m.z;
        if (dx * dx + dz * dz > 26 * 26) { a->before = m; a->offset[0] = a->offset[1] = a->offset[2] = 0; a->cam_y = m.y; a->fade = maxf(a->fade, 0.8f); }
        else { a->offset[0] += dx; a->offset[1] += dy; a->offset[2] += dz; a->before.x -= dx; a->before.y -= dy; a->before.z -= dz; }
        a->motion = m;
    }
    if (a->act_wait <= 0) { for (i = 0; i < ABILITY_SLOTS; i++) a->cooldown_shown[i] = (F32)f->cooldown[i] / 10; a->wait_shown = (F32)f->wait_all / 100; }
}

/* ---- hands ---- */
static Vector3 mouse_ground(App *a, int *hit)
{
    const View *v = &a->gfx.v; F32 x = (a->ui.mx / a->ui.w * 2 - 1) * v->tan_x, y = (1 - a->ui.my / a->ui.h * 2) * v->tan_y, t; Vector3 d = v3_unit(v3(v->forward.x + v->right.x * x + v->up.x * y, v->forward.y + v->right.y * x + v->up.y * y, v->forward.z + v->right.z * x + v->up.z * y)), p;
    if (a->touch || a->pad) { *hit = 1; return v3(a->px + sinf(a->cam_yaw) * 10, a->py, a->pz + cosf(a->cam_yaw) * 10); }
    for (t = 1; t < 70; t += 0.4f) { p = v3(v->eye.x + d.x * t, v->eye.y + d.y * t, v->eye.z + d.z * t); if (p.y <= maxf(app_ground(a, p.x, p.z), a->space ? 0 : WATER_Y)) { *hit = 1; return p; } }
    *hit = 0; return v3(a->px + sinf(a->cam_yaw) * 20, a->py, a->pz + cosf(a->cam_yaw) * 20);
}
static int on_screen(App *a, F32 x, F32 y, F32 z, F32 *sx, F32 *sy)
{
    const View *v = &a->gfx.v; F32 dx = x - v->eye.x, dy = y - v->eye.y, dz = z - v->eye.z, d = dx * v->forward.x + dy * v->forward.y + dz * v->forward.z; if (d < 0.3f) return 0;
    *sx = (1 + (dx * v->right.x + dy * v->right.y + dz * v->right.z) / (d * v->tan_x)) * a->ui.w / 2; *sy = (1 - (dx * v->up.x + dy * v->up.y + dz * v->up.z) / (d * v->tan_y)) * a->ui.h / 2; return 1;
}
static U32 actor_under(App *a, F32 mx, F32 my)
{
    U32 i, best = 0; F32 near = 1e9f;
    for (i = 0; i < ACTOR_MAX; i++)
    {
        Actor *q = &a->actors[i]; F32 sx, sy, tx, ty, w, d; if (!q->id || q->id == a->frame.self || (q->t.kind != KIND_MOB && q->t.kind != KIND_PLAYER && q->t.kind != KIND_PERSON && q->t.kind != KIND_CHEST && q->t.kind != KIND_NODE && q->t.kind != KIND_STAIR) || (q->state & ES_DEAD && q->t.kind == KIND_MOB)) continue;
        if (!on_screen(a, q->x, q->y, q->z, &sx, &sy) || !on_screen(a, q->x, maxf(q->top, q->y + 1), q->z, &tx, &ty)) continue; w = maxf(a->touch ? 26 : 13, (sy - ty) * 0.38f);
        if (q->t.kind == KIND_PERSON && my < ty) { w = 44; ty -= 32; }      /* the name and the mark belong to somebody too */
        if (mx < tx - w || mx > tx + w || my < ty - 12 || my > sy + 8) continue; d = dist2(q->x, q->z, a->gfx.v.eye.x, a->gfx.v.eye.z); if (d < near) { near = d; best = q->id; }
    }
    return best;
}
static int quest_wants(const WireFrame *f, const Actor *q);
/* Quarry a quest asks for comes first; what stands behind a wall comes last. */
static F32 target_worth(const App *a, const Space *s, const Actor *q)
{
    F32 d = distance(a->px, a->pz, q->x, q->z), k = quest_wants(&a->frame, q) ? -26.0f : 0;
    return space_clear(s, a->px, a->pz, atan2f(q->x - a->px, q->z - a->pz), minf(d - 1, 24)) ? k : k + 9;
}
static void target_next(App *a, int nearest)
{
    U32 i, best = 0; F32 lead = 1e9f, now = -1; Actor *t = actor_find(a, a->target); Space sp = play_space(a); U32 k;
    for (k = 0; k < 2u && !best; k++) for (i = 0; i < ACTOR_MAX; i++)
    {
        Actor *q = &a->actors[i]; F32 d, off, score; if (!foe_is(q)) continue; d = distance(q->x, q->z, a->px, a->pz); if (d > 38) continue;
        off = fabsf(angle_wrap(atan2f(q->x - a->px, q->z - a->pz) - (nearest ? a->face : a->cam_yaw))); if (off > 1.3f && d > 6) continue; if (!space_sees(&sp, a->px, a->pz, q->x, q->z)) continue;
        score = d + off * (nearest ? 5 : 8) + (q->state & ES_FIGHT ? 0 : 12) + (MOBS[q->t.type % MOB_COUNT].flags & MF_HOSTILE || q->t.kind == KIND_PLAYER ? 0 : 14) + (q->t.flags & TF_USED ? 25 : 0) + (F32)(q->id % 97u) * 0.001f + target_worth(a, &sp, q);
        if (!nearest && t && q == t) { now = score; continue; } if (!nearest && t && !k && now < 0) { Actor *o = t; F32 od = distance(o->x, o->z, a->px, a->pz), oo = fabsf(angle_wrap(atan2f(o->x - a->px, o->z - a->pz) - a->cam_yaw)); now = od + oo * 8 + (o->state & ES_FIGHT ? 0 : 12) + (o->t.kind == KIND_MOB && !(MOBS[o->t.type % MOB_COUNT].flags & MF_HOSTILE) ? 14 : 0) + (o->t.flags & TF_USED ? 25 : 0) + (F32)(o->id % 97u) * 0.001f + target_worth(a, &sp, o); }
        if (!nearest && !k && foe_is(t) && score <= now) continue; if (score < lead) { lead = score; best = q->id; }
    }
    if (best) { if (a->target != best) sound_play(&a->sound, S_CLICK, 0.3f, 0); a->target = best; }
}
static void play_order(App *a, U32 type, U32 x, U32 y) { if (a->has_frame) link_order(&a->link, type, x, y); }

/* Presses an ability. Its first pose is shown at once; the server decides the rest. */
static void play_cast(App *a, U32 slot, int fresh)
{
    const WireFrame *f = &a->frame; U32 index = f->class_id * ABILITY_SLOTS + slot; const AbilityInfo *q = &ABILITIES[index]; Actor *m = self_of(a), *t = actor_find(a, a->target); F32 wait; U32 point; int hit = 0; Vector3 g;
    if (!a->has_frame || !m || !f->health) return;
    if (f->level < q->level) { if (fresh) notice(a, NOTE_LEVEL, q->level); return; }
    wait = maxf(a->cooldown_shown[slot], q->flags & AF_NO_GCD ? 0 : a->wait_shown); if (a->act_wait > 0) wait = maxf(wait, a->act_wait); if (f->cast_left) wait = maxf(wait, (F32)f->cast_left / 100);
    if (wait > 0.02f) { if (wait < (a->auto_attack && slot && fresh ? 1.6f : 0.45f)) { a->queued = slot + 1u; a->queued_time = wait + 0.15f; } else if (fresh) notice(a, NOTE_NOT_READY, 0); return; }
    if (q->flags & AF_SPEND && !f->charges) { if (fresh) notice(a, NOTE_NO_CHARGE, 0); return; }
    if ((F32)f->resource / 10 < q->cost) { if (fresh) notice(a, NOTE_NO_RESOURCE, 0); return; }
    if (q->shape == SHAPE_FOE || q->shape == SHAPE_BOLT || q->shape == SHAPE_LEAP)
    {
        F32 d; if (!foe_is(t)) { target_next(a, 1); t = actor_find(a, a->target); } if (!foe_is(t)) { if (fresh) notice(a, NOTE_NO_TARGET, 0); return; }
        d = distance(a->px, a->pz, t->x, t->z); if (d > q->range + (F32)t->t.size * 0.07f + 0.9f)
        {   /* the plain strike walks up by itself */
            if (!slot && fresh && d < 45) { a->auto_attack = a->approach = 1; return; }
            /* and so do the other blows of those who fight close by, if it is only a few steps */
            if (fresh && q->shape == SHAPE_FOE && d < 16 && q->range < 8 && q->range >= ABILITIES[f->class_id * ABILITY_SLOTS].range - 0.1f && !a->moving) { a->auto_attack = a->approach = 1; a->queued = slot + 1u; a->queued_time = 2.6f; return; }
            if (fresh) notice(a, NOTE_TOO_FAR, 0);
            return;
        }
        a->face = atan2f(t->x - a->px, t->z - a->pz); a->turned = 0.6f; if (!slot && fresh) a->auto_attack = 1;     /* and on, until something else is wished */
    }
    else if (q->shape == SHAPE_CONE) { if (foe_is(t) && distance(a->px, a->pz, t->x, t->z) < q->range + 6) a->face = atan2f(t->x - a->px, t->z - a->pz); else a->face = a->touch ? a->face : a->cam_yaw; a->turned = 0.6f; }
    if (q->shape == SHAPE_GROUND && foe_is(t)) g = v3(t->x, t->y, t->z); else g = mouse_ground(a, &hit); if (q->shape == SHAPE_GROUND) { a->face = atan2f(g.x - a->px, g.z - a->pz); a->turned = 0.6f; }
    point = wire_point(clampf(g.x, 0, ISLAND_SIZE), clampf(g.z, 0, ISLAND_SIZE)); play_order(a, ACT_CAST, slot, point); a->act_wait = maxf(0.18f, a->lag + 0.12f); a->queued = 0;
    if (q->cast <= 0) { m->action = ability_action(index); m->action_time = 0; a->own_action = 0.5f; }
    if (!(q->flags & AF_NO_GCD)) a->wait_shown = 1.0f; if (q->cast <= 0) a->cooldown_shown[slot] = maxf(a->cooldown_shown[slot], q->cooldown);
}
static void person_open(App *a, const Actor *q)
{
    U32 fl; a->person = q->id; a->person_type = q->t.type % PERSON_COUNT; a->panel = PANEL_PERSON; a->panel_time = 0; a->scroll = 0; a->quest_open = 0; fl = PEOPLE[a->person_type].flags; a->tab = TAB_TALK; (void)fl; play_order(a, ACT_INTERACT, 0, q->id); sound_play(&a->sound, S_OPEN, 0.5f, 0);
}
static void trip_begin(App *a, U32 kind, U32 what, F32 x, F32 z);
/* Whatever is out of reach is walked to first. */
static void play_touch_thing(App *a, U32 id)
{
    Actor *q = actor_find(a, id); if (!q) return; if (distance(q->x, q->z, a->px, a->pz) > 6.6f) { trip_begin(a, TRIP_THING, id, 0, 0); return; }
    if (q->t.kind == KIND_PERSON) person_open(a, q); else play_order(a, ACT_INTERACT, 0, id);
}
static void play_dig(App *a) { play_order(a, ACT_USE, a->letter_slot - 1u, 0); sound_play(&a->sound, S_TAKE, 0.5f, 0); }
static void play_fish(App *a) { play_order(a, ACT_FISH, 0, 0); sound_play(&a->sound, a->frame.fish_state ? S_ROLL : S_LEAP, 0.4f, 0); }
static void panel_toggle(App *a, U32 panel) { a->panel = a->panel == panel ? PANEL_NONE : panel; a->panel_time = 0; a->scroll = 0; a->bag_pick = -1; a->leave_ask = 0; sound_play(&a->sound, a->panel ? S_OPEN : S_CLOSE, 0.4f, 0); }

static void chat_send(App *a)
{
    static const char *const EMOTES[] = { "wave", "bow", "dance", "cheer", "sit", "laugh" }; char *t = a->chat_text; U32 i; while (*t == ' ') t++;
    if (!*t) return;
    if (*t == '/')
    {
        t++; for (i = 0; i < COUNT_OF(EMOTES); i++) if (!strcmp(t, EMOTES[i])) { play_order(a, ACT_EMOTE, ACTION_WAVE + i, 0); return; }
        if (!strncmp(t, "p ", 2)) { link_say(&a->link, SAY_PARTY, t + 2); return; } if (!strncmp(t, "a ", 2)) { link_say(&a->link, SAY_ALL, t + 2); return; } if (!strncmp(t, "s ", 2)) { link_say(&a->link, SAY_NEAR, t + 2); return; }
        if (!strcmp(t, "invite") && a->target) { play_order(a, ACT_INVITE, 0, a->target); return; } if (!strcmp(t, "duel") && a->target) { play_order(a, ACT_DUEL, 0, a->target); return; } if (!strcmp(t, "leave")) { play_order(a, ACT_LEAVE, 0, 0); return; }
        if (!strncmp(t, "l ", 2)) { link_say(&a->link, SAY_LODGE, t + 2); return; } if (!strncmp(t, "lodge ", 6)) { link_say(&a->link, SAY_FOUND, t + 6); return; } if (!strcmp(t, "trade") && a->target) { play_order(a, ACT_TRADE, 0, a->target); return; }
        if (!strncmp(t, "w ", 2)) { link_say(&a->link, SAY_WHISPER, t + 2); return; } if (!strncmp(t, "r ", 2) && a->whisper_from[0]) { link_say(&a->link, SAY_WHISPER, TextFormat("%s %s", a->whisper_from, t + 2)); return; } if (!strcmp(t, "friend") && a->target) { play_order(a, ACT_FRIEND, 0, a->target); return; }
        chat_add(a, "", C_GREY, "/w NAME and words whisper, /r and words answer, /friend,"); chat_add(a, "", C_GREY, "/s near, /a everyone, /p company, /l lodge,"); chat_add(a, "", C_GREY, "/invite, /trade, /duel, /leave, /lodge NAME founds a lodge,"); chat_add(a, "", C_GREY, "/wave /bow /dance /cheer /sit /laugh"); return;
    }
    link_say(&a->link, a->chat_kind ? a->chat_kind : SAY_ALL, t);
}

static void play_spark(App *a, U32 i)
{
    if (a->spark_wait > 0 || !a->frame.spark_offer[i]) return;
    play_order(a, ACT_SPARK, i, 0); a->spark_wait = 0.6f; sound_play(&a->sound, S_READY, 0.7f, 0);
}
static void play_tonic(App *a)
{
    U32 i;
    for (i = 0; i < BAG_MAX; i++) if (a->frame.bag[i].kind == ITEM_TONIC) { play_order(a, ACT_USE, i, 0); return; }
    note_show(a, C_RED, "No tonics left. A grocer sells them");
}
static void play_keys(App *a)
{
    static const int NUM[ABILITY_SLOTS] = { KEY_ONE, KEY_TWO, KEY_THREE, KEY_FOUR, KEY_FIVE, KEY_SIX, KEY_SEVEN, KEY_EIGHT }; U32 i; Ui *u = &a->ui; int c;
    if (a->chatting)
    {
        U32 n = (U32)strlen(a->chat_text); while ((c = GetCharPressed()) != 0) if (c >= 32 && c < 127 && n + 1u < sizeof a->chat_text) { a->chat_text[n++] = (char)c; a->chat_text[n] = 0; }
        if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && n) a->chat_text[n - 1u] = 0; if (IsKeyPressed(KEY_ENTER)) { chat_send(a); a->chatting = 0; } if (IsKeyPressed(KEY_ESCAPE)) a->chatting = 0; a->chat_wake = 8; return;
    }
    for (i = 0; i < ABILITY_SLOTS; i++) if (IsKeyPressed(NUM[i])) play_cast(a, i, 1); else if (IsKeyDown(NUM[i])) play_cast(a, i, 0);
    if (IsKeyPressed(KEY_ENTER)) { while (GetCharPressed()) { } a->chatting = 1; a->chat_text[0] = 0; return; } if (IsKeyPressed(KEY_SLASH)) { while (GetCharPressed()) { } a->chatting = 1; strcpy(a->chat_text, "/"); return; }
    if (IsKeyPressed(KEY_TAB)) target_next(a, 0);
    if (IsKeyPressed(KEY_F1)) a->target = a->frame.self; for (i = 0; i < PARTY_MAX - 1u; i++) if (IsKeyPressed(KEY_F2 + (int)i) && a->frame.mates[i].id) a->target = a->frame.mates[i].id;
    if (IsKeyPressed(KEY_E) && a->panel != PANEL_PERSON) { if (a->near_id) play_touch_thing(a, a->near_id); else if (letter_here(a)) play_dig(a); else if (a->shore || a->frame.fish_state) play_fish(a); }
    if (IsKeyPressed(KEY_Q)) play_tonic(a);
    if (IsKeyPressed(KEY_R)) a->auto_attack = a->approach = !a->auto_attack; if (IsKeyPressed(KEY_NUM_LOCK) || IsKeyPressed(KEY_BACKSLASH)) a->auto_run = !a->auto_run;
    if (a->spark_open)
    {   /* the three keys choose while there is something to choose */
        static const int PICK[SPARK_CHOICES] = { KEY_Z, KEY_X, KEY_C }; for (i = 0; i < SPARK_CHOICES; i++) if (IsKeyPressed(PICK[i])) play_spark(a, i);
    }
    else { if (IsKeyPressed(KEY_C)) panel_toggle(a, PANEL_HERO); if (IsKeyPressed(KEY_X)) play_order(a, ACT_EMOTE, ACTION_SIT, 0); if (IsKeyPressed(KEY_Z)) play_order(a, ACT_EMOTE, ACTION_WAVE + (a->frame_count % 5u == 4u ? 5 : a->frame_count % 5u), 0); }
    if (IsKeyPressed(KEY_H)) play_order(a, ACT_RIDE, 0, 0); if (IsKeyPressed(KEY_B) || IsKeyPressed(KEY_I)) panel_toggle(a, PANEL_HERO); if (IsKeyPressed(KEY_N) || IsKeyPressed(KEY_K)) panel_toggle(a, PANEL_TALENTS); if (IsKeyPressed(KEY_L) || IsKeyPressed(KEY_J)) panel_toggle(a, PANEL_QUESTS); if (IsKeyPressed(KEY_M)) panel_toggle(a, PANEL_MAP); if (IsKeyPressed(KEY_O)) panel_toggle(a, PANEL_PEOPLE); if (IsKeyPressed(KEY_P)) panel_toggle(a, PANEL_DEEDS); if (IsKeyPressed(KEY_F5)) panel_toggle(a, PANEL_HELP);
    if (IsKeyPressed(KEY_G)) trip_next(a); if (IsKeyPressed(KEY_V)) a->hide = !a->hide;
    if (IsKeyPressed(KEY_ESCAPE)) { if (a->panel) panel_toggle(a, a->panel); else if (a->target) { a->target = 0; a->auto_attack = 0; } else panel_toggle(a, PANEL_MENU); }
    if (IsKeyPressed(KEY_SPACE)) a->jump_held = 1; if (IsKeyPressed(KEY_LEFT_SHIFT) || IsKeyPressed(KEY_RIGHT_SHIFT)) a->roll_wish = 4;
    (void)u;
}
static void play_pointer(App *a, F32 dt)
{
    Ui *u = &a->ui; Vector2 d = GetMouseDelta(); F32 wheel = GetMouseWheelMove(), k = 0.0042f * a->tune.look_speed * (0.4f + 1.2f * a->settings.turn); (void)dt;
    if (a->touch) return;
    if (!u->taken && wheel != 0) a->cam_dist = clampf(a->cam_dist * powf(0.88f, wheel), 2.6f, 20);
    if (u->pressed && !u->taken) { a->drag = 1; a->dragged = 0; } if (u->right_pressed && !u->taken) { a->drag = 2; a->dragged = 0; }
    if (a->drag && !IsMouseButtonDown(a->drag == 1 ? MOUSE_BUTTON_LEFT : MOUSE_BUTTON_RIGHT))
    {
        if (a->dragged < 6)
        {   /* a click, not a drag */
            U32 id = actor_under(a, u->mx, u->my); Actor *q = actor_find(a, id); if (q && (q->t.kind == KIND_MOB || q->t.kind == KIND_PLAYER)) { a->target = id; sound_play(&a->sound, S_CLICK, 0.4f, 0); if (a->drag == 2 && foe_is(q)) a->auto_attack = a->approach = 1; else if (a->drag == 1 && foe_is(q)) a->auto_attack = 0; } else if (q) play_touch_thing(a, id); else if (a->drag == 1) { a->target = 0; a->auto_attack = 0; }
        }
        a->drag = 0;
    }
    if (a->drag) { a->dragged += fabsf(d.x) + fabsf(d.y); if (a->dragged >= 6) { a->cam_yaw = angle_wrap(a->cam_yaw - d.x * k); a->cam_pitch = clampf(a->cam_pitch + d.y * k, -0.25f, 1.35f); a->looked = 1.2f; } }
}

/* what E would touch, and whether an open conversation has walked away */
static void play_near(App *a)
{
    U32 i; F32 lead = 1e9f, wx, wz; Actor *me = self_of(a); a->near_id = 0; a->near_kind = 0; letter_follow(a);
    a->shore = me && !a->space && !a->moving && !(a->frame.self_state & (ES_FIGHT | ES_RIDE | ES_SWIM | ES_DEAD)) && fish_spot(a->island, a->px, a->pz, me->face, &wx, &wz);
    if (a->frame.fish_state != a->fish_seen) { if (a->frame.fish_state == FISH_BITING) sound_play(&a->sound, S_SPLASH, 0.8f, 0); a->fish_seen = a->frame.fish_state; }
    for (i = 0; i < ACTOR_MAX; i++)
    {
        Actor *q = &a->actors[i]; F32 d, reach; if (!q->id || q->gone > 0) continue; switch (q->t.kind) { case KIND_PERSON: reach = 4.6f; break; case KIND_NODE: reach = 3.6f; break; case KIND_CHEST: reach = q->t.flags & TF_USED ? 0 : 4; break; case KIND_STAIR: reach = 5; break; default: reach = 0; break; }
        d = distance(q->x, q->z, a->px, a->pz); if (reach <= 0 || d > reach) continue; if (d < lead) { lead = d; a->near_id = q->id; a->near_kind = q->t.kind; }
    }
    if (a->panel == PANEL_PERSON) { Actor *q = actor_find(a, a->person); if (!q || distance(q->x, q->z, a->px, a->pz) > 7.5f) a->panel = PANEL_NONE; }
}

/* Straight on if there is room, otherwise the smallest turn that has some, held for a moment so as not to dither. */
static void way_find(App *a, const Space *s, F32 x, F32 z, F32 d)
{
    F32 way = atan2f(x - a->px, z - a->pz), look = clampf(d - 0.8f, 0, 5); U32 i;
    a->way_time -= TICK_DT;
    if (space_clear(s, a->px, a->pz, way, look)) { if (a->way_time <= 0) a->way_off = 0; }
    else if (a->way_time <= 0 || !space_clear(s, a->px, a->pz, way + a->way_off, 1.6f))
    {
        F32 side = a->way_off < 0 ? -1.0f : 1.0f;
        for (i = 2; i < 16u; i++) { F32 off = side * (i & 1u ? -1.0f : 1.0f) * (F32)(i / 2u) * 0.38f; if (space_clear(s, a->px, a->pz, way + off, minf(look, 3.5f))) { a->way_off = off; a->way_time = 0.7f; break; } }
    }
    a->walk_yaw = way + a->way_off;
}

/* ---- one thirtieth of a second ---- */
static void play_step(App *a, double now)
{
    MoveInput in; F32 fx = 0, fz = 0, yaw; int typing = a->chatting || a->naming; Space s = play_space(a); Actor *t = actor_find(a, a->target);
    memset(&in, 0, sizeof in);
    if (!typing && !a->touch) { if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) { fz += 1; a->auto_run = 0; } if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) { fz -= 1; a->auto_run = 0; } if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) fx += 1; if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) fx -= 1; if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) && IsMouseButtonDown(MOUSE_BUTTON_RIGHT) && a->drag) fz = 1; }
    if (a->touch) { fx = a->stick_x; fz = a->stick_y; } else if (a->pad && (a->pad_x != 0 || a->pad_y != 0)) { fx = a->pad_x; fz = a->pad_y; a->auto_run = 0; } if (a->auto_run) fz = 1; if (a->demo) { fx = a->demo_x; fz = a->demo_z; }
    a->moving = fx * fx + fz * fz > 0.04f;
    if (a->auto_attack && foe_is(t))
    {   /* striking goes over to another foe only if that one is in the fight already */
        if (a->auto_attack == 1) { a->auto_attack = 2; a->struck = t->id; }
        else if (a->struck != t->id) { a->struck = t->id; if (!(t->state & ES_FIGHT)) a->auto_attack = 0; }
    }
    if (a->moving || !a->auto_attack) a->approach = 0;
    if (a->approach && foe_is(t) && !a->frame.cast_left && !(a->frame.self_state & ES_DEAD))
    {   /* chosen to strike what is out of reach: go there, until one's own feet say otherwise */
        F32 d = distance(a->px, a->pz, t->x, t->z), reach = ABILITIES[a->frame.class_id * ABILITY_SLOTS].range + (F32)t->t.size * 0.07f;
        if (d > 60) a->approach = 0;
        else if (d > reach * 0.9f || !space_sees(&s, a->px, a->pz, t->x, t->z))
        {
            way_find(a, &s, t->x, t->z, d); a->face = a->walk_yaw; in.buttons |= MOVE_GO; in.move_yaw = angle_pack(a->walk_yaw);
        }
    }
    if (!in.buttons && trip_step(a, &s)) { in.buttons |= MOVE_GO; in.move_yaw = angle_pack(a->walk_yaw); a->face += clampf(angle_wrap(a->walk_yaw - a->face), -0.4f, 0.4f); }
    if (a->moving) { yaw = a->cam_yaw - atan2f(fx, fz); a->walk_yaw = yaw; in.buttons |= MOVE_GO; if (a->turned <= 0) a->face += clampf(angle_wrap(yaw - a->face), -0.55f, 0.55f); in.move_yaw = angle_pack(yaw); }
    if (a->jump_held || (!typing && IsKeyDown(KEY_SPACE))) in.buttons |= MOVE_JUMP; a->jump_held = 0; if (a->roll_wish > 0) { in.buttons |= MOVE_ROLL; a->roll_wish--; }
    if (a->queued) { U32 q = a->queued - 1u; a->queued_time -= TICK_DT; if (a->queued_time <= 0) a->queued = 0; else if (a->act_wait <= 0) play_cast(a, q, 0); }
    if (a->auto_attack) { if (!foe_is(t)) a->auto_attack = 0; else if (a->wait_shown <= 0.02f && a->act_wait <= 0 && !a->queued) { const AbilityInfo *q = &ABILITIES[a->frame.class_id * ABILITY_SLOTS]; if (distance(a->px, a->pz, t->x, t->z) < q->range + (F32)t->t.size * 0.07f + 0.6f && (q->cost <= 0 || (F32)a->frame.resource / 10 >= q->cost + 20) && !(q->cast > 0 && a->moving)) play_cast(a, 0, 0); } }
    in.face = (U8)(angle_pack(a->face) >> 8);
    if (a->bot_plays && a->link.frame)
    {
        if (a->sequence % 2u == 0) { bot_think(&a->bot, a->link.frame); while (a->bot.queue_count) { WireAction *q = &a->bot.queue[a->bot.queue_first % 16u]; if (q->type == ACT_CAST) { a->target = a->bot.in.target; play_cast(a, q->a, 0); } else play_order(a, q->type, q->a, q->b); a->bot.queue_first++; a->bot.queue_count--; } }
        in = a->bot.in.moves[INPUT_MOVES - 1u]; a->target = a->bot.in.target; a->moving = in.buttons & MOVE_GO; a->walk_yaw = angle_unpack(in.move_yaw); if (a->turned <= 0 && a->moving) a->face = a->walk_yaw;
    }
    { int was = a->motion.rolling; F32 vy = a->motion.vy; int ground = a->motion.on_ground;
      link_step(&a->link, in, a->target); a->sequence = a->link.in.move_sequence; a->steps[a->sequence % STEPS_KEPT] = in; a->step_sequence[a->sequence % STEPS_KEPT] = a->sequence; a->before = a->motion; if (a->has_frame) motion_step(&s, &a->motion, in, a->frame.speed);
      if (a->motion.rolling && !was) { sound_play(&a->sound, S_ROLL, 0.5f, 0); a->roll_wish = 0; if (a->moving && a->turned <= 0) a->face = a->walk_yaw; } if (ground && !a->motion.on_ground && a->motion.vy > 4) sound_play(&a->sound, S_JUMP, 0.35f, 0); if (!ground && a->motion.on_ground && vy < -9) { sound_play(&a->sound, S_STEP, 0.7f, 0); fx_burst(&a->fx, a->px, a->py + 0.1f, a->pz, 8, 2.5f, tint(180, 166, 146), SPRITE_SMOKE, 0.4f, 0.5f, 0); } }
    net_step(a, now);
}

/* ---- each picture: where everybody is right now ---- */
static void play_actors(App *a, F32 dt, F32 part)
{
    U32 i, me = a->frame.self; F32 want, back = exp2f(-dt / 0.055f);
    want = (F32)((double)a->frame_tick - a->play_tick) - (a->net == NET_SOLO ? 2.6f : a->tune.lag_ticks); if (fabsf(want) > 15) a->play_tick = (double)a->frame_tick - (a->net == NET_SOLO ? 2.6 : a->tune.lag_ticks); else a->play_tick += (double)(dt * 30 + want * clampf(dt * a->tune.catch_up, 0, 0.5f));
    a->offset[0] *= back; a->offset[1] *= back; a->offset[2] *= back;
    for (i = 0; i < ACTOR_MAX; i++)
    {
        Actor *q = &a->actors[i]; Sample *p, *n; F32 t, ox, oz, oy, sp; U32 k; if (!q->id) continue;
        ox = q->x; oy = q->y; oz = q->z; q->age += dt; q->hurt = maxf(0, q->hurt - dt * 2); q->action_time += dt; q->say_time = maxf(0, q->say_time - dt);
        /* the two samples around play_tick */
        n = &q->s[q->newest]; p = n; for (k = 1; k < q->count && (double)p->tick > a->play_tick; k++) { n = p; p = &q->s[(q->newest + SAMPLES - k) % SAMPLES]; }
        if (n->tick < a->frame_tick && a->play_tick > (double)n->tick + 1) { q->gone += dt; if (q->gone > (q->t.kind == KIND_MOB && q->state & ES_DEAD ? 0.5f : 0.25f)) { q->id = 0; continue; } }
        if (n != p) { t = clampf((F32)((a->play_tick - p->tick) / maxf(1, (F32)(n->tick - p->tick))), 0, 1); if (dist2(n->x, n->z, p->x, p->z) > 30 * 30) t = 1; } else t = 1;
        q->x = mixf(p->x, n->x, t); q->y = mixf(p->y, n->y, t); q->z = mixf(p->z, n->z, t); { F32 fa = p->face + angle_wrap(n->face - p->face) * t; q->turn = angle_wrap(fa - q->face); q->face = angle_wrap(q->face + angle_wrap(fa - q->face) * (1 - exp2f(-dt / 0.035f))); }
        { F32 l = (F32)(t > 0.5f ? n->life : p->life) / 255; q->life = l; } q->progress = n->progress >= p->progress ? mixf(p->progress, n->progress, t) / 255 : (F32)n->progress / 255; q->state = t > 0.5f ? n->state : p->state;
        k = t > 0.5f ? n->action_count : p->action_count; if (k != q->action_seen) { q->action_seen = k; if (q->id != me || a->own_action <= 0 || n->action >= ACTION_WAVE) { q->action = t > 0.5f ? n->action : p->action; q->action_time = 0; } }
        if (q->action_time > 0.9f && q->action < ACTION_WAVE) q->action = ACTION_IDLE; if (q->action >= ACTION_WAVE && (q->speed > 1 || (q->action != ACTION_SIT && q->action != ACTION_FISH && q->action_time > 3.4f && q->action != ACTION_DANCE))) q->action = ACTION_IDLE;
        if (q->id == me)
        {
            q->x = mixf(a->before.x, a->motion.x, part) + a->offset[0]; q->y = mixf(a->before.y, a->motion.y, part) + a->offset[1]; q->z = mixf(a->before.z, a->motion.z, part) + a->offset[2];
            q->turn = angle_wrap(a->face - q->face); q->face = angle_wrap(q->face + q->turn * (1 - exp2f(-dt / 0.03f))); q->state &= ~(U32)(ES_ROLL | ES_AIR | ES_SWIM); if (a->motion.rolling) q->state |= ES_ROLL; if (!a->motion.on_ground && !a->motion.swimming) q->state |= ES_AIR; if (a->motion.swimming) q->state |= ES_SWIM;
            a->px = q->x; a->py = q->y; a->pz = q->z;
        }
        sp = q->fresh || dt <= 0 ? 0 : distance(ox, oz, q->x, q->z) / dt; if (sp > 30) sp = 30; q->speed = mixf(q->speed, sp, 1 - exp2f(-dt / 0.05f)); q->vertical = q->fresh || dt <= 0 ? 0 : (q->y - oy) / dt; q->fresh = 0;
        { F32 was = q->phase, pace = q->state & ES_RIDE ? 0.62f : 1.35f / maxf(0.6f, q->t.kind == KIND_MOB ? actor_size(q) : 1); q->phase += q->speed * dt * pace; if (q->id == me && floorf(was / PI_F) != floorf(q->phase / PI_F) && q->speed > 2 && !(q->state & (ES_AIR | ES_SWIM | ES_ROLL))) { sound_play(&a->sound, S_STEP, 0.16f, 0); if (!a->space && q->y > 0.3f && !(q->state & ES_ROLL)) { Particle *d = fx_particle(&a->fx, q->x, q->y + 0.08f, q->z, tint(190, 176, 150), SPRITE_SMOKE, 0.22f, 0.5f); d->grow = 0.7f; d->vy = 0.4f; d->glow = 20; } } }
        q->air = q->state & ES_AIR ? q->air + dt : 0; q->dead = q->state & ES_DEAD ? q->dead + dt : 0; q->roll = q->state & ES_ROLL ? minf(q->roll + dt / ROLL_TIME, 1) : 0; q->cast = q->state & ES_CAST ? q->cast + dt : 0;
    }
}

/* The descent and the island both push the camera in rather than let it through a wall. */
static F32 camera_room(App *a, Vector3 at, Vector3 dir, F32 want)
{
    F32 t; Space s = play_space(a); int solid = 0;
    for (t = 0.5f; t <= want; t += 0.25f)
    {
        F32 x = at.x + dir.x * t, y = at.y + dir.y * t, z = at.z + dir.z * t;
        if (a->space)
        {   /* walls are seen through from behind, so the eye may stand inside one, but not in the room beyond it */
            int now = dig_solid(&a->scene.dig, x, z); if (y < WALL_HIGH && solid && (!now || !dig_solid(&a->scene.dig, x + dir.x * 0.6f, z + dir.z * 0.6f))) return maxf(0.6f, t - 0.25f); solid |= now;
        }
        else { F32 g = island_height(a->island, x, z); if (y < g + 0.25f && t > 1.2f) return maxf(1.0f, t - 0.2f);
            { U32 cx = (U32)clampf(x / PROP_CELL, 0, PROP_CELLS - 1u), cz = (U32)clampf(z / PROP_CELL, 0, PROP_CELLS - 1u), c, i; S32 ox, oz; for (oz = -1; oz <= 1; oz++) for (ox = -1; ox <= 1; ox++) { S32 qx = (S32)cx + ox, qz = (S32)cz + oz; if (qx < 0 || qz < 0 || qx >= (S32)PROP_CELLS || qz >= (S32)PROP_CELLS) continue; c = (U32)qz * PROP_CELLS + (U32)qx; for (i = a->island->cell_first[c]; i < a->island->cell_first[c + 1u]; i++) { const Prop *p = &a->island->props[i]; F32 hx, hz, dx, dz, lx, lz, high; if (p->kind == PROP_HOUSE) high = 6.4f; else if (p->kind == PROP_TENT) high = 3.4f; else if (p->kind == PROP_TOWER) high = 60; else if (p->kind == PROP_BELLTOWER) high = 16; else if (p->kind == PROP_ROCK || p->kind == PROP_SLAG) high = 1.7f; else continue; dx = x - p->x; dz = z - p->z; high *= p->scale; if (y > p->y + high) continue; if (p->kind == PROP_HOUSE || p->kind == PROP_TENT) { hx = PROP_BOX[p->kind][0] * p->scale + 0.3f; hz = PROP_BOX[p->kind][1] * p->scale + 0.3f; lx = dx * cosf(p->yaw) - dz * sinf(p->yaw); lz = dx * sinf(p->yaw) + dz * cosf(p->yaw); { F32 up = (y - p->y) / high; if (p->kind == PROP_TENT) hx *= 1.05f - 0.8f * up; else if (up > 0.5f) hx *= 1.25f - (up - 0.5f) * 2.2f; } if (fabsf(lx) < hx && fabsf(lz) < hz) return maxf(0.6f, t - 0.4f); } else if (dx * dx + dz * dz < powf(PROP_RADIUS[p->kind] * p->scale + 0.25f, 2)) return maxf(0.6f, t - 0.4f); } } } }
    }
    (void)s; return want;
}
static void play_camera(App *a, F32 dt)
{
    F32 want = a->cam_dist, room, k, high, pitch; Vector3 at, dir; Actor *m = self_of(a);
    a->looked = maxf(0, a->looked - dt);
    /* on touch and when running with the camera left alone, it drifts behind the runner */
    if ((a->moving || a->trip) && a->looked <= 0 && !a->drag && fabsf(angle_wrap(a->walk_yaw - a->cam_yaw)) < 2.4f && fabsf(angle_wrap(a->walk_yaw - a->cam_yaw)) > 0.05f) a->cam_yaw = angle_wrap(a->cam_yaw + clampf(angle_wrap(a->walk_yaw - a->cam_yaw), -1, 1) * dt * (a->touch ? 1.1f : 0.55f));
    a->cam_y = mixf(a->cam_y, a->py, 1 - exp2f(-dt / (a->motion.on_ground ? 0.045f : 0.12f))); if (fabsf(a->cam_y - a->py) > 3) a->cam_y = a->py + clampf(a->cam_y - a->py, -3, 3);
    high = a->tune.camera_height + (m && m->state & ES_RIDE ? 0.9f : 0) - (m && m->state & ES_DEAD ? 0.7f : 0); at = v3(a->px, a->cam_y + high, a->pz);
    /* with a wall or a hillside close behind, look down from higher up instead of crawling into the hero's back */
    { F32 lift, best = 0, most = -1, enough = minf(want, 4.5f); room = 0; for (lift = 0; lift < 1.01f && a->cam_pitch + lift < 1.3f; lift += 0.2f) { F32 p = a->cam_pitch + lift, r = camera_room(a, at, v3(-sinf(a->cam_yaw) * cosf(p), sinf(p), -cosf(a->cam_yaw) * cosf(p)), want); if (r > most + 0.4f) { most = r; best = lift; } if (r >= enough) break; } a->cam_lift = mixf(a->cam_lift, best, 1 - exp2f(-dt / (best > a->cam_lift ? 0.07f : 0.25f))); }
    pitch = a->cam_pitch + a->cam_lift; dir = v3(-sinf(a->cam_yaw) * cosf(pitch), sinf(pitch), -cosf(a->cam_yaw) * cosf(pitch)); room = camera_room(a, at, dir, want); if (a->space) room = minf(room, 13);
    a->cam_now = room < a->cam_now ? mixf(a->cam_now, room, 1 - exp2f(-dt / 0.03f)) : mixf(a->cam_now, room, 1 - exp2f(-dt / 0.22f)); if (a->cam_now > room + 0.5f) a->cam_now = room + 0.5f;
    a->eye = v3(at.x + dir.x * a->cam_now, at.y + dir.y * a->cam_now, at.z + dir.z * a->cam_now); if (!a->space) a->eye.y = maxf(a->eye.y, maxf(island_height(a->island, a->eye.x, a->eye.z), 0) + 0.35f); else a->eye.y = maxf(a->eye.y, 0.3f);
    a->shake = maxf(0, a->shake - dt * (0.6f + a->shake * 3)); k = a->settings.flags & SET_STEADY ? 0 : a->shake * a->shake * 0.9f * a->tune.shake; a->eye.x += k * sinf(a->time * 61); a->eye.y += k * sinf(a->time * 73 + 1); at.x += k * 0.4f * sinf(a->time * 57 + 2); a->look_at = at;
}

/* ---- drawing people and things ---- */
static void play_stage(App *a, F32 dt)
{
    Stage *s = &a->stage; U32 i; Fx *f = &a->fx;
    s->count = s->bodies = 0; s->eye = a->gfx.v.eye; hold_draw_gates(a);
    for (i = 0; i < ACTOR_MAX; i++)
    {
        Actor *q = &a->actors[i]; Moves m; M34 root; F32 far; if (!q->id) continue; far = distance(q->x, q->z, a->px, a->pz); memset(&m, 0, sizeof m);
        m.speed = q->speed; m.phase = q->phase; m.time = a->time + (F32)(q->id % 50u); m.action = q->action; m.action_time = q->action_time; m.air = q->air; m.vertical = q->vertical; m.dead = q->dead; m.roll = q->roll; m.cast = q->cast; m.turn = clampf(q->turn * 2, -1, 1); m.seed = (F32)(q->id % 17u); m.fight = q->state & ES_FIGHT; m.swim = q->state & ES_SWIM ? 1 : 0;
        s->hurt = maxf(0, q->hurt * 2.5f - 1.5f) * 0.8f; s->aside = q->t.kind == KIND_MOB; s->rim = 0; s->shine = 0; root = m34_turn_y(m34_move(m34_one(), q->x, q->y, q->z), a->look_open && q->id == a->frame.self ? a->cam_yaw + PI_F + 0.35f + 0.4f * sinf(a->time * 0.35f) : q->face);
        if (q->id == a->frame.self && a->cam_now < 1.5f) { q->top = q->y + 2; continue; }
        switch (q->t.kind)
        {
        case KIND_PLAYER:
        {
            Outfit o = outfit_player(q->t.type % CLASS_COUNT, q->id == a->frame.self && a->look_open ? a->look_try : q->t.look, q->t.weapon_glow, q->t.coat_glow); if (q->t.side) { Tint own = watch_tint(q->t.side); o.main = tint_mix(o.main, tint_shade(own, 0.85f), 0.8f); o.trim = own; o.glow = own; } F32 swim = m.swim ? 0.35f : 0; U32 k; if (m.fight && q->id == a->frame.self && a->frame.auras[0].kind == 0) m.fight = 1;
            for (k = 0; k < 6u; k++) { U32 au = q->t.auras[k]; if (au == AURA_SHIELD) { s->rim = maxf(s->rim, 0.35f); fx_sprite(f, q->x, q->y + 1.05f, q->z, 1.35f, tint(150, 200, 255), 0.13f, SPRITE_RING, 0.4f, 0); } else if (au == AURA_VEIL) { if (rng01(&f->rng) < dt * 20) { Particle *p = fx_particle(f, q->x, q->y + fx_rand(f, 0.2f, 1.5f), q->z, tint(130, 120, 150), SPRITE_SMOKE, 0.7f, 0.7f); p->grow = 0.8f; p->glow = 10; } } else if (au == AURA_FRENZY || au == AURA_RAGE) s->rim = 0.6f; else if (au == AURA_HASTE && rng01(&f->rng) < dt * 14) { Particle *p = fx_particle(f, q->x + fx_rand(f, -0.4f, 0.4f), q->y + fx_rand(f, 0.1f, 1.2f), q->z + fx_rand(f, -0.4f, 0.4f), tint(255, 220, 110), SPRITE_SPARK, 0.12f, 0.5f); p->vy = 1.5f; } }
            if (q->action == ACTION_FISH && !m.dead)
            {   /* the line and the float; only the one who fishes sees it bite */
                F32 wx, wz, bite = q->id == a->frame.self && a->frame.fish_state == FISH_BITING, sn = sinf(q->face), cs = cosf(q->face), dip = bite * (0.12f + 0.1f * sinf(a->time * 22)) + 0.03f * sinf(a->time * 2.1f + m.seed);
                if (fish_spot(a->island, q->x, q->z, q->face, &wx, &wz) && q->action_time > 0.45f)
                {
                    Vector3 tip = v3(q->x + sn * 2.55f - cs * 0.3f, q->y + 2.35f - 0.25f * bite, q->z + cs * 2.55f + sn * 0.3f), drop = v3(wx, WATER_Y + 0.06f - dip, wz), mid = v3((tip.x + wx) / 2, (tip.y + drop.y) / 2 - 0.35f * (1 - bite), (tip.z + wz) / 2);
                    fx_streak(f, tip, mid, 0.02f, tint(236, 236, 226), 0.65f, SPRITE_BEAM, 0); fx_streak(f, mid, drop, 0.02f, tint(236, 236, 226), 0.65f, SPRITE_BEAM, 0);
                    put(s, P_BALL, m34_move(m34_one(), drop.x, drop.y, drop.z), 0.13f, 0.15f, 0.13f, tint(232, 70, 50), 0.15f); put(s, P_BALL, m34_move(m34_one(), drop.x, drop.y - 0.1f, drop.z), 0.11f, 0.11f, 0.11f, tint(240, 236, 226), 0);
                    if (rng01(&f->rng) < dt * (bite ? 9 : 0.5f)) { Particle *p = fx_particle(f, wx, WATER_Y + 0.05f, wz, tint(220, 240, 250), SPRITE_RING, 0.25f, 0.8f); p->grow = 1.2f; p->spin = 0; }
                    if (bite && rng01(&f->rng) < dt * 24) { Particle *p = fx_particle(f, wx, WATER_Y + 0.1f, wz, tint(230, 244, 255), SPRITE_DOT, 0.12f, 0.6f); p->vx = fx_rand(f, -1.2f, 1.2f); p->vz = fx_rand(f, -1.2f, 1.2f); p->vy = fx_rand(f, 1.5f, 3.2f); p->gravity = 9; }
                }
            }
            if (q->state & ES_RIDE) { Moves r = m; Tint c = tint_mix(tint(150, 116, 84), tint_of(CLOTHS[q->t.look[2] % 8u]), q->t.look[2] % 8u ? 0.25f : 0); r.action = 0; quad_draw(s, root, 5, tint_mix(tint(255, 255, 255), c, q->t.look[2] % 8u ? 0.4f : 0), &r); m.ride = 1; m.action = 0; q->top = biped_draw(s, m34_move(root, 0, 0.78f + 0.06f * fabsf(cosf(q->phase)) * clampf(q->speed / 7, 0, 1), -0.05f), &o, &m).y; scene_lamp(&a->scene, q->x, q->y + 2.4f, q->z, 9, 0.7f * a->gfx.v.night, 0.5f * a->gfx.v.night, 0.25f * a->gfx.v.night); }
            else q->top = biped_draw(s, m34_move(root, 0, swim, 0), &o, &m).y;
            if (q->state & ES_DEAD) q->top = q->y + 1; if (far < 30) { F32 n = a->space ? 0.5f : a->gfx.v.night; scene_lamp(&a->scene, q->x + sinf(q->face) * 0.3f, q->y + 1.4f, q->z + cosf(q->face) * 0.3f, q->id == a->frame.self ? 11 : 6, 0.95f * n, 0.62f * n, 0.32f * n); }
            if (m.cast > 0 && q->state & ES_CAST) { Tint c = q->t.type == CLASS_CHIMEWRIGHT ? tint(150, 250, 210) : tint(255, 170, 80); F32 hx = q->x + sinf(q->face) * 0.55f, hz = q->z + cosf(q->face) * 0.55f; fx_sprite(f, hx, q->y + 1.5f, hz, 0.35f + 0.25f * minf(1, m.cast), c, 0.9f, SPRITE_STAR, 1, a->time * 0.2f - floorf(a->time * 0.2f)); if (rng01(&f->rng) < dt * 24) { Particle *p = fx_particle(f, hx + fx_rand(f, -0.7f, 0.7f), q->y + 1.5f + fx_rand(f, -0.6f, 0.6f), hz + fx_rand(f, -0.7f, 0.7f), c, SPRITE_SPARK, 0.11f, 0.35f); p->vx = (hx - p->x) * 2.6f; p->vy = (q->y + 1.5f - p->y) * 2.6f; p->vz = (hz - p->z) * 2.6f; } }
            break;
        }
        case KIND_MOB:
        {
            const MobInfo *b = &MOBS[q->t.type % MOB_COUNT]; F32 k = actor_size(q), rise = smooth01(q->age * 2.2f); U32 n; if (q->state & ES_GLEAM || q->t.flags & TF_GLEAM) { s->rim = 0.7f; if (rng01(&f->rng) < dt * 10) { Particle *p = fx_particle(f, q->x + fx_rand(f, -0.7f, 0.7f) * k, q->y + fx_rand(f, 0.2f, 1.6f) * k, q->z + fx_rand(f, -0.7f, 0.7f) * k, tint(255, 226, 130), SPRITE_STAR, 0.2f, 0.8f); p->vy = 0.6f; } }
            if (q->t.flags & TF_ELITE) s->rim = maxf(s->rim, 0.18f); s->hurt /= maxf(1, 0.4f + 0.6f * k); if (q->state & ES_CAST && q->progress > 0) s->rim = maxf(s->rim, 0.25f + 0.45f * q->progress); for (n = 0; n < 6u; n++) { U32 au = q->t.auras[n]; if (au == AURA_BURN && rng01(&f->rng) < dt * 16) { Particle *p = fx_particle(f, q->x + fx_rand(f, -0.4f, 0.4f) * k, q->y + fx_rand(f, 0.2f, 1.3f) * k, q->z + fx_rand(f, -0.4f, 0.4f) * k, tint(255, 140, 50), SPRITE_FLAME, 0.35f * k, 0.5f); p->vy = 1; p->spin = 0; } else if (au == AURA_BLEED && rng01(&f->rng) < dt * 6) { Particle *p = fx_particle(f, q->x, q->y + 0.9f * k, q->z, tint(210, 30, 44), SPRITE_DOT, 0.09f, 0.6f); p->gravity = -9; p->vx = fx_rand(f, -1, 1); p->vz = fx_rand(f, -1, 1); } else if (au == AURA_STUN) { F32 w = a->time * 5; fx_sprite(f, q->x + sinf(w) * 0.5f * k, q->top + 0.15f, q->z + cosf(w) * 0.5f * k, 0.28f, tint(255, 230, 120), 1, SPRITE_STAR, 0.8f, 0); fx_sprite(f, q->x - sinf(w) * 0.5f * k, q->top + 0.15f, q->z - cosf(w) * 0.5f * k, 0.28f, tint(255, 230, 120), 1, SPRITE_STAR, 0.8f, 0); } else if (au == AURA_RAGE) s->rim = 0.8f; else if (au == AURA_ROOT) fx_sprite(f, q->x, q->y + 0.3f, q->z, 0.9f * k, tint(160, 220, 255), 0.5f, SPRITE_STAR, 0.5f, 0.1f); }
            if (q->dead > 1.6f) root = m34_move(root, 0, -0.5f * (q->dead - 1.6f), 0); if (q->dead > 5) break; if (q->state & ES_SWIM) root = m34_move(root, 0, -0.4f, 0);
            q->top = mob_draw(s, m34_scale(root, k * rise, k * rise, k * rise), q->t.type % MOB_COUNT, &m).y; if (b->rig == RIG_FLOATER || q->t.type == MOB_KILN || q->t.type == MOB_SOOTGIANT || b->flags & MF_BOSS) scene_lamp(&a->scene, q->x, q->y + 1.4f * k, q->z, 5 + 2 * k, b->accent[0] / 255.0f * 0.8f, b->accent[1] / 255.0f * 0.8f, b->accent[2] / 255.0f * 0.8f);
            break;
        }
        case KIND_PERSON: { Outfit o = outfit_person(q->t.type % PERSON_COUNT); if (far < 6 && !m.speed) { F32 w = atan2f(a->px - q->x, a->pz - q->z), d = angle_wrap(w - q->face); m.turn = 0; root = m34_turn_y(m34_move(m34_one(), q->x, q->y, q->z), q->face + clampf(d, -1.2f, 1.2f) * clampf((6 - far) / 2, 0, 1)); } q->top = biped_draw(s, root, &o, &m).y; break; }
        case KIND_WARNING: decal_warning(a, q); break;
        case KIND_PATCH: { U32 k; F32 r = (F32)q->t.health / 100; U8 c[4] = { 255, 130, 50, 110 }; decal_ring(a, q->x, q->z, 0, r, 0, PI_F, 0.5f, 1, c, 0); for (k = 0; k < 2u; k++) if (rng01(&f->rng) < dt * 16) { F32 w = fx_rand(f, 0, TAU_F), d = r * sqrtf(fx_rand(f, 0, 1)); Particle *p = fx_particle(f, q->x + sinf(w) * d, q->y + 0.35f, q->z + cosf(w) * d, tint(255, 140, 50), SPRITE_FLAME, 0.55f, 0.7f); p->spin = 0; p->vy = 0.4f; } break; }
        case KIND_LOOT:
        {
            U32 rare = q->t.type ? q->t.type - 1u : 0; int gear = q->t.level >= ITEM_GEAR && q->t.level < ITEM_GEAR + SLOT_COUNT; Tint c = !q->t.type ? tint(255, 206, 90) : gear ? tint_of(RARITY_COLORS[rare % RARE_COUNT]) : tint(214, 196, 170); F32 y = q->y + 0.32f + 0.08f * sinf(a->time * 3 + (F32)i), pop = q->age < 0.4f ? sinf(q->age / 0.4f * PI_F) * 0.9f : 0;
            root = m34_turn_y(m34_move(m34_one(), q->x, y + pop, q->z), a->time * 1.6f + (F32)i); s->shine = 0.8f; if (!q->t.type) { put(s, P_BELT, m34_turn_x(root, 1.57f), 0.16f, 0.05f, 0.16f, c, 0.25f); put(s, P_BELT, m34_turn_x(m34_move(root, 0.13f, -0.12f, 0.05f), 1.2f), 0.13f, 0.05f, 0.13f, c, 0.2f); } else if (gear) put(s, P_GEM, root, 0.17f, 0.24f, 0.17f, c, 0.4f); else put(s, P_SACK, root, 0.2f, 0.24f, 0.2f, c, 0);
            fx_sprite(f, q->x, y, q->z, 0.8f, c, 0.35f, SPRITE_DOT, 0.5f, 0); if (gear && rare >= RARE_BRIGHT) fx_streak(f, v3(q->x, q->y, q->z), v3(q->x, q->y + 2.5f + 2.2f * (F32)rare, q->z), 0.16f + 0.05f * (F32)rare, c, 0.75f, SPRITE_BEAM, 0.7f); q->top = y + 0.5f; break;
        }
        case KIND_NODE: scene_put_simple(&a->scene, q->t.type == NODE_BLOOM ? MORE_BLOOM : MORE_ORE, q->x, q->y, q->z, (F32)(q->id % 6u), 1); fx_sprite(f, q->x, q->y + 0.7f, q->z, 1.3f, q->t.type == NODE_BLOOM ? tint(255, 140, 110) : tint(150, 226, 250), 0.28f + 0.1f * sinf(a->time * 2.5f + (F32)i), SPRITE_DOT, 0.4f, 0); if (rng01(&f->rng) < dt * 1.5f) { Particle *p = fx_particle(f, q->x + fx_rand(f, -0.4f, 0.4f), q->y + 0.6f, q->z + fx_rand(f, -0.4f, 0.4f), q->t.type == NODE_BLOOM ? tint(255, 180, 130) : tint(200, 244, 255), SPRITE_STAR, 0.17f, 1.4f); p->vy = 0.5f; } q->top = q->y + 1.1f; break;
        case KIND_CHEST: if (q->t.type >= CHEST_LAMP)
        {   /* the curios of side rooms */
            int used = q->t.flags & TF_USED; Tint c = q->t.type == CHEST_WELL ? tint(130, 210, 255) : q->t.type == CHEST_BELL ? tint(200, 255, 210) : tint(255, 190, 100); q->top = q->y + 3.2f;
            scene_put_simple(&a->scene, q->t.type == CHEST_LAMP ? (U32)MORE_COLD_LAMP : q->t.type == CHEST_WELL ? (U32)PROP_WELL : (U32)MORE_BELL, q->x, q->y, q->z, q->face, q->t.type == CHEST_WELL ? 0.85f : 1);
            if (q->t.type == CHEST_LAMP) { if (used) { F32 ex = a->gfx.v.eye.x - q->x, ez = a->gfx.v.eye.z - q->z, k = 0.62f / maxf(0.1f, sqrtf(ex * ex + ez * ez)); fx_fire(f, q->x + ex * k, q->y + 1.35f, q->z + ez * k, 0.6f, (F32)i, a->time, c); fx_sprite(f, q->x + ex * k, q->y + 1.85f, q->z + ez * k, 3.4f, c, 0.4f, SPRITE_DOT, 0.6f, 0); scene_lamp(&a->scene, q->x, q->y + 2, q->z, 15, 1.5f, 1.0f, 0.5f); } else fx_sprite(f, q->x, q->y + 1.9f, q->z, 1.6f, tint(130, 170, 220), 0.22f + 0.08f * sinf(a->time * 2), SPRITE_DOT, 0.3f, 0); }
            else if (!used) { fx_sprite(f, q->x, q->y + 1.3f, q->z, 2.6f, c, 0.25f + 0.08f * sinf(a->time * 2), SPRITE_DOT, 0.4f, 0); if (rng01(&f->rng) < dt * 4) { Particle *p = fx_particle(f, q->x + fx_rand(f, -0.8f, 0.8f), q->y + fx_rand(f, 0.6f, 1.6f), q->z + fx_rand(f, -0.8f, 0.8f), c, SPRITE_STAR, 0.18f, 1.1f); p->vy = 0.5f; } }
            break;
        }
        scene_put_simple(&a->scene, q->t.flags & TF_USED ? MORE_CHEST_OPEN : MORE_CHEST, q->x, q->y, q->z, q->face, 1.15f); if (!(q->t.flags & TF_USED)) { fx_sprite(f, q->x, q->y + 0.8f, q->z, 1.8f, tint(255, 210, 120), 0.28f, SPRITE_DOT, 0.4f, 0); if (rng01(&f->rng) < dt * 3) { Particle *p = fx_particle(f, q->x + fx_rand(f, -0.7f, 0.7f), q->y + fx_rand(f, 0.5f, 1.2f), q->z + fx_rand(f, -0.5f, 0.5f), tint(255, 226, 150), SPRITE_STAR, 0.2f, 0.9f); p->vy = 0.3f; } } q->top = q->y + 1.4f; break;
        case KIND_BEACON: if (a->space) hold_draw_lamp(a, q, (F32)i); else q->top = q->y + 8.5f; break;
        case KIND_STAIR: scene_put_simple(&a->scene, MORE_STAIR, q->x, q->y, q->z, q->face, 1); fx_streak(f, v3(q->x, q->y, q->z), v3(q->x, q->y + 6, q->z), 1.6f, tint(255, 224, 160), 0.4f, SPRITE_BEAM, 0.5f); scene_lamp(&a->scene, q->x, q->y + 1.5f, q->z, 9, 1.0f, 0.8f, 0.5f); q->top = q->y + 2.2f; break;
        default: break;
        }
        s->hurt = s->rim = s->shine = s->aside = 0;
    }
#if defined(LR_CHEATS)
    if (parade) parade_put(s, a->px, a->py, a->pz + 4, a->time);
#endif
    watch_world(a, a->dt); lamplings_world(a, a->dt); letter_glint(a, a->dt);
    /* a ring under the chosen one */
    { Actor *t = actor_find(a, a->target); if (t && !(t->state & ES_DEAD) && t->id != a->frame.self) { U8 c[4] = { 255, 90, 70, 210 }; F32 r = 0.75f * maxf(0.8f, actor_size(t)) + 0.15f; if (!foe_is(t)) { c[0] = 120; c[1] = 230; c[2] = 130; } else if (t->t.kind == KIND_MOB && !(t->t.flags & TF_HOSTILE) && !(t->state & ES_FIGHT)) { c[0] = 255; c[1] = 214; c[2] = 90; } decal_ring(a, t->x, t->z, r * 0.78f, r, a->time * 0.6f, PI_F, 0, 0.5f, c, 0); } }
}
