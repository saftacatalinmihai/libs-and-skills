/* place.h - turns a map (the mere, or one isle) into land, stones, trees and a sea bed. */
#ifndef TOLLMERE_PLACE_H
#define TOLLMERE_PLACE_H

#include "shapes.h"

/* What a cell looks like. Both kinds of map are translated to these letters:
   ~ water  . floor  # stone  r reeds (decoration)  , reeds that move  = planks  _ cradle  ! belfry  * chorus  A shrine  ^ raised rim */
enum { TILE_CELLS = 8, PLACE_TILES = ((int)WORLD_WIDTH/TILE_CELLS + 1)*((int)WORLD_HEIGHT/TILE_CELLS + 1) };
typedef struct Place {
    int width, height, rim;             /* rim: an isle, closed in by a bank of its own */
    char cell[WORLD_WIDTH * WORLD_HEIGHT];
    Mesh tile[PLACE_TILES]; int tiles_wide, tiles;      /* land and what stands on it, in squares, so that only what is in view is drawn */
    Texture2D bed;
    Vector4 bed_frame;                  /* origin, one over size */
} Place;

static char place_cell(const Place *p, int x, int y)
{
    if (x < 0 || y < 0 || x >= p->width || y >= p->height)
        return p->rim && x >= -1 && y >= -1 && x <= p->width && y <= p->height ? '^' : '~';
    return p->cell[y * p->width + x];
}
static int cell_land(char c) { return c != '~' && c != '='; }

/* Distance from a point to the nearest land, 0 on it; a little uneven, so no shore is straight. */
static float place_height(const Place *p, float x, float z)
{
    int cx = (int)floorf(x + 0.5f), cz = (int)floorf(z + 0.5f), i, k; float best = 9.0f, rim = 0.0f, wobble;
    for (k = cz - 2; k <= cz + 2; k++) for (i = cx - 2; i <= cx + 2; i++)
    {
        char c = place_cell(p, i, k); float dx, dz, d;
        if (!cell_land(c) || c == '^') continue;
        dx = fmaxf(fabsf(x - (float)i) - 0.5f, 0.0f); dz = fmaxf(fabsf(z - (float)k) - 0.5f, 0.0f); d = sqrtf(dx*dx + dz*dz);
        if (d < best) best = d;
    }
    wobble = 0.10f*sinf(x*4.1f + z*1.3f) + 0.08f*sinf(z*5.3f - x*2.2f) + 0.05f*sinf(x*11.0f + z*7.0f);
    /* Out on the mere the shore bulges past its cells, so that no coast is a staircase. */
    if (!p->rim) best = fmaxf(best - 0.27f - 0.13f*sinf(x*1.1f + 2.0f*sinf(z*0.8f)) - 0.05f*sinf(z*3.1f + x), 0.0f);
    if (best > 0.0f && best < 0.5f) best = Clamp(best*(1.0f + wobble), 0.0f, 0.55f);
    if (p->rim)
    {   /* An isle is closed in by a bank: higher at the back, low in front, its outline drawn by slow waves. */
        float ox = fmaxf(fmaxf(-0.5f - x, x - ((float)p->width - 0.5f)), 0.0f), oz = fmaxf(fmaxf(-0.5f - z, z - ((float)p->height - 0.5f)), 0.0f), out = sqrtf(ox*ox + oz*oz);
        if (out > 0.0f)
        {
            float a = atan2f(z - (float)p->height*0.5f, x - (float)p->width*0.5f), edge = 1.42f + 0.24f*sinf(a*3.0f + (float)p->width) + 0.20f*sinf(a*5.0f + (float)p->height*2.0f) + 0.10f*sinf(a*11.0f);
            float high = Lerp(0.16f, 0.60f, ease((float)p->height, -0.6f, z)), over = out - edge;
            if (over < 0.0f) { best = 0.0f; rim = high*ease(0.0f, 0.22f, out)*(0.82f + 0.18f*sinf(x*2.3f + z*1.7f)); }
            else { best = fminf(best, over*0.9f); rim = high*ease(0.42f, 0.0f, over); }
        }
    }
    return best >= 2.0f ? -1.25f : (best <= 0.0f ? 0.0f : -0.75f*ease(0.0f, 0.46f, best) - 0.5f*ease(0.4f, 1.9f, best)) + rim*(1.0f + wobble);
}

static int tile_of(const Place *p, int x, int z) { return ((z + 3)/TILE_CELLS)*p->tiles_wide + (x + 3)/TILE_CELLS; }
static void place_build(Place *p, int seed)
{
    enum { FINE = 6 };
    static Clay tile[PLACE_TILES]; int x0 = -3, z0 = -3, nx = (p->width + 6)*FINE, nz = (p->height + 6)*FINE, i, k; float *h; unsigned char *bed;
    p->tiles_wide = (p->width + 5)/TILE_CELLS + 1; p->tiles = p->tiles_wide*((p->height + 5)/TILE_CELLS + 1); if (p->tiles > PLACE_TILES) abort();
    for (i = 0; i < p->tiles; i++) clay_init(&tile[i]);
    h = (float *)malloc(sizeof *h * (size_t)((nx + 1)*(nz + 1))); bed = (unsigned char *)malloc((size_t)((nx + 1)*(nz + 1)));
    if (h == NULL || bed == NULL) abort();
    for (k = 0; k <= nz; k++) for (i = 0; i <= nx; i++)
    {
        float y = place_height(p, (float)x0 - 0.5f + (float)i/FINE, (float)z0 - 0.5f + (float)k/FINE);
        h[k*(nx+1) + i] = y; bed[k*(nx+1) + i] = (unsigned char)(255.0f * Clamp((y + 1.25f) / 0.95f, 0, 1));
    }
    for (k = 0; k < nz; k++) for (i = 0; i < nx; i++)
    {
        static const int cx[6] = { 0, 1, 1, 0, 0, 1 }, cz[6] = { 0, 1, 0, 0, 1, 1 }; int j; Clay *land = &tile[(k/FINE/TILE_CELLS)*p->tiles_wide + i/FINE/TILE_CELLS]; float lowest = fmaxf(fmaxf(h[k*(nx+1)+i], h[k*(nx+1)+i+1]), fmaxf(h[(k+1)*(nx+1)+i], h[(k+1)*(nx+1)+i+1]));
        if (lowest <= -1.24f) continue;
        for (j = 0; j < 6; j++)
        {
            int a = i + cx[j], b = k + cz[j]; float y = h[b*(nx+1) + a], X = (float)x0 - 0.5f + (float)a/FINE, Z = (float)z0 - 0.5f + (float)b/FINE; int l = a ? a - 1 : a, r = a < nx ? a + 1 : a, u = b ? b - 1 : b, d = b < nz ? b + 1 : b; Vector3 n, rgb; float g = hash1(a + seed, b), slope;
            n = Vector3Normalize(v3(-(h[b*(nx+1)+r] - h[b*(nx+1)+l]) * FINE * 0.5f, 1.0f, -(h[d*(nx+1)+a] - h[u*(nx+1)+a]) * FINE * 0.5f)); slope = 1.0f - n.y;
            rgb = Vector3Lerp(v3(0.47f, 0.54f, 0.31f), v3(0.68f, 0.62f, 0.38f), 0.5f + 0.5f*sinf(X*0.9f + sinf(Z*0.7f)*1.7f + (float)seed));
            rgb = Vector3Lerp(rgb, v3(0.56f, 0.45f, 0.37f), ease(0.10f, 0.42f, slope)); rgb = Vector3Lerp(rgb, v3(0.72f, 0.64f, 0.50f), ease(-0.16f, -0.42f, y));
            rgb = Vector3Scale(rgb, 0.93f + 0.14f*g);
            clay_vertex(land, v3(X, y, Z), n, rgb, 0.62f + 0.38f*ease(-0.5f, 0.0f, y));
        }
    }
    for (k = -1; k <= p->height; k++) for (i = -1; i <= p->width; i++)
    {
        char c = place_cell(p, i, k); int id = i*57 + k*131 + seed*977; Vector3 at = v3((float)i, 0, (float)k); float pick = hash1(id, 1); Clay *dress = &tile[tile_of(p, i, k)];
        if (c == '^')
        {
            int south = k >= p->height; float y = place_height(p, (float)i, (float)k) - 0.03f, jx = (hash1(id, 2) - 0.5f)*0.3f, jz = (hash1(id, 3) - 0.5f)*0.3f;
            at = v3((float)i + jx, y, (float)k + jz);
            if (south) { if (pick < 0.45f) clay_boulder(dress, at, 0.26f + 0.12f*hash1(id, 4), id); else { clay_tuft(dress, at, 14, 0.30f, id); clay_flowers(dress, v3(at.x + 0.2f, y, at.z), id); } }
            else if (pick < 0.50f) clay_tree(dress, at, k < 0 ? 1.10f : 0.78f, id); else if (pick < 0.72f) clay_boulder(dress, at, 0.42f, id); else { clay_tuft(dress, at, 18, 0.42f, id); clay_flowers(dress, at, id); }
            continue;
        }
        if (c == '#')
        {
            if (!p->rim && pick < 0.62f) clay_tree(dress, at, 0.95f + 0.35f*hash1(id, 6), id); else if (pick < (p->rim ? 0.62f : 0.85f)) clay_boulder(dress, at, 0.47f, id); else clay_menhir(dress, at, id);
            clay_tuft(dress, v3(at.x + 0.36f, 0, at.z + 0.32f), 8, 0.22f, id); clay_tuft(dress, v3(at.x - 0.36f, 0, at.z + 0.30f), 8, 0.20f, id + 1);
        }
        if (c == 'r') { int j; for (j = 0; j < 30; j++) { float a = hash1(id, j)*2*PI, r = sqrtf(hash1(id, j + 40))*0.46f; clay_blade(dress, v3(at.x + cosf(a)*r, -0.02f, at.z + sinf(a)*r), 0.55f + 0.45f*hash1(id, j + 80), 0.02f, hash1(id, j + 120)*2*PI, 0.25f, v3(0.34f, 0.40f, 0.18f), v3(0.86f, 0.74f, 0.38f), 0.7f); } }
        if (c == '.' || c == ',' || c == '_' || c == '*' || c == 'A')
        {
            int paved = p->rim || c != '.' || sinf((float)i*0.62f + sinf((float)k*0.5f)*1.4f) + sinf((float)k*0.83f - (float)i*0.21f) + pick*0.5f > 0.45f; Vector3 stone = Vector3Lerp(v3(0.78f, 0.67f, 0.53f), v3(0.66f, 0.59f, 0.55f), hash1(id, 5));
            if (c == ',') stone = v3(0.52f, 0.46f, 0.38f);
            if ((i + k) & 1) stone = Vector3Scale(stone, 0.87f);
            if (paved) clay_slab(dress, v3(at.x, 0.012f, at.z), v3(0.462f, 0.034f, 0.462f), 0.030f, (hash1(id, 7) - 0.5f)*0.05f, stone, 0.45f);
            if (!paved || (!p->rim && pick < 0.25f) || (p->rim && pick < 0.12f)) clay_tuft(dress, v3(at.x + (hash1(id, 8) - 0.5f)*0.7f, 0.0f, at.z + (hash1(id, 9) > 0.5f ? 0.46f : -0.46f)), p->rim ? 5 : 9, p->rim ? 0.13f : 0.20f, id);
            if (!paved && pick > 0.86f) clay_flowers(dress, at, id);
        }
        if (c == '!' && place_cell(p, i - 1, k) == '!' && place_cell(p, i + 1, k) == '!' && place_cell(p, i, k - 1) == '!' && place_cell(p, i, k + 1) == '!') { size_t j, first = (size_t)dress->count; clay_belfry(dress); for (j = first; j < (size_t)dress->count; j++) { dress->position[j*3] += at.x; dress->position[j*3+2] += at.z; } }
    }
    for (i = 0; i < p->tiles; i++) p->tile[i] = clay_mesh(&tile[i]);
    { Image image; image.data = bed; image.width = nx + 1; image.height = nz + 1; image.mipmaps = 1; image.format = PIXELFORMAT_UNCOMPRESSED_GRAYSCALE; p->bed = LoadTextureFromImage(image); SetTextureFilter(p->bed, TEXTURE_FILTER_BILINEAR); SetTextureWrap(p->bed, TEXTURE_WRAP_CLAMP); }
    p->bed_frame.x = (float)x0 - 0.5f; p->bed_frame.y = (float)z0 - 0.5f; p->bed_frame.z = (float)FINE/(float)(nx + 1); p->bed_frame.w = (float)FINE/(float)(nz + 1);
    free(h); free(bed);
}
static BoundingBox place_box(const Place *p, int i) { BoundingBox b; b.min = v3((float)(i % p->tiles_wide*TILE_CELLS) - 4.2f, -4.0f, (float)(i / p->tiles_wide*TILE_CELLS) - 4.2f); b.max = v3(b.min.x + (float)TILE_CELLS + 1.4f, 4.0f, b.min.z + (float)TILE_CELLS + 1.4f); return b; }
static void place_free(Place *p) { int i; if (!p->tiles) return; for (i = 0; i < p->tiles; i++) if (p->tile[i].vertexCount) UnloadMesh(p->tile[i]); UnloadTexture(p->bed); p->tiles = 0; }

/* Planks over water. which: '=', '1', '2' or '3', all cells of that letter in one mesh. */
static Mesh bridge_mesh(char which)
{
    Clay c; int i; clay_init(&c);
    for (i = 0; i < (int)WORLD_CELLS; i++)
    {
        int x = i % (int)WORLD_WIDTH, y = i / (int)WORLD_WIDTH, k, along; Vector3 wood = v3(0.70f, 0.52f, 0.38f);
        if (world_map[i] != which) continue;
        along = which == '=' || which == '2';           /* runs east and west */
        for (k = 0; k < 4; k++) { float o = ((float)k - 1.5f)*0.25f; clay_slab(&c, along ? v3((float)x + o, -0.02f, (float)y) : v3((float)x, -0.02f, (float)y + o), along ? v3(0.112f, 0.030f, 0.53f) : v3(0.53f, 0.030f, 0.112f), 0.012f, (hash1(i, k) - 0.5f)*0.05f, Vector3Scale(wood, 0.82f + 0.30f*hash1(i, k + 9)), 0.6f); }
        if ((along ? x : y) % 3 == 0)
        {
            int side = along ? (world_map[i - (int)WORLD_WIDTH] == which ? 1 : -1) : (world_map[i - 1] == which ? 1 : -1); Vector3 at = along ? v3((float)x, 0, (float)y + 0.56f*(float)side) : v3((float)x + 0.56f*(float)side, 0, (float)y);
            clay_pole(&c, v3(at.x, -1.1f, at.z), v3(at.x, 0.52f, at.z), 0.055f, 0.045f, 7, v3(0.46f, 0.32f, 0.27f));
            c.skin = SKIN_GLOW; clay_lump(&c, v3(at.x, 0.60f, at.z), v3(0.055f, 0.07f, 0.055f), 6, 0, 1, 1, v3(1.0f, 0.68f, 0.34f), v3(1.0f, 0.84f, 0.5f)); c.skin = SKIN_PLAIN;
        }
    }
    return clay_mesh(&c);
}
#endif
