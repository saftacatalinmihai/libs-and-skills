/* shapes.h - every model in Tollmere is built here, from numbers, when the game starts. */
#ifndef TOLLMERE_SHAPES_H
#define TOLLMERE_SHAPES_H

#include <math.h>
#include <stdlib.h>
#include <raylib.h>
#include <raymath.h>

enum { SKIN_PLAIN, SKIN_METAL, SKIN_GLOW, SKIN_GLASS, SKIN_CLOTH };

/* Triangles in the making. Grows; the finished arrays are handed to raylib. */
typedef struct Clay { float *position, *normal, *uv; unsigned char *color; int count, room; float sway, skin; } Clay;

static void clay_init(Clay *c) { c->position = c->normal = c->uv = NULL; c->color = NULL; c->count = c->room = 0; c->sway = 0.0f; c->skin = 0.0f; }
static void clay_vertex(Clay *c, Vector3 p, Vector3 n, Vector3 rgb, float ao)
{
    int i = c->count;
    if (i == c->room)
    {
        c->room = c->room ? c->room * 2 : 3072;
        c->position = (float *)MemRealloc(c->position, (unsigned)(c->room * 3) * sizeof(float));
        c->normal = (float *)MemRealloc(c->normal, (unsigned)(c->room * 3) * sizeof(float));
        c->uv = (float *)MemRealloc(c->uv, (unsigned)(c->room * 2) * sizeof(float));
        c->color = (unsigned char *)MemRealloc(c->color, (unsigned)(c->room * 4));
    }
    c->position[i*3] = p.x; c->position[i*3+1] = p.y; c->position[i*3+2] = p.z;
    c->normal[i*3] = n.x; c->normal[i*3+1] = n.y; c->normal[i*3+2] = n.z;
    c->uv[i*2] = c->sway; c->uv[i*2+1] = c->skin;
    c->color[i*4] = (unsigned char)(Clamp(rgb.x, 0, 1) * 255.0f); c->color[i*4+1] = (unsigned char)(Clamp(rgb.y, 0, 1) * 255.0f);
    c->color[i*4+2] = (unsigned char)(Clamp(rgb.z, 0, 1) * 255.0f); c->color[i*4+3] = (unsigned char)(Clamp(ao, 0, 1) * 255.0f);
    c->count++;
}
static Mesh clay_mesh(Clay *c)
{
    Mesh m = { 0 };
    m.vertexCount = c->count; m.triangleCount = c->count / 3;
    m.vertices = c->position; m.normals = c->normal; m.texcoords = c->uv; m.colors = c->color;
    if (c->count) UploadMesh(&m, false);
    return m;
}

static Vector3 v3(float x, float y, float z) { Vector3 v; v.x = x; v.y = y; v.z = z; return v; }
static float hash1(int a, int b) { unsigned h = (unsigned)a * 374761393u + (unsigned)b * 668265263u; h = (h ^ h >> 13) * 1274126177u; return (float)((h ^ h >> 16) & 0xffffffu) / 16777215.0f; }
static float ease(float a, float b, float x) { x = Clamp((x - a) / (b - a), 0, 1); return x * x * (3.0f - 2.0f * x); }

static void clay_flat(Clay *c, Vector3 a, Vector3 b, Vector3 d, Vector3 rgb, float aa, float ab, float ad)
{
    Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(d, a)));
    clay_vertex(c, a, n, rgb, aa); clay_vertex(c, b, n, rgb, ab); clay_vertex(c, d, n, rgb, ad);
}

/* A slab with softened edges: top, bevel, sides. Turned by `angle` about its own middle. */
static void clay_slab(Clay *c, Vector3 at, Vector3 half, float bevel, float angle, Vector3 rgb, float ao_low)
{
    int i, k; float cs = cosf(angle), sn = sinf(angle);
    float hx[3], hz[3], y[3], ao[3];
    hx[0] = half.x; hx[1] = half.x; hx[2] = half.x - bevel; hz[0] = half.z; hz[1] = half.z; hz[2] = half.z - bevel;
    y[0] = -half.y; y[1] = half.y - bevel; y[2] = half.y; ao[0] = ao_low; ao[1] = 0.9f; ao[2] = 1.0f;
    for (i = 0; i < 4; i++)
    {
        static const float sx[5] = { -1, 1, 1, -1, -1 }, sz[5] = { 1, 1, -1, -1, 1 };
        for (k = 0; k < 2; k++)
        {
            Vector3 p[4]; int j;
            p[0] = v3(sx[i]*hx[k], y[k], sz[i]*hz[k]); p[1] = v3(sx[i+1]*hx[k], y[k], sz[i+1]*hz[k]);
            p[2] = v3(sx[i+1]*hx[k+1], y[k+1], sz[i+1]*hz[k+1]); p[3] = v3(sx[i]*hx[k+1], y[k+1], sz[i]*hz[k+1]);
            for (j = 0; j < 4; j++) p[j] = v3(at.x + p[j].x*cs - p[j].z*sn, at.y + p[j].y, at.z + p[j].x*sn + p[j].z*cs);
            clay_flat(c, p[0], p[1], p[2], rgb, ao[k], ao[k], ao[k+1]); clay_flat(c, p[0], p[2], p[3], rgb, ao[k], ao[k+1], ao[k+1]);
        }
    }
    {
        Vector3 p[4]; static const float sx[4] = { -1, 1, 1, -1 }, sz[4] = { 1, 1, -1, -1 };
        for (i = 0; i < 4; i++) p[i] = v3(at.x + sx[i]*hx[2]*cs - sz[i]*hz[2]*sn, at.y + y[2], at.z + sx[i]*hx[2]*sn + sz[i]*hz[2]*cs);
        clay_flat(c, p[0], p[1], p[2], rgb, 1, 1, 1); clay_flat(c, p[0], p[2], p[3], rgb, 1, 1, 1);
    }
}

/* Turned on a wheel: profile is pairs of radius and height, from below. */
static void clay_lathe(Clay *c, Vector3 at, const float *profile, int points, int sides, Vector3 low, Vector3 high, float ao_low, float ao_high)
{
    int i, k;
    for (k = 0; k + 1 < points; k++)
    {
        float r0 = profile[k*2], y0 = profile[k*2+1], r1 = profile[k*2+2], y1 = profile[k*2+3];
        float f0 = (float)k / (float)(points - 1), f1 = (float)(k + 1) / (float)(points - 1);
        /* smooth along the profile: average the slopes that meet */
        float ax = k > 0 ? r1 - profile[k*2-2] : r1 - r0, ay = k > 0 ? y1 - profile[k*2-1] : y1 - y0;
        float bx = k + 2 < points ? profile[k*2+4] - r0 : r1 - r0, by = k + 2 < points ? profile[k*2+5] - y0 : y1 - y0;
        for (i = 0; i < sides; i++)
        {
            float a0 = (float)i / (float)sides * 2*PI, a1 = (float)(i + 1) / (float)sides * 2*PI;
            Vector3 p[4], n[4], c0 = Vector3Lerp(low, high, f0), c1 = Vector3Lerp(low, high, f1); float o0 = Lerp(ao_low, ao_high, f0), o1 = Lerp(ao_low, ao_high, f1);
            p[0] = v3(at.x + cosf(a0)*r0, at.y + y0, at.z + sinf(a0)*r0); p[1] = v3(at.x + cosf(a1)*r0, at.y + y0, at.z + sinf(a1)*r0);
            p[2] = v3(at.x + cosf(a1)*r1, at.y + y1, at.z + sinf(a1)*r1); p[3] = v3(at.x + cosf(a0)*r1, at.y + y1, at.z + sinf(a0)*r1);
            n[0] = Vector3Normalize(v3(cosf(a0)*ay, -ax, sinf(a0)*ay)); n[1] = Vector3Normalize(v3(cosf(a1)*ay, -ax, sinf(a1)*ay));
            n[2] = Vector3Normalize(v3(cosf(a1)*by, -bx, sinf(a1)*by)); n[3] = Vector3Normalize(v3(cosf(a0)*by, -bx, sinf(a0)*by));
            clay_vertex(c, p[0], n[0], c0, o0); clay_vertex(c, p[2], n[2], c1, o1); clay_vertex(c, p[1], n[1], c0, o0);
            clay_vertex(c, p[0], n[0], c0, o0); clay_vertex(c, p[3], n[3], c1, o1); clay_vertex(c, p[2], n[2], c1, o1);
        }
    }
}

/* A lump: a sphere pushed about by noise. smooth = 0 leaves its facets. */
static void clay_lump(Clay *c, Vector3 at, Vector3 size, int detail, float rough, int seed, int smooth, Vector3 low, Vector3 high)
{
    int i, k, j;
    for (k = 0; k < detail; k++) for (i = 0; i < detail * 2; i++)
    {
        Vector3 p[4], n[4], col[4]; float ao[4];
        for (j = 0; j < 4; j++)
        {
            int ii = (i + (j == 1 || j == 2)) % (detail * 2), kk = k + (j >= 2);
            float a = (float)ii / (float)(detail * 2) * 2*PI, b = ((float)kk / (float)detail - 0.5f) * PI, r = 1.0f;
            Vector3 d = v3(cosf(a)*cosf(b), sinf(b), sinf(a)*cosf(b));
            r += rough * (sinf(d.x*3.1f + (float)seed) * cosf(d.z*2.7f + (float)seed*1.7f) + 0.5f*sinf(d.y*5.3f + d.x*4.1f + (float)seed*0.6f));
            if (!smooth && kk > 0 && kk < detail) r += rough * (hash1(ii + seed*31, kk) - 0.5f) * 0.9f;
            p[j] = v3(at.x + d.x*size.x*r, at.y + d.y*size.y*r, at.z + d.z*size.z*r); n[j] = Vector3Normalize(v3(d.x/size.x, d.y/size.y, d.z/size.z));
            col[j] = Vector3Lerp(low, high, Clamp(d.y*0.5f + 0.5f, 0, 1)); ao[j] = 0.45f + 0.55f*Clamp(d.y*0.7f + 0.6f, 0, 1);
        }
        if (smooth)
        {
            static const int order[6] = { 0, 2, 1, 0, 3, 2 };
            for (j = 0; j < 6; j++) clay_vertex(c, p[order[j]], n[order[j]], col[order[j]], ao[order[j]]);
        }
        else { clay_flat(c, p[0], p[2], p[1], Vector3Lerp(col[0], col[2], 0.5f), ao[0], ao[2], ao[1]); clay_flat(c, p[0], p[3], p[2], Vector3Lerp(col[0], col[2], 0.5f), ao[0], ao[3], ao[2]); }
    }
}

/* One blade of grass or reed: a bent strip with a light tip. It moves with the wind. */
static void clay_blade(Clay *c, Vector3 at, float height, float width, float angle, float bend, Vector3 low, Vector3 high, float stiff)
{
    float cs = cosf(angle), sn = sinf(angle), keep = c->sway; int k; Vector3 up = Vector3Normalize(v3(cs*bend, 1.0f, sn*bend));
    for (k = 0; k < 2; k++)
    {
        float f0 = (float)k * 0.5f, f1 = f0 + 0.5f, w0 = width * (1.0f - f0*0.55f), w1 = k ? 0.0f : width * 0.72f;
        Vector3 m0 = v3(at.x + cs*bend*f0*f0*height, at.y + height*f0, at.z + sn*bend*f0*f0*height), m1 = v3(at.x + cs*bend*f1*f1*height, at.y + height*f1, at.z + sn*bend*f1*f1*height);
        Vector3 a = v3(m0.x - sn*w0, m0.y, m0.z + cs*w0), b = v3(m0.x + sn*w0, m0.y, m0.z - cs*w0), d = v3(m1.x + sn*w1, m1.y, m1.z - cs*w1), e = v3(m1.x - sn*w1, m1.y, m1.z + cs*w1);
        Vector3 c0 = Vector3Lerp(low, high, f0), c1 = Vector3Lerp(low, high, f1); float o0 = 0.45f + 0.55f*f0, o1 = 0.45f + 0.55f*f1, s0 = 0.02f + f0*f0*stiff, s1 = 0.02f + f1*f1*stiff;
        c->sway = s0; clay_vertex(c, a, up, c0, o0); clay_vertex(c, b, up, c0, o0); c->sway = s1; clay_vertex(c, d, up, c1, o1);
        if (!k) { c->sway = s0; clay_vertex(c, a, up, c0, o0); c->sway = s1; clay_vertex(c, d, up, c1, o1); clay_vertex(c, e, up, c1, o1); }
    }
    c->sway = keep;
}

static void clay_pole(Clay *c, Vector3 a, Vector3 b, float r0, float r1, int sides, Vector3 rgb)
{
    int i; Vector3 way = Vector3Normalize(Vector3Subtract(b, a)), side = Vector3Normalize(Vector3CrossProduct(way, fabsf(way.y) > 0.9f ? v3(1, 0, 0) : v3(0, 1, 0))), other = Vector3CrossProduct(way, side);
    for (i = 0; i < sides; i++)
    {
        float t0 = (float)i / (float)sides * 2*PI, t1 = (float)(i + 1) / (float)sides * 2*PI;
        Vector3 n0 = Vector3Add(Vector3Scale(side, cosf(t0)), Vector3Scale(other, sinf(t0))), n1 = Vector3Add(Vector3Scale(side, cosf(t1)), Vector3Scale(other, sinf(t1)));
        Vector3 p0 = Vector3Add(a, Vector3Scale(n0, r0)), p1 = Vector3Add(a, Vector3Scale(n1, r0)), q0 = Vector3Add(b, Vector3Scale(n0, r1)), q1 = Vector3Add(b, Vector3Scale(n1, r1));
        clay_vertex(c, p0, n0, rgb, 0.7f); clay_vertex(c, p1, n1, rgb, 0.7f); clay_vertex(c, q1, n1, rgb, 1); clay_vertex(c, p0, n0, rgb, 0.7f); clay_vertex(c, q1, n1, rgb, 1); clay_vertex(c, q0, n0, rgb, 1);
        clay_vertex(c, b, way, rgb, 1); clay_vertex(c, q0, way, rgb, 1); clay_vertex(c, q1, way, rgb, 1);
    }
}

/* ---- things ---- */

static void clay_boulder(Clay *c, Vector3 at, float size, int seed)
{
    Vector3 rock = Vector3Lerp(v3(0.50f, 0.49f, 0.53f), v3(0.60f, 0.54f, 0.50f), hash1(seed, 3)), moss = v3(0.44f, 0.52f, 0.27f);
    clay_lump(c, v3(at.x, at.y + size*0.42f, at.z), v3(size*0.98f, size*0.80f, size*0.92f), 6, 0.13f, seed, 0, Vector3Scale(rock, 0.72f), Vector3Lerp(rock, moss, 0.55f));
    clay_lump(c, v3(at.x + size*(hash1(seed, 5) - 0.5f)*1.5f, at.y + size*0.16f, at.z + size*0.75f), v3(size*0.42f, size*0.32f, size*0.38f), 5, 0.14f, seed + 9, 0, Vector3Scale(rock, 0.7f), rock);
}
/* One standing stone: a tapering block with seven uneven sides. */
static void clay_menhir(Clay *c, Vector3 at, int seed)
{
    int k, i; float h = 1.0f + hash1(seed, 2)*0.4f, lean = (hash1(seed, 1) - 0.5f)*0.18f; Vector3 rock = Vector3Lerp(v3(0.58f, 0.55f, 0.57f), v3(0.66f, 0.57f, 0.50f), hash1(seed, 3)), moss = v3(0.44f, 0.52f, 0.25f), p[5][8];
    for (k = 0; k < 5; k++) for (i = 0; i < 8; i++)
    {
        static const float wide[5] = { 0.42f, 0.40f, 0.35f, 0.27f, 0.10f }, up[5] = { -0.05f, 0.30f, 0.72f, 0.95f, 1.03f }; float a = (float)(i % 7)/7.0f*2*PI + 0.3f, r = wide[k]*(0.86f + 0.28f*hash1(seed + i % 7, 20 + (k > 2 ? 2 : k)));
        p[k][i] = v3(at.x + cosf(a)*r + lean*up[k], at.y + up[k]*h + (k > 1 ? 0.10f*cosf(a + (float)seed) : 0), at.z + sinf(a)*r*0.82f);
    }
    for (k = 0; k < 4; k++) for (i = 0; i < 7; i++)
    {
        Vector3 col = Vector3Lerp(Vector3Scale(rock, 0.80f + 0.25f*hash1(seed + i, k)), moss, k == 3 ? 0.65f : k == 2 ? 0.18f : 0.0f); float low = k ? 0.75f + 0.08f*(float)k : 0.30f, high = 0.75f + 0.08f*(float)(k + 1);
        clay_flat(c, p[k][i], p[k+1][i+1], p[k][i+1], col, low, high, low); clay_flat(c, p[k][i], p[k+1][i], p[k+1][i+1], col, low, high, high);
    }
}
static void clay_tree(Clay *c, Vector3 at, float size, int seed)
{
    static const float palette[5][3] = { { 0.93f, 0.62f, 0.24f }, { 0.87f, 0.42f, 0.25f }, { 0.62f, 0.66f, 0.30f }, { 0.96f, 0.74f, 0.36f }, { 0.80f, 0.34f, 0.34f } };
    int k, n = 5; const float *p = palette[(int)(hash1(seed, 1) * 4.99f)]; Vector3 leaf = v3(p[0], p[1], p[2]); float h = size * (0.95f + 0.4f*hash1(seed, 2)), keep = c->sway;
    Vector3 bark = v3(0.40f, 0.29f, 0.27f), top = v3(at.x + (hash1(seed, 3) - 0.5f)*0.25f*size, at.y + h, at.z + (hash1(seed, 4) - 0.5f)*0.2f*size);
    clay_pole(c, v3(at.x, at.y - 0.1f, at.z), top, 0.10f*size, 0.05f*size, 7, bark);
    for (k = 0; k < n; k++)
    {
        float a = (float)k * 2.39996f + (float)seed, r = k ? 0.34f*size : 0.0f, s = (k ? 0.40f : 0.52f)*size*(0.85f + 0.3f*hash1(seed, 20 + k));
        Vector3 q = v3(top.x + cosf(a)*r, top.y + (k ? (hash1(seed, 30 + k) - 0.55f)*0.42f*size : 0.22f*size), top.z + sinf(a)*r);
        c->sway = 0.30f + 0.2f*hash1(seed, 40 + k);
        clay_lump(c, q, v3(s, s*0.78f, s), 8, 0.10f, seed*7 + k, 1, Vector3Scale(leaf, 0.62f), Vector3Lerp(leaf, v3(1.0f, 0.88f, 0.55f), 0.32f));
    }
    c->sway = keep;
}
static void clay_tuft(Clay *c, Vector3 at, int blades, float height, int seed)
{
    int k; Vector3 low = v3(0.30f, 0.40f, 0.18f), high = Vector3Lerp(v3(0.66f, 0.70f, 0.30f), v3(0.90f, 0.74f, 0.36f), hash1(seed, 2));
    for (k = 0; k < blades; k++) { float a = hash1(seed, k*3) * 2*PI, r = hash1(seed, k*3 + 1) * 0.10f; clay_blade(c, v3(at.x + cosf(a)*r, at.y, at.z + sinf(a)*r), height*(0.6f + 0.6f*hash1(seed, k*3 + 2)), 0.014f, a, 0.35f + 0.4f*hash1(seed, k + 50), low, high, 0.6f); }
}
static void clay_flowers(Clay *c, Vector3 at, int seed)
{
    int k; Vector3 petal = hash1(seed, 1) < 0.5f ? v3(0.98f, 0.93f, 0.88f) : v3(0.98f, 0.62f, 0.60f);
    for (k = 0; k < 4; k++) { float a = hash1(seed, k)*2*PI, r = 0.05f + hash1(seed, k + 9)*0.2f, h = 0.10f + hash1(seed, k + 19)*0.10f; Vector3 p = v3(at.x + cosf(a)*r, at.y, at.z + sinf(a)*r); clay_blade(c, p, h, 0.008f, a, 0.1f, v3(0.3f, 0.42f, 0.2f), v3(0.45f, 0.55f, 0.25f), 0.3f); c->sway = 0.3f; clay_lump(c, v3(p.x, p.y + h, p.z), v3(0.030f, 0.018f, 0.030f), 3, 0.0f, 1, 1, petal, petal); c->sway = 0.0f; }
}

static Mesh shape_reeds(void)
{
    Clay c; int k; clay_init(&c);
    for (k = 0; k < 46; k++)
    {
        float a = hash1(k, 1)*2*PI, r = sqrtf(hash1(k, 2))*0.43f, h = 0.75f + 0.45f*hash1(k, 3); Vector3 p = v3(cosf(a)*r, 0.0f, sinf(a)*r);
        clay_blade(&c, p, h, 0.024f, hash1(k, 4)*2*PI, 0.10f + 0.22f*hash1(k, 5), v3(0.30f, 0.38f, 0.16f), k % 3 ? v3(0.74f, 0.72f, 0.32f) : v3(0.93f, 0.78f, 0.42f), 0.75f);
        if (k % 5 == 0) { c.sway = 0.4f; clay_pole(&c, p, v3(p.x, h*0.98f, p.z), 0.008f, 0.007f, 4, v3(0.55f, 0.55f, 0.28f)); c.sway = 0.55f; clay_pole(&c, v3(p.x, h*0.86f, p.z), v3(p.x, h*1.10f, p.z), 0.030f, 0.026f, 6, v3(0.48f, 0.27f, 0.17f)); c.sway = 0.0f; }
    }
    return clay_mesh(&c);
}
static Mesh shape_lily(void)
{
    Clay c; int i, sides = 40; Vector3 green = v3(0.36f, 0.56f, 0.32f), light = v3(0.62f, 0.76f, 0.38f), rim = v3(0.80f, 0.52f, 0.36f); clay_init(&c);
    for (i = 0; i < sides; i++)
    {
        float a0 = 0.16f + (float)i / (float)sides * (2*PI - 0.32f), a1 = 0.16f + (float)(i + 1) / (float)sides * (2*PI - 0.32f), r = 0.445f; int vein = i % 5 == 0;
        Vector3 m = v3(0, 0.035f, 0), p0 = v3(cosf(a0)*r, 0.03f, sinf(a0)*r), p1 = v3(cosf(a1)*r, 0.03f, sinf(a1)*r), q0 = v3(cosf(a0)*(r+0.03f), 0.085f, sinf(a0)*(r+0.03f)), q1 = v3(cosf(a1)*(r+0.03f), 0.085f, sinf(a1)*(r+0.03f)), b0 = v3(cosf(a0)*r*0.93f, -0.05f, sinf(a0)*r*0.93f), b1 = v3(cosf(a1)*r*0.93f, -0.05f, sinf(a1)*r*0.93f), up = v3(0, 1, 0);
        Vector3 col = vein ? light : green;
        clay_vertex(&c, m, up, light, 1); clay_vertex(&c, p1, up, col, 0.92f); clay_vertex(&c, p0, up, col, 0.92f);
        clay_flat(&c, p0, p1, q1, rim, 0.8f, 0.8f, 1); clay_flat(&c, p0, q1, q0, rim, 0.8f, 1, 1); clay_flat(&c, b0, q0, q1, Vector3Scale(rim, 0.75f), 0.5f, 1, 1); clay_flat(&c, b0, q1, b1, Vector3Scale(rim, 0.75f), 0.5f, 1, 0.5f);
    }
    for (i = 0; i < 9; i++) { float a = (float)i / 9.0f * 2*PI; clay_lump(&c, v3(0.30f + cosf(a)*0.055f, 0.085f, 0.30f*0.8f + sinf(a)*0.055f), v3(0.032f, 0.045f, 0.032f), 4, 0.0f, 1, 1, v3(0.95f, 0.48f, 0.52f), v3(1.0f, 0.88f, 0.86f)); }
    clay_lump(&c, v3(0.30f, 0.09f, 0.24f), v3(0.03f, 0.03f, 0.03f), 4, 0, 1, 1, v3(1.0f, 0.8f, 0.3f), v3(1.0f, 0.9f, 0.5f));
    return clay_mesh(&c);
}

/* Bells stand on a wooden ring, and rock about it when they ring. */
static Mesh shape_ring(void)
{
    static const float ring[] = { 0.30f,0.0f, 0.415f,0.0f, 0.425f,0.025f, 0.405f,0.052f, 0.32f,0.058f, 0.29f,0.04f }; Clay c; int k; clay_init(&c);
    clay_lathe(&c, v3(0, 0, 0), ring, 6, 32, v3(0.40f, 0.27f, 0.21f), v3(0.62f, 0.44f, 0.31f), 0.45f, 0.8f);
    for (k = 0; k < 4; k++) { float a = (float)k*PI/2 + PI/4; clay_slab(&c, v3(cosf(a)*0.385f, 0.032f, sinf(a)*0.385f), v3(0.050f, 0.034f, 0.050f), 0.014f, a, v3(0.36f, 0.24f, 0.20f), 0.6f); }
    return clay_mesh(&c);
}
/* the loop a bell is lifted by */
static void clay_handle(Clay *c, Vector3 rgb)
{
    int k; for (k = 0; k < 10; k++) { float a = (float)k/10*PI, b = (float)(k + 1)/10*PI; clay_pole(c, v3(cosf(a)*0.092f, 0.665f + sinf(a)*0.135f, 0), v3(cosf(b)*0.092f, 0.665f + sinf(b)*0.135f, 0), 0.030f, 0.030f, 8, rgb); }
}
static Mesh shape_bell(int glass)
{
    static const float bronze_profile[] = { 0.30f,0.0f, 0.365f,0.0f, 0.385f,0.030f, 0.368f,0.070f, 0.310f,0.150f, 0.262f,0.250f, 0.236f,0.370f, 0.226f,0.490f, 0.212f,0.580f, 0.172f,0.645f, 0.105f,0.675f, 0.045f,0.680f };
    static const float glass_profile[] = { 0.27f,0.0f, 0.330f,0.0f, 0.350f,0.030f, 0.332f,0.085f, 0.300f,0.200f, 0.286f,0.340f, 0.262f,0.470f, 0.205f,0.585f, 0.120f,0.655f, 0.045f,0.675f };
    static const float low_band[] = { 0.330f,0.118f, 0.342f,0.126f, 0.328f,0.146f, 0.306f,0.158f }, high_band[] = { 0.226f,0.500f, 0.238f,0.510f, 0.234f,0.528f, 0.218f,0.540f }, glass_band[] = { 0.294f,0.250f, 0.306f,0.262f, 0.302f,0.282f, 0.288f,0.294f };
    Clay c; Vector3 gold = v3(0.98f, 0.80f, 0.50f); clay_init(&c);
    if (glass) { c.skin = SKIN_GLASS; clay_lathe(&c, v3(0, 0, 0), glass_profile, 10, 32, v3(0.20f, 0.66f, 0.74f), v3(0.62f, 0.95f, 0.92f), 0.75f, 1.0f); c.skin = SKIN_METAL; clay_lathe(&c, v3(0, 0, 0), glass_band, 4, 32, v3(0.92f, 0.90f, 0.84f), v3(0.92f, 0.90f, 0.84f), 1, 1); clay_handle(&c, v3(0.92f, 0.90f, 0.84f)); }
    else { c.skin = SKIN_METAL; clay_lathe(&c, v3(0, 0, 0), bronze_profile, 12, 32, v3(0.80f, 0.50f, 0.30f), v3(0.90f, 0.62f, 0.38f), 0.70f, 1.0f); clay_lathe(&c, v3(0, 0, 0), low_band, 4, 32, gold, gold, 1, 1); clay_lathe(&c, v3(0, 0, 0), high_band, 4, 32, gold, gold, 1, 1); clay_handle(&c, gold); }
    return clay_mesh(&c);
}
static Mesh shape_cradle(void)
{
    static const float dish[] = { 0.455f,0.0f, 0.455f,0.07f, 0.43f,0.095f, 0.34f,0.095f, 0.315f,0.05f, 0.0f,0.045f };
    Clay c; int k; clay_init(&c);
    clay_lathe(&c, v3(0, 0, 0), dish, 6, 36, v3(0.74f, 0.70f, 0.70f), v3(0.60f, 0.56f, 0.60f), 0.6f, 0.75f);
    c.skin = SKIN_GLOW;
    { static const float inlay[] = { 0.408f,0.0965f, 0.362f,0.0965f }; clay_lathe(&c, v3(0, 0, 0), inlay, 2, 36, v3(1.0f, 0.72f, 0.36f), v3(1.0f, 0.72f, 0.36f), 1, 1); }
    for (k = 0; k < 4; k++) { float a = (float)k * PI/2; clay_slab(&c, v3(cosf(a)*0.20f, 0.05f, sinf(a)*0.20f), v3(0.045f, 0.006f, 0.010f), 0.002f, a, v3(1.0f, 0.72f, 0.36f), 1); }
    return clay_mesh(&c);
}
static Mesh shape_chorus(void)
{
    static const float dish[] = { 0.47f,0.0f, 0.47f,0.05f, 0.45f,0.075f, 0.0f,0.075f }; Clay c; clay_init(&c);
    clay_lathe(&c, v3(0, 0, 0), dish, 4, 32, v3(0.66f, 0.60f, 0.66f), v3(0.78f, 0.72f, 0.72f), 0.5f, 1.0f); c.skin = SKIN_GLOW;
    { static const float a[] = { 0.41f,0.078f, 0.38f,0.078f }, b[] = { 0.25f,0.078f, 0.23f,0.078f }, d[] = { 0.09f,0.078f, 0.0f,0.078f }; Vector3 g = v3(1.0f, 0.70f, 0.40f); clay_lathe(&c, v3(0,0,0), a, 2, 32, g, g, 1, 1); clay_lathe(&c, v3(0,0,0), b, 2, 32, g, g, 1, 1); clay_lathe(&c, v3(0,0,0), d, 2, 12, g, g, 1, 1); }
    return clay_mesh(&c);
}

/* A bell keeper: reed hat, long cloak, a lantern on a crook. Faces +z. */
static Mesh shape_keeper(void)
{
    static const float cloak[] = { 0.225f,0.02f, 0.235f,0.06f, 0.205f,0.18f, 0.165f,0.33f, 0.130f,0.46f, 0.085f,0.53f, 0.0f,0.55f };
    static const float hat[] = { 0.285f,0.655f, 0.292f,0.668f, 0.20f,0.735f, 0.10f,0.815f, 0.035f,0.875f, 0.0f,0.885f };
    static const float under[] = { 0.0f,0.665f, 0.285f,0.655f };
    Clay c; Vector3 straw = v3(0.93f, 0.78f, 0.48f), skin = v3(0.94f, 0.76f, 0.62f); int k; clay_init(&c);
    c.skin = SKIN_CLOTH; clay_lathe(&c, v3(0, 0, 0), cloak, 7, 22, v3(0.74f, 0.74f, 0.74f), v3(1, 1, 1), 0.45f, 1);
    { static const float scarf[] = { 0.10f,0.475f, 0.135f,0.495f, 0.135f,0.53f, 0.095f,0.555f }; c.skin = SKIN_PLAIN; clay_lathe(&c, v3(0, 0, 0), scarf, 4, 18, v3(0.96f, 0.90f, 0.80f), v3(0.99f, 0.95f, 0.88f), 0.7f, 0.9f); }
    clay_slab(&c, v3(-0.06f, 0.42f, -0.145f), v3(0.035f, 0.10f, 0.012f), 0.006f, 0.2f, v3(0.97f, 0.92f, 0.83f), 0.8f);
    clay_lump(&c, v3(0, 0.615f, 0.012f), v3(0.105f, 0.098f, 0.102f), 8, 0, 1, 1, Vector3Scale(skin, 0.92f), skin);
    for (k = -1; k <= 1; k += 2) clay_lump(&c, v3((float)k*0.040f, 0.612f, 0.106f), v3(0.012f, 0.018f, 0.010f), 4, 0, 1, 1, v3(0.13f, 0.09f, 0.14f), v3(0.13f, 0.09f, 0.14f));
    clay_lathe(&c, v3(0, 0, 0), under, 2, 24, v3(0.55f, 0.42f, 0.28f), v3(0.62f, 0.47f, 0.30f), 0.5f, 0.6f);
    clay_lathe(&c, v3(0, 0, 0), hat, 6, 24, v3(0.80f, 0.60f, 0.34f), straw, 0.85f, 1);
    { static const float ribbon[] = { 0.153f,0.777f, 0.128f,0.797f }; c.skin = SKIN_CLOTH; clay_lathe(&c, v3(0, 0.003f, 0), ribbon, 2, 24, v3(1, 1, 1), v3(1, 1, 1), 1, 1); }
    c.skin = SKIN_PLAIN;
    clay_pole(&c, v3(0.20f, 0.02f, 0.10f), v3(0.23f, 0.80f, 0.10f), 0.013f, 0.011f, 6, v3(0.45f, 0.31f, 0.24f));
    clay_pole(&c, v3(0.23f, 0.80f, 0.10f), v3(0.27f, 0.84f, 0.19f), 0.011f, 0.009f, 6, v3(0.45f, 0.31f, 0.24f));
    clay_slab(&c, v3(0.27f, 0.795f, 0.19f), v3(0.040f, 0.010f, 0.040f), 0.004f, 0, v3(0.35f, 0.26f, 0.24f), 1); clay_slab(&c, v3(0.27f, 0.685f, 0.19f), v3(0.040f, 0.010f, 0.040f), 0.004f, 0, v3(0.35f, 0.26f, 0.24f), 1);
    c.skin = SKIN_GLOW; clay_lump(&c, v3(0.27f, 0.74f, 0.19f), v3(0.036f, 0.048f, 0.036f), 6, 0, 1, 1, v3(1.0f, 0.70f, 0.34f), v3(1.0f, 0.84f, 0.52f));
    c.skin = SKIN_CLOTH; clay_lump(&c, v3(0.175f, 0.40f, 0.10f), v3(0.055f, 0.05f, 0.06f), 6, 0, 1, 1, v3(0.8f, 0.8f, 0.8f), v3(1, 1, 1)); clay_lump(&c, v3(-0.165f, 0.36f, 0.05f), v3(0.05f, 0.075f, 0.055f), 6, 0, 1, 1, v3(0.8f, 0.8f, 0.8f), v3(1, 1, 1));
    return clay_mesh(&c);
}

/* A shrine: a stone bowl on a stem, with a flame of its own (a separate glow). */
static Mesh shape_shrine(void)
{
    static const float bowl[] = { 0.20f,0.0f, 0.22f,0.05f, 0.10f,0.12f, 0.075f,0.30f, 0.10f,0.40f, 0.21f,0.50f, 0.235f,0.56f, 0.20f,0.555f, 0.12f,0.50f, 0.0f,0.49f };
    static const float base[] = { 0.47f,0.0f, 0.47f,0.05f, 0.45f,0.07f, 0.0f,0.07f }; Clay c; clay_init(&c);
    clay_lathe(&c, v3(0, 0, 0), base, 4, 32, v3(0.68f, 0.62f, 0.64f), v3(0.80f, 0.74f, 0.70f), 0.5f, 0.9f);
    clay_lathe(&c, v3(0, 0.05f, -0.24f), bowl, 10, 24, v3(0.62f, 0.58f, 0.62f), v3(0.84f, 0.80f, 0.78f), 0.6f, 1);
    return clay_mesh(&c);
}
static Mesh shape_flame(void)
{
    static const float f[] = { 0.0f,0.0f, 0.075f,0.05f, 0.085f,0.11f, 0.055f,0.20f, 0.02f,0.29f, 0.0f,0.33f }; Clay c; clay_init(&c); c.skin = SKIN_GLOW; c.sway = 0.35f;
    clay_lathe(&c, v3(0, 0, 0), f, 6, 12, v3(1, 1, 1), v3(1, 1, 1), 1, 1); return clay_mesh(&c);
}

/* The Great Bell, on three by three cells. */
static void clay_belfry(Clay *c)
{
    int i, k; Vector3 stone = v3(0.80f, 0.74f, 0.72f), dark = v3(0.60f, 0.54f, 0.58f), roof = v3(0.33f, 0.46f, 0.50f);
    clay_slab(c, v3(0, 0.12f, 0), v3(1.46f, 0.12f, 1.46f), 0.05f, 0, dark, 0.4f); clay_slab(c, v3(0, 0.32f, 0), v3(1.25f, 0.10f, 1.25f), 0.04f, 0, stone, 0.5f);
    for (i = -1; i <= 1; i += 2) for (k = -1; k <= 1; k += 2)
    {
        clay_slab(c, v3((float)i*1.0f, 0.55f, (float)k*1.0f), v3(0.20f, 0.16f, 0.20f), 0.04f, 0, dark, 0.5f);
        clay_pole(c, v3((float)i*1.0f, 0.6f, (float)k*1.0f), v3((float)i*0.93f, 2.75f, (float)k*0.93f), 0.13f, 0.10f, 10, stone);
        clay_slab(c, v3((float)i*0.93f, 2.75f, (float)k*0.93f), v3(0.19f, 0.07f, 0.19f), 0.03f, 0, dark, 0.8f);
    }
    for (i = -1; i <= 1; i += 2) { clay_slab(c, v3(0, 2.88f, (float)i*0.93f), v3(1.22f, 0.08f, 0.10f), 0.03f, 0, v3(0.50f, 0.33f, 0.28f), 0.7f); clay_slab(c, v3((float)i*0.93f, 2.88f, 0), v3(0.10f, 0.08f, 1.22f), 0.03f, 0, v3(0.50f, 0.33f, 0.28f), 0.7f); }
    clay_slab(c, v3(0, 2.82f, 0), v3(1.0f, 0.07f, 0.09f), 0.02f, 0, v3(0.42f, 0.28f, 0.25f), 0.7f);
    for (k = 0; k < 12; k++)                            /* a roof that sweeps up, in tiled courses */
    {
        float f0 = (float)k/12, f1 = (float)(k + 1)/12, r0 = 1.62f*powf(1 - f0, 1.5f) + 0.07f, r1 = 1.62f*powf(1 - f1, 1.5f) + 0.07f, y0 = 2.98f + 1.12f*f0, y1 = 2.98f + 1.12f*f1, lift = 0.13f*(1 - f0)*(1 - f0), lift1 = 0.13f*(1 - f1)*(1 - f1); int side, t; Vector3 tile = Vector3Scale(roof, (k & 1 ? 0.92f : 1.08f));
        for (side = 0; side < 4; side++) for (t = 0; t < 8; t++)
        {
            float cs = cosf((float)side*PI/2), sn = sinf((float)side*PI/2), u0 = (float)t/4 - 1, u1 = (float)(t + 1)/4 - 1; Vector3 p[4]; int j;
            p[0] = v3(u0*r0, y0 + lift*u0*u0*u0*u0, r0); p[1] = v3(u1*r0, y0 + lift*u1*u1*u1*u1, r0); p[2] = v3(u1*r1, y1 + lift1*u1*u1*u1*u1, r1 + 0.012f); p[3] = v3(u0*r1, y1 + lift1*u0*u0*u0*u0, r1 + 0.012f);
            for (j = 0; j < 4; j++) p[j] = v3(p[j].x*cs - p[j].z*sn, p[j].y, p[j].x*sn + p[j].z*cs);
            clay_flat(c, p[0], p[1], p[2], tile, 0.7f, 0.7f, 1); clay_flat(c, p[0], p[2], p[3], tile, 0.7f, 1, 1);
        }
    }
    clay_slab(c, v3(0, 2.96f, 0), v3(1.45f, 0.04f, 1.45f), 0.02f, 0, v3(0.42f, 0.28f, 0.25f), 0.5f);
    c->skin = SKIN_METAL; clay_lump(c, v3(0, 4.12f, 0), v3(0.09f, 0.14f, 0.09f), 8, 0, 1, 1, v3(0.95f, 0.7f, 0.4f), v3(1.0f, 0.8f, 0.5f)); c->skin = SKIN_PLAIN;
}

#endif
