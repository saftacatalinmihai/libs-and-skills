/* shapes.h - every solid thing in the game, built from numbers at the start: trees, houses,
   the parts of people and creatures. A Build collects triangles under a transform. */

typedef struct { Vert *v; U32 count, capacity; M34 m; U8 color[4], paint[4]; U32 seed; F32 vary; const Art *art; int far; } Build;      /* far: the light version, for what stands a way off */

static void b_begin(Build *b, U32 capacity) { b->v = malloc(capacity * sizeof(Vert)); b->capacity = capacity; b->count = 0; b->m = m34_one(); b->color[0] = b->color[1] = b->color[2] = 200; b->color[3] = A_PLAIN; b->seed = 1; b->vary = 0; b->paint[0] = b->paint[1] = b->paint[2] = 0; b->paint[3] = 255; b->art = NULL; b->far = 0; }
/* What the next pieces are made of: a surface of art.h and how often it repeats in a metre. */
static void b_tile(Build *b, U32 tile, F32 repeats) { b->paint[0] = (U8)tile; b->paint[1] = PAINT_TILE; b->paint[2] = (U8)clampf(repeats * 64.0f, 1, 255); }
static void b_plain(Build *b) { b->paint[0] = b->paint[1] = b->paint[2] = 0; }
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
    v->c[3] = b->color[3]; v->uv[0] = v->uv[1] = 0; memcpy(v->paint, b->paint, 4);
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
/* A sculpted model, as large as it was baked, under the build's transform and colour (white leaves it as it is). */
static void b_art_fine(Build *b, U32 id, U32 grain)      /* grain: a surface laid finely over it, one more than its layer; 0 none */
{
    const Sculpt *m = &b->art->mesh[id][b->far]; U32 i, k; U8 keep[4]; const F32 *a = b->m.a; F32 turn = a[0] * (a[5] * a[10] - a[6] * a[9]) - a[1] * (a[4] * a[10] - a[6] * a[8]) + a[2] * (a[4] * a[9] - a[5] * a[8]); memcpy(keep, b->paint, 4); if (!m->verts) return;
    b->paint[0] = (U8)m->layer; b->paint[1] = PAINT_SKIN; b->paint[2] = (U8)grain;
    for (i = 0; i < m->indices; i++)
    {
        const SkinVert *v = &m->v[m->index[turn < 0 && i % 3u ? i / 3u * 3u + 3u - i % 3u : i]]; Vert *q; b->paint[3] = (U8)((U32)v->n[3] * 2u);
        b_vert(b, v3(v->x, v->y, v->z), v3(v->n[0], v->n[1], v->n[2]), 1); q = &b->v[b->count - 1u]; for (k = 0; k < 2u; k++) q->uv[k] = v->uv[k];
    }
    memcpy(b->paint, keep, 4);
}
static void b_art(Build *b, U32 id) { b_art_fine(b, id, 0); }
/* A picture with holes: from the middle of its foot along `up`, `side` to both sides. n lights it. */
static void b_card(Build *b, U32 card, Vector3 foot, Vector3 up, Vector3 side, Vector3 n, F32 low, F32 high)
{
    static const U32 ORDER[6] = { 0, 1, 2, 2, 1, 3 }; U8 keep[4]; U32 i; memcpy(keep, b->paint, 4); b->paint[0] = (U8)card; b->paint[1] = PAINT_CARD;
    for (i = 0; i < 6u; i++) { U32 q = ORDER[i]; F32 x = q & 1u ? 1.0f : -1.0f, y = q & 2u ? 1.0f : 0.0f; Vert *v; b_vert(b, v3(foot.x + side.x * x + up.x * y, foot.y + side.y * x + up.y * y, foot.z + side.z * x + up.z * y), n, y > 0.5f ? high : low); v = &b->v[b->count - 1u]; v->uv[0] = x > 0 ? 65535 : 0; v->uv[1] = y > 0.5f ? 0 : 65535; }
    memcpy(b->paint, keep, 4);
}
/* A bunch of leaves: two pictures through each other, facing away from the middle of the crown. */
static void b_bunch(Build *b, U32 card, Vector3 at, F32 size, Vector3 n, F32 turn, F32 low, F32 high)
{
    U32 i; Vector3 a = v3_unit(v3_cross(n, fabsf(n.y) < 0.9f ? v3(0, 1, 0) : v3(1, 0, 0))), c = v3_cross(a, n);
    for (i = 0; i < 2u; i++) { F32 t = turn + 1.45f * (F32)i, s = sinf(t), k = cosf(t), lean = i ? 0.75f : 0.35f; Vector3 up = v3_unit(v3(a.x * s + c.x * k + n.x * lean, a.y * s + c.y * k + n.y * lean + 0.25f, a.z * s + c.z * k + n.z * lean)), side = v3_unit(v3(a.x * k - c.x * s, a.y * k - c.y * s, a.z * k - c.z * s)); F32 h = size * 0.5f; b_card(b, card, v3(at.x - up.x * h, at.y - up.y * h, at.z - up.z * h), v3(up.x * size, up.y * size, up.z * size), v3(side.x * h, side.y * h, side.z * h), n, low, high); }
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

static void shape_pine(Build *b)
{
    U32 i, k, tiers = b->far ? 5u : 8u; b_color(b, 116, 84, 64); b_tile(b, TILE_BARK, 0.5f); b_stick(b, v3(0, -0.4f, 0), v3(0.05f, 7.9f, 0), 0.34f, 0.04f, b->far ? 4 : 7); b_plain(b);
    for (i = 0; i < tiers; i++)
    {
        F32 t = (F32)i / (F32)tiers, y = 1.35f + t * 6.1f, r = 3.0f * (1.0f - t * 0.76f); U32 n = b->far ? 4u : 7u - i / 3u; b_color(b, 128, 134, 124); b_sway(b, 0.12f + 0.2f * t);
        for (k = 0; k < n; k++)
        {
            F32 a = TAU_F * ((F32)k + (F32)i * 0.41f) / (F32)n + 0.25f * hash01(hash3(i, k, 3)), drop = 0.30f + 0.18f * hash01(hash3(i, k, 5)) - 0.20f * t, l = r * (0.88f + 0.24f * hash01(hash3(i, k, 7))) * (b->far ? 1.1f : 1.0f), w = l * (b->far ? 0.72f : 0.52f); Vector3 out = v3(sinf(a), 0, cosf(a));
            b_card(b, CARD_FIR, v3(out.x * 0.05f, y + 0.35f, out.z * 0.05f), v3(out.x * l, -drop * l, out.z * l), v3(out.z * w, 0.10f * w, -out.x * w), v3_unit(v3(out.x * 0.75f, 0.75f, out.z * 0.75f)), 0.50f + 0.12f * t, 1.0f + 0.12f * t);
        }
    }
    for (k = 0; k < 2u; k++) b_card(b, CARD_FIR, v3(0, 6.3f, 0), v3(0, 2.5f, 0), v3(k ? 0.75f : 0, 0, k ? 0 : 0.75f), v3(0, 1, 0), 0.8f, 1.15f);
}
static void shape_birch(Build *b)
{   /* an old oak; its crown is bunches of leaves on a ball that is wider than high */
    U32 i, n = b->far ? 9u : 21u; M34 keep = b->m; b_color(b, 255, 250, 240); b->m = m34_scale(m34_move(keep, 0, -0.1f, 0), 0.92f, 0.92f, 1.5f); b_art_fine(b, ART_oak, 1u + TILE_BARK); b->m = keep;
    b_color(b, 128, 128, 128); b_sway(b, 0.22f);
    for (i = 0; i < n; i++)
    {
        F32 u = ((F32)i + 0.5f) / (F32)n, a = (F32)i * 2.39996f, up = 1.0f - 1.35f * u, flat = sqrtf(maxf(0, 1.0f - up * up)), h = hash01(hash2(i, 9)); Vector3 d = v3(sinf(a) * flat, up, cosf(a) * flat), at = v3(d.x * 2.55f, 5.35f + d.y * 1.75f, d.z * 2.45f);
        b_bunch(b, i % 5u == 4u ? CARD_GREEN : CARD_AUTUMN, at, (b->far ? 3.6f : 2.5f) + 0.6f * h, v3_unit(v3(d.x, d.y + 0.35f, d.z)), a * 1.7f, 0.62f + 0.22f * maxf(0, up), 0.92f + 0.2f * maxf(0, up));
    }
}
static void shape_bush(Build *b)
{
    U32 i; b_color(b, 128, 128, 128); b_sway(b, 0.06f);
    for (i = 0; i < (b->far ? 3u : 6u); i++) { F32 a = (F32)i * 1.047f, r = i > 2u ? 0.42f : 0.0f, h = 1.25f + 0.25f * hash01(i); Vector3 side = v3(cosf(a) * h * 0.6f, 0, sinf(a) * h * 0.6f), out = v3(-sinf(a) * r, -0.08f, cosf(a) * r); if (i % 3u == 2u && !b->far) b_card(b, CARD_IVY, v3(out.x, -0.25f, out.z), v3(out.x * 0.3f, h * 0.95f, out.z * 0.3f), side, v3(out.x, 1, out.z), 0.55f, 1.05f); else b_card(b, CARD_HEATHER, out, v3(out.x * 0.35f, h, out.z * 0.35f), side, v3(out.x, 1, out.z), 0.6f, 1.1f); }
}
static void shape_rock(Build *b, U32 r, U32 g, U32 bl)
{
    M34 keep = b->m; b_color(b, r, g, bl); b->m = m34_move(keep, 0, -0.18f, 0); b_art_fine(b, ART_rock, 1u + TILE_CLIFF); b->m = m34_scale(m34_turn_y(m34_move(keep, 1.15f, -0.15f, 0.75f), 1.9f), 0.45f, 0.45f, 0.45f); if (!b->far) b_art_fine(b, ART_rock, 1u + TILE_CLIFF); b->m = keep;
}
static void shape_thistle(Build *b, F32 height)
{
    M34 keep = b->m; F32 k = height / 13.0f; int far = b->far; if (height < 5) b->far = 1; b_color(b, 255, 255, 255); b->m = m34_scale(m34_move(keep, 0, -0.15f * k, 0), k, k, k); b_art(b, ART_thistle); b->m = keep; b->far = far; b_sway_by_height(b, 0, height * 0.2f, height * 1.2f, height > 4 ? 0.55f : 0.3f);
}
static void shape_mushroom(Build *b)
{
    U32 i; static const F32 at[3][4] = { { 0, 0, 0, 1 }, { 0.95f, 0, 0.45f, 0.52f }, { -0.65f, 0, 0.75f, 0.38f } }; M34 keep = b->m; int far = b->far; b_color(b, 255, 255, 255);
    for (i = 0; i < 3u; i++) { b->far = far || i; b->m = m34_scale(m34_turn_y(m34_turn_z(m34_move(keep, at[i][0], -0.05f, at[i][2]), i ? 0.15f - 0.25f * (F32)(i & 1u) : 0.04f), (F32)i * 2.0f), at[i][3], at[i][3], at[i][3]); b_art(b, ART_mushroom); } b->m = keep; b->far = far;
}
static void shape_crystals(Build *b, F32 size)
{
    M34 keep = b->m; int far = b->far; if (size < 0.5f) b->far = 1; b_color(b, 255, 255, 255); b->m = m34_scale(m34_move(keep, 0, -0.08f * size, 0), size, size, size); b_art(b, ART_crystal); b->m = keep; b->far = far;
}
static void shape_rib(Build *b)
{
    U32 i, k; b_color(b, 222, 212, 192); b_tile(b, TILE_PLASTER, 0.5f);
    for (i = 0; i < 3u; i++) for (k = 0; k < 7u; k++) { F32 z = 1.4f * ((F32)i - 1.0f), h = 1.0f - 0.18f * fabsf((F32)i - 1.0f), a0 = 0.05f + 0.33f * (F32)k, a1 = a0 + 0.35f; b_stick(b, v3(-1.5f + 1.9f * sinf(a0) * h, -0.3f + 4.2f * (1 - cosf(a0)) * 0.5f * h + 1.2f * sinf(a0) * h, z), v3(-1.5f + 1.9f * sinf(a1) * h, -0.3f + 4.2f * (1 - cosf(a1)) * 0.5f * h + 1.2f * sinf(a1) * h, z), 0.3f - 0.033f * (F32)k, 0.27f - 0.033f * (F32)k, 6); }
    b_shade(b, 0, 0, 2, 0.7f, 1.05f);
}
static void shape_reed(Build *b)
{
    U32 i; b_color(b, 128, 124, 100); b_sway(b, 0.3f); for (i = 0; i < 4u; i++) { F32 a = (F32)i * 0.785f; b_card(b, i & 1u ? CARD_FERN : CARD_GRASS, v3(0, -0.15f, 0), v3(0.1f * sinf(a * 3), i & 1u ? 1.1f : 2.3f, 0), v3(cosf(a) * 0.75f, 0, sinf(a) * 0.75f), v3(0, 1, 0), 0.5f, 1.1f); }
}
static void shape_column(Build *b)
{
    M34 keep = b->m; b_color(b, 255, 255, 255); b->m = m34_move(keep, 0, -0.3f, 0); b_art_fine(b, ART_pillar, 1u + TILE_PLASTER); if (!b->far) { b->m = m34_scale(m34_turn_z(m34_turn_y(m34_move(keep, 1.5f, 0.45f, 1.3f), 0.6f), 1.5f), 0.7f, 0.42f, 0.7f); b_art_fine(b, ART_pillar, 1u + TILE_PLASTER); } b->m = keep;
}
static void shape_deadtree(Build *b) { M34 keep = b->m; b_color(b, 176, 168, 176); b->m = m34_scale(m34_move(keep, 0, -0.1f, 0), 0.78f, 0.80f, 1.1f); b_art_fine(b, ART_oak, 1u + TILE_BARK); b->m = keep; b_sway_by_height(b, 0, 2, 6, 0.08f); }
static void shape_slag(Build *b, int vent)
{
    U32 i; M34 keep = b->m; b->vary = 0.1f; b_color(b, 84, 72, 74); b_tile(b, TILE_ASH, 0.35f);
    if (vent) { F32 p[6][2] = { { 1.9f, -0.3f }, { 1.45f, 0.35f }, { 1.0f, 0.85f }, { 0.74f, 1.2f }, { 0.52f, 1.12f }, { 0.45f, 0.75f } }; b_lathe(b, p, 6, 11, 0); b_plain(b); b_glow(b, 255, 120, 36, 1); { F32 q[2][2] = { { 0.5f, 0.78f }, { 0, 0.82f } }; b_lathe(b, q, 2, 9, 0); } }
    else { b_plain(b); b_color(b, 118, 92, 92); b->m = m34_scale(m34_move(keep, 0, -0.3f, 0), 1.0f, 1.7f, 1.05f); b_art_fine(b, ART_rock, 1u + TILE_CLIFF); b->m = keep; }
    b_plain(b); for (i = 0; i < 11u; i++) { F32 a = (F32)i * 2.4f, y = 0.05f + 0.1f * (F32)i, r = vent ? 1.62f - 0.72f * y : 1.24f; if (!vent) break; b_glow(b, 255, 100 + 6 * i, 34, 0.9f); b_stick(b, v3(sinf(a) * r, y, cosf(a) * r), v3(sinf(a + 0.3f) * r * 0.93f, y + 0.26f, cosf(a + 0.3f) * r * 0.93f), 0.05f, 0.010f, 3); }
    b->vary = 0;
}
static void shape_lamppost(Build *b)
{
    M34 keep = b->m; b_color(b, 255, 255, 255); b_art(b, ART_lamppost); b->m = m34_scale(m34_move(keep, 0, 2.28f, 0.95f), 1.55f, 1.55f, 1.55f); b_art(b, ART_lantern); b->m = keep;
}
static void shape_house(Build *b)
{   /* box 7.2 x 9.2; the door looks along +z. The sculpted gables are open, so boards and plaster close them. */
    U32 i; b_color(b, 226, 206, 176); b_tile(b, TILE_PLASTER, 0.3f); for (i = 0; i < 2u; i++) { F32 z = i ? 3.95f : -3.95f; b_tri(b, v3(-3.0f, 4.0f, z), v3(3.0f, 4.0f, z), v3(0, 7.5f, z)); } b_plain(b);
    b_color(b, 255, 255, 255); b_art(b, ART_house);
}
static void shape_inn(Build *b) { M34 keep = b->m; b_color(b, 255, 255, 255); b->m = m34_scale(keep, 0.86f, 0.86f, 0.86f); b_art(b, ART_inn); b->m = keep; }
static void shape_tent(Build *b) { b_color(b, 255, 255, 255); b_art(b, ART_tent); }
static void shape_well(Build *b)
{
    U32 i; M34 keep = b->m; b_color(b, 255, 255, 255); b->m = m34_move(keep, 0, -0.08f, 0); b_art(b, ART_well); b->m = keep; b_color(b, 40, 66, 92); { F32 q[2][2] = { { 1.03f, 0.55f }, { 0, 0.56f } }; b_lathe(b, q, 2, 12, 0); }
    b_color(b, 132, 96, 70); b_tile(b, TILE_BARK, 0.9f); b_stick(b, v3(-1.18f, 0.3f, 0), v3(-1.18f, 2.75f, 0), 0.12f, 0.10f, 7); b_stick(b, v3(1.18f, 0.3f, 0), v3(1.18f, 2.75f, 0), 0.12f, 0.10f, 7); b_stick(b, v3(-1.35f, 2.1f, 0), v3(1.35f, 2.1f, 0), 0.10f, 0.10f, 7); b_stick(b, v3(0, 2.1f, 0), v3(0, 1.1f, 0), 0.02f, 0.02f, 3);
    b_tile(b, TILE_PLANK, 0.8f); b_box_at(b, 0, 0.85f, 0, 0.36f, 0.32f, 0.36f); for (i = 0; i < 2u; i++) b_box_at(b, i ? 1.5f : -1.5f, 2.5f, 0, 0.12f, 0.14f, 2.2f);
    b_color(b, 110, 112, 128); b_tile(b, TILE_SHINGLE, 0.55f); for (i = 0; i < 2u; i++) { b->m = m34_turn_x(m34_move(keep, 0, 3.52f, 0), i ? 0.70f : -0.70f); b_box_at(b, 0, -0.10f, i ? 0.72f : -0.72f, 3.5f, 0.13f, 1.52f); } b->m = keep; b_plain(b);
}
static void shape_stall(Build *b)
{
    U32 i; b_color(b, 255, 255, 255); b_art(b, ART_stall);
    for (i = 0; i < 12u; i++) { static const U8 fruit[4][3] = { { 208, 64, 46 }, { 232, 160, 50 }, { 120, 160, 60 }, { 160, 90, 160 } }; b_color(b, fruit[i / 3u][0], fruit[i / 3u][1], fruit[i / 3u][2]); if (!b->far) b_ball_at(b, -1.3f + 0.8f * (F32)(i / 3u) + 0.2f * (F32)(i % 3u), 1.12f, 0.95f + 0.14f * (F32)(i % 2u), 0.12f, 5, 0, 1); }
    { M34 keep = b->m; b_color(b, 255, 255, 255); b->m = m34_move(keep, 1.4f, 2.0f, 0.95f); b_art(b, ART_lantern); b->m = keep; }
}
static void shape_beacon(Build *b)
{
    b_color(b, 255, 255, 255); { M34 keep = b->m; b->m = m34_move(keep, 0, -0.4f, 0); b_art_fine(b, ART_beacon, 1u + TILE_BLOCK); b->m = keep; }
    b_color(b, 92, 84, 82); b_tile(b, TILE_STEEL, 0.5f); { F32 q[5][2] = { { 0.5f, 4.6f }, { 1.1f, 5.2f }, { 1.55f, 5.95f }, { 1.38f, 5.98f }, { 0, 5.45f } }; b_lathe(b, q, 5, 14, 1); } b_plain(b);
}
static void shape_gate(Build *b)
{   /* an arch over stairs that go down into the dark */
    U32 i; b_glow(b, 10, 12, 22, 0.95f); b_quad(b, v3(-2.6f, 0.02f, -0.35f), v3(2.6f, 0.02f, -0.35f), v3(2.6f, 5.0f, -0.35f), v3(-2.6f, 5.0f, -0.35f)); b_quad(b, v3(2.6f, 0.02f, -0.37f), v3(-2.6f, 0.02f, -0.37f), v3(-2.6f, 5.0f, -0.37f), v3(2.6f, 5.0f, -0.37f)); b_tri(b, v3(-2.6f, 5.0f, -0.35f), v3(2.6f, 5.0f, -0.35f), v3(0, 7.0f, -0.35f)); b_tri(b, v3(2.6f, 5.0f, -0.37f), v3(-2.6f, 5.0f, -0.37f), v3(0, 7.0f, -0.37f));
    b_color(b, 138, 134, 140); b_tile(b, TILE_FLAG, 0.4f); for (i = 0; i < 4u; i++) b_box_at(b, 0, -0.25f, 0.2f + 0.55f * (F32)i, 5.0f, 0.42f - 0.07f * (F32)i, 0.55f); b_plain(b);
    b_color(b, 255, 255, 255); { M34 keep = b->m; b->m = m34_move(keep, 0, -0.25f, 0); b_art_fine(b, ART_gate, 1u + TILE_BLOCK); b->m = keep; }
}
static void shape_tower(Build *b) { M34 keep = b->m; b_color(b, 255, 255, 255); b->m = m34_move(keep, 0, -2.0f, 0); b_art_fine(b, ART_tower, 1u + TILE_BLOCK); b->m = keep; }
static void shape_greatlamp(Build *b) { M34 keep = b->m; b_color(b, 255, 255, 255); b->m = m34_move(keep, 0, -0.12f, 0); b_art(b, ART_greatlamp); b->m = keep; }
static void shape_stone(Build *b) { M34 keep = b->m; b_color(b, 255, 255, 255); b->m = m34_scale(m34_turn_z(m34_move(keep, 0, -0.1f, 0), 0.05f), 1, 1, 1.35f); b_art(b, ART_stone); b->m = keep; }
static void shape_wreck(Build *b) { M34 keep = b->m; b_color(b, 255, 250, 245); b->m = m34_turn_z(m34_move(keep, 0.4f, -1.4f, 0), 0.30f); b_art(b, ART_wreck); b->m = keep; }
static void shape_belltower(Build *b) { M34 keep = b->m; b_color(b, 255, 255, 255); b->m = m34_scale(m34_turn_z(m34_turn_x(m34_move(keep, 0, -1.2f, 0), 0.06f), -0.09f), 1.02f, 1, 1.02f); b_art_fine(b, ART_belltower, 1u + TILE_BLOCK); b->m = keep; }
static void shape_forge(Build *b)
{
    U32 i; M34 keep = b->m; b_color(b, 255, 255, 255); b->m = m34_move(keep, 0, -0.05f, -0.2f); b_art(b, ART_forge); b->m = keep;
    b_color(b, 112, 82, 62); b_tile(b, TILE_BARK, 0.8f); b_stick(b, v3(2.2f, 0, 1.4f), v3(2.2f, 0.75f, 1.4f), 0.36f, 0.34f, 10); b_color(b, 118, 120, 132); b_tile(b, TILE_STEEL, 0.8f); b_box_at(b, 2.2f, 0.75f, 1.4f, 0.42f, 0.18f, 0.34f); b_box_at(b, 2.2f, 0.93f, 1.4f, 1.0f, 0.24f, 0.42f); b_stick(b, v3(2.7f, 1.06f, 1.4f), v3(3.05f, 1.08f, 1.4f), 0.13f, 0.02f, 8);
    b_color(b, 112, 82, 62); b_tile(b, TILE_PLANK, 0.8f); for (i = 0; i < 2u; i++) { b_stick(b, v3(-2.4f, 0, i ? 1.4f : 0), v3(-2.4f, 1.3f, i ? 1.4f : 0), 0.07f, 0.06f, 5); } b_stick(b, v3(-2.4f, 1.15f, -0.2f), v3(-2.4f, 1.15f, 1.6f), 0.05f, 0.05f, 5); b_color(b, 160, 164, 178); b_tile(b, TILE_STEEL, 0.8f); for (i = 0; i < 3u; i++) b_box_at(b, -2.32f, 0.35f, 0.2f + 0.45f * (F32)i, 0.05f, 1.0f, 0.12f); b_plain(b);
}
static void shape_fence(Build *b) { U32 i; b_color(b, 136, 100, 74); b_tile(b, TILE_BARK, 0.8f); for (i = 0; i < 3u; i++) b_stick(b, v3(-1.5f + 1.5f * (F32)i, -0.3f, 0), v3(-1.5f + 1.5f * (F32)i, 1.15f, 0), 0.09f, 0.07f, 5); b_stick(b, v3(-1.6f, 0.5f, 0.05f), v3(1.6f, 0.45f, 0.05f), 0.055f, 0.05f, 4); b_stick(b, v3(-1.6f, 0.95f, 0.05f), v3(1.6f, 0.92f, 0.05f), 0.055f, 0.05f, 4); }
static void shape_crate(Build *b) { M34 keep = b->m; b_color(b, 255, 255, 255); b->m = m34_scale(m34_move(keep, 0, -0.03f, 0), 0.85f, 0.85f, 0.85f); b_art(b, ART_goods); b->m = keep; }
static void shape_campfire(Build *b)
{
    U32 i; b->vary = 0.1f; for (i = 0; i < 8u; i++) { F32 a = TAU_F * (F32)i / 8.0f; b_color(b, 118, 112, 114); b_tile(b, TILE_CLIFF, 0.9f); b_ball_at(b, sinf(a) * 0.75f, 0.08f, cosf(a) * 0.75f, 0.24f, 3, 0.2f, 0); } for (i = 0; i < 5u; i++) { F32 a = TAU_F * (F32)i / 5.0f; b_color(b, 92, 66, 52); b_tile(b, TILE_BARK, 0.9f); b_stick(b, v3(sinf(a) * 0.62f, 0.06f, cosf(a) * 0.62f), v3(-sinf(a) * 0.08f, 0.62f, -cosf(a) * 0.08f), 0.09f, 0.06f, 5); } b_plain(b); b_glow(b, 255, 120, 40, 1); b_ball_at(b, 0, 0.1f, 0, 0.36f, 4, 0.2f, 0); b->vary = 0;
}
static void shape_bloom(Build *b)
{
    U32 i, k; b_color(b, 92, 128, 84); b_stick(b, v3(0, -0.1f, 0), v3(0.05f, 0.62f, 0), 0.035f, 0.025f, 4); for (i = 0; i < 3u; i++) { M34 keep = b->m; b->m = m34_turn_x(m34_turn_y(m34_move(keep, 0, 0.1f + 0.1f * (F32)i, 0), 2.1f * (F32)i), -0.5f); b_leaf(b, 0.42f, 0.08f, 0.14f); b->m = keep; }
    for (k = 0; k < 2u; k++) for (i = 0; i < 7u; i++) { M34 keep = b->m; b->m = m34_turn_x(m34_turn_y(m34_move(keep, 0.05f, 0.62f + 0.03f * (F32)k, 0), TAU_F * ((F32)i + 0.5f * (F32)k) / 7.0f), k ? -1.0f : -0.45f); b_glow(b, 255, k ? 176 : 118, k ? 84 : 62, 0.65f); b_leaf(b, k ? 0.22f : 0.34f, 0.07f, 0.05f); b->m = keep; } b_glow(b, 255, 232, 150, 1); b_ball_at(b, 0.05f, 0.68f, 0, 0.075f, 4, 0, 1); b_sway_by_height(b, 0, 0, 1, 0.12f);
}
static void shape_ore(Build *b) { U32 i; shape_rock(b, 215, 208, 230); for (i = 0; i < 6u; i++) { F32 a = (F32)i * 1.9f; M34 keep = b->m; b->m = m34_move(keep, sinf(a) * 0.65f, 0.55f + 0.1f * (F32)(i & 1u), cosf(a) * 0.55f); if (i & 1u) b_glow(b, 150, 214, 255, 0.75f); else b_glow(b, 236, 200, 130, 0.7f); b_crystal(b, 0.13f, 0.75f, 0.65f, a); b->m = keep; } }
static void shape_chest(Build *b, int open)
{
    U32 i; M34 keep = b->m; if (!open) { b_color(b, 255, 255, 255); b_art(b, ART_chest); return; }
    b->vary = 0.05f; b_color(b, 128, 84, 58); b_tile(b, TILE_PLANK, 0.8f); b_box(b, 1.3f, 0.62f, 0.86f); b_color(b, 206, 164, 84); b_box_at(b, 0, 0, 0, 1.36f, 0.1f, 0.92f); for (i = 0; i < 2u; i++) b_box_at(b, i ? 0.52f : -0.52f, 0, 0, 0.14f, 0.66f, 0.92f); if (open) { b_glow(b, 60, 44, 40, 0.4f); b_box_at(b, 0, 0.56f, 0, 1.1f, 0.08f, 0.68f); }
    b->m = m34_turn_x(m34_move(keep, 0, 0.62f, -0.43f), open ? -1.9f : 0); { U32 k; for (k = 0; k < 5u; k++) { F32 a0 = PI_F * (F32)k / 5.0f, a1 = PI_F * (F32)(k + 1u) / 5.0f, y0 = sinf(a0) * 0.4f, y1 = sinf(a1) * 0.4f, z0 = 0.43f + cosf(a0) * 0.43f, z1 = 0.43f + cosf(a1) * 0.43f; b_color(b, 142, 94, 64); b_quad(b, v3(-0.65f, y0, z0), v3(0.65f, y0, z0), v3(0.65f, y1, z1), v3(-0.65f, y1, z1)); b_quad(b, v3(-0.65f, y1, z1), v3(0.65f, y1, z1), v3(0.65f, y0, z0), v3(-0.65f, y0, z0)); b_tri(b, v3(0.65f, y0, z0), v3(0.65f, 0, 0.43f), v3(0.65f, y1, z1)); b_tri(b, v3(-0.65f, y1, z1), v3(-0.65f, 0, 0.43f), v3(-0.65f, y0, z0)); } } b_color(b, 206, 164, 84); b_box_at(b, 0, -0.12f, 0.88f, 0.26f, 0.3f, 0.08f); b->m = keep; b->vary = 0;
}
/* A lamp nobody has lit for long, and a bell between two posts: the curios of a descent. */
static void shape_cold_lamp(Build *b)
{
    U32 i; b->vary = 0.05f; b_color(b, 120, 116, 128); b_tile(b, TILE_BLOCK, 0.4f); b_taper(b, 1.7f, 0.35f, 1.7f, 1.5f, 1.5f); b_taper(b, 1.0f, 1.25f, 1.0f, 0.7f, 0.7f);
    b_color(b, 74, 66, 70); b_box_at(b, 0, 1.25f, 0, 1.15f, 0.14f, 1.15f); b_color(b, 92, 108, 128); b_box_at(b, 0, 1.39f, 0, 0.72f, 0.95f, 0.72f); b_color(b, 74, 66, 70);
    for (i = 0; i < 4u; i++) b_box_at(b, i & 1u ? 0.42f : -0.42f, 1.39f, i & 2u ? 0.42f : -0.42f, 0.12f, 0.95f, 0.12f);
    b_box_at(b, 0, 2.34f, 0, 1.15f, 0.12f, 1.15f); { M34 keep = b->m; b->m = m34_move(keep, 0, 2.46f, 0); b_cone(b, 0.75f, 0.6f, 6, 0); b->m = keep; } b_plain(b); b->vary = 0;
}
static void shape_quiet_bell(Build *b)
{
    static const F32 p[6][2] = { { 0, 2.35f }, { 0.22f, 2.3f }, { 0.36f, 1.95f }, { 0.42f, 1.5f }, { 0.68f, 1.12f }, { 0.58f, 1.14f } }; M34 keep = b->m; U32 i;
    b->vary = 0.05f; b_color(b, 120, 116, 128); b_tile(b, TILE_BLOCK, 0.4f); b_box_at(b, 0, 0, 0, 2.7f, 0.22f, 1.1f); b_color(b, 118, 86, 64); b_tile(b, TILE_BARK, 0.7f);
    for (i = 0; i < 2u; i++) b_box_at(b, i ? 1.1f : -1.1f, 0.2f, 0, 0.24f, 2.6f, 0.3f);
    b_box_at(b, 0, 2.65f, 0, 2.9f, 0.26f, 0.38f); b_stick(b, v3(0, 2.3f, 0), v3(0, 2.7f, 0), 0.05f, 0.05f, 5);
    b_color(b, 206, 166, 92); b_tile(b, TILE_STEEL, 0.6f); b_lathe(b, p, 6, 12, 1); b_ball_at(b, 0, 1.1f, 0, 0.14f, 2, 0, 1); b->m = keep; b->vary = 0;
}
static void shape_stair(Build *b) { U32 i; b->vary = 0.05f; b_tile(b, TILE_FLAG, 0.4f); for (i = 0; i < 8u; i++) { F32 a = 0.45f * (F32)i; M34 keep = b->m; b->m = m34_turn_y(keep, a); b_color(b, 140, 136, 150); b_box_at(b, 0, 0.42f * (F32)i, 1.2f, 1.0f, 0.24f, 1.7f); b->m = keep; } b_plain(b); b_glow(b, 255, 224, 160, 0.9f); b_stick(b, v3(0, 0, 0), v3(0, 4.4f, 0), 0.24f, 0.1f, 8); b->vary = 0; }
/* for the walls of a descent: y 0 is the floor, the wall lies at z 0 and the room along +z */
static void shape_sconce(Build *b)
{
    M34 keep = b->m; b_color(b, 58, 52, 54); b_box_at(b, 0, 2.25f, 0.06f, 0.3f, 0.6f, 0.12f); b_stick(b, v3(0, 2.4f, 0.05f), v3(0, 2.5f, 0.42f), 0.05f, 0.04f, 5); b->m = m34_move(keep, 0, 2.5f, 0.42f);
    { F32 p[4][2] = { { 0.05f, 0 }, { 0.2f, 0.12f }, { 0.22f, 0.2f }, { 0, 0.2f } }; b_lathe(b, p, 4, 7, 0); } b_glow(b, 255, 190, 100, 1); b->m = m34_move(keep, 0, 2.68f, 0.42f); b_cone(b, 0.1f, 0.24f, 5, 0); b->m = keep;
}
static void shape_pilaster(Build *b)
{
    b_tile(b, TILE_BLOCK, 0.33f); b->vary = 0.05f; b_color(b, 150, 146, 156); b_box_at(b, 0, 0, 0.15f, 1.5f, 0.5f, 1.1f); b_box_at(b, 0, 0.5f, 0.12f, 1.25f, 0.25f, 0.9f); b_color(b, 132, 128, 140); b_box_at(b, 0, 0.75f, 0.08f, 0.95f, 5.0f, 0.7f); b_color(b, 150, 146, 156); b_box_at(b, 0, 5.6f, 0.12f, 1.25f, 0.3f, 0.9f); b_box_at(b, 0, 5.9f, 0.15f, 1.6f, 1.15f, 1.2f);
}
static void shape_banner(Build *b)
{
    U32 i, from; b_color(b, 96, 74, 52); b_stick(b, v3(-0.75f, 5.1f, 0.32f), v3(0.75f, 5.1f, 0.32f), 0.05f, 0.05f, 5); b_stick(b, v3(0, 5.1f, 0), v3(0, 5.1f, 0.32f), 0.04f, 0.04f, 4);
    b_tile(b, TILE_CLOTH, 0.6f); from = b->count; for (i = 0; i < 6u; i++) { F32 y1 = 5.1f - 0.45f * (F32)i, y0 = y1 - 0.45f, z0 = 0.33f + 0.05f * sinf((F32)i * 1.3f), z1 = 0.33f + 0.05f * sinf((F32)i * 1.3f + 1.3f); if (i == 1 || i == 4) b_color(b, 220, 178, 104); else b_color(b, 128, 48, 58);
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
    U32 i; b->vary = 0.08f; b_tile(b, TILE_CLIFF, 0.7f); for (i = 0; i < 7u; i++) { F32 a = (F32)i * 2.4f, r = 0.14f * (F32)i; M34 keep = b->m; b_color(b, 134, 128, 138); b->m = m34_turn_y(m34_move(keep, sinf(a) * r, -0.04f, cosf(a) * r), a * 1.7f); b_taper(b, 0.34f - 0.03f * (F32)i, 0.2f - 0.015f * (F32)i, 0.26f, 0.2f, 0.18f); b->m = keep; }
}
static void shape_grass(Build *b)
{
    U32 i; b_color(b, 128, 128, 128); for (i = 0; i < 3u; i++) { F32 a = (F32)i * 1.047f + 0.2f, off = 0.12f * ((F32)i - 1.0f); b_card(b, CARD_GRASS, v3(sinf(a) * off, -0.06f, cosf(a) * off), v3(sinf(a) * 0.14f, 0.76f, cosf(a) * 0.14f), v3(cosf(a) * 0.56f, 0, -sinf(a) * 0.56f), v3(0, 1, 0), 1, 1); }
}
