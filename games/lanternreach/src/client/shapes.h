/* shapes.h - every solid thing in the game, built from numbers at the start: trees, houses,
   the parts of people and creatures. A Build collects triangles under a transform. */

typedef struct { Vert *v; U32 count, capacity; M34 m; U8 color[4]; U32 seed; F32 vary; } Build;

static void b_begin(Build *b, U32 capacity) { b->v = malloc(capacity * sizeof(Vert)); b->capacity = capacity; b->count = 0; b->m = m34_one(); b->color[0] = b->color[1] = b->color[2] = 200; b->color[3] = A_PLAIN; b->seed = 1; b->vary = 0; }
static void b_color(Build *b, U32 r, U32 g, U32 bl) { b->color[0] = (U8)r; b->color[1] = (U8)g; b->color[2] = (U8)bl; b->color[3] = A_PLAIN; }
static void b_glow(Build *b, U32 r, U32 g, U32 bl, F32 amount) { b_color(b, r, g, bl); b->color[3] = (U8)(A_PLAIN - (U32)(amount * 127.0f)); }
static void b_sway(Build *b, F32 amount) { b->color[3] = (U8)(A_PLAIN + (U32)(clampf(amount, 0, 1) * 127.0f)); }

static void b_vert(Build *b, Vector3 p, Vector3 n, F32 shade)
{
    Vert *v; Vector3 q; F32 length, nx, ny, nz; const F32 *a = b->m.a; U32 i;
    if (b->count == b->capacity) { b->capacity *= 2u; b->v = realloc(b->v, b->capacity * sizeof(Vert)); }
    v = &b->v[b->count++]; q = m34_point(&b->m, p.x, p.y, p.z);
    v->x = q.x; v->y = q.y; v->z = q.z;
    nx = a[0] * n.x + a[1] * n.y + a[2] * n.z; ny = a[4] * n.x + a[5] * n.y + a[6] * n.z; nz = a[8] * n.x + a[9] * n.y + a[10] * n.z;
    length = sqrtf(nx * nx + ny * ny + nz * nz) + 1e-9f;
    v->n[0] = (signed char)(nx / length * 127); v->n[1] = (signed char)(ny / length * 127); v->n[2] = (signed char)(nz / length * 127); v->n[3] = 0;
    for (i = 0; i < 3u; i++) v->c[i] = (U8)clampf((F32)b->color[i] * shade, 0, 255);
    v->c[3] = b->color[3];
}
static Vector3 v3(F32 x, F32 y, F32 z) { Vector3 v; v.x = x; v.y = y; v.z = z; return v; }
static Vector3 v3_cross(Vector3 a, Vector3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static Vector3 v3_sub(Vector3 a, Vector3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static Vector3 v3_mix(Vector3 a, Vector3 b, F32 t) { return v3(mixf(a.x, b.x, t), mixf(a.y, b.y, t), mixf(a.z, b.z, t)); }
static Vector3 v3_unit(Vector3 a) { F32 l = sqrtf(a.x * a.x + a.y * a.y + a.z * a.z) + 1e-9f; return v3(a.x / l, a.y / l, a.z / l); }

static void b_tri(Build *b, Vector3 p, Vector3 q, Vector3 r)
{   /* one flat facet, each a little different in tone */
    Vector3 n = v3_cross(v3_sub(q, p), v3_sub(r, p)); F32 s = 1.0f + b->vary * (rng01(&b->seed) - 0.5f) * 2.0f;
    b_vert(b, p, n, s); b_vert(b, q, n, s); b_vert(b, r, n, s);
}
static void b_quad(Build *b, Vector3 p, Vector3 q, Vector3 r, Vector3 s) { b_tri(b, p, q, r); b_tri(b, p, r, s); }

/* Box around the origin with its foot at y = 0; top may be narrower than the bottom. */
static void b_taper(Build *b, F32 w, F32 h, F32 d, F32 top_w, F32 top_d)
{
    Vector3 p[8]; U32 i;
    for (i = 0; i < 8u; i++) { F32 sx = (i & 1u) ^ (i >> 1 & 1u) ? 0.5f : -0.5f, sz = i & 2u ? 0.5f : -0.5f; int up = (i & 4u) != 0; p[i] = v3(sx * (up ? top_w : w), up ? h : 0, sz * (up ? top_d : d)); }
    b_quad(b, p[1], p[0], p[4], p[5]); b_quad(b, p[2], p[1], p[5], p[6]); b_quad(b, p[3], p[2], p[6], p[7]); b_quad(b, p[0], p[3], p[7], p[4]);
    b_quad(b, p[5], p[4], p[7], p[6]); b_quad(b, p[0], p[1], p[2], p[3]);
}
static void b_box(Build *b, F32 w, F32 h, F32 d) { b_taper(b, w, h, d, w, d); }
static void b_box_at(Build *b, F32 x, F32 y, F32 z, F32 w, F32 h, F32 d) { M34 keep = b->m; b->m = m34_move(b->m, x, y, z); b_box(b, w, h, d); b->m = keep; }

/* Turns a profile of (radius, height) pairs around the y axis. */
static void b_lathe(Build *b, const F32 (*profile)[2], U32 count, U32 sides, int smooth)
{
    U32 i, k;
    for (i = 0; i + 1u < count; i++) for (k = 0; k < sides; k++)
    {
        F32 a0 = TAU_F * (F32)k / (F32)sides, a1 = TAU_F * (F32)(k + 1u) / (F32)sides, r0 = profile[i][0], r1 = profile[i + 1u][0], y0 = profile[i][1], y1 = profile[i + 1u][1];
        Vector3 p0 = v3(sinf(a0) * r0, y0, cosf(a0) * r0), p1 = v3(sinf(a1) * r0, y0, cosf(a1) * r0), p2 = v3(sinf(a1) * r1, y1, cosf(a1) * r1), p3 = v3(sinf(a0) * r1, y1, cosf(a0) * r1);
        if (smooth)
        {
            Vector3 n0, n1, n2, n3; F32 lo_r = i ? profile[i - 1u][0] : r0, lo_y = i ? profile[i - 1u][1] : y0, hi_r = i + 2u < count ? profile[i + 2u][0] : r1, hi_y = i + 2u < count ? profile[i + 2u][1] : y1;
            F32 dr0 = r1 - lo_r, dy0 = y1 - lo_y, dr1 = hi_r - r0, dy1 = hi_y - y0, l0 = sqrtf(dr0 * dr0 + dy0 * dy0) + 1e-6f, l1 = sqrtf(dr1 * dr1 + dy1 * dy1) + 1e-6f;
            n0 = v3(sinf(a0) * dy0 / l0, -dr0 / l0, cosf(a0) * dy0 / l0); n1 = v3(sinf(a1) * dy0 / l0, -dr0 / l0, cosf(a1) * dy0 / l0);
            n2 = v3(sinf(a1) * dy1 / l1, -dr1 / l1, cosf(a1) * dy1 / l1); n3 = v3(sinf(a0) * dy1 / l1, -dr1 / l1, cosf(a0) * dy1 / l1);
            if (r0 > 1e-4f) { b_vert(b, p0, n0, 1); b_vert(b, p1, n1, 1); b_vert(b, p2, n2, 1); }
            if (r1 > 1e-4f) { b_vert(b, p0, n0, 1); b_vert(b, p2, n2, 1); b_vert(b, p3, n3, 1); }
        }
        else { if (r0 > 1e-4f) b_tri(b, p0, p1, p2); if (r1 > 1e-4f) b_tri(b, p0, p2, p3); }
    }
}
/* A tapered round stick from one point to another. */
static void b_stick(Build *b, Vector3 p, Vector3 q, F32 r0, F32 r1, U32 sides)
{
    Vector3 up = v3_unit(v3_sub(q, p)), side = v3_unit(v3_cross(up, fabsf(up.y) < 0.9f ? v3(0, 1, 0) : v3(1, 0, 0))), other = v3_cross(side, up); U32 k;
    for (k = 0; k < sides; k++)
    {
        F32 a0 = TAU_F * (F32)k / (F32)sides, a1 = TAU_F * (F32)(k + 1u) / (F32)sides;
        Vector3 d0 = v3(other.x * cosf(a0) + side.x * sinf(a0), other.y * cosf(a0) + side.y * sinf(a0), other.z * cosf(a0) + side.z * sinf(a0)), d1 = v3(other.x * cosf(a1) + side.x * sinf(a1), other.y * cosf(a1) + side.y * sinf(a1), other.z * cosf(a1) + side.z * sinf(a1));
        Vector3 a = v3(p.x + d0.x * r0, p.y + d0.y * r0, p.z + d0.z * r0), c = v3(p.x + d1.x * r0, p.y + d1.y * r0, p.z + d1.z * r0), e = v3(q.x + d1.x * r1, q.y + d1.y * r1, q.z + d1.z * r1), f = v3(q.x + d0.x * r1, q.y + d0.y * r1, q.z + d0.z * r1);
        b_vert(b, a, d0, 1); b_vert(b, c, d1, 1); b_vert(b, e, d1, 1); b_vert(b, a, d0, 1); b_vert(b, e, d1, 1); b_vert(b, f, d0, 1);
    }
}
/* A ball, dented by noise. detail: rings. */
static void b_ball(Build *b, F32 rx, F32 ry, F32 rz, U32 detail, F32 dents, int smooth)
{
    U32 rings = detail, sides = detail * 2u, i, k, seed = b->seed * 7u + 3u;
    for (i = 0; i < rings; i++) for (k = 0; k < sides; k++)
    {
        Vector3 p[4]; U32 q; static const U32 di[4] = { 1, 1, 0, 0 }, dk[4] = { 0, 1, 1, 0 };
        for (q = 0; q < 4u; q++)
        {
            U32 ring = i + di[q], side = (k + dk[q]) % sides; F32 t = PI_F * (F32)ring / (F32)rings, a = TAU_F * (F32)side / (F32)sides, dent;
            if (ring == 0 || ring == rings) side = 0;
            dent = 1.0f + dents * (hash01(hash3(ring, side, seed)) - 0.5f) * 2.0f;
            p[q] = v3(sinf(t) * sinf(a) * rx * dent, cosf(t) * ry * dent, sinf(t) * cosf(a) * rz * dent);
        }
        if (smooth)
        {
            Vector3 n[4]; for (q = 0; q < 4u; q++) n[q] = v3(p[q].x / (rx * rx), p[q].y / (ry * ry), p[q].z / (rz * rz));
            if (i + 1u < rings) { b_vert(b, p[0], n[0], 1); b_vert(b, p[1], n[1], 1); b_vert(b, p[2], n[2], 1); }
            if (i) { b_vert(b, p[0], n[0], 1); b_vert(b, p[2], n[2], 1); b_vert(b, p[3], n[3], 1); }
        }
        else { if (i + 1u < rings) b_tri(b, p[0], p[1], p[2]); if (i) b_tri(b, p[0], p[2], p[3]); }
    }
    b->seed++;
}
static void b_ball_at(Build *b, F32 x, F32 y, F32 z, F32 r, U32 detail, F32 dents, int smooth) { M34 keep = b->m; b->m = m34_move(b->m, x, y, z); b_ball(b, r, r, r, detail, dents, smooth); b->m = keep; }
static void b_cone(Build *b, F32 r, F32 h, U32 sides, int smooth) { F32 p[3][2]; p[0][0] = 0; p[0][1] = 0; p[1][0] = r; p[1][1] = 0; p[2][0] = 0; p[2][1] = h; b_lathe(b, p, 3, sides, 0); (void)smooth; }
/* Both sides of a leaf: a bent diamond from the origin out along +z. */
static void b_leaf(Build *b, F32 length, F32 width, F32 droop)
{
    Vector3 a = v3(0, 0, 0), l = v3(-width, -droop * 0.3f, length * 0.45f), r = v3(width, -droop * 0.3f, length * 0.45f), t = v3(0, -droop, length), m = v3(0, -droop * 0.2f + width * 0.35f, length * 0.45f);
    b_tri(b, a, m, l); b_tri(b, l, m, t); b_tri(b, a, r, m); b_tri(b, m, r, t);
}
/* Darkens the part between y0 and y1 of what was added since `from`: light does not reach everywhere. */
static void b_shade(Build *b, U32 from, F32 y0, F32 y1, F32 low, F32 high)
{
    U32 i, k;
    for (i = from; i < b->count; i++) { F32 s = mixf(low, high, stepf(y0, y1, b->v[i].y)); if (b->v[i].c[3] < A_PLAIN) continue; for (k = 0; k < 3u; k++) b->v[i].c[k] = (U8)clampf((F32)b->v[i].c[k] * s, 0, 255); }
}
static void b_sway_by_height(Build *b, U32 from, F32 y0, F32 y1, F32 amount) { U32 i; for (i = from; i < b->count; i++) if (b->v[i].c[3] >= A_PLAIN) b->v[i].c[3] = (U8)(A_PLAIN + (U32)(127.0f * amount * stepf(y0, y1, b->v[i].y))); }

/* ---- small pieces used in many places ---- */
static void b_lantern(Build *b, F32 size)
{   /* hangs from the origin */
    M34 keep = b->m; b->m = m34_scale(b->m, size, size, size);
    b_color(b, 58, 50, 48); { F32 p[5][2] = { { 0, 0.02f }, { 0.05f, 0 }, { 0.2f, -0.12f }, { 0.22f, -0.16f }, { 0, -0.17f } }; b_lathe(b, p, 5, 6, 0); }
    b_glow(b, 255, 190, 96, 1.0f); { F32 p[4][2] = { { 0.13f, -0.17f }, { 0.16f, -0.3f }, { 0.12f, -0.45f }, { 0, -0.45f } }; b_lathe(b, p, 4, 6, 0); }
    b_color(b, 58, 50, 48); { F32 p[4][2] = { { 0.0f, -0.44f }, { 0.17f, -0.45f }, { 0.13f, -0.52f }, { 0, -0.53f } }; b_lathe(b, p, 4, 6, 0); }
    { U32 k; for (k = 0; k < 6u; k++) { F32 a = TAU_F * ((F32)k + 0.0f) / 6.0f; b_stick(b, v3(sinf(a) * 0.17f, -0.16f, cosf(a) * 0.17f), v3(sinf(a) * 0.15f, -0.46f, cosf(a) * 0.15f), 0.014f, 0.014f, 3); } }
    b->m = keep;
}
static void b_crystal(Build *b, F32 r, F32 h, F32 lean, F32 yaw)
{
    M34 keep = b->m; F32 p[4][2]; b->m = m34_turn_x(m34_turn_y(b->m, yaw), lean);
    p[0][0] = r * 0.75f; p[0][1] = -0.3f; p[1][0] = r; p[1][1] = h * 0.7f; p[2][0] = r * 0.55f; p[2][1] = h * 0.88f; p[3][0] = 0; p[3][1] = h;
    b_lathe(b, p, 4, 6, 0); b->m = keep;
}

static void shape_pine(Build *b, int far)
{
    U32 i, k, sides = far ? 5u : 8u, layers = far ? 3u : 5u;
    b_color(b, 92, 66, 52); b_stick(b, v3(0, -0.4f, 0), v3(0, 3.2f, 0), 0.32f, 0.18f, far ? 4 : 6);
    b->vary = 0.12f;
    for (i = 0; i < layers; i++)
    {
        F32 t = (F32)i / (F32)layers, y = 1.5f + t * 6.0f, r = 2.35f * (1.0f - t * 0.82f), h = 2.5f - t * 0.7f;
        b_color(b, 58 + 20 * i, 96 + 12 * i, 74 + 6 * i);
        for (k = 0; k < sides; k++)
        {   /* skirts of branches, long and short in turn */
            F32 a0 = TAU_F * ((F32)k + (F32)i * 0.4f) / (F32)sides, a1 = TAU_F * ((F32)k + 1.0f + (F32)i * 0.4f) / (F32)sides, am = (a0 + a1) * 0.5f, dip = 0.35f + 0.25f * hash01(hash3(i, k, 5));
            Vector3 top = v3(0, y + h, 0), p0 = v3(sinf(a0) * r * 0.78f, y + 0.12f, cosf(a0) * r * 0.78f), p1 = v3(sinf(a1) * r * 0.78f, y + 0.12f, cosf(a1) * r * 0.78f), tip = v3(sinf(am) * r * 1.12f, y - dip, cosf(am) * r * 1.12f), in = v3(0, y + 0.35f, 0);
            b_tri(b, top, p0, tip); b_tri(b, top, tip, p1); if (!far) { b_tri(b, in, tip, p0); b_tri(b, in, p1, tip); }
        }
    }
    b->vary = 0; b_shade(b, 0, 0.5f, 6.5f, 0.72f, 1.12f); b_sway_by_height(b, 0, 2, 9, 0.35f);
}
static void shape_birch(Build *b, int far)
{
    static const F32 crown[6][4] = { { 0, 5.4f, 0, 1.75f }, { 1.2f, 4.4f, 0.4f, 1.3f }, { -1.0f, 4.7f, 0.7f, 1.25f }, { 0.2f, 4.2f, -1.2f, 1.35f }, { 0.1f, 6.7f, 0.2f, 1.2f }, { -0.7f, 3.9f, -0.5f, 0.95f } }; U32 i;
    b_color(b, 214, 206, 196); b_stick(b, v3(0, -0.4f, 0), v3(0.15f, 2.6f, 0.05f), 0.2f, 0.15f, far ? 4 : 7); b_stick(b, v3(0.15f, 2.6f, 0.05f), v3(0, 5.0f, 0), 0.15f, 0.08f, far ? 4 : 6);
    if (!far) { b_color(b, 70, 60, 58); for (i = 0; i < 7u; i++) { F32 a = (F32)i * 2.1f; b_box_at(b, 0.04f * (F32)i / 3 + sinf(a) * 0.15f, 0.4f + 0.34f * (F32)i, cosf(a) * 0.15f, 0.14f, 0.05f, 0.14f); } b_color(b, 190, 180, 170); b_stick(b, v3(0.1f, 2.4f, 0), v3(1.1f, 4.0f, 0.4f), 0.08f, 0.03f, 4); b_stick(b, v3(0.1f, 2.7f, 0), v3(-0.9f, 4.3f, 0.6f), 0.07f, 0.03f, 4); }
    b->vary = 0.13f;
    for (i = 0; i < (far ? 3u : 6u); i++) { b_color(b, 226 - 9 * i, 160 - 12 * i, 72 - 2 * i); b_ball_at(b, crown[i][0], crown[i][1], crown[i][2], crown[i][3] * (far ? 1.2f : 1.0f), far ? 3 : 5, 0.16f, 0); }
    b->vary = 0; b_shade(b, 0, 2.6f, 7.0f, 0.74f, 1.12f); b_sway_by_height(b, 0, 2, 8, 0.5f);
}
static void shape_bush(Build *b)
{
    U32 i; b->vary = 0.14f;
    for (i = 0; i < 5u; i++) { F32 a = (F32)i * 1.26f; b_color(b, i & 1u ? 126 : 92, i & 1u ? 92 : 104, i & 1u ? 134 : 82); b_ball_at(b, sinf(a) * 0.55f, 0.3f + 0.1f * (F32)(i % 3u), cosf(a) * 0.55f, 0.5f, 4, 0.2f, 0); }
    b_color(b, 168, 118, 172); for (i = 0; i < 14u; i++) { F32 a = (F32)i * 2.4f, r = 0.25f + 0.045f * (F32)i; b_ball_at(b, sinf(a) * r, 0.78f - r * 0.35f, cosf(a) * r, 0.09f, 2, 0, 0); }
    b->vary = 0; b_shade(b, 0, 0, 0.7f, 0.6f, 1.1f); b_sway_by_height(b, 0, 0.1f, 1.2f, 0.15f);
}
static void shape_rock(Build *b, U32 r, U32 g, U32 bl)
{
    M34 keep = b->m; b->vary = 0.08f; b_color(b, r, g, bl);
    b->m = m34_move(b->m, 0, 0.35f, 0); b->seed = 11; b_ball(b, 1.25f, 0.95f, 1.0f, 5, 0.17f, 0); b->m = m34_move(keep, 1.0f, 0.1f, 0.55f); b_ball(b, 0.6f, 0.45f, 0.55f, 4, 0.18f, 0); b->m = keep;
    b->vary = 0; b_shade(b, 0, -0.3f, 0.9f, 0.62f, 1.1f);
}
static void shape_thistle(Build *b, int far, F32 height)
{   /* a thistle as tall as a tree: ribbed stalk, saw leaves, a bulb with a burning crown */
    U32 i, k, sides = far ? 4u : 7u; F32 bend = height * 0.05f; M34 keep = b->m; Vector3 head = v3(bend * 1.6f, height, 0);
    b_color(b, 88, 116, 104); b_stick(b, v3(0, -0.4f, 0), v3(bend, height * 0.5f, 0.1f), height * 0.045f, height * 0.032f, sides); b_stick(b, v3(bend, height * 0.5f, 0.1f), head, height * 0.032f, height * 0.022f, sides);
    b->vary = 0.12f;
    for (i = 0; i < (far ? 5u : 11u); i++)
    {
        F32 t = (F32)i / (far ? 5.0f : 11.0f), a = (F32)i * 2.4f, y = height * (0.08f + 0.68f * t), length = height * (0.36f - 0.22f * t);
        b->m = m34_turn_x(m34_turn_y(m34_move(keep, bend * minf(1, y / height * 2), y, 0), a), -0.55f - 0.3f * t);
        b_color(b, 72 + (U32)(30 * t), 122 + (U32)(20 * t), 106); b_leaf(b, length, length * 0.13f, length * 0.42f);
        if (!far) for (k = 0; k < 3u; k++) { M34 at = b->m; b->m = m34_turn_y(m34_move(at, 0, -length * 0.05f * (F32)k, length * (0.25f + 0.2f * (F32)k)), k & 1u ? 0.9f : -0.9f); b_leaf(b, length * 0.26f, length * 0.05f, length * 0.1f); b->m = at; }
    }
    b->m = m34_move(keep, head.x, head.y, head.z);
    { F32 r = height * 0.088f, p[6][2]; p[0][0] = r * 0.3f; p[0][1] = -r * 0.3f; p[1][0] = r * 0.95f; p[1][1] = r * 0.4f; p[2][0] = r * 1.05f; p[2][1] = r * 0.9f; p[3][0] = r * 0.8f; p[3][1] = r * 1.6f; p[4][0] = r * 0.55f; p[4][1] = r * 1.85f; p[5][0] = 0; p[5][1] = r * 1.9f;
      b_color(b, 96, 134, 112); b_lathe(b, p, 6, far ? 6 : 10, 0);
      if (!far) for (i = 0; i < 26u; i++) { F32 a = (F32)i * 2.4f, y = r * (0.2f + 0.055f * (F32)i), out = r * (i < 13u ? 0.98f : 1.08f - 0.02f * (F32)i); b_stick(b, v3(sinf(a) * out * 0.8f, y, cosf(a) * out * 0.8f), v3(sinf(a) * out * 1.6f, y + r * 0.22f, cosf(a) * out * 1.6f), r * 0.06f, 0, 3); }
      for (i = 0; i < (far ? 7u : 22u); i++) { F32 a = (F32)i * 2.4f, q = r * 0.75f * sqrtf((F32)i / 22.0f + 0.05f), tall = r * (1.9f - 0.5f * q / r); b_glow(b, 214 + (i % 3u) * 14, 92 + (i % 4u) * 22, 214, 0.55f); b_stick(b, v3(sinf(a) * q * 0.6f, r * 1.6f, cosf(a) * q * 0.6f), v3(sinf(a) * q * 2.0f, r * 1.6f + tall, cosf(a) * q * 2.0f), r * 0.13f, r * 0.02f, 3); } }
    b->m = keep; b->vary = 0; b_shade(b, 0, 0, height, 0.6f, 1.15f); b_sway_by_height(b, 0, height * 0.2f, height * 1.2f, height > 4 ? 0.75f : 0.4f);
}
static void shape_mushroom(Build *b)
{
    U32 i; static const F32 at[3][4] = { { 0, 0, 0, 1 }, { 0.8f, 0, 0.35f, 0.55f }, { -0.5f, 0, 0.6f, 0.42f } }; M34 keep = b->m;
    for (i = 0; i < 3u; i++)
    {
        F32 stem[4][2] = { { 0.24f, -0.2f }, { 0.17f, 0.5f }, { 0.13f, 1.2f }, { 0.2f, 1.5f } }, gills[3][2] = { { 0.18f, 1.42f }, { 0.6f, 1.34f }, { 0.98f, 1.36f } }, cap[5][2] = { { 1.0f, 1.36f }, { 0.94f, 1.62f }, { 0.68f, 1.95f }, { 0.32f, 2.12f }, { 0, 2.16f } }; U32 k;
        b->m = m34_scale(m34_turn_z(m34_move(keep, at[i][0], at[i][1], at[i][2]), i ? 0.15f - 0.25f * (F32)(i & 1u) : 0.04f), at[i][3], at[i][3], at[i][3]);
        b_color(b, 206, 198, 176); b_lathe(b, stem, 4, 8, 1); b_glow(b, 96, 228, 200, 0.7f); b_lathe(b, gills, 3, 12, 0); b_color(b, 74, 96, 128); b_lathe(b, cap, 5, 12, 1);
        b_glow(b, 130, 240, 216, 0.6f); for (k = 0; k < 7u; k++) { F32 a = (F32)k * 2.3f, r = 0.25f + 0.09f * (F32)k; b_ball_at(b, sinf(a) * r, 2.1f - r * r * 0.62f, cosf(a) * r, 0.075f, 3, 0, 1); }
    }
    b->m = keep; b_shade(b, 0, 0, 0.8f, 0.6f, 1.0f);
}
static void shape_crystals(Build *b, U32 count, F32 size)
{
    U32 i; b->vary = 0.16f;
    for (i = 0; i < count; i++) { F32 a = (F32)i * 2.4f, h = size * (i ? 1.0f - 0.55f * hash01(hash2(i, 3)) : 1.25f), out = i ? size * 0.22f : 0; M34 keep = b->m; b->m = m34_move(b->m, sinf(a) * out, 0, cosf(a) * out); if (i % 3u == 1u) b_glow(b, 150, 226, 236, 0.35f); else b_color(b, 142 + 10 * (i % 4u), 206, 216); b_crystal(b, size * 0.13f * (1.2f - 0.05f * (F32)i), h, i ? 0.22f + 0.1f * (F32)(i % 4u) : 0.05f, a); b->m = keep; }
    b->vary = 0; b_shade(b, 0, 0, size * 0.9f, 0.62f, 1.18f);
}
static void shape_rib(Build *b)
{
    U32 i, k; b_color(b, 222, 212, 192);
    for (i = 0; i < 3u; i++) for (k = 0; k < 7u; k++) { F32 z = 1.4f * ((F32)i - 1.0f), h = 1.0f - 0.18f * fabsf((F32)i - 1.0f), a0 = 0.05f + 0.33f * (F32)k, a1 = a0 + 0.35f; b_stick(b, v3(-1.5f + 1.9f * sinf(a0) * h, -0.3f + 4.2f * (1 - cosf(a0)) * 0.5f * h + 1.2f * sinf(a0) * h, z), v3(-1.5f + 1.9f * sinf(a1) * h, -0.3f + 4.2f * (1 - cosf(a1)) * 0.5f * h + 1.2f * sinf(a1) * h, z), 0.3f - 0.033f * (F32)k, 0.27f - 0.033f * (F32)k, 6); }
    b_shade(b, 0, 0, 2, 0.7f, 1.05f);
}
static void shape_reed(Build *b)
{
    U32 i;
    for (i = 0; i < 13u; i++) { F32 a = (F32)i * 2.4f, r = 0.07f * sqrtf((F32)i) * 2.0f, h = 1.6f + 0.9f * hash01(hash2(i, 5)); M34 keep = b->m; b->m = m34_turn_x(m34_turn_y(m34_move(b->m, sinf(a) * r, 0, cosf(a) * r), a), 0.12f); b_color(b, 128 + 5 * i, 142 + 2 * i, 92); b_stick(b, v3(0, -0.5f, 0), v3(0, h, 0.05f), 0.032f, 0.012f, 3); if (i % 3u == 0) { b_color(b, 104, 70, 50); b_stick(b, v3(0, h - 0.05f, 0.05f), v3(0, h + 0.42f, 0.06f), 0.06f, 0.05f, 5); } b->m = keep; }
    b_shade(b, 0, 0, 1.4f, 0.6f, 1.1f); b_sway_by_height(b, 0, 0.1f, 3, 0.9f);
}
static void shape_column(Build *b)
{
    F32 p[9][2] = { { 1.15f, -0.4f }, { 1.15f, 0.35f }, { 0.95f, 0.45f }, { 0.78f, 0.6f }, { 0.74f, 2.4f }, { 0.68f, 4.0f }, { 0.72f, 4.7f }, { 0.5f, 5.0f }, { 0, 4.8f } }; M34 keep = b->m;
    b->vary = 0.07f; b_color(b, 172, 170, 166); b_lathe(b, p, 9, 10, 0); b->m = m34_turn_z(m34_move(keep, 1.9f, 0.25f, 0.9f), 1.5f); { F32 q[4][2] = { { 0, -0.7f }, { 0.68f, -0.7f }, { 0.7f, 0.7f }, { 0, 0.72f } }; b_lathe(b, q, 4, 10, 0); } b->m = keep;
    b->vary = 0; b_shade(b, 0, 0, 3.2f, 0.62f, 1.08f);
}
static void shape_deadtree(Build *b)
{
    U32 i; b_color(b, 92, 80, 78); b_stick(b, v3(0, -0.4f, 0), v3(0.2f, 1.6f, 0.1f), 0.34f, 0.24f, 6); b_stick(b, v3(0.2f, 1.6f, 0.1f), v3(-0.15f, 3.4f, 0.2f), 0.24f, 0.14f, 6); b_stick(b, v3(-0.15f, 3.4f, 0.2f), v3(0.2f, 5.2f, 0), 0.14f, 0.03f, 5);
    for (i = 0; i < 7u; i++) { F32 a = (F32)i * 2.4f, y = 1.5f + 0.48f * (F32)i, l = 1.7f - 0.17f * (F32)i; Vector3 p = v3(0, y, 0.1f), q = v3(sinf(a) * l * 0.6f, y + l * 0.35f, cosf(a) * l * 0.6f), r = v3(sinf(a + 0.5f) * l * 1.05f, y + l * 0.95f, cosf(a + 0.5f) * l * 1.05f); b_stick(b, p, q, 0.11f, 0.07f, 4); b_stick(b, q, r, 0.07f, 0.01f, 4); b_stick(b, q, v3(sinf(a - 0.6f) * l * 1.1f, y + l * 0.6f, cosf(a - 0.6f) * l * 1.1f), 0.05f, 0.01f, 3); }
    b_shade(b, 0, 0, 4, 0.7f, 1.1f); b_sway_by_height(b, 0, 2, 6, 0.15f);
}
static void shape_slag(Build *b, int vent)
{
    U32 i; b->vary = 0.1f; b_color(b, 66, 58, 62);
    if (vent) { F32 p[5][2] = { { 1.5f, -0.3f }, { 1.05f, 0.5f }, { 0.7f, 1.1f }, { 0.52f, 1.05f }, { 0.45f, 0.75f } }; b_lathe(b, p, 5, 9, 0); b_glow(b, 255, 120, 36, 1); { F32 q[2][2] = { { 0.5f, 0.78f }, { 0, 0.82f } }; b_lathe(b, q, 2, 9, 0); } }
    else { b->m = m34_move(b->m, 0, 0.5f, 0); b->seed = 31; b_ball(b, 1.3f, 1.35f, 1.15f, 5, 0.2f, 0); b->m = m34_move(b->m, 0, -0.5f, 0); }
    for (i = 0; i < 9u; i++) { F32 a = (F32)i * 2.4f, y = 0.1f + 0.11f * (F32)i, r = vent ? 1.28f - 0.5f * y : 1.24f; b_glow(b, 255, 110 + 6 * i, 34, 0.9f); b_stick(b, v3(sinf(a) * r, y, cosf(a) * r), v3(sinf(a + 0.28f) * r * 1.0f, y + 0.3f, cosf(a + 0.28f) * r), 0.055f, 0.012f, 3); }
    b->vary = 0; b_shade(b, 0, -0.2f, 1.6f, 0.7f, 1.15f);
}
static void shape_lamppost(Build *b)
{
    F32 p[6][2] = { { 0.3f, -0.4f }, { 0.28f, 0.2f }, { 0.13f, 0.34f }, { 0.08f, 0.6f }, { 0.065f, 3.1f }, { 0, 3.35f } }; M34 keep = b->m;
    b_color(b, 66, 60, 62); b_lathe(b, p, 6, 7, 0); b_stick(b, v3(0, 2.85f, 0), v3(0, 3.15f, 0.55f), 0.04f, 0.03f, 4); b_stick(b, v3(0, 2.5f, 0), v3(0, 3.05f, 0.4f), 0.025f, 0.02f, 4); b_stick(b, v3(0, 3.15f, 0.55f), v3(0, 3.02f, 0.62f), 0.03f, 0.02f, 4);
    b->m = m34_move(keep, 0, 3.02f, 0.62f); b_lantern(b, 1.25f); b->m = keep;
}
static void shape_house(Build *b)
{   /* box 7.2 x 9.2; the door looks along +z */
    U32 i, k; const F32 w = 3.55f, d = 4.5f, eave = 3.1f, ridge = 6.9f;
    b->vary = 0.05f; b_color(b, 128, 120, 116); b_box_at(b, 0, -1.0f, 0, w * 2 + 0.3f, 1.55f, d * 2 + 0.3f);
    b_color(b, 206, 190, 162); b_box_at(b, 0, 0.5f, 0, w * 2, eave - 0.5f, d * 2);
    b_tri(b, v3(-w, eave, d), v3(w, eave, d), v3(0, ridge - 0.35f, d)); b_tri(b, v3(w, eave, -d), v3(-w, eave, -d), v3(0, ridge - 0.35f, -d));
    b_color(b, 92, 66, 52);         /* timber */
    for (i = 0; i < 2u; i++) for (k = 0; k < 4u; k++) { F32 z = i ? d + 0.03f : -d - 0.03f, x = -w + 0.1f + (F32)k * (w * 2 - 0.2f) / 3.0f; b_box_at(b, x, 0.45f, z, 0.24f, eave - 0.4f, 0.14f); }
    for (i = 0; i < 2u; i++) for (k = 0; k < 4u; k++) { F32 x = i ? w + 0.03f : -w - 0.03f, z = -d + 0.6f + (F32)k * (d * 2 - 1.2f) / 3.0f; b_box_at(b, x, 0.45f, z, 0.14f, eave - 0.4f, 0.24f); }
    for (i = 0; i < 2u; i++) { F32 z = i ? d + 0.04f : -d - 0.04f; b_box_at(b, 0, eave - 0.12f, z, w * 2 + 0.2f, 0.26f, 0.16f); b_stick(b, v3(-w * 0.55f, eave, z), v3(0, ridge - 0.9f, z), 0.1f, 0.1f, 4); b_stick(b, v3(w * 0.55f, eave, z), v3(0, ridge - 0.9f, z), 0.1f, 0.1f, 4); }
    for (i = 0; i < 2u; i++) b_box_at(b, i ? w + 0.04f : -w - 0.04f, eave - 0.12f, 0, 0.16f, 0.26f, d * 2);
    for (i = 0; i < 2u; i++) for (k = 0; k < 8u; k++)       /* shingles in strips, each a step lower */
    {
        F32 s = i ? 1.0f : -1.0f, t0 = (F32)k / 8.0f, t1 = (F32)(k + 1u) / 8.0f, x0 = s * mixf(0.0f, w + 0.75f, t0), x1 = s * mixf(0.0f, w + 0.75f, t1), y0 = mixf(ridge, eave - 0.55f, t0) + 0.10f, y1 = mixf(ridge, eave - 0.55f, t1), z = d + 0.55f; U32 q;
        for (q = 0; q < 6u; q++) { F32 za = -z + 2 * z * (F32)q / 6.0f, zb = -z + 2 * z * (F32)(q + 1u) / 6.0f, tone = 0.88f + 0.24f * hash01(hash3(k, q, i)); b_color(b, (U32)(132 * tone), (U32)(84 * tone), (U32)(76 * tone)); if (i) { b_quad(b, v3(x0, y0, za), v3(x0, y0, zb), v3(x1, y1 + 0.06f, zb), v3(x1, y1 + 0.06f, za)); b_quad(b, v3(x1, y1 + 0.06f, za), v3(x1, y1 + 0.06f, zb), v3(x1, y1 - 0.08f, zb), v3(x1, y1 - 0.08f, za)); } else { b_quad(b, v3(x0, y0, zb), v3(x0, y0, za), v3(x1, y1 + 0.06f, za), v3(x1, y1 + 0.06f, zb)); b_quad(b, v3(x1, y1 + 0.06f, zb), v3(x1, y1 + 0.06f, za), v3(x1, y1 - 0.08f, za), v3(x1, y1 - 0.08f, zb)); } }
    }
    b_color(b, 84, 60, 50); for (i = 0; i < 2u; i++) { F32 z = i ? d + 0.5f : -d - 0.5f; b_stick(b, v3(-w - 0.7f, eave - 0.6f, z), v3(0, ridge + 0.08f, z), 0.1f, 0.1f, 4); b_stick(b, v3(w + 0.7f, eave - 0.6f, z), v3(0, ridge + 0.08f, z), 0.1f, 0.1f, 4); }
    b_color(b, 74, 52, 44); b_box_at(b, 0, 0.45f, d + 0.06f, 1.3f, 2.15f, 0.12f); b_color(b, 118, 78, 54); b_box_at(b, 0, 0.5f, d + 0.1f, 1.05f, 1.95f, 0.12f); b_color(b, 212, 172, 90); b_ball_at(b, 0.36f, 1.4f, d + 0.2f, 0.07f, 3, 0, 1);
    b_color(b, 140, 132, 126); b_box_at(b, 0, -0.4f, d + 0.75f, 1.8f, 0.7f, 1.1f); b_box_at(b, 0, -0.5f, d + 1.4f, 2.2f, 0.45f, 0.9f);
    for (i = 0; i < 6u; i++)        /* windows, lit from inside */
    {
        F32 x = i < 2u ? (i ? 2.2f : -2.2f) : (i & 1u ? w : -w), z = i < 2u ? d : (i < 4u ? -1.9f : 1.9f); int front = i < 2u;
        b_color(b, 84, 60, 48); if (front) b_box_at(b, x, 1.15f, z + 0.03f, 1.15f, 1.35f, 0.14f); else b_box_at(b, x, 1.15f, z, 0.14f, 1.35f, 1.15f);
        b_glow(b, 255, 186, 96, 0.8f); if (front) b_box_at(b, x, 1.28f, z + 0.07f, 0.9f, 1.1f, 0.1f); else b_box_at(b, x + (i & 1u ? 0.04f : -0.04f), 1.28f, z, 0.12f, 1.1f, 0.9f);
        b_color(b, 84, 60, 48); if (front) { b_box_at(b, x, 1.28f, z + 0.1f, 0.07f, 1.1f, 0.1f); b_box_at(b, x, 1.8f, z + 0.1f, 0.9f, 0.07f, 0.1f); } else { b_box_at(b, x + (i & 1u ? 0.08f : -0.08f), 1.28f, z, 0.1f, 1.1f, 0.07f); b_box_at(b, x + (i & 1u ? 0.08f : -0.08f), 1.8f, z, 0.1f, 0.07f, 0.9f); }
    }
    b_color(b, 126, 112, 106); b_box_at(b, 1.7f, 4.0f, -2.2f, 0.95f, 4.1f, 0.95f); b_color(b, 96, 84, 80); b_box_at(b, 1.7f, 8.0f, -2.2f, 1.15f, 0.25f, 1.15f);
    b->vary = 0; b_shade(b, 0, -0.2f, 2.4f, 0.72f, 1.0f);
}
static void shape_tent(Build *b)
{
    U32 i; F32 w = 2.3f, d = 2.6f, h = 3.0f; b->vary = 0.05f;
    for (i = 0; i < 6u; i++) { F32 a = -d + 2 * d * (F32)i / 6.0f, c = -d + 2 * d * (F32)(i + 1u) / 6.0f; if (i & 1u) b_color(b, 196, 178, 146); else b_color(b, 154, 88, 78); b_quad(b, v3(0, h, a), v3(0, h, c), v3(w, 0, c), v3(w, 0, a)); b_quad(b, v3(0, h, c), v3(0, h, a), v3(-w, 0, a), v3(-w, 0, c)); }
    b_color(b, 90, 62, 58); b_tri(b, v3(w, 0, -d), v3(-w, 0, -d), v3(0, h, -d)); b_color(b, 60, 44, 44); b_tri(b, v3(-w, 0, d - 0.3f), v3(w, 0, d - 0.3f), v3(0, h, d - 0.3f)); b_color(b, 154, 88, 78); b_tri(b, v3(-w, 0, d), v3(-w * 0.35f, 0, d + 0.4f), v3(0, h, d)); b_tri(b, v3(w * 0.35f, 0, d + 0.4f), v3(w, 0, d), v3(0, h, d));
    b_color(b, 106, 78, 56); b_stick(b, v3(0, 0, d + 0.1f), v3(0, h + 0.5f, d + 0.1f), 0.07f, 0.05f, 5); b_stick(b, v3(0, 0, -d), v3(0, h + 0.5f, -d), 0.07f, 0.05f, 5); b_stick(b, v3(0, h, -d - 0.2f), v3(0, h, d + 0.4f), 0.05f, 0.05f, 4);
    b_glow(b, 214, 160, 80, 0.35f); b_box_at(b, 0, 0.3f, d - 0.36f, 0.7f, 0.9f, 0.05f);
    b->vary = 0; b_shade(b, 0, 0, 2, 0.75f, 1.05f);
}
static void shape_well(Build *b)
{
    F32 p[5][2] = { { 1.35f, -0.4f }, { 1.3f, 0.95f }, { 1.05f, 0.98f }, { 1.02f, 0.3f }, { 0, 0.3f } }; U32 i; b->vary = 0.09f; b_color(b, 146, 140, 138); b_lathe(b, p, 5, 12, 0); b_color(b, 60, 90, 116); { F32 q[2][2] = { { 1.03f, 0.45f }, { 0, 0.46f } }; b_lathe(b, q, 2, 12, 0); }
    b_color(b, 98, 70, 54); b_stick(b, v3(-1.15f, 0.5f, 0), v3(-1.15f, 2.8f, 0), 0.1f, 0.09f, 5); b_stick(b, v3(1.15f, 0.5f, 0), v3(1.15f, 2.8f, 0), 0.1f, 0.09f, 5); b_stick(b, v3(-1.3f, 2.1f, 0), v3(1.3f, 2.1f, 0), 0.09f, 0.09f, 6); b_stick(b, v3(0, 2.1f, 0), v3(0, 1.1f, 0), 0.02f, 0.02f, 3); b_box_at(b, 0, 0.85f, 0, 0.36f, 0.32f, 0.36f);
    for (i = 0; i < 2u; i++) { F32 s = i ? 1.0f : -1.0f; b_color(b, 132, 84, 76); if (i) b_quad(b, v3(-1.6f, 3.5f, 0), v3(-1.6f, 2.6f, s * 1.1f), v3(1.6f, 2.6f, s * 1.1f), v3(1.6f, 3.5f, 0)); else b_quad(b, v3(1.6f, 3.5f, 0), v3(1.6f, 2.6f, s * 1.1f), v3(-1.6f, 2.6f, s * 1.1f), v3(-1.6f, 3.5f, 0)); if (!i) b_quad(b, v3(-1.6f, 3.48f, 0), v3(-1.6f, 2.58f, s * 1.1f), v3(1.6f, 2.58f, s * 1.1f), v3(1.6f, 3.48f, 0)); else b_quad(b, v3(1.6f, 3.48f, 0), v3(1.6f, 2.58f, s * 1.1f), v3(-1.6f, 2.58f, s * 1.1f), v3(-1.6f, 3.48f, 0)); }
    b->vary = 0; b_shade(b, 0, -0.2f, 1.2f, 0.7f, 1.0f);
}
static void shape_stall(Build *b)
{
    U32 i; b->vary = 0.05f; b_color(b, 118, 84, 62); b_box_at(b, 0, 0, 0.4f, 3.8f, 1.05f, 0.9f); b_color(b, 146, 108, 78); b_box_at(b, 0, 1.02f, 0.4f, 4.1f, 0.1f, 1.2f);
    b_color(b, 98, 70, 54); for (i = 0; i < 4u; i++) b_stick(b, v3(i & 1u ? 1.9f : -1.9f, 0, i & 2u ? 1.0f : -1.0f), v3(i & 1u ? 1.9f : -1.9f, i & 2u ? 2.5f : 3.0f, i & 2u ? 1.0f : -1.0f), 0.07f, 0.06f, 5);
    for (i = 0; i < 8u; i++) { F32 x0 = -2.2f + 0.55f * (F32)i, x1 = x0 + 0.55f; if (i & 1u) b_color(b, 224, 204, 168); else b_color(b, 168, 82, 74); b_quad(b, v3(x0, 3.05f, -1.2f), v3(x0, 2.45f, 1.4f), v3(x1, 2.45f, 1.4f), v3(x1, 3.05f, -1.2f)); b_quad(b, v3(x1, 3.03f, -1.2f), v3(x1, 2.43f, 1.4f), v3(x0, 2.43f, 1.4f), v3(x0, 3.03f, -1.2f)); b_tri(b, v3(x0, 2.45f, 1.4f), v3((x0 + x1) / 2, 2.12f, 1.42f), v3(x1, 2.45f, 1.4f)); b_tri(b, v3(x1, 2.45f, 1.39f), v3((x0 + x1) / 2, 2.12f, 1.41f), v3(x0, 2.45f, 1.39f)); }
    for (i = 0; i < 12u; i++) { static const U8 fruit[4][3] = { { 208, 84, 62 }, { 226, 170, 70 }, { 130, 160, 80 }, { 176, 120, 170 } }; b_color(b, fruit[i / 3u][0], fruit[i / 3u][1], fruit[i / 3u][2]); b_ball_at(b, -1.5f + 0.95f * (F32)(i / 3u) + 0.2f * (F32)(i % 3u), 1.22f, 0.3f + 0.14f * (F32)(i % 2u), 0.13f, 3, 0, 1); }
    { M34 keep = b->m; b->m = m34_move(keep, 1.6f, 2.45f, 1.2f); b_lantern(b, 0.8f); b->m = keep; } b->vary = 0;
}
static void shape_beacon(Build *b)
{
    F32 p[9][2] = { { 2.9f, -1.5f }, { 2.6f, 0.4f }, { 2.0f, 0.9f }, { 1.7f, 3.8f }, { 2.0f, 4.4f }, { 2.5f, 4.9f }, { 2.45f, 5.4f }, { 2.0f, 5.45f }, { 0, 5.0f } }; U32 i; b->vary = 0.08f; b_color(b, 150, 146, 146); b_lathe(b, p, 9, 12, 0);
    b_color(b, 78, 66, 60); { F32 q[4][2] = { { 1.2f, 5.0f }, { 1.75f, 5.9f }, { 1.6f, 5.95f }, { 0, 5.45f } }; b_lathe(b, q, 4, 10, 0); }
    for (i = 0; i < 6u; i++) { F32 a = TAU_F * (F32)i / 6.0f; M34 keep = b->m; b_color(b, 128, 122, 124); b_stick(b, v3(sinf(a) * 2.6f, 0.2f, cosf(a) * 2.6f), v3(sinf(a) * 1.95f, 4.2f, cosf(a) * 1.95f), 0.32f, 0.22f, 4); b->m = m34_move(m34_turn_y(keep, a + 0.52f), 0, 2.2f, 1.78f); b_glow(b, 255, 196, 110, 0.6f); b_box(b, 0.24f, 0.7f, 0.14f); b_box_at(b, 0, 0.3f, 0, 0.6f, 0.14f, 0.13f); b->m = keep; }
    b->vary = 0; b_shade(b, 0, -0.5f, 3, 0.66f, 1.0f);
}
static void shape_gate(Build *b)
{   /* an arch over stairs that go down into the dark */
    U32 i; b->vary = 0.07f;
    for (i = 0; i < 2u; i++) { F32 s = i ? 1.0f : -1.0f; b_color(b, 142, 138, 146); b_box_at(b, s * 3.4f, -1, 0, 2.1f, 1.8f, 3.0f); b_box_at(b, s * 3.3f, 0.6f, 0, 1.6f, 4.0f, 2.2f); b_color(b, 122, 118, 128); b_box_at(b, s * 3.3f, 4.5f, 0, 2.0f, 0.5f, 2.6f); }
    for (i = 0; i < 9u; i++) { F32 a0 = PI_F * (F32)i / 9.0f, a1 = PI_F * (F32)(i + 1u) / 9.0f; M34 keep = b->m; F32 am = (a0 + a1) * 0.5f; b_color(b, 136 + 6 * (i & 1u), 132, 142); b->m = m34_turn_z(m34_move(keep, cosf(am) * 3.0f, 4.7f + sinf(am) * 2.4f, 0), am - 1.5708f); b_box(b, 1.25f, 0.95f, 1.9f); b->m = keep; }
    b_glow(b, 120, 236, 220, 0.8f); { M34 keep = b->m; b->m = m34_turn_z(m34_move(keep, 0, 7.15f, 1.0f), 0.785f); b_box_at(b, 0, -0.35f, 0, 0.7f, 0.7f, 0.2f); b->m = keep; }
    b_glow(b, 14, 16, 26, 0.95f); b_quad(b, v3(-2.6f, 0.02f, -0.6f), v3(2.6f, 0.02f, -0.6f), v3(2.6f, 5.0f, -0.6f), v3(-2.6f, 5.0f, -0.6f)); b_quad(b, v3(2.6f, 0.02f, -0.62f), v3(-2.6f, 0.02f, -0.62f), v3(-2.6f, 5.0f, -0.62f), v3(2.6f, 5.0f, -0.62f)); b_tri(b, v3(-2.6f, 5.0f, -0.6f), v3(2.6f, 5.0f, -0.6f), v3(0, 6.8f, -0.6f)); b_tri(b, v3(2.6f, 5.0f, -0.62f), v3(-2.6f, 5.0f, -0.62f), v3(0, 6.8f, -0.62f));
    b_color(b, 110, 106, 116); for (i = 0; i < 4u; i++) b_box_at(b, 0, -0.25f, 0.2f + 0.55f * (F32)i, 5.0f, 0.42f - 0.07f * (F32)i, 0.55f);
    b->vary = 0; b_shade(b, 0, -0.5f, 3, 0.7f, 1.0f);
}
static void shape_tower(Build *b)
{   /* the First Lantern: seen from everywhere, dark for a hundred years */
    F32 p[12][2] = { { 12.5f, -4 }, { 11.8f, 1.5f }, { 10.2f, 3 }, { 9.0f, 18 }, { 9.8f, 19 }, { 9.8f, 20.5f }, { 8.0f, 21.5f }, { 6.8f, 40 }, { 7.8f, 41 }, { 7.8f, 42.5f }, { 6.0f, 43.5f }, { 5.4f, 52 } }; U32 i, k; M34 keep = b->m;
    b->vary = 0.06f; b_color(b, 156, 148, 150); b_lathe(b, p, 12, 16, 0);
    for (i = 0; i < 8u; i++) { F32 a = TAU_F * (F32)i / 8.0f; b_color(b, 134, 126, 132); b_stick(b, v3(sinf(a) * 12.2f, -2, cosf(a) * 12.2f), v3(sinf(a) * 8.9f, 24, cosf(a) * 8.9f), 1.3f, 0.7f, 5); for (k = 0; k < 4u; k++) { b->m = m34_move(m34_turn_y(keep, a + 0.39f), 0, 8.0f + 9.5f * (F32)k, k < 2u ? 9.7f - 0.55f * (F32)k : 8.4f - 0.55f * (F32)k); b_glow(b, k == 3u ? 90 : 60, 74, 96, 0.3f); b_taper(b, 1.0f, 3.2f, 0.5f, 0.5f, 0.4f); b->m = keep; } }
    b_color(b, 80, 72, 76); { F32 q[5][2] = { { 5.4f, 52 }, { 8.2f, 53.5f }, { 8.2f, 54.4f }, { 6.0f, 54.8f }, { 0, 54.8f } }; b_lathe(b, q, 5, 12, 0); }
    for (i = 0; i < 8u; i++) { F32 a = TAU_F * (F32)i / 8.0f; b_color(b, 88, 74, 66); b_stick(b, v3(sinf(a) * 5.6f, 54.5f, cosf(a) * 5.6f), v3(sinf(a) * 6.4f, 60, cosf(a) * 6.4f), 0.35f, 0.3f, 5); b_stick(b, v3(sinf(a) * 6.4f, 60, cosf(a) * 6.4f), v3(sinf(a) * 5.0f, 67, cosf(a) * 5.0f), 0.3f, 0.3f, 5); }
    b_color(b, 86, 104, 122); { F32 q[4][2] = { { 5.0f, 55 }, { 5.8f, 60 }, { 4.5f, 66.8f }, { 0, 67 } }; b_lathe(b, q, 4, 8, 0); }
    b_color(b, 104, 74, 66); { F32 q[6][2] = { { 7.6f, 66.4f }, { 6.6f, 68.4f }, { 4.0f, 71 }, { 2.0f, 75.5f }, { 0.7f, 81 }, { 0, 87 } }; b_lathe(b, q, 6, 12, 0); }
    b_color(b, 70, 56, 52); b->m = m34_move(keep, 0, 0, 11.6f); b_box(b, 4.4f, 6.6f, 1.2f); b_glow(b, 255, 190, 100, 0.5f); b_box_at(b, 0, 0, 0.12f, 3.0f, 5.2f, 1.2f); b->m = keep;
    b->vary = 0; b_shade(b, 0, -2, 14, 0.7f, 1.0f);
}
static void shape_greatlamp(Build *b)
{
    F32 p[9][2] = { { 1.9f, -0.5f }, { 1.8f, 0.35f }, { 1.3f, 0.5f }, { 1.2f, 0.95f }, { 0.55f, 1.3f }, { 0.36f, 2.0f }, { 0.3f, 5.2f }, { 0.75f, 5.7f }, { 0, 5.8f } }; U32 i;
    b->vary = 0.06f; b_color(b, 150, 142, 138); b_lathe(b, p, 4, 10, 0); b_color(b, 92, 76, 64); b_lathe(b, p + 3, 6, 10, 0); b_glow(b, 255, 196, 104, 1); { F32 q[4][2] = { { 0.62f, 5.8f }, { 0.85f, 6.8f }, { 0.6f, 7.8f }, { 0, 7.8f } }; b_lathe(b, q, 4, 8, 0); }
    b_color(b, 92, 76, 64); for (i = 0; i < 8u; i++) { F32 a = TAU_F * (F32)i / 8.0f; b_stick(b, v3(sinf(a) * 0.66f, 5.75f, cosf(a) * 0.66f), v3(sinf(a) * 0.9f, 6.8f, cosf(a) * 0.9f), 0.045f, 0.045f, 4); b_stick(b, v3(sinf(a) * 0.9f, 6.8f, cosf(a) * 0.9f), v3(sinf(a) * 0.62f, 7.8f, cosf(a) * 0.62f), 0.045f, 0.045f, 4); }
    { F32 q[5][2] = { { 1.15f, 7.65f }, { 0.9f, 8.0f }, { 0.35f, 8.5f }, { 0.12f, 9.1f }, { 0, 9.7f } }; b_color(b, 126, 72, 64); b_lathe(b, q, 5, 8, 0); }
    for (i = 0; i < 4u; i++) { F32 a = TAU_F * ((F32)i + 0.5f) / 4.0f; M34 keep = b->m; b_color(b, 92, 76, 64); b_stick(b, v3(sinf(a) * 0.3f, 4.2f, cosf(a) * 0.3f), v3(sinf(a) * 1.35f, 4.75f, cosf(a) * 1.35f), 0.07f, 0.05f, 4); b->m = m34_move(keep, sinf(a) * 1.35f, 4.72f, cosf(a) * 1.35f); b_lantern(b, 1.0f); b->m = keep; }
    b->vary = 0;
}
static void shape_stone(Build *b)
{
    M34 keep = b->m; U32 i; b->vary = 0.08f; b_color(b, 138, 134, 140); b->m = m34_turn_z(keep, 0.06f); b_taper(b, 1.35f, 0.9f, 0.8f, 1.25f, 0.72f); b->m = m34_move(b->m, 0, 0.9f, 0); b_taper(b, 1.25f, 1.5f, 0.72f, 0.95f, 0.55f); b->m = m34_move(b->m, 0, 1.5f, 0); b_taper(b, 0.95f, 0.45f, 0.55f, 0.45f, 0.3f);
    b->m = m34_turn_z(keep, 0.06f); b_glow(b, 255, 200, 120, 0.55f); for (i = 0; i < 3u; i++) b_box_at(b, i == 1u ? 0.12f : -0.1f, 0.8f + 0.42f * (F32)i, 0.37f - 0.02f * (F32)i, 0.4f, 0.09f, 0.08f); b_box_at(b, 0, 0.75f, 0.36f, 0.08f, 1.1f, 0.08f);
    b->m = keep; b->vary = 0; b_shade(b, 0, 0, 1.6f, 0.65f, 1.05f);
}
static void shape_wreck(Build *b)
{   /* a hull on its side, ribs showing */
    U32 i, k; M34 keep = b->m; b->m = m34_turn_z(m34_move(keep, 0, 0.6f, 0), 0.32f); b->vary = 0.09f;
    for (i = 0; i < 10u; i++)
    {
        F32 z0 = -10.0f + 2.0f * (F32)i, z1 = z0 + 2.0f, w0 = 3.0f * sqrtf(clampf(1.0f - (z0 / 10.6f) * (z0 / 10.6f), 0, 1)) + 0.1f, w1 = 3.0f * sqrtf(clampf(1.0f - (z1 / 10.6f) * (z1 / 10.6f), 0, 1)) + 0.1f;
        for (k = 0; k < 5u; k++) { U32 side; F32 t0 = (F32)k / 5.0f, t1 = (F32)(k + 1u) / 5.0f; for (side = 0; side < 2u; side++) { F32 s = side ? 1.0f : -1.0f, a = s * w0 * sinf(t0 * 1.5f), c = s * w1 * sinf(t0 * 1.5f), e = s * w1 * sinf(t1 * 1.5f), f = s * w0 * sinf(t1 * 1.5f), y0 = -1.2f + 4.0f * (1 - cosf(t0 * 1.5f)), y1 = -1.2f + 4.0f * (1 - cosf(t1 * 1.5f)); if (hash01(hash3(i, k, side)) < (side && k > 1u ? 0.45f : 0.12f)) continue; b_color(b, 112 + 10 * (k & 1u), 88 + 6 * (k & 1u), 74); b_quad(b, v3(a, y0, z0), v3(c, y0, z1), v3(e, y1, z1), v3(f, y1, z0)); b_quad(b, v3(f, y1, z0), v3(e, y1, z1), v3(c, y0, z1), v3(a, y0, z0)); } }
        b_color(b, 84, 64, 56); for (k = 0; k < 4u; k++) { U32 side; F32 t0 = 0.375f * (F32)k, t1 = t0 + 0.375f; for (side = 0; side < 2u; side++) { F32 s = side ? 0.95f : -0.95f; b_stick(b, v3(s * w0 * sinf(t0), -1.1f + 4.0f * (1 - cosf(t0)), z0), v3(s * w0 * sinf(t1), -1.1f + 4.0f * (1 - cosf(t1)), z0), 0.13f, 0.12f, 4); } }
    }
    b_color(b, 96, 74, 62); b_stick(b, v3(0, -1, 1.5f), v3(-0.3f, 9.5f, 0.5f), 0.32f, 0.16f, 6); b_stick(b, v3(-3.2f, 6.6f, 0.9f), v3(2.8f, 7.1f, 0.6f), 0.12f, 0.1f, 5);
    b_color(b, 190, 182, 164); for (i = 0; i < 4u; i++) { F32 x0 = -2.6f + 1.2f * (F32)i, x1 = x0 + 1.2f, d0 = 3.2f - 1.3f * hash01(hash2(i, 8)), d1 = 3.2f - 1.3f * hash01(hash2(i + 1u, 8)); b_quad(b, v3(x0, 6.7f, 0.8f), v3(x0, d0, 1.1f), v3(x1, d1, 1.1f), v3(x1, 6.8f, 0.8f)); b_quad(b, v3(x1, 6.8f, 0.79f), v3(x1, d1, 1.09f), v3(x0, d0, 1.09f), v3(x0, 6.7f, 0.79f)); }
    b->m = keep; b->vary = 0; b_shade(b, 0, -0.5f, 3.5f, 0.6f, 1.05f);
}
static void shape_belltower(Build *b)
{
    M34 keep = b->m; U32 i; b->m = m34_turn_z(m34_turn_x(m34_move(keep, 0, -2.0f, 0), 0.07f), -0.1f); b->vary = 0.07f;
    b_color(b, 150, 154, 152); b_taper(b, 5.4f, 9, 5.4f, 4.8f, 4.8f); b_color(b, 128, 134, 134); b_box_at(b, 0, 9, 0, 5.4f, 0.5f, 5.4f); b_box_at(b, 0, 3.6f, 0, 5.35f, 0.4f, 5.35f);
    for (i = 0; i < 4u; i++) { b_color(b, 150, 154, 152); b_box_at(b, i & 1u ? 2.0f : -2.0f, 9.4f, i & 2u ? 2.0f : -2.0f, 0.85f, 3.8f, 0.85f); }
    b_color(b, 128, 134, 134); b_box_at(b, 0, 13.1f, 0, 5.6f, 0.45f, 5.6f); b->m = m34_move(b->m, 0, 13.5f, 0); b_color(b, 84, 110, 112); b_taper(b, 5.9f, 4.8f, 5.9f, 0.2f, 0.2f);
    b->m = m34_move(b->m, 0, -0.5f, 0); { F32 p[6][2] = { { 0, -0.3f }, { 0.5f, -0.45f }, { 0.75f, -1.1f }, { 0.85f, -1.9f }, { 1.3f, -2.5f }, { 1.15f, -2.45f } }; b_color(b, 190, 150, 80); b_lathe(b, p, 6, 12, 1); b_ball_at(b, 0, -2.5f, 0, 0.26f, 4, 0, 1); }
    b->m = m34_turn_z(m34_turn_x(m34_move(keep, 0, -2.0f, 0), 0.07f), -0.1f); for (i = 0; i < 4u; i++) { M34 at = b->m; b->m = m34_move(m34_turn_y(at, 1.5708f * (F32)i), 0, 5.2f, 2.5f); b_glow(b, 76, 108, 116, 0.4f); b_taper(b, 0.8f, 2.0f, 0.25f, 0.4f, 0.25f); b->m = at; }
    b->m = keep; b->vary = 0; b_shade(b, 0, -1, 6, 0.6f, 1.05f);
}
static void shape_forge(Build *b)
{
    U32 i; b->vary = 0.07f; b_color(b, 132, 122, 118); b_taper(b, 3.0f, 1.5f, 2.6f, 2.8f, 2.4f); b_glow(b, 255, 130, 44, 1); b_box_at(b, 0, 1.38f, 0.2f, 1.9f, 0.18f, 1.4f); b_box_at(b, 0, 0.4f, 1.16f, 1.1f, 0.6f, 0.3f); b_color(b, 116, 106, 104); b_box_at(b, 0, 1.4f, -0.95f, 2.8f, 2.4f, 0.7f); { M34 keep = b->m; b->m = m34_move(keep, 0, 3.5f, -0.6f); b_taper(b, 2.8f, 1.4f, 1.8f, 1.0f, 0.9f); b->m = m34_move(b->m, 0, 1.4f, 0); b_box(b, 0.95f, 2.0f, 0.9f); b->m = keep; }
    b_color(b, 104, 76, 58); b_stick(b, v3(2.2f, 0, 1.4f), v3(2.2f, 0.75f, 1.4f), 0.36f, 0.34f, 8); b_color(b, 78, 78, 88); b_box_at(b, 2.2f, 0.75f, 1.4f, 0.42f, 0.18f, 0.34f); b_box_at(b, 2.2f, 0.93f, 1.4f, 1.0f, 0.24f, 0.42f); b_stick(b, v3(2.7f, 1.06f, 1.4f), v3(3.05f, 1.08f, 1.4f), 0.13f, 0.02f, 6);
    b_color(b, 104, 76, 58); for (i = 0; i < 2u; i++) { b_stick(b, v3(-2.4f, 0, i ? 1.4f : 0), v3(-2.4f, 1.3f, i ? 1.4f : 0), 0.07f, 0.06f, 4); } b_stick(b, v3(-2.4f, 1.15f, -0.2f), v3(-2.4f, 1.15f, 1.6f), 0.05f, 0.05f, 4); b_color(b, 150, 152, 164); for (i = 0; i < 3u; i++) b_box_at(b, -2.32f, 0.35f, 0.2f + 0.45f * (F32)i, 0.05f, 1.0f, 0.12f);
    b->vary = 0; b_shade(b, 0, 0, 1.5f, 0.7f, 1);
}
static void shape_fence(Build *b) { U32 i; b_color(b, 124, 92, 68); for (i = 0; i < 3u; i++) b_stick(b, v3(-1.5f + 1.5f * (F32)i, -0.3f, 0), v3(-1.5f + 1.5f * (F32)i, 1.15f, 0), 0.09f, 0.07f, 5); b_stick(b, v3(-1.6f, 0.5f, 0.05f), v3(1.6f, 0.45f, 0.05f), 0.055f, 0.05f, 4); b_stick(b, v3(-1.6f, 0.95f, 0.05f), v3(1.6f, 0.92f, 0.05f), 0.055f, 0.05f, 4); }
static void shape_crate(Build *b)
{
    U32 i; b->vary = 0.05f; b_color(b, 150, 112, 78); b_box(b, 1.2f, 1.15f, 1.2f); b_color(b, 104, 76, 56);
    for (i = 0; i < 4u; i++) { F32 x = i & 1u ? 0.58f : -0.58f, z = i & 2u ? 0.58f : -0.58f; b_box_at(b, x, -0.02f, z, 0.16f, 1.22f, 0.16f); } for (i = 0; i < 2u; i++) { F32 y = i ? 1.06f : -0.02f; b_box_at(b, 0, y, 0.58f, 1.3f, 0.15f, 0.14f); b_box_at(b, 0, y, -0.58f, 1.3f, 0.15f, 0.14f); b_box_at(b, 0.58f, y, 0, 0.14f, 0.15f, 1.3f); b_box_at(b, -0.58f, y, 0, 0.14f, 0.15f, 1.3f); } b->vary = 0; b_shade(b, 0, 0, 1, 0.75f, 1.05f);
}
static void shape_campfire(Build *b)
{
    U32 i; b->vary = 0.1f; for (i = 0; i < 8u; i++) { F32 a = TAU_F * (F32)i / 8.0f; b_color(b, 118, 112, 114); b_ball_at(b, sinf(a) * 0.75f, 0.08f, cosf(a) * 0.75f, 0.24f, 3, 0.2f, 0); } for (i = 0; i < 5u; i++) { F32 a = TAU_F * (F32)i / 5.0f; b_color(b, 92, 66, 52); b_stick(b, v3(sinf(a) * 0.62f, 0.06f, cosf(a) * 0.62f), v3(-sinf(a) * 0.08f, 0.62f, -cosf(a) * 0.08f), 0.09f, 0.06f, 5); } b_glow(b, 255, 120, 40, 1); b_ball_at(b, 0, 0.1f, 0, 0.36f, 4, 0.2f, 0); b->vary = 0;
}
static void shape_bloom(Build *b)
{
    U32 i, k; b_color(b, 92, 128, 84); b_stick(b, v3(0, -0.1f, 0), v3(0.05f, 0.62f, 0), 0.035f, 0.025f, 4); for (i = 0; i < 3u; i++) { M34 keep = b->m; b->m = m34_turn_x(m34_turn_y(m34_move(keep, 0, 0.1f + 0.1f * (F32)i, 0), 2.1f * (F32)i), -0.5f); b_leaf(b, 0.42f, 0.08f, 0.14f); b->m = keep; }
    for (k = 0; k < 2u; k++) for (i = 0; i < 7u; i++) { M34 keep = b->m; b->m = m34_turn_x(m34_turn_y(m34_move(keep, 0.05f, 0.62f + 0.03f * (F32)k, 0), TAU_F * ((F32)i + 0.5f * (F32)k) / 7.0f), k ? -1.0f : -0.45f); b_glow(b, 255, k ? 176 : 118, k ? 84 : 62, 0.65f); b_leaf(b, k ? 0.22f : 0.34f, 0.07f, 0.05f); b->m = keep; } b_glow(b, 255, 232, 150, 1); b_ball_at(b, 0.05f, 0.68f, 0, 0.075f, 4, 0, 1); b_sway_by_height(b, 0, 0, 1, 0.12f);
}
static void shape_ore(Build *b) { U32 i; shape_rock(b, 108, 104, 116); for (i = 0; i < 6u; i++) { F32 a = (F32)i * 1.9f; M34 keep = b->m; b->m = m34_move(keep, sinf(a) * 0.65f, 0.55f + 0.1f * (F32)(i & 1u), cosf(a) * 0.55f); if (i & 1u) b_glow(b, 150, 214, 255, 0.75f); else b_glow(b, 236, 200, 130, 0.7f); b_crystal(b, 0.13f, 0.75f, 0.65f, a); b->m = keep; } }
static void shape_chest(Build *b, int open)
{
    U32 i; M34 keep = b->m; b->vary = 0.05f; b_color(b, 128, 84, 58); b_box(b, 1.3f, 0.62f, 0.86f); b_color(b, 206, 164, 84); b_box_at(b, 0, 0, 0, 1.36f, 0.1f, 0.92f); for (i = 0; i < 2u; i++) b_box_at(b, i ? 0.52f : -0.52f, 0, 0, 0.14f, 0.66f, 0.92f); if (open) { b_glow(b, 60, 44, 40, 0.4f); b_box_at(b, 0, 0.56f, 0, 1.1f, 0.08f, 0.68f); }
    b->m = m34_turn_x(m34_move(keep, 0, 0.62f, -0.43f), open ? -1.9f : 0); { U32 k; for (k = 0; k < 5u; k++) { F32 a0 = PI_F * (F32)k / 5.0f, a1 = PI_F * (F32)(k + 1u) / 5.0f, y0 = sinf(a0) * 0.4f, y1 = sinf(a1) * 0.4f, z0 = 0.43f + cosf(a0) * 0.43f, z1 = 0.43f + cosf(a1) * 0.43f; b_color(b, 142, 94, 64); b_quad(b, v3(-0.65f, y0, z0), v3(0.65f, y0, z0), v3(0.65f, y1, z1), v3(-0.65f, y1, z1)); b_quad(b, v3(-0.65f, y1, z1), v3(0.65f, y1, z1), v3(0.65f, y0, z0), v3(-0.65f, y0, z0)); b_tri(b, v3(0.65f, y0, z0), v3(0.65f, 0, 0.43f), v3(0.65f, y1, z1)); b_tri(b, v3(-0.65f, y1, z1), v3(-0.65f, 0, 0.43f), v3(-0.65f, y0, z0)); } } b_color(b, 206, 164, 84); b_box_at(b, 0, -0.12f, 0.88f, 0.26f, 0.3f, 0.08f); b->m = keep; b->vary = 0;
}
/* A lamp nobody has lit for long, and a bell between two posts: the curios of a descent. */
static void shape_cold_lamp(Build *b)
{
    U32 i; b->vary = 0.05f; b_color(b, 120, 116, 128); b_taper(b, 1.7f, 0.35f, 1.7f, 1.5f, 1.5f); b_taper(b, 1.0f, 1.25f, 1.0f, 0.7f, 0.7f);
    b_color(b, 74, 66, 70); b_box_at(b, 0, 1.25f, 0, 1.15f, 0.14f, 1.15f); b_color(b, 92, 108, 128); b_box_at(b, 0, 1.39f, 0, 0.72f, 0.95f, 0.72f); b_color(b, 74, 66, 70);
    for (i = 0; i < 4u; i++) b_box_at(b, i & 1u ? 0.42f : -0.42f, 1.39f, i & 2u ? 0.42f : -0.42f, 0.12f, 0.95f, 0.12f);
    b_box_at(b, 0, 2.34f, 0, 1.15f, 0.12f, 1.15f); { M34 keep = b->m; b->m = m34_move(keep, 0, 2.46f, 0); b_cone(b, 0.75f, 0.6f, 6, 0); b->m = keep; } b->vary = 0;
}
static void shape_quiet_bell(Build *b)
{
    static const F32 p[6][2] = { { 0, 2.35f }, { 0.22f, 2.3f }, { 0.36f, 1.95f }, { 0.42f, 1.5f }, { 0.68f, 1.12f }, { 0.58f, 1.14f } }; M34 keep = b->m; U32 i;
    b->vary = 0.05f; b_color(b, 120, 116, 128); b_box_at(b, 0, 0, 0, 2.7f, 0.22f, 1.1f); b_color(b, 104, 76, 58);
    for (i = 0; i < 2u; i++) b_box_at(b, i ? 1.1f : -1.1f, 0.2f, 0, 0.24f, 2.6f, 0.3f);
    b_box_at(b, 0, 2.65f, 0, 2.9f, 0.26f, 0.38f); b_stick(b, v3(0, 2.3f, 0), v3(0, 2.7f, 0), 0.05f, 0.05f, 5);
    b_color(b, 206, 166, 92); b_lathe(b, p, 6, 12, 1); b_ball_at(b, 0, 1.1f, 0, 0.14f, 2, 0, 1); b->m = keep; b->vary = 0;
}
static void shape_stair(Build *b) { U32 i; b->vary = 0.05f; for (i = 0; i < 8u; i++) { F32 a = 0.45f * (F32)i; M34 keep = b->m; b->m = m34_turn_y(keep, a); b_color(b, 140, 136, 150); b_box_at(b, 0, 0.42f * (F32)i, 1.2f, 1.0f, 0.24f, 1.7f); b->m = keep; } b_glow(b, 255, 224, 160, 0.9f); b_stick(b, v3(0, 0, 0), v3(0, 4.4f, 0), 0.24f, 0.1f, 8); b->vary = 0; }
/* for the walls of a descent: y 0 is the floor, the wall lies at z 0 and the room along +z */
static void shape_sconce(Build *b)
{
    M34 keep = b->m; b_color(b, 58, 52, 54); b_box_at(b, 0, 2.25f, 0.06f, 0.3f, 0.6f, 0.12f); b_stick(b, v3(0, 2.4f, 0.05f), v3(0, 2.5f, 0.42f), 0.05f, 0.04f, 5); b->m = m34_move(keep, 0, 2.5f, 0.42f);
    { F32 p[4][2] = { { 0.05f, 0 }, { 0.2f, 0.12f }, { 0.22f, 0.2f }, { 0, 0.2f } }; b_lathe(b, p, 4, 7, 0); } b_glow(b, 255, 190, 100, 1); b->m = m34_move(keep, 0, 2.68f, 0.42f); b_cone(b, 0.1f, 0.24f, 5, 0); b->m = keep;
}
static void shape_pilaster(Build *b)
{
    b->vary = 0.05f; b_color(b, 150, 146, 156); b_box_at(b, 0, 0, 0.15f, 1.5f, 0.5f, 1.1f); b_box_at(b, 0, 0.5f, 0.12f, 1.25f, 0.25f, 0.9f); b_color(b, 132, 128, 140); b_box_at(b, 0, 0.75f, 0.08f, 0.95f, 5.0f, 0.7f); b_color(b, 150, 146, 156); b_box_at(b, 0, 5.6f, 0.12f, 1.25f, 0.3f, 0.9f); b_box_at(b, 0, 5.9f, 0.15f, 1.6f, 1.15f, 1.2f);
}
static void shape_banner(Build *b)
{
    U32 i, from; b_color(b, 96, 74, 52); b_stick(b, v3(-0.75f, 5.1f, 0.32f), v3(0.75f, 5.1f, 0.32f), 0.05f, 0.05f, 5); b_stick(b, v3(0, 5.1f, 0), v3(0, 5.1f, 0.32f), 0.04f, 0.04f, 4);
    from = b->count; for (i = 0; i < 6u; i++) { F32 y1 = 5.1f - 0.45f * (F32)i, y0 = y1 - 0.45f, z0 = 0.33f + 0.05f * sinf((F32)i * 1.3f), z1 = 0.33f + 0.05f * sinf((F32)i * 1.3f + 1.3f); if (i == 1 || i == 4) b_color(b, 220, 178, 104); else b_color(b, 128, 48, 58);
        if (i < 5u) { b_quad(b, v3(-0.6f, y0, z1), v3(0.6f, y0, z1), v3(0.6f, y1, z0), v3(-0.6f, y1, z0)); b_quad(b, v3(0.6f, y0, z1), v3(-0.6f, y0, z1), v3(-0.6f, y1, z0), v3(0.6f, y1, z0)); }
        else { b_tri(b, v3(-0.6f, y1, z0), v3(-0.3f, y0, z1), v3(0, y1, z0)); b_tri(b, v3(0, y1, z0), v3(0.3f, y0, z1), v3(0.6f, y1, z0)); } }
    (void)from;
}
static void shape_chandelier(Build *b)
{   /* hangs at 5.8 */
    U32 i; M34 keep = b->m; b_color(b, 70, 62, 60); b_stick(b, v3(0, 5.9f, 0), v3(0, 9, 0), 0.04f, 0.04f, 4);
    for (i = 0; i < 8u; i++) { F32 a = (F32)i * 0.7854f, c = a + 0.7854f; b_color(b, 70, 62, 60); b_stick(b, v3(sinf(a) * 1.3f, 5.8f, cosf(a) * 1.3f), v3(sinf(c) * 1.3f, 5.8f, cosf(c) * 1.3f), 0.07f, 0.07f, 4); if (i & 1u) b_stick(b, v3(sinf(a) * 1.3f, 5.8f, cosf(a) * 1.3f), v3(0, 6.9f, 0), 0.03f, 0.03f, 4); b_color(b, 236, 226, 200); b_box_at(b, sinf(a) * 1.3f, 5.85f, cosf(a) * 1.3f, 0.12f, 0.25f, 0.12f); b_glow(b, 255, 200, 110, 1); b->m = m34_move(keep, sinf(a) * 1.3f, 6.12f, cosf(a) * 1.3f); b_cone(b, 0.06f, 0.2f, 4, 0); b->m = keep; }
}
static void shape_candles(Build *b)
{
    U32 i; M34 keep = b->m; for (i = 0; i < 6u; i++) { F32 a = (F32)i * 2.4f, r = 0.1f + 0.07f * (F32)i, h = 0.16f + 0.1f * (F32)((i * 5u) % 4u); b_color(b, 232, 222, 196); b_box_at(b, sinf(a) * r, 0, cosf(a) * r, 0.11f, h, 0.11f); b_glow(b, 255, 196, 104, 1); b->m = m34_move(keep, sinf(a) * r, h + 0.02f, cosf(a) * r); b_cone(b, 0.045f, 0.15f, 4, 0); b->m = keep; }
}
static void shape_rubble(Build *b)
{
    U32 i; b->vary = 0.08f; for (i = 0; i < 7u; i++) { F32 a = (F32)i * 2.4f, r = 0.14f * (F32)i; M34 keep = b->m; b_color(b, 134, 128, 138); b->m = m34_turn_y(m34_move(keep, sinf(a) * r, -0.04f, cosf(a) * r), a * 1.7f); b_taper(b, 0.34f - 0.03f * (F32)i, 0.2f - 0.015f * (F32)i, 0.26f, 0.2f, 0.18f); b->m = keep; }
}
static void shape_grass(Build *b)
{
    U32 i; for (i = 0; i < 7u; i++) { F32 a = (F32)i * 2.4f, r = 0.06f + 0.05f * (F32)i, h = 0.42f + 0.32f * hash01(hash2(i, 77)), w = 0.035f, x = sinf(a) * r, z = cosf(a) * r, lean = 0.16f; Vector3 p = v3(x - cosf(a) * w, 0, z + sinf(a) * w), q = v3(x + cosf(a) * w, 0, z - sinf(a) * w), m0 = v3(x - cosf(a) * w * 0.8f + sinf(a) * lean * 0.35f, h * 0.55f, z + sinf(a) * w * 0.8f + cosf(a) * lean * 0.35f), m1 = v3(x + cosf(a) * w * 0.8f + sinf(a) * lean * 0.35f, h * 0.55f, z - sinf(a) * w * 0.8f + cosf(a) * lean * 0.35f), t = v3(x + sinf(a) * lean, h, z + cosf(a) * lean), up = v3(0, 1, 0); b_color(b, 128, 128, 128); b_vert(b, p, up, 1); b_vert(b, q, up, 1); b_vert(b, m1, up, 1); b_vert(b, p, up, 1); b_vert(b, m1, up, 1); b_vert(b, m0, up, 1); b_vert(b, m0, up, 1); b_vert(b, m1, up, 1); b_vert(b, t, up, 1); }
}
