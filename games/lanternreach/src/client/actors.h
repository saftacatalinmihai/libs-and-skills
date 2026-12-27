/* actors.h - bodies in motion. No keyframes anywhere: each pose is computed from speed,
   time and the action the server named, then hung with parts from parts.h. */

#define PARTS_MAX 9000u
typedef struct {
    Part part[PARTS_MAX]; U8 kind[PARTS_MAX]; U32 count;
    Part sorted[PARTS_MAX]; U32 first[P_COUNT + 1u];
    F32 hurt, shine, rim, aside;         /* for the actor being drawn */
} Stage;

typedef struct { U8 r, g, b; } Tint;
static Tint tint(U32 r, U32 g, U32 b) { Tint t; t.r = (U8)r; t.g = (U8)g; t.b = (U8)b; return t; }
static Tint tint_of(const U8 c[3]) { return tint(c[0], c[1], c[2]); }
static Tint tint_mix(Tint a, Tint b, F32 t) { return tint((U32)mixf(a.r, b.r, t), (U32)mixf(a.g, b.g, t), (U32)mixf(a.b, b.b, t)); }
static Tint tint_shade(Tint a, F32 s) { return tint((U32)clampf(a.r * s, 0, 255), (U32)clampf(a.g * s, 0, 255), (U32)clampf(a.b * s, 0, 255)); }

static void put(Stage *s, U32 kind, M34 m, F32 sx, F32 sy, F32 sz, Tint c, F32 glow)
{
    Part *p;
    if (s->count == PARTS_MAX) return;
    p = &s->part[s->count]; s->kind[s->count++] = (U8)kind;
    p->m = m34_scale(m, sx, sy, sz);
    p->color[0] = c.r; p->color[1] = c.g; p->color[2] = c.b; p->color[3] = (U8)(clampf(glow, 0, 1) * 255);
    p->other[0] = (U8)(clampf(s->shine, 0, 1) * 255); p->other[1] = (U8)(clampf(s->hurt, 0, 1) * 255); p->other[2] = (U8)(clampf(s->rim, 0, 1) * 255); p->other[3] = s->aside > 0 ? 255 : 0;
}
static void stage_sort(Stage *s)
{
    U32 i, at[P_COUNT + 1u];
    for (i = 0; i <= P_COUNT; i++) s->first[i] = 0;
    for (i = 0; i < s->count; i++) s->first[s->kind[i] + 1u]++;
    for (i = 0; i < P_COUNT; i++) s->first[i + 1u] += s->first[i];
    for (i = 0; i <= P_COUNT; i++) at[i] = s->first[i];
    for (i = 0; i < s->count; i++) s->sorted[at[s->kind[i]]++] = s->part[i];
}

/* ---- what somebody wears ---- */
enum { HEAD_BARE, HEAD_HOOD, HEAD_HELM, HEAD_HAT, HEAD_CAP, HEAD_BELL, HEAD_MUSHROOM, HEAD_MASK, HEAD_NONE, HEAD_KEEPER, HEAD_CRYSTAL, HEAD_CAPTAIN };
enum { HOLD_NONE, HOLD_MAUL, HOLD_KNIFE, HOLD_STAFF, HOLD_BELL, HOLD_SABER, HOLD_SPADE, HOLD_SNUFFER, HOLD_DOOR, HOLD_LANTERN, HOLD_ROD };
typedef struct {
    Tint skin, hair, main, second, trim, metal, glow;
    U8 head, hair_kind, right, left, robe, cape, beard, scarf, pads, lamp;
    F32 build, tall, hunch, head_size;      /* build: breadth */
    U8 weapon_rarity, coat_rarity;
} Outfit;

typedef struct {
    F32 speed, phase, time, action_time, air, dead, roll, ride, swim, cast, turn, seed, vertical;
    U32 action, fight;
} Moves;

static F32 swing_curve(F32 t, F32 wind, F32 hit, F32 end) { return t < wind ? -smooth01(t / wind) : t < hit ? mixf(-1, 1, smooth01((t - wind) / (hit - wind))) : t < end ? 1.0f - smooth01((t - hit) / (end - hit)) : 0.0f; }

static void weapon_put(Stage *s, U32 hold, M34 hand, const Outfit *o, F32 time)
{
    static const F32 GLOW[RARE_COUNT] = { 0, 0, 0.12f, 0.3f, 0.5f };
    Tint c = o->metal; F32 g = GLOW[minu(o->weapon_rarity, RARE_COUNT - 1u)], keep = s->rim, shine = s->shine; M34 m = hand;
    if (o->weapon_rarity >= RARE_BRIGHT) { c = tint_mix(c, tint_of(RARITY_COLORS[o->weapon_rarity]), 0.45f); s->rim = g * 1.6f; }
    s->shine = 0.9f;
    switch (hold)
    {
    case HOLD_MAUL: put(s, P_MAUL, m, 1.05f, 1.05f, 1.05f, c, g * 0.5f); break;
    case HOLD_KNIFE: put(s, P_KNIFE, m, 1.05f, 1.05f, 1.05f, c, g * 0.6f); break;
    case HOLD_STAFF: put(s, P_STAFF, m34_move(m, 0, 0.1f, 0), 1, 1, 1, c, 0); m = m34_move(m, -0.03f, 1.24f + 0.03f * sinf(time * 3), 0); s->rim = 0; put(s, P_GEM, m34_turn_y(m, time * 1.4f), 0.10f, 0.16f, 0.10f, o->glow, 0.95f); break;
    case HOLD_BELL: put(s, P_BELLMACE, m, 1.1f, 1.1f, 1.1f, c, g * 0.5f); break;
    case HOLD_SABER: put(s, P_SABER, m, 1, 1, 1, c, g * 0.6f); break;
    case HOLD_SPADE: put(s, P_SPADE, m, 1, 1, 1, c, 0); break;
    case HOLD_SNUFFER: put(s, P_SNUFFER, m, 1, 1, 1, c, 0); break;
    case HOLD_DOOR: put(s, P_DOOR, m34_move(m, 0, 0.12f, 0.14f), 0.92f, 0.92f, 1, tint_mix(tint(152, 104, 74), c, 0.2f), g * 0.35f); break;
    case HOLD_ROD: s->shine = 0; put(s, P_LIMB, m34_turn_x(m34_move(m, 0, 0, -0.35f), -1.5708f), 0.022f, 1.6f, 0.022f, tint(150, 104, 62), 0); put(s, P_LIMB, m34_turn_x(m34_move(m, 0, 0, 1.2f), -1.5f), 0.012f, 1.1f, 0.012f, tint(196, 160, 104), 0); break;
    case HOLD_LANTERN: put(s, P_LANTERN, m, 0.9f, 0.9f, 0.9f, o->glow, 0.95f); break;
    default: break;
    }
    s->rim = keep; s->shine = shine;
}

/* A person or anything that walks like one, standing at `root` and looking along +z. Returns where the head is. */
static Vector3 biped_draw(Stage *s, M34 root, const Outfit *o, const Moves *v)
{
    F32 run = clampf(v->speed / 7.0f, 0, 1.4f), walk = clampf(v->speed / 2.0f, 0, 1), sn = sinf(v->phase), cs = cosf(v->phase), breath = sinf(v->time * 1.9f + v->seed), t = v->action_time, tall = o->tall, b = o->build;
    F32 rise = 0, lean = 0.10f * run + o->hunch, twist = 0, side = 0, head_x = 0, head_y = 0, arm_x[2], arm_z[2], arm_y[2] = { 0, 0 }, elbow[2], leg_x[2], knee[2], leg_z[2], tilt[2] = { 0, 0 }, hip = 0.88f; U32 i; Vector3 top; M34 body, chest, neck, m;
    int two_hands = o->right == HOLD_STAFF || o->right == HOLD_SPADE || o->right == HOLD_SNUFFER;
    /* gait */
    leg_x[0] = sn * 0.85f * minf(run * 1.15f, 1) + 0.03f; leg_x[1] = -sn * 0.85f * minf(run * 1.15f, 1) + 0.03f; knee[0] = walk * (0.25f + 0.95f * run * maxf(0, cs)) ; knee[1] = walk * (0.25f + 0.95f * run * maxf(0, -cs));
    leg_z[0] = -0.06f; leg_z[1] = 0.06f; arm_x[0] = -sn * 0.8f * run; arm_x[1] = sn * 0.8f * run; elbow[0] = elbow[1] = 0.25f + 0.85f * run; arm_z[0] = -0.16f; arm_z[1] = 0.16f;
    rise = -0.03f * walk + fabsf(cs) * 0.07f * run; twist = sn * 0.14f * run; side = v->turn * 0.12f; head_y = -twist * 0.8f;
    if (walk < 0.2f) { rise += breath * 0.008f; arm_x[0] += breath * 0.03f; arm_x[1] += breath * 0.03f; head_x = 0.04f * sinf(v->time * 0.7f + v->seed); head_y += 0.18f * sinf(v->time * 0.37f + v->seed * 3) * (v->fight ? 0 : 1); }
    if (v->fight && walk < 0.6f) { rise -= 0.07f; leg_x[0] = 0.35f; leg_x[1] = -0.3f; knee[0] = 0.45f; knee[1] = 0.4f; leg_z[0] = -0.14f; leg_z[1] = 0.14f; lean += 0.1f; arm_x[1] = 0.55f; elbow[1] = 1.0f; arm_x[0] = 0.6f; elbow[0] = 1.05f; arm_x[1] += breath * 0.05f; }
    if (o->left == HOLD_DOOR) { arm_x[0] = mixf(arm_x[0], 0.5f, 0.75f); elbow[0] = 1.15f; arm_z[0] = -0.3f; }
    if (o->right == HOLD_MAUL || o->right == HOLD_SPADE) tilt[1] = 0.35f;
    if (two_hands) { arm_x[1] = mixf(arm_x[1], 0.5f, 0.7f); elbow[1] = 0.9f; tilt[1] = 0.05f; arm_z[1] = 0.28f; }
    if (o->left == HOLD_LANTERN) { arm_x[0] = 0.75f; elbow[0] = 0.75f; }
    /* special conditions, from weak to strong */
    if (v->air > 0) { F32 a = clampf(v->air * 5, 0, 1), up = clampf(v->vertical * 0.12f, -1, 1); leg_x[0] = mixf(leg_x[0], 0.75f, a); leg_x[1] = mixf(leg_x[1], -0.25f, a); knee[0] = mixf(knee[0], 1.2f, a); knee[1] = mixf(knee[1], 0.6f, a); arm_z[0] = mixf(arm_z[0], -0.75f + 0.3f * up, a); arm_z[1] = mixf(arm_z[1], 0.75f - 0.3f * up, a); lean += 0.12f * a; }
    if (v->swim > 0) { lean = 1.15f; hip = 0.75f; leg_x[0] = sinf(v->time * 7) * 0.4f; leg_x[1] = -leg_x[0]; knee[0] = knee[1] = 0.3f; arm_x[0] = 1.6f + 1.2f * sinf(v->time * 3.4f); arm_x[1] = 1.6f - 1.2f * sinf(v->time * 3.4f); head_x = -0.9f; }
    if (v->ride > 0) { hip = 0.72f; rise = 0.05f * sinf(v->phase * 1.0f) * run; leg_x[0] = leg_x[1] = 1.15f; knee[0] = knee[1] = 1.2f; leg_z[0] = -0.62f; leg_z[1] = 0.62f; arm_x[0] = arm_x[1] = 0.75f; elbow[0] = elbow[1] = 0.65f; lean = 0.14f * run; twist = 0; }
    if (v->cast > 0 && v->action != ACTION_SWING) { F32 a = clampf(v->cast * 6, 0, 1), w = sinf(v->time * 9) * 0.06f; arm_x[1] = mixf(arm_x[1], 1.9f + w, a); elbow[1] = mixf(elbow[1], 0.35f, a); arm_x[0] = mixf(arm_x[0], 1.25f - w, a); elbow[0] = mixf(elbow[0], 0.5f, a); arm_z[0] = -0.35f; lean -= 0.12f * a; head_x -= 0.15f * a; }
    switch (v->action)
    {
    case ACTION_SWING: { F32 k = swing_curve(t, 0.10f, 0.24f, 0.6f), q = (F32)((U32)v->seed + (U32)(v->turn * 0)) * 0; (void)q; twist += -0.75f * k; lean += 0.16f * fabsf(k); arm_x[1] = 1.5f - 0.55f * k; arm_z[1] = 0.75f - 1.15f * k; elbow[1] = 0.45f; tilt[1] = 0.9f + 0.55f * k; if (o->left == HOLD_KNIFE) { F32 j = swing_curve(t - 0.13f, 0.08f, 0.22f, 0.5f); arm_x[0] = 1.4f - 0.4f * j; arm_z[0] = -0.7f + 1.0f * j; elbow[0] = 0.4f; tilt[0] = 0.9f + 0.4f * j; } break; }
    case ACTION_THRUST: { F32 k = swing_curve(t, 0.10f, 0.2f, 0.55f); twist += -0.5f * k; lean += 0.25f * maxf(k, 0); arm_x[1] = 1.35f; elbow[1] = 0.8f - 0.75f * k; tilt[1] = 1.45f; leg_x[0] += 0.35f * maxf(k, 0); if (o->left == HOLD_DOOR) { arm_x[0] = 1.2f + 0.2f * k; elbow[0] = 0.9f - 0.7f * k; } if (o->left == HOLD_KNIFE) { arm_x[0] = 1.35f; elbow[0] = 0.8f + 0.5f * k; tilt[0] = 1.4f; } break; }
    case ACTION_CAST: { F32 k = clampf(t / 0.12f, 0, 1) * (1 - stepf(0.3f, 0.6f, t)); arm_x[1] = mixf(arm_x[1], 1.55f, k); elbow[1] = mixf(elbow[1], 0.1f, k); arm_x[0] = mixf(arm_x[0], 1.2f, k); elbow[0] = mixf(elbow[0], 0.2f, k); lean += 0.18f * k; tilt[1] = mixf(tilt[1], 0.6f, k); twist -= 0.25f * k; break; }
    case ACTION_RAISE: { F32 k = clampf(t / 0.15f, 0, 1) * (1 - stepf(0.45f, 0.8f, t)); arm_x[1] = mixf(arm_x[1], 2.75f, k); elbow[1] = mixf(elbow[1], 0.15f, k); arm_x[0] = mixf(arm_x[0], 2.3f, k); arm_z[0] = -0.5f; rise += 0.05f * k; head_x -= 0.3f * k; lean -= 0.1f * k; break; }
    case ACTION_LEAP: { F32 k = 1 - stepf(0.1f, 0.5f, t); lean += 0.45f * k; leg_x[0] = mixf(leg_x[0], 1.1f, k); knee[0] = mixf(knee[0], 1.3f, k); leg_x[1] = mixf(leg_x[1], -0.8f, k); arm_x[1] = mixf(arm_x[1], 2.2f, k); rise += 0.4f * k; break; }
    case ACTION_SLAM: { F32 k = swing_curve(t, v->cast > 0 ? 1.1f : 0.16f, v->cast > 0 ? 1.4f : 0.28f, v->cast > 0 ? 1.8f : 0.7f); arm_x[0] = arm_x[1] = 1.6f - 1.15f * k; arm_z[0] = -0.15f; arm_z[1] = 0.15f; elbow[0] = elbow[1] = 0.25f; lean += 0.32f * k; rise += k < 0 ? -0.08f * k : -0.18f * k; knee[0] += 0.4f * maxf(k, 0); knee[1] += 0.4f * maxf(k, 0); break; }
    case ACTION_HURT: { F32 k = 1 - clampf(t / 0.3f, 0, 1); lean -= 0.35f * k; twist += 0.3f * k; break; }
    case ACTION_WAVE: arm_x[1] = 2.7f; arm_z[1] = 0.35f + 0.35f * sinf(t * 9); elbow[1] = 0.35f; head_y = 0.1f; break;
    case ACTION_BOW: { F32 k = clampf(t / 0.3f, 0, 1) * (1 - stepf(1.1f, 1.6f, t)); lean += 1.0f * k; arm_x[1] = 0.6f * k; elbow[1] = 1.6f * k; arm_x[0] = -0.5f * k; head_x += 0.25f * k; break; }
    case ACTION_DANCE: { F32 q = t * 6.2f; rise += 0.09f * fabsf(sinf(q)); twist += 0.55f * sinf(q * 0.5f); side = 0.16f * sinf(q); arm_x[0] = 1.8f + 0.9f * sinf(q); arm_x[1] = 1.8f - 0.9f * sinf(q); arm_z[0] = -0.7f; arm_z[1] = 0.7f; leg_x[0] = 0.5f * sinf(q); leg_x[1] = -0.5f * sinf(q); knee[0] = 0.5f + 0.4f * sinf(q); knee[1] = 0.5f - 0.4f * sinf(q); break; }
    case ACTION_CHEER: arm_x[0] = arm_x[1] = 2.8f + 0.2f * sinf(t * 14); arm_z[0] = -0.4f; arm_z[1] = 0.4f; elbow[0] = elbow[1] = 0.2f; rise += 0.16f * fabsf(sinf(t * 7)); head_x = -0.25f; break;
    case ACTION_FISH: { F32 k = 1 - clampf(t / 0.5f, 0, 1); arm_x[1] = 0.95f + 1.5f * k + 0.03f * breath; elbow[1] = 0.55f; arm_x[0] = 0.8f + 0.5f * k; elbow[0] = 1.1f; arm_z[0] = 0.35f; lean += 0.04f; leg_x[0] = 0.16f; leg_x[1] = -0.12f; break; }
    case ACTION_SIT: hip = 0.36f; leg_x[0] = leg_x[1] = 1.45f; knee[0] = knee[1] = 1.0f; leg_z[0] = -0.25f; leg_z[1] = 0.25f; lean = 0.05f; arm_x[0] = arm_x[1] = 0.5f; elbow[0] = elbow[1] = 0.7f; break;
    case ACTION_LAUGH: lean += 0.12f + 0.08f * sinf(t * 16); head_x = -0.35f; arm_x[0] = arm_x[1] = 0.7f; elbow[0] = elbow[1] = 1.7f; arm_z[0] = 0.25f; arm_z[1] = -0.25f; break;
    default: break;
    }
    /* the poses above are written for a hero seen in a mirror: x grows toward the left hand. Turn everything over. */
    #define TRADE(a, sign) { F32 keep = a[0]; a[0] = sign a[1]; a[1] = sign keep; }
    TRADE(arm_x, +) TRADE(elbow, +) TRADE(tilt, +) TRADE(leg_x, +) TRADE(knee, +) TRADE(arm_z, -) TRADE(arm_y, -) TRADE(leg_z, -) twist = -twist; side = -side; head_y = -head_y;
    #undef TRADE
    m = m34_scale(root, tall, tall, tall);
    if (v->dead > 0) { F32 k = 1 - (1 - clampf(v->dead / 0.65f, 0, 1)) * (1 - clampf(v->dead / 0.65f, 0, 1)); m = m34_turn_x(m34_move(m, 0, 0.17f * k, -0.2f * k), -1.5f * k); arm_z[0] = -0.2f - 0.9f * k; arm_z[1] = 0.2f + 0.7f * k; leg_z[0] = -0.15f * k - 0.05f; knee[1] = 0.5f * k; lean = -0.1f; }
    if (v->roll > 0) { F32 a = v->roll * TAU_F; m = m34_move(m34_turn_x(m34_move(m, 0, 0.55f, 0), a), 0, -0.55f, 0); hip = 0.62f; lean = 1.0f; leg_x[0] = leg_x[1] = 1.7f; knee[0] = knee[1] = 2.0f; arm_x[0] = arm_x[1] = 1.4f; elbow[0] = elbow[1] = 1.5f; head_x = 0.6f; }

    body = m34_turn_z(m34_turn_y(m34_move(m, 0, hip + rise, 0), -twist * 0.4f), side);
    /* legs */
    for (i = 0; i < 2u; i++)
    {
        F32 x = (i ? 0.115f : -0.115f) * b; M34 l = m34_turn_x(m34_turn_z(m34_move(body, x, 0, 0), leg_z[i]), -leg_x[i]);
        if (!o->robe) put(s, P_LIMB, l, 0.105f * b, 0.40f, 0.115f * b, o->second, 0);
        l = m34_turn_x(m34_move(l, 0, -0.41f, 0), knee[i]);
        put(s, P_LIMB, l, 0.085f * b, 0.32f, 0.09f * b, o->robe ? o->second : tint_shade(o->second, 0.9f), 0);
        l = m34_turn_x(m34_move(l, 0, -0.335f, 0.0f), clampf(leg_x[i] - knee[i], -0.5f, 0.4f) * 0.4f);
        put(s, P_BOOT, l, 0.098f * b, 0.115f, 0.105f * b, tint_shade(o->trim, 0.55f), 0);
    }
    /* trunk */
    chest = m34_turn_y(m34_turn_x(body, lean), -twist);
    put(s, P_TORSO, chest, 0.25f * b, 0.56f, 0.25f * b, o->main, 0);
    if (o->robe) put(s, P_ROBE, m34_turn_x(m34_move(body, 0, 0.1f, 0), lean * 0.3f - 0.12f * run), 0.30f * b, 0.86f, 0.27f * b, o->main, 0); else put(s, P_COAT, m34_turn_x(m34_move(body, 0, 0.05f, 0), lean * 0.4f - 0.18f * run), 0.255f * b, 0.40f, 0.21f * b, tint_shade(o->main, 0.92f), 0);
    s->shine = 0.5f; put(s, P_BELT, m34_move(chest, 0, 0.045f, 0), 0.158f * b, 0.075f, 0.165f * b, tint_shade(o->trim, 0.6f), 0); s->shine = 0;
    if (o->lamp) put(s, P_LANTERN, m34_turn_x(m34_move(body, 0.2f * b, 0.02f, 0.08f), -0.3f * run * sn), 0.36f, 0.36f, 0.36f, o->glow, 0.9f);
    if (o->scarf) put(s, P_SCARF, m34_move(chest, 0, 0.56f, 0.01f), 0.135f, 0.12f, 0.135f, o->trim, 0);
    if (o->cape) { F32 q = 0.12f + 0.55f * run + 0.05f * sinf(v->time * 2.3f + v->seed); M34 c = m34_turn_x(m34_move(chest, 0, 0.55f, -0.17f * b), q * 0.5f); for (i = 0; i < 3u; i++) { put(s, P_CAPE, c, 0.62f * b * (1 + 0.12f * (F32)i), 0.36f, 0.6f, o->trim, 0); c = m34_turn_x(m34_move(c, 0, -0.35f, 0), q * 0.30f + 0.10f * sinf(v->time * 4 + (F32)i * 1.3f) * run); } }
    /* arms */
    for (i = 0; i < 2u; i++)
    {
        F32 x = (i ? 0.265f : -0.265f) * b; U32 hold = v->action == ACTION_FISH ? (i ? HOLD_NONE : HOLD_ROD) : i ? o->left : o->right; M34 a = m34_turn_x(m34_turn_z(m34_turn_y(m34_move(chest, x, 0.48f, 0), arm_y[i]), arm_z[i]), -arm_x[i]);
        put(s, P_LIMB, a, 0.078f * b, 0.27f, 0.08f * b, o->main, 0);
        if (o->pads) { F32 big = 0.135f + 0.02f * (F32)o->pads; s->shine = 0.8f; if (o->coat_rarity >= RARE_RADIANT) s->rim = 0.35f + 0.25f * (F32)(o->coat_rarity - RARE_RADIANT); put(s, P_PAULDRON, m34_turn_z(m34_move(chest, x * 1.08f, 0.51f, 0), i ? -0.55f : 0.55f), big * b, big, big * b, o->metal, 0); s->shine = 0; s->rim = 0; }
        a = m34_turn_x(m34_move(a, 0, -0.28f, 0), -elbow[i]);
        put(s, P_LIMB, a, 0.068f * b, 0.23f, 0.07f * b, o->pads > 1u ? o->metal : tint_shade(o->main, 0.86f), 0);
        a = m34_move(a, 0, -0.275f, 0); put(s, P_HAND, i ? m34_turn_y(a, 3.14159f) : a, 0.072f, 0.075f, 0.07f, o->pads > 1u ? tint_shade(o->trim, 0.6f) : o->skin, 0);
        if (hold) { M34 h = m34_turn_x(m34_move(a, 0, 0, 0.02f), 1.5708f + elbow[i] * 0.45f - 0.35f + tilt[i] * 0.55f - 0.3f); if (hold == HOLD_STAFF || hold == HOLD_SNUFFER || hold == HOLD_SPADE) h = m34_turn_x(m34_move(a, 0, 0, 0.03f), arm_x[i] + elbow[i] - lean - 0.1f + tilt[i] * 0.6f); if (hold == HOLD_DOOR) h = m34_turn_y(m34_turn_x(a, arm_x[i] + elbow[i] - lean), 0.15f); if (hold == HOLD_LANTERN) h = m34_turn_x(a, arm_x[i] + elbow[i] - lean); weapon_put(s, hold, h, o, v->time); }
    }
    /* head */
    neck = m34_turn_x(m34_turn_y(m34_move(chest, 0, 0.575f, 0.01f), head_y + twist), head_x - lean * 0.75f);
    if (o->head != HEAD_NONE && o->head != HEAD_CAPTAIN) put(s, P_LIMB, m34_move(neck, 0, 0.09f, 0), 0.06f, 0.14f, 0.06f, o->skin, 0);
    neck = m34_move(neck, 0, 0.215f, 0.015f); m = m34_scale(neck, o->head_size, o->head_size, o->head_size);
    switch (o->head)
    {
    case HEAD_BELL: s->shine = 0.8f; put(s, P_BELL, m34_turn_z(m, 0.06f * sinf(v->time * 3) + 0.1f * sn * run), 0.21f, 0.23f, 0.21f, o->metal, 0); s->shine = 0; put(s, P_BALL, m34_move(m, 0, -0.1f, 0.06f), 0.05f, 0.05f, 0.05f, o->glow, 1); break;
    case HEAD_MUSHROOM: put(s, P_BALL, m, 0.17f, 0.19f, 0.17f, o->skin, 0); put(s, P_EYE, m34_move(m, -0.065f, 0.02f, 0.15f), 0.035f, 0.045f, 0.03f, o->skin, 0); put(s, P_EYE, m34_move(m, 0.065f, 0.02f, 0.15f), 0.035f, 0.045f, 0.03f, o->skin, 0); put(s, P_MUSHROOM, m34_turn_z(m34_move(m, 0, 0.1f, 0), 0.05f * sinf(v->time * 4)), 0.36f, 0.32f, 0.36f, o->trim, 0.12f); break;
    case HEAD_MASK: put(s, P_HOOD, m, 0.175f, 0.185f, 0.18f, o->main, 0); put(s, P_MASK, m34_move(m, 0, 0, 0.12f), 0.15f, 0.19f, 0.15f, o->trim, 0.25f); break;
    case HEAD_KEEPER: put(s, P_HOOD, m, 0.19f, 0.2f, 0.19f, o->main, 0); put(s, P_LANTERN, m34_move(m, 0, 0.16f, 0.03f), 0.62f, 0.62f, 0.62f, o->glow, 0.9f); break;
    case HEAD_CRYSTAL: put(s, P_BALL, m, 0.15f, 0.17f, 0.16f, o->skin, 0); s->shine = 1; put(s, P_CRYSTALS, m34_move(m, 0, 0.05f, -0.03f), 0.32f, 0.3f, 0.32f, o->glow, 0.25f); s->shine = 0; put(s, P_BALL, m34_move(m, -0.06f, 0.02f, 0.14f), 0.026f, 0.026f, 0.02f, o->glow, 1); put(s, P_BALL, m34_move(m, 0.06f, 0.02f, 0.14f), 0.026f, 0.026f, 0.02f, o->glow, 1); break;
    case HEAD_CAPTAIN: put(s, P_HAT, m34_turn_x(m34_move(m, 0, 0.05f + 0.03f * sinf(v->time * 2), 0), 0.1f), 0.17f, 0.12f, 0.17f, o->second, 0); put(s, P_BALL, m34_move(m, -0.055f, 0.03f, 0.08f), 0.03f, 0.03f, 0.03f, o->glow, 1); put(s, P_BALL, m34_move(m, 0.055f, 0.03f, 0.08f), 0.03f, 0.03f, 0.03f, o->glow, 1); break;
    case HEAD_NONE: break;
    default:
        put(s, P_HEAD, m, 0.158f, 0.175f, 0.165f, o->skin, 0);
        if (o->head == HEAD_HOOD) put(s, P_HOOD, m, 0.172f, 0.18f, 0.182f, o->main, 0);
        else if (o->head == HEAD_HELM) { s->shine = 0.9f; put(s, P_HELM, m34_move(m, 0, 0.02f, 0), 0.165f, 0.17f, 0.172f, o->metal, 0); s->shine = 0; }
        else
        {
            put(s, P_HAIR_SHORT + o->hair_kind % 4u, m, 0.163f, 0.175f, 0.17f, o->hair, 0);
            if (o->head == HEAD_HAT) put(s, P_HAT, m34_move(m, 0, 0.02f, 0), 0.158f, 0.15f, 0.158f, o->second, 0);
            if (o->head == HEAD_CAP) put(s, P_CAP, m34_move(m, 0, 0.02f, 0), 0.165f, 0.15f, 0.17f, o->second, 0);
        }
        if (o->beard) put(s, P_BEARD, m, 0.16f, 0.175f, 0.165f, o->hair, 0);
    }
    top = m34_point(&m, 0, 0.25f, 0);
    return top;
}

/* ---- outfits ---- */
static const U8 SKINS[8][3] = { { 246, 214, 188 }, { 232, 190, 158 }, { 206, 158, 122 }, { 170, 120, 88 }, { 128, 86, 64 }, { 92, 62, 50 }, { 186, 196, 170 }, { 170, 186, 212 } };
static const U8 HAIRS[8][3] = { { 60, 44, 42 }, { 112, 72, 48 }, { 176, 112, 60 }, { 222, 180, 110 }, { 164, 60, 44 }, { 214, 212, 206 }, { 82, 92, 140 }, { 96, 130, 104 } };
static const U8 CLOTHS[8][3] = { { 0, 0, 0 }, { 150, 62, 66 }, { 72, 108, 160 }, { 84, 128, 84 }, { 206, 158, 78 }, { 128, 88, 150 }, { 76, 76, 92 }, { 200, 190, 170 } };
static Outfit outfit_blank(void)
{
    Outfit o; memset(&o, 0, sizeof o);
    o.skin = tint(232, 190, 158); o.hair = tint(112, 72, 48); o.main = tint(120, 100, 90); o.second = tint(84, 74, 76); o.trim = tint(190, 150, 90); o.metal = tint(160, 164, 176); o.glow = tint(255, 200, 110);
    o.build = 1; o.tall = 1; o.head_size = 1; return o;
}
static Outfit outfit_player(U32 class_id, const U8 look[4], U32 weapon, U32 coat)
{
    Outfit o = outfit_blank(); Tint c = tint_of(CLASSES[class_id].color); U32 dye = look[3] & 7u;
    o.skin = tint_of(SKINS[look[0] & 7u]); o.hair_kind = look[1] & 3u; o.beard = look[1] >> 2 & 1u; o.hair = tint_of(HAIRS[look[2] & 7u]); o.weapon_rarity = (U8)weapon; o.coat_rarity = (U8)coat; o.lamp = 1;
    if (dye) c = tint_of(CLOTHS[dye]);
    o.main = c; o.build = look[3] & 8u ? 1.1f : 0.97f;
    switch (class_id)
    {
    case CLASS_BULWARK: o.main = tint_shade(c, 0.82f); o.second = tint(82, 78, 88); o.trim = tint(214, 172, 96); o.metal = tint(152, 162, 182); o.pads = (U8)(1u + (coat >= RARE_BRIGHT)); o.head = look[1] & 8u ? HEAD_BARE : HEAD_HELM; o.right = HOLD_MAUL; o.left = HOLD_DOOR; o.build += 0.12f; break;
    case CLASS_ASHBLADE: o.main = tint_shade(tint_mix(c, tint(60, 50, 58), 0.45f), 0.9f); o.second = tint(58, 52, 60); o.trim = tint_shade(c, 0.95f); o.metal = tint(188, 192, 206); o.head = look[1] & 8u ? HEAD_BARE : HEAD_HOOD; o.scarf = 1; o.right = o.left = HOLD_KNIFE; o.build -= 0.06f; break;
    case CLASS_EMBERWRIGHT: o.main = tint_shade(tint_mix(c, tint(120, 60, 50), 0.4f), 0.95f); o.second = tint(74, 54, 62); o.trim = tint(240, 190, 110); o.glow = tint(255, 150, 60); o.head = look[1] & 8u ? HEAD_BARE : HEAD_HAT; o.right = HOLD_STAFF; o.build -= 0.04f; break;
    default: o.main = tint_mix(c, tint(230, 226, 210), 0.35f); o.second = tint(92, 110, 116); o.trim = tint(214, 178, 104); o.metal = tint(222, 184, 104); o.head = look[1] & 8u ? HEAD_BARE : HEAD_CAP; o.robe = 1; o.right = HOLD_BELL; o.scarf = 1; break;
    }
    if (coat >= RARE_BRIGHT) o.cape = 1;
    if (coat >= RARE_RADIANT && !o.pads) o.pads = 1;
    if (coat >= RARE_BRIGHT) o.trim = tint_mix(o.trim, tint_of(RARITY_COLORS[coat]), 0.35f);
    return o;
}
static Outfit outfit_person(U32 who)
{
    const PersonInfo *p = &PEOPLE[who]; Outfit o = outfit_blank(); U32 h = hash2(who, 17);
    o.main = tint_of(p->color); o.trim = tint_of(p->accent); o.skin = tint_of(SKINS[h % 6u]); o.hair = tint_of(HAIRS[(h >> 4) % 6u]); o.hair_kind = (U8)(h >> 8 & 3u); o.build = 0.95f + 0.2f * hash01(h);
    switch (p->look)
    {
    case 0: o.head = HEAD_BARE; o.hair_kind = 2; o.hair = tint(196, 190, 184); o.left = HOLD_LANTERN; o.cape = 1; o.robe = 1; break;
    case 1: o.head = HEAD_CAP; o.build = 1.28f; o.beard = 1; o.second = tint(200, 190, 170); break;
    case 2: o.head = HEAD_BARE; o.build = 1.2f; o.right = HOLD_MAUL; o.beard = h & 1u; o.trim = tint(110, 80, 60); break;
    case 3: o.head = HEAD_HAT; o.scarf = 1; o.build = 0.88f; break;
    case 4: o.head = HEAD_HOOD; o.robe = 1; o.left = HOLD_LANTERN; o.glow = tint(130, 236, 216); break;
    case 5: o.head = HEAD_HAT; o.second = tint(150, 110, 70); break;
    case 6: o.head = HEAD_BARE; o.build = 1.25f; o.beard = 1; o.hair = tint(210, 206, 198); o.right = HOLD_SPADE; o.cape = 1; break;
    case 7: o.head = HEAD_HAT; o.right = HOLD_STAFF; o.glow = tint(120, 220, 240); o.scarf = 1; break;
    case 8: o.head = HEAD_CAP; o.scarf = 1; o.build = 0.86f; o.tall = 0.92f; break;
    case 9: o.head = HEAD_BARE; o.hair_kind = 1; o.hair = tint(200, 196, 200); o.right = HOLD_BELL; o.metal = tint(214, 176, 96); o.cape = 1; break;
    case 10: o.head = HEAD_HOOD; o.beard = 1; o.hair = tint(190, 196, 190); o.right = HOLD_STAFF; o.glow = tint(150, 220, 190); o.robe = 1; break;
    case 11: o.head = HEAD_HELM; o.pads = 2; o.right = HOLD_MAUL; o.build = 1.2f; o.metal = tint(150, 128, 120); break;
    case 12: o.head = HEAD_CAP; o.second = tint(214, 206, 180); o.scarf = 1; break;
    default: o.head = HEAD_BARE; o.hair_kind = 3; o.hair = tint(190, 120, 60); o.head_size = 1.25f; o.left = HOLD_LANTERN; o.tall = 1.0f; break;
    }
    return o;
}
static Outfit outfit_mob(U32 type)
{
    const MobInfo *q = &MOBS[type]; Outfit o = outfit_blank();
    o.main = tint_of(q->color); o.trim = tint_of(q->accent); o.second = tint_shade(o.main, 0.7f); o.glow = o.trim; o.metal = tint(140, 132, 130);
    switch (q->look)
    {
    case 1: o.head = HEAD_HOOD; o.skin = tint(120, 112, 124); o.right = HOLD_SNUFFER; o.metal = tint(176, 148, 90); o.hunch = 0.16f; o.scarf = 1; break;
    case 2: o.head = HEAD_MASK; o.robe = 1; o.right = HOLD_STAFF; o.hunch = 0.12f; break;
    case 3: o.head = HEAD_MUSHROOM; o.skin = o.main; o.build = 1.35f; o.head_size = 1.5f; break;
    case 4: o.head = HEAD_CRYSTAL; o.skin = tint(200, 196, 190); o.glow = tint(130, 220, 240); o.hunch = 0.3f; o.right = HOLD_SPADE; o.metal = tint(150, 200, 214); break;
    case 5: o.head = HEAD_BELL; o.skin = tint(110, 140, 140); o.metal = tint(196, 156, 84); o.build = 1.2f; o.right = HOLD_MAUL; o.robe = 1; break;
    case 6: o.head = HEAD_CAPTAIN; o.skin = tint(90, 110, 130); o.right = HOLD_SABER; o.cape = 1; o.pads = 1; o.trim = tint(200, 170, 96); o.second = tint(40, 44, 60); break;
    case 7: o.head = HEAD_BELL; o.metal = tint(150, 130, 84); o.right = HOLD_SPADE; o.robe = 1; o.cape = 1; o.build = 1.25f; o.skin = tint(110, 140, 130); break;
    case 8: o.head = HEAD_MASK; o.robe = 1; o.cape = 1; o.right = HOLD_BELL; o.metal = tint(150, 230, 210); o.weapon_rarity = RARE_BRIGHT; o.pads = 1; break;
    case 9: o.head = HEAD_HAT; o.skin = tint(190, 206, 214); o.robe = 1; o.right = HOLD_STAFF; o.glow = tint(110, 230, 250); o.scarf = 1; break;
    default: o.head = HEAD_KEEPER; o.robe = 1; o.cape = 1; o.pads = 2; o.right = HOLD_STAFF; o.left = HOLD_LANTERN; o.glow = tint(255, 200, 100); o.metal = tint(70, 64, 84); o.trim = tint(56, 50, 74); o.build = 1.15f; break;
    }
    return o;
}

/* ---- four legs ---- */
static Vector3 quad_draw(Stage *s, M34 root, U32 look, Tint c, Tint a, const Moves *v)
{
    F32 run = clampf(v->speed / 6.5f, 0, 1.3f), sn = sinf(v->phase), cs = cosf(v->phase), h = 0.62f, len = 0.55f, fat = 0.33f, leg = 0.075f, t = v->action_time, lunge = 0, crouch = 0, up; U32 i; M34 m = root, body, head; Vector3 top;
    if (look == 0 || look == 4) { h = 0.55f; len = 0.62f; fat = 0.40f; leg = 0.085f; } else if (look == 1) { h = 0.55f; len = 0.62f; fat = 0.42f; leg = 0.08f; } else if (look == 2) { h = 0.72f; len = 0.72f; fat = 0.26f; leg = 0.07f; } else if (look == 3) { h = 0.78f; len = 0.72f; fat = 0.33f; leg = 0.09f; } else if (look == 5) { h = 1.22f; len = 0.72f; fat = 0.36f; leg = 0.085f; }
    if (v->action == ACTION_SWING || v->action == ACTION_THRUST) lunge = maxf(0, swing_curve(t, 0.08f, 0.2f, 0.5f)); if (v->action == ACTION_LEAP) { F32 k = 1 - stepf(0.1f, 0.5f, t); m = m34_turn_x(m34_move(m, 0, 0.7f * k, 0), -0.4f * k); }
    if (v->cast > 0) crouch = 0.12f * clampf(v->cast * 3, 0, 1);
    if (v->dead > 0) { F32 k = clampf(v->dead / 0.5f, 0, 1); k = k * k; m = m34_turn_z(m34_move(m, 0, fat * 0.8f * k, 0), 1.5f * k); h *= 1 - 0.45f * k; }
    up = h - crouch + fabsf(cs) * 0.08f * run + 0.01f * sinf(v->time * 2 + v->seed) + 0.03f * v->air;
    body = m34_turn_x(m34_move(m, 0, up, 0.12f * lunge), 0.10f * sn * run - 0.2f * lunge);
    put(s, P_BODY, body, fat, fat * 1.05f, len, c, 0);
    if (look == 5) put(s, P_BALL, m34_move(body, 0, 0.12f, len * 0.6f), fat * 0.85f, fat * 1.05f, fat * 0.9f, c, 0);
    for (i = 0; i < 4u; i++)
    {
        F32 side = i & 1u ? 1.0f : -1.0f, front = i < 2u ? 1.0f : -1.0f, q = sinf(v->phase + (i == 1u || i == 2u ? PI_F : 0) * (run > 0.7f ? 0.35f : 1.0f) + (front < 0 ? PI_F * (run > 0.7f ? 0.9f : 0) : 0)), k = maxf(0, cosf(v->phase + (i == 1u || i == 2u ? PI_F : 0))), half = h * 0.52f;
        M34 l = m34_turn_x(m34_move(body, side * fat * 0.62f, -fat * 0.2f, front * len * 0.62f), -q * 0.75f * minf(run * 1.2f, 1) + (front < 0 ? 0.12f : -0.05f) + (v->dead > 0 ? 0.3f * front : 0));
        put(s, P_LIMB, l, leg * 1.35f, half, leg * 1.5f, c, 0); l = m34_turn_x(m34_move(l, 0, -half * 0.96f, 0), (front < 0 ? -0.2f : 0.12f) + 0.8f * k * run * (front < 0 ? 1 : 1)); put(s, P_LIMB, l, leg * 0.85f, half * 0.95f, leg * 0.9f, look == 3 ? c : tint_shade(c, 0.75f), 0); put(s, P_BALL, m34_move(l, 0, -half * 0.95f, 0.03f), leg * 1.1f, leg * 0.8f, leg * 1.4f, tint_shade(look == 1 ? a : c, 0.6f), 0);
    }
    head = m34_turn_y(m34_turn_x(m34_move(body, 0, fat * 0.35f, len * 0.92f), 0.12f * lunge - 0.08f * sn * run + 0.05f * sinf(v->time * 1.1f + v->seed)), 0.2f * sinf(v->time * 0.5f + v->seed) * (v->fight ? 0 : 1));
    switch (look)
    {
    case 0: case 4:
        put(s, P_BOARHEAD, m34_move(head, 0, -0.03f, 0.12f), 0.3f, 0.3f, 0.3f, c, 0); put(s, P_EAR, m34_turn_z(m34_move(head, -0.2f, 0.2f, 0.06f), 0.5f), 0.12f, 0.2f, 0.12f, c, 0); put(s, P_EAR, m34_turn_z(m34_move(head, 0.2f, 0.2f, 0.06f), -0.5f), 0.12f, 0.2f, 0.12f, c, 0);
        put(s, P_SPIKES, m34_move(body, 0, fat * 0.75f, 0), look == 4 ? 0.95f : 0.62f, look == 4 ? 1.15f : 0.62f, len * 0.95f, a, 0); if (look == 4) { put(s, P_SPIKES, m34_turn_z(m34_move(body, -fat * 0.5f, fat * 0.45f, 0), 0.7f), 0.8f, 0.85f, len * 0.85f, a, 0); put(s, P_SPIKES, m34_turn_z(m34_move(body, fat * 0.5f, fat * 0.45f, 0), -0.7f), 0.8f, 0.85f, len * 0.85f, a, 0); } put(s, P_LIMB, m34_turn_x(m34_move(body, 0, 0.05f, -len), 0.8f), 0.025f, 0.25f, 0.025f, c, 0); break;
    case 1: put(s, P_HAREHEAD, m34_move(head, 0, 0.12f, 0.08f), 0.3f, 0.3f, 0.3f, c, 0); put(s, P_BALL, m34_move(body, 0, 0.1f, -len * 0.98f), 0.13f, 0.13f, 0.13f, a, 0); put(s, P_BALL, m34_move(body, 0, -0.1f, len * 0.55f), 0.24f, 0.24f, 0.26f, a, 0); break;
    case 2: put(s, P_CATHEAD, m34_move(head, 0, 0.08f, 0.12f), 0.24f, 0.24f, 0.26f, c, 0); for (i = 0; i < 2u; i++) put(s, P_BALL, m34_move(head, i ? 0.1f : -0.1f, 0.13f, 0.32f), 0.034f, 0.03f, 0.03f, a, 1); for (i = 0; i < 5u; i++) put(s, P_BALL, m34_move(body, 0, fat * 0.92f, len * (0.7f - 0.35f * (F32)i)), 0.045f, 0.03f, 0.07f, a, 0.9f); { M34 q = m34_turn_x(m34_move(body, 0, 0.1f, -len * 0.95f), 1.2f); for (i = 0; i < 4u; i++) { put(s, P_LIMB, q, 0.05f - 0.007f * (F32)i, 0.24f, 0.05f - 0.007f * (F32)i, c, 0); q = m34_turn_x(m34_turn_z(m34_move(q, 0, -0.23f, 0), 0.25f * sinf(v->time * 2.2f + (F32)i)), 0.28f); } put(s, P_BALL, q, 0.07f, 0.07f, 0.07f, a, 0.9f); } break;
    case 3: put(s, P_CATHEAD, m34_move(head, 0, 0.06f, 0.16f), 0.29f, 0.29f, 0.36f, c, 0); for (i = 0; i < 2u; i++) put(s, P_BALL, m34_move(head, i ? 0.12f : -0.12f, 0.13f, 0.42f), 0.04f, 0.035f, 0.035f, a, 1); put(s, P_ROCKS, m34_move(body, 0, fat * 0.4f, len * 0.35f), fat * 1.05f, fat * 0.8f, 0.34f, tint_shade(c, 0.85f), 0); put(s, P_SPIKES, m34_move(body, 0, fat * 0.9f, 0.05f), 0.8f, 0.7f, len * 0.8f, a, 0.85f); for (i = 0; i < 4u; i++) put(s, P_BALL, m34_move(body, (i & 1u ? 1 : -1) * fat * 0.88f, -0.02f, len * (i < 2u ? 0.25f : -0.3f)), 0.05f, 0.09f, 0.13f, a, 0.85f); put(s, P_LIMB, m34_turn_x(m34_move(body, 0, 0.1f, -len * 0.95f), 0.9f), 0.05f, 0.45f, 0.05f, c, 0); break;
    default:        /* the stag people ride */
        { M34 q = m34_turn_x(m34_move(body, 0, 0.12f, len * 0.75f), -0.75f + 0.08f * sn * run); put(s, P_LIMB, m34_turn_x(m34_move(q, 0, 0.62f, 0), 0), 0.15f, 0.62f, 0.19f, c, 0); put(s, P_DEERHEAD, m34_turn_x(m34_move(q, 0, 0.72f, 0.04f), 0.72f), 0.28f, 0.28f, 0.28f, c, 0); put(s, P_ANTLER, m34_turn_x(m34_move(q, 0, 0.86f, -0.02f), 0.6f), 1, 1, 1, tint(206, 186, 152), 0); put(s, P_LANTERN, m34_turn_x(m34_move(q, 0, 0.42f, 0.2f), 0.7f), 0.42f, 0.42f, 0.42f, a, 0.95f); }
        put(s, P_BLOCK, m34_move(body, 0, fat * 0.95f, -0.05f), 0.46f, 0.1f, 0.62f, tint(140, 70, 66), 0); put(s, P_BLOCK, m34_move(body, 0, fat * 0.5f, -0.05f), fat * 2.12f, 0.5f, 0.5f, tint(196, 160, 96), 0); put(s, P_BALL, m34_move(body, 0, 0.18f, -len * 0.98f), 0.09f, 0.16f, 0.09f, tint(236, 226, 206), 0); break;
    }
    top = m34_point(&head, 0, 0.45f, 0.1f);
    return top;
}

/* ---- things that hang in the air ---- */
static Vector3 floater_draw(Stage *s, M34 root, U32 look, Tint c, Tint a, const Moves *v)
{
    F32 bob = 0.12f * sinf(v->time * 1.7f + v->seed), t = v->action_time, push = v->action == ACTION_CAST || v->action == ACTION_SWING ? maxf(0, 1 - t / 0.35f) : 0, charge = clampf(v->cast * 2, 0, 1), gone = v->dead > 0 ? clampf(v->dead / 0.7f, 0, 1) : 0; U32 i; M34 m = m34_turn_x(m34_move(root, 0, 1.05f + bob - 0.9f * gone, 0.25f * push), 0.05f * v->speed), q; Vector3 top;
    m = m34_scale(m, 1 - gone * 0.8f, 1 - gone * 0.8f, 1 - gone * 0.8f);
    switch (look)
    {
    case 0:
        put(s, P_BALL, m, 0.2f + 0.02f * sinf(v->time * 7), 0.2f, 0.2f, a, 1); for (i = 0; i < 3u; i++) { q = m34_turn_z(m34_turn_y(m, v->time * (1.1f + 0.3f * (F32)i) + (F32)i * 2), 0.5f + 0.4f * (F32)i); put(s, P_RING, q, 0.34f + 0.07f * (F32)i, 0.4f, 0.34f + 0.07f * (F32)i, c, 0.75f); } q = m; for (i = 0; i < 4u; i++) { q = m34_turn_x(m34_move(q, 0.05f * sinf(v->time * 4 + (F32)i), -0.16f, -0.05f), 0.2f); put(s, P_BALL, q, 0.1f - 0.02f * (F32)i, 0.12f - 0.02f * (F32)i, 0.1f - 0.02f * (F32)i, c, 0.85f); } break;
    case 2:
        put(s, P_ROCKS, m34_turn_y(m, v->time), 0.24f, 0.24f, 0.24f, tint(74, 54, 52), 0); put(s, P_BALL, m, 0.215f, 0.215f, 0.215f, c, 1); for (i = 0; i < 6u; i++) { F32 k = v->time * 1.6f + (F32)i * 1.047f; put(s, P_ROCKS, m34_turn_y(m34_move(m, sinf(k) * (0.42f + 0.25f * charge), 0.14f * sinf(k * 2), cosf(k) * (0.42f + 0.25f * charge)), k), 0.09f, 0.08f, 0.08f, tint(84, 60, 56), 0); } for (i = 0; i < 2u; i++) put(s, P_BALL, m34_move(m, i ? 0.08f : -0.08f, 0.05f, 0.19f), 0.035f, 0.05f, 0.03f, tint(60, 20, 20), 0); break;
    case 5:         /* a bell that mourns */
        s->shine = 0.8f; put(s, P_BELL, m34_turn_z(m, 0.16f * sinf(v->time * 2)), 0.55f, 0.6f, 0.55f, tint(196, 164, 96), 0); s->shine = 0; put(s, P_VEIL, m34_move(m, 0, 0.12f, -0.04f), 0.68f, 0.62f, 0.66f, c, 0.12f); put(s, P_MASK, m34_move(m, 0, 0.22f, 0.5f), 0.2f, 0.26f, 0.2f, a, 0.35f); for (i = 0; i < 2u; i++) { q = m34_turn_x(m34_turn_z(m34_move(m, i ? 0.62f : -0.62f, 0.12f, 0.12f), i ? 0.55f : -0.55f), -0.7f - 0.5f * push - 0.8f * charge); put(s, P_LIMB, q, 0.07f, 0.55f, 0.07f, c, 0.1f); put(s, P_HAND, m34_move(q, 0, -0.62f, 0), 0.1f, 0.13f, 0.1f, c, 0.1f); } break;
    case 4:         /* one voice, two faces */
        put(s, P_VEIL, m34_move(m, 0, 0, 0), 0.42f, 0.62f, 0.4f, c, 0.12f); for (i = 0; i < 2u; i++) { q = m34_turn_y(m34_move(m, i ? 0.26f : -0.26f, 0.5f + 0.06f * sinf(v->time * 2 + (F32)i * 2), 0.12f), i ? 0.35f : -0.35f); put(s, P_HOOD, q, 0.2f, 0.21f, 0.2f, i ? tint_mix(c, a, 0.5f) : tint_shade(c, 0.7f), 0); put(s, P_MASK, m34_move(q, 0, 0, 0.14f), 0.17f, 0.21f, 0.17f, i ? a : tint(170, 230, 250), 0.4f); q = m34_turn_x(m34_turn_z(m34_move(m, i ? 0.4f : -0.4f, 0.15f, 0.05f), i ? 0.8f : -0.8f), -0.8f - 0.9f * charge - 0.4f * push); put(s, P_LIMB, q, 0.06f, 0.5f, 0.06f, c, 0.1f); put(s, P_BALL, m34_move(q, 0, -0.62f, 0), 0.09f, 0.09f, 0.09f, i ? a : tint(130, 220, 255), 0.95f); } break;
    default:        /* 1: the choirless, 3: hushlings */
        put(s, P_VEIL, m, look == 3 ? 0.30f : 0.34f, look == 3 ? 0.5f : 0.6f, look == 3 ? 0.30f : 0.32f, c, look == 3 ? 0.35f : 0.1f);
        q = m34_turn_z(m34_move(m, 0, look == 3 ? 0.42f : 0.55f, 0.06f), 0.1f * sinf(v->time * 1.3f + v->seed)); if (look == 1) { put(s, P_HOOD, q, 0.19f, 0.2f, 0.19f, tint_shade(c, 0.8f), 0); put(s, P_BALL, m34_move(q, 0, 0, 0.05f), 0.14f, 0.17f, 0.13f, a, 0.3f); put(s, P_BALL, m34_move(q, 0, -0.07f, 0.17f), 0.05f, 0.03f + 0.06f * charge, 0.02f, tint(30, 20, 50), 0); } else { put(s, P_BALL, q, 0.17f, 0.19f, 0.17f, c, 0.4f); put(s, P_BALL, m34_move(q, -0.06f, 0.02f, 0.14f), 0.032f, 0.05f, 0.03f, tint(40, 50, 80), 0); put(s, P_BALL, m34_move(q, 0.06f, 0.02f, 0.14f), 0.032f, 0.05f, 0.03f, tint(40, 50, 80), 0); }
        for (i = 0; i < 2u; i++) { q = m34_turn_x(m34_turn_z(m34_move(m, i ? 0.3f : -0.3f, 0.2f, 0.05f), i ? 0.45f : -0.45f), -0.9f - 0.7f * push - 0.8f * charge + 0.2f * sinf(v->time * 2 + (F32)i)); put(s, P_LIMB, q, 0.055f, 0.48f, 0.055f, c, look == 3 ? 0.35f : 0.1f); if (look == 3) put(s, P_SPIKES, m34_turn_x(m34_move(q, 0, -0.55f, 0), 3.14f), 0.25f, 0.4f, 0.08f, a, 0.4f); else put(s, P_BALL, m34_move(q, 0, -0.52f, 0), 0.06f, 0.08f, 0.06f, a, 0.3f); }
        break;
    }
    top = m34_point(&m, 0, look == 5 ? 0.95f : 0.85f, 0);
    return top;
}

/* ---- big ones ---- */
static Vector3 giant_draw(Stage *s, M34 root, U32 look, Tint c, Tint a, const Moves *v)
{
    F32 run = clampf(v->speed / 4.0f, 0, 1.2f), sn = sinf(v->phase * 0.8f), cs = cosf(v->phase * 0.8f), t = v->action_time, k = 0, lean = 0.22f + 0.08f * run, arm[2], out[2] = { -0.35f, 0.35f }, bend[2] = { 0.35f, 0.35f }; U32 i; M34 m = root, body, chest, q; Vector3 top; F32 glow = look == 1 || look == 3 ? 0.9f : look == 2 ? 0.4f : 0.15f;
    U32 rock = look == 0 ? P_BALL : look == 4 ? P_CRYSTALS : P_ROCKS;
    arm[0] = 0.25f - sn * 0.6f * run; arm[1] = 0.25f + sn * 0.6f * run;
    if (v->action == ACTION_SWING) { k = swing_curve(t, 0.14f, 0.28f, 0.7f); arm[1] = 1.4f - 0.8f * k; out[1] = 0.8f - 0.9f * k; lean += 0.15f * k; }
    if (v->action == ACTION_SLAM || v->cast > 0) { F32 up = v->cast > 0 ? clampf(v->cast * 2.2f, 0, 1) : 0, down = v->cast > 0 ? stepf(0.92f, 1.0f, v->cast) : v->action == ACTION_SLAM ? 1 - stepf(0.1f, 0.6f, t) : 0; arm[0] = mixf(arm[0], 2.7f, up); arm[1] = mixf(arm[1], 2.7f, up); arm[0] = mixf(arm[0], 0.7f, down); arm[1] = mixf(arm[1], 0.7f, down); lean += -0.25f * up + 0.7f * down; }
    if (v->dead > 0) { F32 d = clampf(v->dead / 0.9f, 0, 1); d *= d; m = m34_turn_x(m34_move(m, 0, 0.2f * d, 0), 1.45f * d); }
    body = m34_turn_z(m34_move(m, 0, 0.92f + fabsf(cs) * 0.08f * run + 0.02f * sinf(v->time * 1.2f + v->seed), 0), 0.06f * sn * run);
    for (i = 0; i < 2u; i++)
    {
        F32 side = i ? 1.0f : -1.0f, swing = (i ? -sn : sn) * 0.6f * run; q = m34_turn_x(m34_move(body, side * 0.32f, -0.05f, 0), -swing); put(s, P_LIMB, q, 0.2f, 0.42f, 0.22f, tint_shade(c, 0.85f), 0); q = m34_turn_x(m34_move(q, 0, -0.42f, 0), 0.15f + 0.4f * run * maxf(0, i ? -cs : cs)); put(s, P_LIMB, q, 0.17f, 0.34f, 0.18f, c, 0); put(s, P_BALL, m34_move(q, 0, -0.38f, 0.07f), 0.2f, 0.12f, 0.27f, tint_shade(c, 0.7f), 0);
    }
    chest = m34_turn_x(body, lean); put(s, look == 0 ? P_BALL : P_ROCKS, m34_move(chest, 0, 0.18f, 0), 0.44f, 0.4f, 0.38f, c, 0); put(s, look == 0 ? P_BALL : P_ROCKS, m34_turn_y(m34_move(chest, 0, 0.62f, 0), 1), 0.62f, 0.46f, 0.46f, c, 0);
    if (look == 1 || look == 3) { put(s, P_BALL, m34_move(chest, 0, 0.42f, 0.3f), 0.2f, 0.24f, 0.14f, a, 1); for (i = 0; i < 6u; i++) put(s, P_BALL, m34_move(chest, 0.45f * sinf((F32)i * 1.9f), 0.25f + 0.1f * (F32)i, 0.36f * cosf((F32)i * 1.9f)), 0.05f, 0.11f, 0.06f, a, 0.95f); }
    if (look == 0) for (i = 0; i < 12u; i++) { F32 z = (F32)i * 2.4f, y = 0.35f + 0.055f * (F32)i; put(s, P_CONE, m34_turn_x(m34_turn_y(m34_move(chest, 0, y, -0.08f), 3.14f + 0.9f * sinf(z)), 0.9f), 0.06f, 0.75f, 0.06f, tint_mix(c, a, 0.35f), 0); }
    if (look == 0 || look == 2) for (i = 0; i < 3u; i++) put(s, look == 0 ? P_MUSHROOM : P_CRYSTALS, m34_turn_x(m34_move(chest, -0.34f + 0.34f * (F32)i, 0.95f - 0.06f * (F32)(i & 1u ? 0u : 1u), -0.14f), -0.3f), 0.22f, 0.22f, 0.22f, a, look == 2 ? 0.4f : 0.2f);
    if (look == 4) for (i = 0; i < 3u; i++) { s->shine = 1; put(s, P_CRYSTALS, m34_turn_z(m34_move(chest, -0.5f + 0.5f * (F32)i, 0.85f, -0.1f), 0.5f - 0.5f * (F32)i), 0.5f, 0.75f, 0.5f, a, 0.3f); s->shine = 0; }
    if (look == 5) { s->shine = 0.8f; put(s, P_BELL, m34_turn_x(m34_move(chest, 0, 0.5f, -0.42f), -0.3f), 0.42f, 0.42f, 0.42f, a, 0); s->shine = 0; }
    for (i = 0; i < 2u; i++)
    {
        F32 side = i ? 1.0f : -1.0f; q = m34_turn_x(m34_turn_z(m34_move(chest, side * 0.62f, 0.72f, 0), out[i]), -arm[i]); put(s, P_ROCKS, m34_move(q, 0, 0.02f, 0), 0.27f, 0.25f, 0.27f, tint_shade(c, 1.1f), 0); put(s, P_LIMB, q, 0.17f, 0.5f, 0.17f, c, 0); q = m34_turn_x(m34_move(q, 0, -0.5f, 0), -bend[i]); put(s, look == 0 ? P_LIMB : P_LIMB, q, 0.2f, 0.42f, 0.2f, tint_shade(c, 0.95f), 0); put(s, rock == P_CRYSTALS ? P_ROCKS : rock, m34_move(q, 0, -0.52f, 0), 0.25f, 0.23f, 0.25f, look == 1 || look == 3 ? tint_mix(c, a, 0.4f) : tint_shade(c, 0.85f), look == 3 ? 0.4f : 0);
        if (look == 5 && i) { s->shine = 0.8f; put(s, P_BELL, m34_turn_x(m34_move(q, 0, -0.75f, 0), 0), 0.34f, 0.4f, 0.34f, a, 0); s->shine = 0; }
    }
    q = m34_turn_x(m34_move(chest, 0, 1.0f, 0.24f), -lean * 0.8f); if (look == 5) { s->shine = 0.8f; put(s, P_HELM, q, 0.22f, 0.25f, 0.22f, a, 0); s->shine = 0; } else put(s, look == 0 ? P_BALL : P_ROCKS, q, 0.24f, 0.22f, 0.24f, tint_shade(c, 1.12f), 0);
    for (i = 0; i < 2u; i++) put(s, P_BALL, m34_move(q, i ? 0.09f : -0.09f, 0.04f, 0.2f), 0.042f, 0.036f, 0.035f, look == 2 ? tint(40, 50, 80) : a, look == 2 ? 0 : 1); if (look == 0 || look == 3) for (i = 0; i < 2u; i++) put(s, P_HORN, m34_turn_z(m34_turn_x(m34_move(q, i ? 0.16f : -0.16f, 0.14f, 0), -0.4f), i ? -0.6f : 0.6f), 0.42f, 0.42f, 0.42f, look == 3 ? a : tint(200, 186, 160), look == 3 ? 0.6f : 0);
    if (look == 2) { put(s, P_BALL, m34_move(chest, 0, 0.45f, 0.36f), 0.3f, 0.1f + 0.14f * v->cast, 0.12f, tint(40, 50, 80), 0); for (i = 0; i < 6u; i++) put(s, P_CONE, m34_turn_x(m34_move(chest, -0.2f + 0.08f * (F32)i, 0.52f + 0.06f * v->cast, 0.44f), 3.14f), 0.035f, 0.12f, 0.035f, a, 0.4f); }
    (void)glow; top = m34_point(&q, 0, 0.5f, 0);
    return top;
}

/* ---- crabs and eels ---- */
static Vector3 crawler_draw(Stage *s, M34 root, U32 look, Tint c, Tint a, const Moves *v)
{
    F32 t = v->action_time, snap = v->action == ACTION_SWING ? maxf(0, swing_curve(t, 0.08f, 0.2f, 0.5f)) : 0, up = clampf(v->cast * 2, 0, 1); U32 i; M34 m = root, q; Vector3 top;
    if (look == 0)
    {
        if (v->dead > 0) { F32 d = clampf(v->dead / 0.5f, 0, 1); m = m34_turn_z(m34_move(m, 0, 0.5f * d, 0), 3.0f * d); }
        m = m34_move(m, 0, 0.42f + 0.02f * sinf(v->phase * 2), 0); s->shine = 0.9f; put(s, P_SHELL, m, 0.5f, 0.5f, 0.5f, c, 0.05f); put(s, P_CRYSTALS, m34_move(m, 0, 0.16f, -0.1f), 0.5f, 0.55f, 0.5f, a, 0.25f); s->shine = 0;
        for (i = 0; i < 6u; i++) { F32 side = i & 1u ? 1.0f : -1.0f, z = -0.25f + 0.22f * (F32)(i / 2u), w = sinf(v->phase * 1.6f + (F32)i * 2.1f) * 0.25f * clampf(v->speed / 2, 0, 1); q = m34_turn_z(m34_turn_y(m34_move(m, side * 0.45f, -0.05f, z), side * (w - 0.3f * (F32)((S32)(i / 2u) - 1))), side * 1.9f); put(s, P_LIMB, q, 0.06f, 0.38f, 0.06f, tint_shade(c, 0.85f), 0); q = m34_turn_z(m34_move(q, 0, -0.38f, 0), -side * 1.55f); put(s, P_LIMB, q, 0.045f, 0.45f, 0.045f, tint_shade(c, 0.75f), 0); }
        for (i = 0; i < 2u; i++) { F32 side = i ? 1.0f : -1.0f; q = m34_turn_y(m34_move(m, side * 0.45f, 0.05f, 0.35f), side * (0.45f - 0.7f * snap)); put(s, P_CLAW, m34_turn_x(m34_move(q, 0, 0.05f + 0.35f * up, 0.22f + 0.25f * snap), -0.5f * up), 0.42f, 0.42f, 0.42f, tint_mix(c, a, 0.3f), 0.03f); put(s, P_LIMB, m34_turn_x(m34_move(m, side * 0.12f, 0.36f, 0.42f), 0.2f), 0.022f, 0.2f, 0.022f, c, 0); put(s, P_EYE, m34_move(m, side * 0.12f, 0.4f, 0.44f), 0.06f, 0.06f, 0.06f, a, 0); }
        top = m34_point(&m, 0, 1.0f, 0); return top;
    }
    /* an eel that swims through mist, a bell in its throat */
    { F32 flat = v->dead > 0 ? 1 - clampf(v->dead / 0.5f, 0, 1) : 1, z = 0.55f + 0.5f * snap, y = (0.72f + 0.3f * up) * flat + 0.16f; Tint d = c;
      for (i = 0; i < 9u; i++) { F32 k = (F32)i, r = i < 2u ? 0.17f : 0.2f - 0.018f * k, x = sinf(v->time * 3.5f - k * 0.7f + v->seed) * 0.13f * (1 + 0.1f * k); q = m34_move(m, x, y, z); put(s, P_BALL, q, r, r * 1.1f, 0.2f, d, 0); if (i > 1u) put(s, P_FEATHER, m34_turn_x(m34_move(q, 0, r * 0.7f, 0.1f), -2.2f), 0.34f - 0.02f * k, 0.4f, 0.34f, a, 0.55f); if (i == 1u) { s->shine = 0.8f; put(s, P_BELL, m34_move(q, 0, -0.24f, 0), 0.11f, 0.12f, 0.11f, a, 0.1f); s->shine = 0; } z -= 0.2f; y = maxf(0.18f, y - 0.11f * flat); d = tint_shade(c, 1.0f - 0.03f * k); }
      q = m34_turn_x(m34_move(m, sinf(v->time * 3.5f + 0.7f + v->seed) * 0.13f, (0.76f + 0.3f * up) * flat + 0.16f, 0.72f + 0.5f * snap), -0.15f); put(s, P_CATHEAD, q, 0.19f, 0.18f, 0.27f, c, 0); for (i = 0; i < 2u; i++) put(s, P_BALL, m34_move(q, i ? 0.1f : -0.1f, 0.07f, 0.17f), 0.035f, 0.04f, 0.03f, a, 1); top = m34_point(&q, 0, 0.4f, 0); return top; }
}

/* ---- wings ---- */
static Vector3 moth_draw(Stage *s, M34 root, U32 look, Tint c, Tint a, const Moves *v)
{
    F32 beat = sinf(v->time * (look == 1 ? 7.0f : look == 2 ? 6.0f : 11.0f) + v->seed), t = v->action_time, dive = v->action == ACTION_SWING ? maxf(0, swing_curve(t, 0.1f, 0.22f, 0.5f)) : 0, up = clampf(v->cast * 2, 0, 1), fall = v->dead > 0 ? clampf(v->dead / 0.6f, 0, 1) : 0; U32 i; Vector3 top;
    M34 m = m34_turn_x(m34_move(root, 0, (1.35f + 0.1f * beat * -0.5f + 0.08f * sinf(v->time * 1.4f)) * (1 - fall) + 0.2f, 0.3f * dive), 0.25f + 0.5f * dive - 0.6f * up), q; if (fall > 0) beat = 0.8f;
    put(s, P_BODY, m34_move(m, 0, 0, -0.2f), 0.14f, 0.14f, 0.4f, c, 0); put(s, P_BALL, m34_move(m, 0, 0.03f, 0.1f), 0.18f, 0.17f, 0.2f, look == 1 ? c : tint_mix(c, tint(250, 244, 230), 0.4f), 0);
    q = m34_move(m, 0, 0.06f, 0.33f); if (look == 1) { put(s, P_MASK, m34_move(q, 0, 0, 0.02f), 0.13f, 0.15f, 0.2f, tint(236, 236, 226), 0.1f); put(s, P_CONE, m34_turn_x(m34_move(q, 0, -0.04f, 0.1f), 1.7f), 0.06f, 0.3f, 0.06f, tint(220, 170, 90), 0); } else { put(s, P_BALL, q, 0.13f, 0.13f, 0.12f, c, 0); for (i = 0; i < 2u; i++) { put(s, P_BALL, m34_move(q, i ? 0.08f : -0.08f, 0.03f, 0.07f), 0.06f, 0.07f, 0.05f, tint(30, 26, 40), 0); put(s, P_FEATHER, m34_turn_y(m34_turn_x(m34_move(q, i ? 0.05f : -0.05f, 0.1f, 0.05f), -0.9f), i ? 0.5f : -0.5f), 0.4f, 0.4f, 0.4f, a, 0.4f); } }
    for (i = 0; i < 2u; i++)
    {   /* the left wing is the right one mirrored */
        F32 side = i ? 1.0f : -1.0f; q = m34_turn_z(m34_move(m, side * 0.1f, 0.06f, 0.05f), side * (0.25f + 0.75f * beat)); put(s, P_WING, m34_scale(q, side, 1, 1), look == 1 ? 1.35f : 1.05f, 1, look == 1 ? 0.62f : 1.0f, c, 0.03f); q = m34_turn_y(m34_turn_z(m34_move(m, side * 0.08f, 0.02f, -0.12f), side * (0.15f + 0.6f * beat)), side * 0.6f); put(s, P_WING, m34_scale(q, side, 1, 1), 0.72f, 1, look == 1 ? 0.5f : 0.75f, tint_mix(c, a, 0.4f), 0.06f);
    }
    if (look != 1) put(s, P_BALL, m34_move(m, 0, -0.06f, -0.52f), 0.13f, 0.12f, 0.16f, a, 1); if (look == 2) for (i = 0; i < 5u; i++) { M34 l = m34_turn_z(m34_move(m, -0.24f + 0.12f * (F32)i, -0.1f, -0.25f), 0.1f * sinf(v->time * 2 + (F32)i)); put(s, P_LIMB, l, 0.008f, 0.3f + 0.08f * (F32)(i & 1u), 0.008f, tint(60, 50, 60), 0); put(s, P_LANTERN, m34_move(l, 0, -0.3f - 0.08f * (F32)(i & 1u), 0), 0.24f, 0.24f, 0.24f, a, 1); }
    top = m34_point(&m, 0, 0.55f, 0.2f);
    return top;
}

static Vector3 mob_draw(Stage *s, M34 root, U32 type, const Moves *v)
{
    const MobInfo *q = &MOBS[type]; Tint c = tint_of(q->color), a = tint_of(q->accent);
    switch (q->rig)
    {
    case RIG_QUAD: return quad_draw(s, root, q->look, c, a, v);
    case RIG_FLOATER: return floater_draw(s, root, q->look, c, a, v);
    case RIG_GIANT: return giant_draw(s, root, q->look, c, a, v);
    case RIG_CRAWLER: return crawler_draw(s, root, q->look, c, a, v);
    case RIG_MOTH: return moth_draw(s, root, q->look, c, a, v);
    default: { Outfit o = outfit_mob(type); return biped_draw(s, root, &o, v); }
    }
}

/* ---- lamplings: the shapes of others, small, in their own colours, with a light of their own ---- */
static Vector3 lampling_put(Stage *s, M34 root, U32 kind, const Moves *v)
{
    const LamplingInfo *l = &LAMPLINGS[kind];
    const MobInfo *q = &MOBS[l->mob];
    Tint c = tint_of(l->color), a = tint_of(l->accent);
    M34 m = m34_scale(root, l->size, l->size, l->size);
    Vector3 top;
    switch (q->rig)
    {
    case RIG_QUAD: top = quad_draw(s, m, q->look, c, a, v); break;
    case RIG_FLOATER: top = floater_draw(s, m, q->look, c, a, v); break;
    case RIG_GIANT: top = giant_draw(s, m, q->look, c, a, v); break;
    case RIG_CRAWLER: top = crawler_draw(s, m, q->look, c, a, v); break;
    case RIG_MOTH: top = moth_draw(s, m, q->look, c, a, v); break;
    default: { Outfit o = outfit_mob(l->mob); o.main = c; o.glow = a; o.head_size *= 1.35f; top = biped_draw(s, m, &o, v); }
    }
    return top;
}
