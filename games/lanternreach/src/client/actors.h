/* actors.h - bodies in motion. No keyframes anywhere: each pose is computed from speed,
   time and the action the server named, then hung with parts from parts.h. */

#define PARTS_MAX 9000u
#define BODIES_MAX 320u
/* One sculpted body in its pose; colours as the shader wants them, see VS_SKIN */
typedef struct { M34 bone[BONES_MAX]; F32 paints[5][4], x, y, z, size; U8 art; } Body;
typedef struct {
    Part part[PARTS_MAX]; U8 kind[PARTS_MAX]; U32 count;
    Part sorted[PARTS_MAX]; U32 first[P_COUNT + 1u];
    Body body[BODIES_MAX]; U32 bodies; const Art *art; Vector3 eye;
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
    p->other[0] = (U8)(clampf(s->shine, 0, 1) * 255); p->other[1] = (U8)(clampf(s->hurt, 0, 1) * 255); p->other[2] = (U8)(clampf(s->rim, 0, 1) * 255); p->other[3] = s->aside > 0 ? 255 : 0; memset(p->skin, 0, 4); memset(p->hair, 0, 4);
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

/* ---- sculpted things ---- */
static int stage_far(const Stage *s, const M34 *m, F32 reach) { F32 x = m->a[3] - s->eye.x, y = m->a[7] - s->eye.y, z = m->a[11] - s->eye.z; return x * x + y * y + z * z > reach * reach; }
/* c tints it, or with skin and hair given only its cloth */
static void put_art(Stage *s, U32 art, M34 m, F32 size, Tint c, const Tint *skin, const Tint *hair, F32 glow)
{
    U32 i, before = s->count; Part *p; for (i = 0; i < COUNT_OF(PART_ART) && PART_ART[i] != art; i++) { } if (i == COUNT_OF(PART_ART)) return;
    put(s, P_ART + i * 2u + (U32)stage_far(s, &m, 24.0f), m, size, size, size, c, glow); if (s->count == before || !skin) return;
    p = &s->part[before]; p->skin[0] = skin->r; p->skin[1] = skin->g; p->skin[2] = skin->b; p->skin[3] = 255; p->hair[0] = hair->r; p->hair[1] = hair->g; p->hair[2] = hair->b; p->hair[3] = 255;
}
static void paint_set(F32 p[4], Tint c, F32 a) { p[0] = c.r / 255.0f; p[1] = c.g / 255.0f; p[2] = c.b / 255.0f; p[3] = a; }
static Body *body_put(Stage *s, U32 art, const M34 *root, F32 size, Tint c)
{
    Body *q; U32 i; if (s->bodies == BODIES_MAX || !s->art || !s->art->mesh[art][0].bones) return NULL;
    q = &s->body[s->bodies++]; q->art = (U8)art; q->x = root->a[3]; q->y = root->a[7]; q->z = root->a[11]; q->size = size * sqrtf(root->a[1] * root->a[1] + root->a[5] * root->a[5] + root->a[9] * root->a[9]);
    for (i = 0; i < 5u; i++) paint_set(q->paints[i], tint(255, 255, 255), 0); paint_set(q->paints[4], c, 0);
    q->paints[3][0] = clampf(s->shine, 0, 1); q->paints[3][1] = clampf(s->hurt, 0, 1); q->paints[3][2] = clampf(s->rim, 0, 1); q->paints[3][3] = s->aside > 0 ? 1.0f : 0.0f;
    for (i = 0; i < BONES_MAX; i++) q->bone[i] = *root; return q;
}
/* the matrix that leaves point p where it is and lets something turn about it */
static M34 m34_about(M34 m, const F32 p[3]) { return m34_move(m, p[0], p[1], p[2]); }
static M34 m34_back(M34 m, const F32 p[3]) { return m34_move(m, -p[0], -p[1], -p[2]); }
/* what takes a sculpted limb, from its joint a to its end b, to one that hangs straight down from the frame m */
static M34 m34_hang(M34 m, const F32 a[3], const F32 b[3])
{
    Vector3 d = v3_unit(v3(b[0] - a[0], b[1] - a[1], b[2] - a[2])); F32 c = -d.y, k = 1.0f / maxf(0.05f, 1 + c), x = -d.z, z = d.x; M34 r = m34_one();     /* the axis lies flat: (0,-1,0) x d = (-dz, 0, dx) */
    /* the turn from straight down to d, transposed: it undoes the sculptor's pose */
    r.a[0] = c + x * x * k; r.a[1] = z; r.a[2] = x * z * k; r.a[4] = -z; r.a[5] = c; r.a[6] = x; r.a[8] = x * z * k; r.a[9] = -x; r.a[10] = c + z * z * k;
    return m34_back(m34_mul(&m, &r), a);
}
static F32 span_of(const F32 b[2][3]) { F32 x = b[1][0] - b[0][0], y = b[1][1] - b[0][1], z = b[1][2] - b[0][2]; return sqrtf(x * x + y * y + z * z); }

/* ---- what somebody wears ---- */
enum { HEAD_BARE, HEAD_HOOD, HEAD_HELM, HEAD_HAT, HEAD_CAP, HEAD_BELL, HEAD_MUSHROOM, HEAD_MASK, HEAD_NONE, HEAD_KEEPER, HEAD_CRYSTAL, HEAD_CAPTAIN };
enum { HOLD_NONE, HOLD_MAUL, HOLD_KNIFE, HOLD_STAFF, HOLD_BELL, HOLD_SABER, HOLD_SPADE, HOLD_SNUFFER, HOLD_DOOR, HOLD_LANTERN, HOLD_ROD };
typedef struct {
    Tint skin, hair, main, second, trim, metal, glow;
    U8 head, hair_kind, right, left, robe, cape, beard, scarf, pads, lamp;
    F32 build, tall, hunch, head_size;      /* build: breadth */
    U8 old;
    U8 weapon_rarity, coat_rarity;
    U8 body, own;                            /* which sculpted body, and whether it keeps the colours it was painted with */
    Tint wash;
} Outfit;

typedef struct {
    F32 speed, phase, time, action_time, air, dead, roll, ride, swim, cast, turn, seed, vertical;
    U32 action, fight;
} Moves;

static F32 swing_curve(F32 t, F32 wind, F32 hit, F32 end) { return t < wind ? -smooth01(t / wind) : t < hit ? mixf(-1, 1, smooth01((t - wind) / (hit - wind))) : t < end ? 1.0f - smooth01((t - hit) / (end - hit)) : 0.0f; }

static void weapon_put(Stage *s, U32 hold, M34 hand, const Outfit *o, F32 time)
{
    (void)time;
    static const F32 GLOW[RARE_COUNT] = { 0, 0, 0.12f, 0.3f, 0.5f };
    Tint c = o->metal; F32 g = GLOW[minu(o->weapon_rarity, RARE_COUNT - 1u)], keep = s->rim, shine = s->shine; M34 m = hand;
    if (o->weapon_rarity >= RARE_BRIGHT) { c = tint_mix(c, tint_of(RARITY_COLORS[o->weapon_rarity]), 0.45f); s->rim = g * 1.6f; }
    if (hold == HOLD_MAUL || hold == HOLD_KNIFE || hold == HOLD_STAFF || hold == HOLD_BELL || hold == HOLD_DOOR || hold == HOLD_LANTERN)
    {
        static const U8 art[] = { 0, ART_maul, ART_knife, ART_staff, ART_bellmace, 0, 0, 0, ART_door, ART_lantern }; static const F32 grip[] = { 0, 0.40f, 0.10f, 0.95f, 0.16f, 0, 0, 0, 0.55f, 0.40f }; F32 size = hold == HOLD_KNIFE ? 1.1f : hold == HOLD_MAUL ? 0.82f : hold == HOLD_DOOR ? 0.90f : hold == HOLD_STAFF ? 0.94f : 0.85f;
        c = o->weapon_rarity >= RARE_BRIGHT ? tint_mix(tint(255, 255, 255), tint_of(RARITY_COLORS[o->weapon_rarity]), 0.30f) : tint(255, 255, 255); s->shine = 0;
        if (hold == HOLD_DOOR) m = m34_move(m, 0, 0.08f, 0.16f); put_art(s, art[hold], m34_move(m, 0, -grip[hold] * size, 0), size, c, NULL, NULL, 0); s->rim = keep; s->shine = shine; return;
    }
    s->shine = 0.9f;
    switch (hold)
    {
    case HOLD_SABER: put(s, P_SABER, m, 1, 1, 1, c, g * 0.6f); break;
    case HOLD_SPADE: put(s, P_SPADE, m, 1, 1, 1, c, 0); break;
    case HOLD_SNUFFER: put(s, P_SNUFFER, m, 1, 1, 1, c, 0); break;
    case HOLD_ROD: s->shine = 0; put(s, P_LIMB, m34_turn_x(m34_move(m, 0, 0, -0.35f), -1.5708f), 0.022f, 1.6f, 0.022f, tint(150, 104, 62), 0); put(s, P_LIMB, m34_turn_x(m34_move(m, 0, 0, 1.2f), -1.5f), 0.012f, 1.1f, 0.012f, tint(196, 160, 104), 0); break;
    default: break;
    }
    s->rim = keep; s->shine = shine;
}

/* A person or anything that walks like one, standing at `root` and looking along +z. Returns where the head is. */
static Vector3 biped_draw(Stage *s, M34 root, const Outfit *o, const Moves *v)
{
    F32 run = clampf(v->speed / 7.0f, 0, 1.4f), walk = clampf(v->speed / 2.0f, 0, 1), sn = sinf(v->phase), cs = cosf(v->phase), breath = sinf(v->time * 1.9f + v->seed), t = v->action_time, tall = o->tall, b = o->build;
    F32 rise = 0, lean = 0.10f * run + o->hunch, twist = 0, side = 0, head_x = 0, head_y = 0, arm_x[2], arm_z[2], arm_y[2] = { 0, 0 }, elbow[2], leg_x[2], knee[2], leg_z[2], tilt[2] = { 0, 0 }, hip = 0.88f; U32 i; Vector3 top; M34 body, m;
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
    if (v->dead > 0) { F32 k = 1 - (1 - clampf(v->dead / 0.65f, 0, 1)) * (1 - clampf(v->dead / 0.65f, 0, 1)); m = m34_turn_x(m34_move(m, 0, 0.27f * k, -0.2f * k), -1.5f * k); arm_z[0] = -0.2f - 0.9f * k; arm_z[1] = 0.2f + 0.7f * k; leg_z[0] = -0.15f * k - 0.05f; knee[1] = 0.5f * k; lean = -0.1f; }
    if (v->roll > 0) { F32 a = v->roll * TAU_F; m = m34_move(m34_turn_x(m34_move(m, 0, 0.55f, 0), a), 0, -0.55f, 0); hip = 0.62f; lean = 1.0f; leg_x[0] = leg_x[1] = 1.7f; knee[0] = knee[1] = 2.0f; arm_x[0] = arm_x[1] = 1.4f; elbow[0] = elbow[1] = 1.5f; head_x = 0.6f; }

    {
        const Sculpt *k = &s->art->mesh[o->body][0]; Body *q = body_put(s, o->body, &m, k->span[1], o->wash); const F32 (*B)[2][3] = k->bone; M34 chest, neck, hang; F32 y, drop = 0, high = k->bone[0][0][1], wide = B[7][0][0]; int stands = !(v->air > 0 || v->swim > 0 || v->ride > 0 || v->roll > 0 || v->dead > 0 || v->action == ACTION_SIT || v->action == ACTION_LEAP);
        if (!q) return m34_point(&m, 0, 2, 0);
        if (!o->own) { paint_set(q->paints[0], o->main, 1); paint_set(q->paints[1], o->skin, 1); paint_set(q->paints[2], o->hair, 1); }
        /* whoever stands has the lower foot on the ground, however the knees are bent */
        for (i = 0; i < 2u; i++) drop = maxf(drop, cosf(leg_z[i]) * (span_of(B[7]) * cosf(leg_x[i]) + span_of(B[9]) * cosf(knee[i] - leg_x[i])));
        y = high * hip / 0.88f + rise; if (stands) y = B[11][0][1] + drop + (B[0][0][1] - B[7][0][1]) + 0.05f * fabsf(cs) * run + (v->action == ACTION_DANCE || v->action == ACTION_CHEER || v->action == ACTION_RAISE ? rise * 0.7f : 0);
        body = m34_turn_z(m34_turn_y(m34_move(m, 0, y, B[0][0][2]), -twist * 0.4f), side);
        hang = m34_turn_x(body, lean * 0.35f); q->bone[0] = m34_back(hang, B[0][0]);
        chest = m34_turn_x(m34_turn_y(m34_move(hang, 0, B[1][0][1] - B[0][0][1], B[1][0][2] - B[0][0][2]), -twist), lean * 0.65f); q->bone[1] = m34_back(chest, B[1][0]);
        neck = m34_turn_x(m34_turn_y(m34_move(chest, 0, B[2][0][1] - B[1][0][1], B[2][0][2] - B[1][0][2]), head_y + twist), head_x - lean * 0.75f); q->bone[2] = m34_back(neck, B[2][0]);
        for (i = 0; i < 2u; i++)
        {
            U32 c = 1u - i, hold = v->action == ACTION_FISH ? (i ? HOLD_NONE : HOLD_ROD) : i ? o->left : o->right; F32 side_x = i ? 1.0f : -1.0f; M34 a, l;      /* the sculpted limbs come in pairs, first the one at +x */
            l = m34_turn_x(m34_turn_z(m34_move(body, side_x * wide, B[7][0][1] - B[0][0][1], B[7][0][2] - B[0][0][2]), leg_z[i]), -leg_x[i]); q->bone[7u + c] = m34_hang(l, B[7u + c][0], B[7u + c][1]);
            l = m34_turn_x(m34_move(l, 0, -span_of(B[7]), 0), knee[i]); q->bone[9u + c] = m34_hang(l, B[9u + c][0], B[9u + c][1]);
            l = m34_turn_x(m34_move(l, 0, -span_of(B[9]), 0), clampf(leg_x[i] - knee[i], -0.7f, 0.5f) * (stands ? 0.8f : 0.4f)); q->bone[11u + c] = m34_back(l, B[11u + c][0]);
            a = m34_turn_x(m34_turn_z(m34_turn_y(m34_move(chest, side_x * B[3][0][0], B[3][0][1] - B[1][0][1], B[3][0][2] - B[1][0][2]), arm_y[i]), arm_z[i] + side_x * o->pads * 0.06f), -arm_x[i]); q->bone[3u + c] = m34_hang(a, B[3u + c][0], B[3u + c][1]);
            a = m34_turn_x(m34_move(a, 0, -span_of(B[3]), 0), -elbow[i]); q->bone[5u + c] = m34_hang(a, B[5u + c][0], B[5u + c][1]); a = m34_move(a, 0, -span_of(B[5]) * 0.80f, 0);
            if (hold) { M34 h = m34_turn_x(m34_move(a, 0, 0, 0.02f), 1.5708f + elbow[i] * 0.45f - 0.35f + tilt[i] * 0.55f - 0.3f); if (hold == HOLD_STAFF || hold == HOLD_SNUFFER || hold == HOLD_SPADE) h = m34_turn_x(m34_move(a, 0, 0, 0.03f), arm_x[i] + elbow[i] - lean - 0.1f + tilt[i] * 0.6f); if (hold == HOLD_DOOR) h = m34_turn_y(m34_turn_x(a, arm_x[i] + elbow[i] - lean), 0.15f); if (hold == HOLD_LANTERN) h = m34_turn_x(a, arm_x[i] + elbow[i] - lean); weapon_put(s, hold, h, o, v->time); }
        }
        if (o->cape) { F32 w = 0.10f + 0.55f * run + 0.05f * sinf(v->time * 2.3f + v->seed), broad = B[3][0][0] * 2.3f; M34 c = m34_turn_x(m34_move(chest, 0, B[3][0][1] - B[1][0][1] + 0.05f, -0.10f * k->span[1]), w * 0.5f + 0.06f); for (i = 0; i < 3u; i++) { put(s, P_CAPE, c, broad * (1 + 0.12f * (F32)i), 0.40f, 0.6f, tint_shade(tint_mix(o->main, o->trim, 0.35f), 0.75f), 0); c = m34_turn_x(m34_move(c, 0, -0.39f, 0), w * 0.30f + 0.10f * sinf(v->time * 4 + (F32)i * 1.3f) * run); } }
        if (!o->own)
        {   /* a hero's head is sculpted apart, and so is what is on it */
            static const U8 HEADS[4] = { ART_head0, ART_head2, ART_head3, ART_head4 }; U32 head = o->old ? ART_head5 : o->beard && o->hair_kind != 1u ? ART_head1 : HEADS[o->hair_kind & 3u]; F32 size = o->head_size * 0.94f; M34 h = m34_move(neck, 0, -0.055f, 0.0f);
            if (o->head == HEAD_HOOD || o->head == HEAD_HELM || o->head == HEAD_HAT || o->head == HEAD_CAP) head = o->beard ? ART_head1 : ART_head0;
            if (o->head == HEAD_HELM) put_art(s, ART_helm, m34_move(h, 0, 0.02f, 0), size, tint(255, 255, 255), NULL, NULL, 0); else put_art(s, head, h, size, o->main, &o->skin, &o->hair, 0);
            if (o->head == HEAD_HOOD) put_art(s, ART_hood, m34_move(h, 0, 0, 0), size, o->main, &o->skin, &o->hair, 0);
            if (o->head == HEAD_HAT) put_art(s, ART_hat, m34_move(h, 0, 0.20f, 0), size, o->second, &o->skin, &o->hair, 0);
            if (o->head == HEAD_CAP) put(s, P_CAP, m34_move(h, 0, 0.21f, 0), 0.145f, 0.14f, 0.155f, o->second, 0);
        }
        (void)breath; (void)b; (void)tall; top = m34_point(&neck, 0, B[2][1][1] - B[2][0][1] + 0.12f, 0); return top;
    }
}

/* ---- outfits ---- */
static const U8 SKINS[8][3] = { { 246, 214, 188 }, { 232, 190, 158 }, { 206, 158, 122 }, { 170, 120, 88 }, { 128, 86, 64 }, { 92, 62, 50 }, { 186, 196, 170 }, { 170, 186, 212 } };
static const U8 HAIRS[8][3] = { { 60, 44, 42 }, { 112, 72, 48 }, { 176, 112, 60 }, { 222, 180, 110 }, { 164, 60, 44 }, { 214, 212, 206 }, { 82, 92, 140 }, { 96, 130, 104 } };
static const U8 CLOTHS[8][3] = { { 0, 0, 0 }, { 150, 62, 66 }, { 72, 108, 160 }, { 84, 128, 84 }, { 206, 158, 78 }, { 128, 88, 150 }, { 76, 76, 92 }, { 200, 190, 170 } };
static Outfit outfit_blank(void)
{
    Outfit o; memset(&o, 0, sizeof o);
    o.skin = tint(232, 190, 158); o.hair = tint(112, 72, 48); o.main = tint(120, 100, 90); o.second = tint(84, 74, 76); o.trim = tint(190, 150, 90); o.metal = tint(160, 164, 176); o.glow = tint(255, 200, 110);
    o.build = 1; o.tall = 1; o.head_size = 1; o.wash = tint(255, 255, 255); o.body = ART_worker; return o;
}
static Outfit outfit_player(U32 class_id, const U8 look[4], U32 weapon, U32 coat)
{
    Outfit o = outfit_blank(); Tint c = tint_of(CLASSES[class_id].color); U32 dye = look[3] & 7u;
    o.skin = tint_of(SKINS[look[0] & 7u]); o.hair_kind = look[1] & 3u; o.beard = look[1] >> 2 & 1u; o.hair = tint_of(HAIRS[look[2] & 7u]); o.weapon_rarity = (U8)weapon; o.coat_rarity = (U8)coat; o.lamp = 1;
    { static const U8 BODIES[CLASS_COUNT] = { ART_bulwark, ART_duelist, ART_mage, ART_healer }; o.body = BODIES[class_id]; }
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
    o.tall = look[3] & 8u ? 1.05f : 1.0f;
    if (coat >= RARE_BRIGHT) o.trim = tint_mix(o.trim, tint_of(RARITY_COLORS[coat]), 0.35f);
    return o;
}
static Outfit outfit_person(U32 who)
{
    const PersonInfo *p = &PEOPLE[who]; Outfit o = outfit_blank(); U32 h = hash2(who, 17);
    o.main = tint_of(p->color); o.trim = tint_of(p->accent); o.skin = tint_of(SKINS[h % 6u]); o.hair = tint_of(HAIRS[(h >> 4) % 6u]); o.hair_kind = (U8)(h >> 8 & 3u); o.build = 0.95f + 0.2f * hash01(h);
    o.body = h >> 10 & 1u ? ART_herbalist : ART_worker;
    switch (p->look)
    {
    case 0: o.head = HEAD_BARE; o.hair_kind = 2; o.hair = tint(196, 190, 184); o.left = HOLD_LANTERN; o.cape = 1; o.robe = 1; o.body = ART_healer; break;
    case 1: o.head = HEAD_CAP; o.build = 1.28f; o.beard = 1; o.second = tint(200, 190, 170); o.body = ART_worker; break;
    case 2: o.head = HEAD_BARE; o.build = 1.2f; o.right = HOLD_MAUL; o.beard = h & 1u; o.trim = tint(110, 80, 60); o.body = ART_worker; break;
    case 3: o.head = HEAD_HAT; o.scarf = 1; o.build = 0.88f; o.body = ART_herbalist; break;
    case 4: o.head = HEAD_HOOD; o.robe = 1; o.left = HOLD_LANTERN; o.glow = tint(130, 236, 216); o.body = ART_healer; break;
    case 5: o.head = HEAD_HAT; o.second = tint(150, 110, 70); o.body = ART_worker; break;
    case 6: o.head = HEAD_BARE; o.build = 1.25f; o.beard = 1; o.hair = tint(210, 206, 198); o.right = HOLD_SPADE; o.cape = 1; o.body = ART_worker; o.old = 1; break;
    case 7: o.head = HEAD_HAT; o.right = HOLD_STAFF; o.glow = tint(120, 220, 240); o.scarf = 1; o.body = ART_mage; break;
    case 8: o.head = HEAD_CAP; o.scarf = 1; o.build = 0.86f; o.tall = 0.92f; o.body = ART_herbalist; break;
    case 9: o.head = HEAD_BARE; o.hair_kind = 1; o.hair = tint(200, 196, 200); o.right = HOLD_BELL; o.metal = tint(214, 176, 96); o.cape = 1; o.body = ART_healer; break;
    case 10: o.head = HEAD_HOOD; o.beard = 1; o.hair = tint(190, 196, 190); o.right = HOLD_STAFF; o.glow = tint(150, 220, 190); o.robe = 1; o.body = ART_mage; break;
    case 11: o.head = HEAD_HELM; o.pads = 2; o.right = HOLD_MAUL; o.build = 1.2f; o.metal = tint(150, 128, 120); o.body = ART_bulwark; break;
    case 12: o.head = HEAD_CAP; o.second = tint(214, 206, 180); o.scarf = 1; o.body = ART_worker; break;
    default: o.head = HEAD_BARE; o.hair_kind = 3; o.hair = tint(190, 120, 60); o.head_size = 1.15f; o.left = HOLD_LANTERN; o.tall = 0.8f; o.body = ART_herbalist; break;
    }
    return o;
}
static Outfit outfit_mob(U32 type)
{
    static const struct { U8 body, right, left; F32 hunch; } LOOKS[11] = { [1] = { ART_snuffer, HOLD_SNUFFER, 0, 0.10f }, [2] = { ART_whisperer, HOLD_STAFF, 0, 0.06f }, [3] = { ART_sporeling, 0, 0, 0 }, [4] = { ART_saltwalker, HOLD_SPADE, 0, 0.12f }, [5] = { ART_ringer, HOLD_MAUL, 0, 0.05f }, [6] = { ART_captain, HOLD_SABER, 0, 0 }, [7] = { ART_ringer, HOLD_SPADE, 0, 0.08f }, [8] = { ART_whisperer, HOLD_BELL, 0, 0 }, [9] = { ART_mage, HOLD_STAFF, 0, 0.04f }, [10] = { ART_keeper, HOLD_STAFF, HOLD_LANTERN, 0 }, [0] = { ART_keeper, HOLD_STAFF, HOLD_LANTERN, 0 } };
    const MobInfo *q = &MOBS[type]; Outfit o = outfit_blank(); U32 look = q->look > 10u ? 0u : q->look;
    o.main = tint_of(q->color); o.trim = tint_of(q->accent); o.second = tint_shade(o.main, 0.7f); o.glow = o.trim; o.metal = tint(140, 132, 130); o.own = 1; o.body = LOOKS[look].body; o.right = LOOKS[look].right; o.left = LOOKS[look].left; o.hunch = LOOKS[look].hunch;
    /* three share a body with somebody else and wear it in other colours */
    if (look == 7u) o.wash = tint(196, 226, 190); if (look == 8u) { o.wash = tint(178, 236, 255); o.weapon_rarity = RARE_BRIGHT; o.cape = 1; } if (look == 9u) { o.own = 0; o.head = HEAD_HAT; o.skin = tint(186, 208, 222); o.hair = tint(214, 226, 236); }
    return o;
}

/* ---- four legs ---- */
/* Beasts and giants keep the stance they were sculpted in; what they do is added to it, joint by joint. */
static Vector3 quad_draw(Stage *s, M34 root, U32 look, Tint c, const Moves *v)
{
    static const U8 ARTS[6] = { ART_boar, ART_hare, ART_cat, ART_hound, ART_boar, ART_stag }; U32 art = ARTS[look % 6u], i; F32 run = clampf(v->speed / 6.5f, 0, 1.3f), sn = sinf(v->phase), cs = cosf(v->phase), t = v->action_time, lunge = 0, crouch = 0, gallop = run > 0.7f ? 0.35f : 1.0f;
    M34 m = look == 4 ? m34_scale(root, 1.12f, 1.12f, 1.12f) : root, body, q; const Sculpt *k = &s->art->mesh[art][0]; const F32 (*B)[2][3] = k->bone; Body *o;
    if (v->action == ACTION_SWING || v->action == ACTION_THRUST) lunge = maxf(0, swing_curve(t, 0.08f, 0.2f, 0.5f)); if (v->action == ACTION_LEAP) { F32 j = 1 - stepf(0.1f, 0.5f, t); m = m34_turn_x(m34_move(m, 0, 0.7f * j, 0), -0.4f * j); }
    if (v->cast > 0) crouch = clampf(v->cast * 3, 0, 1);
    if (v->dead > 0) { F32 j = clampf(v->dead / 0.5f, 0, 1); j *= j; m = m34_turn_z(m34_move(m, 0, 0.16f * k->span[1] * j, 0), 1.45f * j); }
    if (!(o = body_put(s, art, &m, k->span[2], c))) return m34_point(&m, 0, 1, 0);
    m = m34_move(m, 0, fabsf(cs) * 0.07f * run + 0.03f * v->air - 0.08f * crouch, 0.15f * lunge);
    body = m34_turn_x(m34_about(m, B[0][0]), 0.08f * sn * run - 0.16f * lunge + 0.05f * crouch); o->bone[0] = m34_back(body, B[0][0]);
    q = m34_turn_x(m34_about(o->bone[0], B[1][0]), -0.14f * cs * run * (run > 0.7f ? 1 : 0.3f) + 0.008f * sinf(v->time * 2 + v->seed)); q = m34_turn_y(q, 0.05f * sn * run); o->bone[1] = m34_back(q, B[1][0]);
    q = m34_turn_y(m34_turn_x(m34_about(o->bone[1], B[2][0]), 0.10f * sn * run - 0.30f * lunge + 0.25f * crouch + 0.04f * sinf(v->time * 1.1f + v->seed)), 0.22f * sinf(v->time * 0.5f + v->seed) * (v->fight ? 0 : 1)); o->bone[2] = m34_back(q, B[2][0]);
    q = m34_turn_x(m34_about(o->bone[2], B[3][0]), 0.35f * lunge - 0.06f * sn * run - 0.12f * crouch); o->bone[3] = m34_back(q, B[3][0]);
    q = m34_turn_y(m34_turn_x(m34_about(o->bone[0], B[4][0]), 0.10f * sinf(v->time * 1.7f + v->seed) + 0.25f * run), 0.25f * sinf(v->time * 2.2f + v->seed)); o->bone[4] = m34_back(q, B[4][0]);
    q = m34_turn_y(m34_about(o->bone[4], B[5][0]), 0.40f * sinf(v->time * 2.2f + v->seed - 0.8f)); o->bone[5] = m34_back(q, B[5][0]);
    for (i = 0; i < 4u; i++)
    {   /* first the fore legs, +x before -x, then the hind legs; a trot goes crosswise, a gallop in pairs */
        int hind = i > 1u; F32 at = v->phase + (i == 1u || i == 2u ? PI_F : 0) * gallop + (hind && run > 0.7f ? PI_F * 0.9f : 0), swing = sinf(at) * 0.62f * minf(run * 1.2f, 1), lift = maxf(0, cosf(at)) * minf(run * 1.3f, 1); U32 upper = 6u + i + (hind ? 2u : 0u), lower = upper + 2u;
        q = m34_turn_x(m34_about(o->bone[hind ? 0 : 1], B[upper][0]), -swing - 0.35f * crouch * (hind ? -0.6f : 1) + (v->dead > 0 ? (hind ? -0.3f : 0.3f) * minf(1, v->dead * 3) : 0) - 0.4f * lunge * !hind); o->bone[upper] = m34_back(q, B[upper][0]);
        q = m34_turn_x(m34_about(o->bone[upper], B[lower][0]), (hind ? 0.55f : 0.9f) * lift + 0.3f * crouch * (hind ? -1 : 1)); o->bone[lower] = m34_back(q, B[lower][0]);
    }
    { Vector3 top = m34_point(&o->bone[3], B[3][0][0], B[3][0][1] + 0.18f * k->span[1], B[3][0][2]); if (look == 5) put_art(s, ART_lantern, m34_move(m34_move(o->bone[2], (B[2][0][0] + B[2][1][0]) / 2, (B[2][0][1] + B[2][1][1]) / 2, (B[2][0][2] + B[2][1][2]) / 2), 0, -0.62f, 0.22f), 0.9f, tint(255, 255, 255), NULL, NULL, 0); return top; }
}

/* A walker on two legs, or a ghost, as sculpted: arms lifted by up, spread by out and bent by bend, all from the pose it has */
typedef struct { F32 lean, twist, nod, turn, up[2], out[2], bend[2], leg[2], knee[2]; } Stance;
static Body *stance_put(Stage *s, U32 art, M34 m, const Stance *p, Tint c)
{
    const Sculpt *k = &s->art->mesh[art][0]; const F32 (*B)[2][3] = k->bone; U32 i; M34 q; Body *o = body_put(s, art, &m, k->span[1], c); if (!o) return NULL;
    o->bone[0] = m34_back(m34_turn_x(m34_about(m, B[0][0]), p->lean * 0.3f), B[0][0]); q = m34_turn_x(m34_turn_y(m34_about(o->bone[0], B[1][0]), p->twist), p->lean * 0.7f); o->bone[1] = m34_back(q, B[1][0]);
    q = m34_turn_x(m34_turn_y(m34_about(o->bone[1], B[2][0]), p->turn - p->twist * 0.7f), p->nod - p->lean * 0.7f); o->bone[2] = m34_back(q, B[2][0]);
    for (i = 0; i < 2u; i++)
    {
        F32 side = i ? -1.0f : 1.0f; q = m34_turn_x(m34_turn_z(m34_about(o->bone[1], B[3u + i][0]), side * p->out[i]), -p->up[i]); o->bone[3u + i] = m34_back(q, B[3u + i][0]); q = m34_turn_x(m34_about(o->bone[3u + i], B[5u + i][0]), -p->bend[i]); o->bone[5u + i] = m34_back(q, B[5u + i][0]);
        q = m34_turn_x(m34_about(m, B[7u + i][0]), -p->leg[i]); o->bone[7u + i] = m34_back(q, B[7u + i][0]); q = m34_turn_x(m34_about(o->bone[7u + i], B[9u + i][0]), p->knee[i]); o->bone[9u + i] = m34_back(q, B[9u + i][0]); q = m34_turn_x(m34_about(o->bone[9u + i], B[11u + i][0]), clampf(p->leg[i] - p->knee[i], -0.6f, 0.5f) * 0.8f); o->bone[11u + i] = m34_back(q, B[11u + i][0]);
    }
    return o;
}

/* ---- things that hang in the air ---- */
static Vector3 floater_draw(Stage *s, M34 root, U32 look, Tint c, Tint a, Tint wash, const Moves *v)
{
    F32 bob = 0.12f * sinf(v->time * 1.7f + v->seed), t = v->action_time, push = v->action == ACTION_CAST || v->action == ACTION_SWING ? maxf(0, 1 - t / 0.35f) : 0, charge = clampf(v->cast * 2, 0, 1), gone = v->dead > 0 ? clampf(v->dead / 0.7f, 0, 1) : 0; U32 i; M34 m = m34_turn_x(m34_move(root, 0, 1.05f + bob - 0.9f * gone, 0.25f * push), 0.05f * v->speed), q; Vector3 top;
    if (look != 0 && look != 2)
    {
        static const U8 ARTS[6] = { 0, ART_choirless, 0, ART_hushling, ART_choirless, ART_knell }; U32 art = ARTS[look % 6u]; Stance p; F32 fade = 1 - gone * 0.75f; memset(&p, 0, sizeof p);
        p.lean = 0.05f * v->speed + 0.18f * push - 0.12f * charge + 0.5f * gone; p.twist = 0.06f * sinf(v->time * 0.9f + v->seed); p.nod = 0.06f * sinf(v->time * 1.3f + v->seed) - 0.25f * charge; p.turn = 0.15f * sinf(v->time * 0.5f + v->seed);
        for (i = 0; i < 2u; i++) { F32 w = sinf(v->time * 1.8f + (F32)i * 1.2f + v->seed); p.up[i] = 0.10f * w + 0.9f * charge + 0.7f * push - 0.5f * gone; p.out[i] = 0.06f * sinf(v->time * 1.3f + (F32)i) + 0.25f * charge; p.bend[i] = 0.10f * w - 0.2f * push; p.leg[i] = 0.10f * sinf(v->time * 1.5f + v->seed + (F32)i * 0.4f) - 0.05f * v->speed; p.knee[i] = 0.12f * sinf(v->time * 1.5f + v->seed - 0.9f) + 0.06f * v->speed; }
        m = m34_scale(m34_move(root, 0, 0.22f + bob - 0.2f * gone, 0.25f * push), fade, fade, fade); if (look == 4) m = m34_scale(m, 1.15f, 1.15f, 1.15f); stance_put(s, art, m, &p, wash); top = m34_point(&m, 0, s->art->mesh[art][0].span[1] + 0.2f, 0);
        if (look == 4) { M34 other = m34_scale(m34_turn_y(m34_move(m, 0.55f, 0.15f * sinf(v->time * 2), -0.35f), 0.3f), 0.8f, 0.8f, 0.8f); stance_put(s, art, other, &p, tint(255, 190, 170)); }       /* one voice, two bodies */
        return top;
    }
    m = m34_scale(m, 1 - gone * 0.8f, 1 - gone * 0.8f, 1 - gone * 0.8f);
    switch (look)
    {
    case 0:
        put(s, P_BALL, m, 0.2f + 0.02f * sinf(v->time * 7), 0.2f, 0.2f, a, 1); for (i = 0; i < 3u; i++) { q = m34_turn_z(m34_turn_y(m, v->time * (1.1f + 0.3f * (F32)i) + (F32)i * 2), 0.5f + 0.4f * (F32)i); put(s, P_RING, q, 0.34f + 0.07f * (F32)i, 0.4f, 0.34f + 0.07f * (F32)i, c, 0.75f); } q = m; for (i = 0; i < 4u; i++) { q = m34_turn_x(m34_move(q, 0.05f * sinf(v->time * 4 + (F32)i), -0.16f, -0.05f), 0.2f); put(s, P_BALL, q, 0.1f - 0.02f * (F32)i, 0.12f - 0.02f * (F32)i, 0.1f - 0.02f * (F32)i, c, 0.85f); } break;
    case 2:
        put(s, P_ROCKS, m34_turn_y(m, v->time), 0.24f, 0.24f, 0.24f, tint(74, 54, 52), 0); put(s, P_BALL, m, 0.215f, 0.215f, 0.215f, c, 1); for (i = 0; i < 6u; i++) { F32 k = v->time * 1.6f + (F32)i * 1.047f; put(s, P_ROCKS, m34_turn_y(m34_move(m, sinf(k) * (0.42f + 0.25f * charge), 0.14f * sinf(k * 2), cosf(k) * (0.42f + 0.25f * charge)), k), 0.09f, 0.08f, 0.08f, tint(84, 60, 56), 0); } for (i = 0; i < 2u; i++) put(s, P_BALL, m34_move(m, i ? 0.08f : -0.08f, 0.05f, 0.19f), 0.035f, 0.05f, 0.03f, tint(60, 20, 20), 0); break;
    default: break;
    }
    top = m34_point(&m, 0, 0.85f, 0);
    return top;
}

/* ---- big ones ---- */
static Vector3 giant_draw(Stage *s, M34 root, U32 look, Tint wash, const Moves *v)
{
    static const U8 ARTS[6] = { ART_briarback, ART_kiln, ART_hushmaw, ART_kiln, ART_glasswright, ART_warden }; U32 art = ARTS[look % 6u], i; F32 run = clampf(v->speed / 4.0f, 0, 1.2f), sn = sinf(v->phase * 0.8f), cs = cosf(v->phase * 0.8f), t = v->action_time; Stance p; M34 m = root; Body *o; const Sculpt *k = &s->art->mesh[art][0];
    memset(&p, 0, sizeof p); p.lean = 0.06f * run + 0.015f * sinf(v->time * 1.2f + v->seed); p.twist = 0.10f * sn * run; p.nod = 0.04f * sinf(v->time * 0.7f + v->seed); p.turn = 0.12f * sinf(v->time * 0.4f + v->seed) * (v->fight ? 0 : 1);
    for (i = 0; i < 2u; i++) { F32 w = i ? sn : -sn; p.up[i] = w * 0.45f * run + 0.03f * sinf(v->time * 1.2f + v->seed + (F32)i); p.leg[i] = -w * 0.5f * run; p.knee[i] = 0.55f * run * maxf(0, i ? cs : -cs); }
    if (v->action == ACTION_SWING) { F32 j = swing_curve(t, 0.14f, 0.28f, 0.7f); p.up[1] = 0.9f - 0.5f * j; p.out[1] = -0.35f * j + 0.15f; p.bend[1] = 0.2f - 0.3f * j; p.twist += 0.35f * j; p.lean += 0.14f * j; }
    if (v->action == ACTION_SLAM || v->cast > 0) { F32 up = v->cast > 0 ? clampf(v->cast * 2.2f, 0, 1) : 0, down = v->cast > 0 ? stepf(0.92f, 1.0f, v->cast) : v->action == ACTION_SLAM ? 1 - stepf(0.1f, 0.6f, t) : 0; for (i = 0; i < 2u; i++) { p.up[i] = mixf(mixf(p.up[i], 2.0f, up), 0.5f, down); p.bend[i] = mixf(0.35f * up, 0, down); } p.lean += -0.22f * up + 0.55f * down; }
    if (v->dead > 0) { F32 d = clampf(v->dead / 0.9f, 0, 1); d *= d; m = m34_turn_x(m34_move(m, 0, 0.25f * d, 0), 1.40f * d); p.up[0] = p.up[1] = 0.6f * d; }
    m = m34_move(m, 0, fabsf(cs) * 0.05f * run, 0); if (look == 5) s->shine = 0.2f; o = stance_put(s, art, m, &p, wash); s->shine = 0; if (!o) return m34_point(&m, 0, 2.4f, 0);
    return m34_point(&o->bone[2], k->bone[2][0][0], maxf(k->bone[2][0][1], k->bone[2][1][1]) + 0.35f, k->bone[2][0][2]);
}

/* ---- crabs and eels ---- */
static Vector3 crawler_draw(Stage *s, M34 root, U32 look, Tint wash, const Moves *v)
{
    F32 t = v->action_time, snap = v->action == ACTION_SWING ? maxf(0, swing_curve(t, 0.08f, 0.2f, 0.5f)) : 0, up = clampf(v->cast * 2, 0, 1), go = clampf(v->speed / 2, 0, 1); U32 i; M34 m = root, q; Vector3 top;
    if (look == 0)
    {   /* a crab is one hard piece: it rocks from side to side as it scuttles */
        if (v->dead > 0) { F32 d = clampf(v->dead / 0.5f, 0, 1); m = m34_turn_z(m34_move(m, 0, 0.75f * d, 0), 3.0f * d); }
        m = m34_turn_y(m34_turn_z(m34_turn_x(m34_move(m, 0, 0.05f * fabsf(sinf(v->phase * 2)) * go + 0.01f * sinf(v->time * 2 + v->seed), 0.3f * snap), -0.30f * up - 0.15f * snap), 0.07f * sinf(v->phase * 2) * go), 0.08f * sinf(v->phase) * go); put_art(s, ART_crab, m, 1, wash, NULL, NULL, 0);
        top = m34_point(&m, 0, 1.25f, 0); return top;
    }
    /* an eel that swims through mist */
    { const Sculpt *k = &s->art->mesh[ART_eel][0]; const F32 (*B)[2][3] = k->bone; F32 flat = v->dead > 0 ? 1 - clampf(v->dead / 0.5f, 0, 1) : 1; Body *o; m = m34_move(m, 0, (0.55f + 0.08f * sinf(v->time * 1.6f + v->seed) + 0.25f * up) * flat, 0.4f * snap); if (flat < 1) m = m34_turn_z(m, 1.3f * (1 - flat)); if (!(o = body_put(s, ART_eel, &m, k->span[2], wash))) return m34_point(&m, 0, 1, 0);
      q = m34_turn_y(m34_turn_x(m34_about(m, B[1][0]), -0.35f * up), 0.16f * sinf(v->time * 3.5f + v->seed)); o->bone[1] = m34_back(q, B[1][0]); q = m34_turn_x(m34_about(o->bone[1], B[0][1]), 0.10f * sinf(v->time * 2) + 0.3f * snap); o->bone[0] = m34_back(q, B[0][1]);
      for (i = 2; i < k->bones; i++) { q = m34_turn_y(m34_about(o->bone[i - 1u], B[i][0]), 0.30f * sinf(v->time * 3.5f - (F32)i * 0.75f + v->seed) * (0.4f + 0.6f * flat)); o->bone[i] = m34_back(q, B[i][0]); }
      top = m34_point(&o->bone[0], 0, 0.75f, B[0][0][2]); return top; }
}

/* ---- wings ---- */
static Vector3 moth_draw(Stage *s, M34 root, U32 look, Tint a, Tint wash, const Moves *v)
{
    F32 pace = look == 1 ? 6.0f : look == 2 ? 5.0f : 10.0f, at = v->time * pace + v->seed, t = v->action_time, dive = v->action == ACTION_SWING ? maxf(0, swing_curve(t, 0.1f, 0.22f, 0.5f)) : 0, up = clampf(v->cast * 2, 0, 1), fall = v->dead > 0 ? clampf(v->dead / 0.6f, 0, 1) : 0, beat = fall > 0 ? 0.8f : sinf(at), late = fall > 0 ? 0.4f : sinf(at - 0.9f); U32 i, art = look == 1 ? ART_gull : ART_moth; Body *o; const Sculpt *k = &s->art->mesh[art][0]; const F32 (*B)[2][3] = k->bone; M34 q;
    M34 m = m34_turn_x(m34_move(root, 0, (1.0f - 0.08f * beat + 0.08f * sinf(v->time * 1.4f)) * (1 - fall), 0.3f * dive), 0.12f + 0.5f * dive - 0.5f * up); if (!(o = body_put(s, art, &m, k->span[0], wash))) return m34_point(&m, 0, 1, 0);
    q = m34_turn_x(m34_about(m, B[1][0]), -0.10f - 0.4f * dive + 0.06f * sinf(v->time * 1.3f)); o->bone[1] = m34_back(q, B[1][0]);
    for (i = 0; i < 2u; i++) { F32 side = i ? -1.0f : 1.0f; q = m34_turn_z(m34_about(m, B[2u + i][0]), side * (0.08f + 0.62f * beat)); o->bone[2u + i] = m34_back(q, B[2u + i][0]); q = m34_turn_z(m34_about(o->bone[2u + i], B[4u + i][0]), side * 0.50f * late); o->bone[4u + i] = m34_back(q, B[4u + i][0]); }
    q = m34_turn_x(m34_about(m, B[6][0]), 0.15f * late); o->bone[6] = m34_back(q, B[6][0]);
    if (look == 2) for (i = 0; i < 5u; i++) { M34 l = m34_turn_z(m34_move(m, -0.30f + 0.15f * (F32)i, 0.28f, -0.25f), 0.1f * sinf(v->time * 2 + (F32)i)); F32 low = 0.45f + 0.10f * (F32)(i & 1u); put(s, P_LIMB, l, 0.008f, low, 0.008f, tint(60, 50, 60), 0); put_art(s, ART_lantern, m34_move(l, 0, -low - 0.40f, 0), 1, a, NULL, NULL, 0.2f); }
    return m34_point(&m, 0, k->span[1] + 0.25f, 0.2f);
}

/* Those who share a sculpted body are washed in other colours */
static Tint mob_wash(U32 type) { const MobInfo *q = &MOBS[type]; int other = (q->rig == RIG_QUAD && q->look == 4) || (q->rig == RIG_GIANT && q->look == 1) || (q->rig == RIG_FLOATER && q->look == 4) || (q->rig == RIG_MOTH && q->look == 2); return tint_mix(tint(255, 255, 255), tint_of(q->color), other ? 0.35f : 0.0f); }
static Vector3 creature_draw(Stage *s, M34 root, const MobInfo *q, Tint c, Tint a, Tint wash, const Moves *v)
{
    switch (q->rig)
    {
    case RIG_QUAD: return quad_draw(s, root, q->look, wash, v);
    case RIG_FLOATER: return floater_draw(s, root, q->look, c, a, wash, v);
    case RIG_GIANT: return giant_draw(s, root, q->look, wash, v);
    case RIG_CRAWLER: return crawler_draw(s, root, q->look, wash, v);
    case RIG_MOTH: return moth_draw(s, root, q->look, a, wash, v);
    default: { Outfit o = outfit_mob((U32)(q - MOBS)); if (wash.r != 255 || wash.g != 255 || wash.b != 255) { o.wash = wash; o.main = c; } return biped_draw(s, root, &o, v); }
    }
}
static Vector3 mob_draw(Stage *s, M34 root, U32 type, const Moves *v) { const MobInfo *q = &MOBS[type]; return creature_draw(s, root, q, tint_of(q->color), tint_of(q->accent), mob_wash(type), v); }

/* ---- lamplings: the shapes of others, small, in their own colours, with a light of their own ---- */
static Vector3 lampling_put(Stage *s, M34 root, U32 kind, const Moves *v)
{
    const LamplingInfo *l = &LAMPLINGS[kind]; Tint c = tint_of(l->color);
    return creature_draw(s, m34_scale(root, l->size, l->size, l->size), &MOBS[l->mob], c, tint_of(l->accent), tint_mix(tint(255, 255, 255), c, 0.45f), v);
}

#if defined(LR_CHEATS)
/* for looking at everybody: a row of heroes, townsfolk or creatures, all doing the same */
static U32 parade, parade_action; static F32 parade_speed;
static void parade_put(Stage *s, F32 x, F32 y, F32 z, F32 time)
{
    U32 i, n = parade == 1u ? 12u : parade == 2u ? 14u : 11u; for (i = 0; i < n; i++)
    {
        Moves m; M34 root = m34_turn_y(m34_move(m34_one(), x + ((F32)i - (F32)(n - 1u) / 2) * (parade < 3u ? 1.5f : 2.7f), y, z), PI_F + (parade < 3u ? 0.0f : 0.6f)); memset(&m, 0, sizeof m); m.time = time + (F32)i; m.seed = (F32)i; m.speed = parade_speed; m.phase = time * 9 + (F32)i; m.action = parade_action; m.action_time = 0.2f; m.fight = parade_action != 0; if (parade_action >= 100u) { m.action = 0; m.fight = 0; m.dead = parade_action == 100u ? 1.0f : 0.0f; m.roll = parade_action == 101u ? 0.4f : 0.0f; m.swim = parade_action == 102u ? 1.0f : 0.0f; }     /* 100 fallen, 101 rolling, 102 swimming */
        if (parade == 1u) { U8 look[4]; Outfit o; look[0] = (U8)i; look[1] = (U8)(i % 4u | (i & 1u) << 2 | (i > 3u ? 8u : 0u)); look[2] = (U8)(i * 3u); look[3] = (U8)(i > 7u ? i : 0u); o = outfit_player(i % 4u, look, i > 7u ? 4 : 0, i > 7u ? 4 : 0); biped_draw(s, root, &o, &m); }
        else if (parade == 2u) { Outfit o = outfit_person(i % PERSON_COUNT); biped_draw(s, root, &o, &m); }
        else if ((parade - 3u) * n + i < MOB_COUNT) mob_draw(s, root, (parade - 3u) * n + i, &m);
    }
}
#endif
