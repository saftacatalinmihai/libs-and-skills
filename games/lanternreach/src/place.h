/* place.h - the island, the descents under it, and how a body moves through them.
   Server and clients build the same ground from the same numbers and step players
   with the same code. Only + - * /, sqrtf, floorf and comparisons: see base.h. */
#ifndef LR_PLACE_H
#define LR_PLACE_H
#include "data.h"

#define ISLAND_SIZE 1536.0f
#define GRID_STEP   2.0f
#define GRID_N      769u            /* corners along one side */
#define WATER_Y     0.0f
#define TICK_HZ     30u
#define TICK_DT     (1.0f / 30.0f)

/* ---- noise ---- */
static F32 noise2(F32 x, F32 z, U32 seed)
{
    F32 fx = floorf(x), fz = floorf(z), tx = x - fx, tz = z - fz;
    U32 ix = (U32)(S32)fx, iz = (U32)(S32)fz;
    F32 a = hash01(hash3(ix, iz, seed)),      b = hash01(hash3(ix + 1u, iz, seed));
    F32 c = hash01(hash3(ix, iz + 1u, seed)), d = hash01(hash3(ix + 1u, iz + 1u, seed));
    tx = tx * tx * (3.0f - 2.0f * tx);
    tz = tz * tz * (3.0f - 2.0f * tz);
    return mixf(mixf(a, b, tx), mixf(c, d, tx), tz) * 2.0f - 1.0f;
}
static F32 noise_layers(F32 x, F32 z, U32 seed, U32 layers)
{
    F32 sum = 0, gain = 0.5f;
    U32 i;
    for (i = 0; i < layers; i++) { sum += noise2(x, z, seed + i) * gain; x = x * 2.03f + 17.1f; z = z * 2.03f - 9.7f; gain *= 0.5f; }
    return sum;
}

/* ---- the island ---- */
enum {
    PROP_NONE, PROP_PINE, PROP_BIRCH, PROP_BUSH, PROP_ROCK, PROP_THISTLE, PROP_THISTLE_SMALL, PROP_MUSHROOM, PROP_CRYSTAL,
    PROP_CRYSTAL_SMALL, PROP_RIB, PROP_REED, PROP_COLUMN, PROP_DEADTREE, PROP_SLAG, PROP_VENT, PROP_LAMPPOST,
    PROP_HOUSE, PROP_TENT, PROP_WELL, PROP_STALL, PROP_BEACON, PROP_GATE, PROP_TOWER, PROP_GREATLAMP, PROP_STONE,
    PROP_WRECK, PROP_BELLTOWER, PROP_FORGE, PROP_FENCE, PROP_CRATE, PROP_CAMPFIRE, PROP_COUNT
};
/* Collision radius of a round thing at scale 1. Houses and wrecks are boxes instead. */
static const F32 PROP_RADIUS[PROP_COUNT] = {
    0, 0.55f, 0.4f, 0, 1.1f, 0.6f, 0, 0.5f, 1.0f, 0, 0.9f, 0, 0.9f, 0.45f, 1.2f, 0, 0.25f,
    0, 0, 1.4f, 0, 2.6f, 0, 11.5f, 1.6f, 0.8f, 0, 3.4f, 0, 0, 0.7f, 0.8f
};
static const F32 PROP_BOX[PROP_COUNT][2] = {   /* half extents of box-shaped things */
    [PROP_HOUSE] = { 3.6f, 4.6f }, [PROP_TENT] = { 2.4f, 2.8f }, [PROP_STALL] = { 2.0f, 1.2f }, [PROP_WRECK] = { 3.2f, 10.5f },
    [PROP_FORGE] = { 3.0f, 3.0f }, [PROP_GATE] = { 4.6f, 1.6f },
};
typedef struct { F32 x, y, z, yaw, scale; U8 kind, zone, tint, big; } Prop;

#define PROP_CELL   16.0f
#define PROP_CELLS  96u
#define PROP_MAX    40000u

typedef struct {
    F32 height[GRID_N * GRID_N];
    U8  road[GRID_N * GRID_N];
    U8  land[GRID_N * GRID_N][ZONE_COUNT];  /* how much of each zone, summing to about 255 */
    F32 place_y[PLACE_COUNT];
    Prop props[PROP_MAX];
    U32 prop_count;
    U32 cell_first[PROP_CELLS * PROP_CELLS + 1u];   /* props sorted by cell */
} Island;

static void island_land(F32 x, F32 z, F32 w[ZONE_COUNT])
{
    F32 wx = x + 70.0f * noise2(x / 130.0f, z / 130.0f, 901u), wz = z + 70.0f * noise2(x / 130.0f, z / 130.0f, 902u), sum = 0;
    U32 i;
    for (i = 0; i < ZONE_COUNT; i++)
    {
        F32 d = dist2(wx, wz, ZONES[i].x, ZONES[i].z) / 40000.0f + 0.05f;
        w[i] = 1.0f / (d * d * d);
        sum += w[i];
    }
    for (i = 0; i < ZONE_COUNT; i++) w[i] /= sum;
}

static F32 island_wild_height(F32 x, F32 z)
{
    F32 w[ZONE_COUNT], h, r, peak, broad = noise_layers(x / 150.0f, z / 150.0f, 11u, 4u), fine = noise2(x / 22.0f, z / 22.0f, 31u);
    island_land(x, z, w);
    h  = w[ZONE_MOOR]    * (11.0f + 17.0f * broad + 1.0f * fine);
    h += w[ZONE_THISTLE] * (17.0f + 30.0f * noise_layers(x / 105.0f, z / 105.0f, 51u, 3u) + 1.6f * fine);
    h += w[ZONE_SALT]    * (3.4f + 4.0f * broad + 0.25f * fine);
    h += w[ZONE_BELFRY]  * (0.9f + 7.5f * noise_layers(x / 75.0f, z / 75.0f, 71u, 3u));
    r = 1.0f - fabsf(noise_layers(x / 170.0f, z / 170.0f, 91u, 3u)) * 2.0f;
    h += w[ZONE_CINDER]  * (17.0f + 34.0f * r * r * r + 2.0f * fine);
    peak = distance(x, z, 1050.0f, 1150.0f);
    if (peak < 100.0f) { F32 t = 1.0f - peak / 100.0f; h += t * t * 95.0f - (peak < 22.0f ? (22.0f - peak) * 1.6f : 0.0f); }
    r = distance(x, z, 768.0f, 768.0f) + 45.0f * noise_layers(x / 120.0f, z / 120.0f, 121u, 3u);
    return mixf(h, -16.0f, stepf(625.0f, 715.0f, r));
}

/* Distance to the nearest road and the ground under its middle. */
static F32 island_road(const Island *is, F32 x, F32 z, F32 *road_y)
{
    F32 best = 1e9f, wx, wz;
    U32 i;
    (void)is;
    *road_y = 0;
    wx = x + 16.0f * noise2(x / 60.0f, z / 60.0f, 301u);
    wz = z + 16.0f * noise2(x / 60.0f, z / 60.0f, 302u);
    for (i = 0; i < COUNT_OF(ROADS); i++)
    {
        const PlaceInfo *a = &PLACES[ROADS[i][0]], *b = &PLACES[ROADS[i][1]];
        F32 dx = b->x - a->x, dz = b->z - a->z, t, d;
        t = clampf(((wx - a->x) * dx + (wz - a->z) * dz) / (dx * dx + dz * dz), 0.0f, 1.0f);
        d = dist2(wx, wz, a->x + dx * t, a->z + dz * t);
        if (d < best) best = d;
    }
    best = sqrtf(best);
    return best;
}

static F32 island_grid_height(const Island *is, U32 x, U32 z) { return is->height[z * GRID_N + x]; }

static F32 island_height(const Island *is, F32 x, F32 z)
{
    F32 gx = clampf(x / GRID_STEP, 0.0f, (F32)(GRID_N - 1u) - 0.001f), gz = clampf(z / GRID_STEP, 0.0f, (F32)(GRID_N - 1u) - 0.001f);
    U32 ix = (U32)gx, iz = (U32)gz;
    F32 tx = gx - (F32)ix, tz = gz - (F32)iz;
    F32 a = island_grid_height(is, ix, iz), b = island_grid_height(is, ix + 1u, iz);
    F32 c = island_grid_height(is, ix, iz + 1u), d = island_grid_height(is, ix + 1u, iz + 1u);
    /* the two triangles that are drawn, so feet stay on the ground */
    return tx + tz < 1.0f ? a + (b - a) * tx + (c - a) * tz : d + (c - d) * (1.0f - tx) + (b - d) * (1.0f - tz);
}

static U32 island_zone(F32 x, F32 z)
{
    F32 w[ZONE_COUNT];
    U32 i, best = 0;
    island_land(x, z, w);
    for (i = 1; i < ZONE_COUNT; i++) if (w[i] > w[best]) best = i;
    return best;
}

/* Open, dry, not too steep, off the road and out of everybody's way. */
static int island_spot_ok(const Island *is, F32 x, F32 z, F32 clear)
{
    U32 i, at;
    if (x < 40 || z < 40 || x > ISLAND_SIZE - 40 || z > ISLAND_SIZE - 40) return 0;
    if (island_height(is, x, z) < 0.6f) return 0;
    at = (U32)(z / GRID_STEP) * GRID_N + (U32)(x / GRID_STEP);
    if (is->road[at] > 60u && clear > 0) return 0;
    if (fabsf(island_height(is, x + 1.5f, z) - island_height(is, x - 1.5f, z)) > 3.2f) return 0;
    for (i = 0; i < PLACE_COUNT; i++)
        if ((PLACES[i].kind == PLACE_TOWN || PLACES[i].kind == PLACE_CAMP || PLACES[i].kind == PLACE_DESCENT || PLACES[i].kind == PLACE_TOWER || PLACES[i].kind == PLACE_BEACON) &&
            dist2(x, z, PLACES[i].x, PLACES[i].z) < (PLACES[i].radius + clear) * (PLACES[i].radius + clear)) return 0;
    return 1;
}

/* Where a keeper's letter leads. The letter is all there is to know: level holds the land, rarity how many
   letters led to this one, seed the rest. The circle is what its reader is shown; the spot lies inside. */
#define LETTER_CIRCLE 45.0f
#define LETTER_REACH  4.5f
static void letter_spot(const Island *is, Item it, F32 *x, F32 *z, F32 *circle_x, F32 *circle_z)
{
    U32 state = hash2(it.seed, 0x6c657474u + it.level * 7u + it.rarity), zone = it.level % ZONE_COUNT, i; F32 a, r;
    for (i = 0; i < 400u; i++)
    {
        *x = ZONES[zone].x + rng_range(&state, -290, 290); *z = ZONES[zone].z + rng_range(&state, -290, 290);
        if (island_spot_ok(is, *x, *z, 8) && island_zone(*x, *z) == zone) break;
    }
    if (i == 400u) { *x = ZONES[zone].x; *z = ZONES[zone].z; }
    a = rng_range(&state, -PI_F, PI_F); r = rng_range(&state, 12, LETTER_CIRCLE - 8);
    *circle_x = *x + turn_sin(a) * r; *circle_z = *z + turn_cos(a) * r;
}

/* Where a line would land for somebody who stands at the shore and looks at the water: 0 when there is none. Client and server ask alike. */
static int fish_spot(const Island *is, F32 x, F32 z, F32 face, F32 *out_x, F32 *out_z)
{
    static const F32 TURN[5] = { 0.3f, -0.3f, 0, 0.7f, -0.7f };
    U32 i; F32 far;
    if (island_height(is, x, z) < WATER_Y - 1.1f) return 0;
    for (far = 5; far < 10; far += 2) for (i = 0; i < 5u; i++)
    {
        F32 a = face + TURN[i], wx = x + turn_sin(a) * far, wz = z + turn_cos(a) * far;
        if (wx < 0 || wz < 0 || wx > ISLAND_SIZE || wz > ISLAND_SIZE || island_height(is, wx, wz) > WATER_Y - 0.45f) continue;
        *out_x = wx; *out_z = wz; return 1;
    }
    return 0;
}

static Prop *island_prop_add(Island *is, U32 kind, F32 x, F32 z, F32 yaw, F32 scale, U32 zone)
{
    Prop *p;
    if (is->prop_count >= PROP_MAX) return NULL;
    p = &is->props[is->prop_count++];
    p->x = x; p->z = z; p->y = island_height(is, x, z);
    p->yaw = yaw; p->scale = scale; p->kind = (U8)kind; p->zone = (U8)zone;
    p->tint = (U8)(hash3((U32)x, (U32)z, 7u) & 255u);
    p->big = kind >= PROP_LAMPPOST;
    return p;
}

/* True where a road reaches the place from direction `angle`: nothing is built there. */
static int place_road_near(U32 place, F32 angle, F32 width)
{
    U32 i;
    for (i = 0; i < COUNT_OF(ROADS); i++)
    {
        const PlaceInfo *a, *b;
        F32 dx, dz, length, along;
        if (ROADS[i][0] != place && ROADS[i][1] != place) continue;
        a = &PLACES[place]; b = &PLACES[ROADS[i][0] == place ? ROADS[i][1] : ROADS[i][0]];
        dx = b->x - a->x; dz = b->z - a->z; length = sqrtf(dx * dx + dz * dz);
        along = (dx * turn_sin(angle) + dz * turn_cos(angle)) / length;
        if (along > 1.0f - width) return 1;
    }
    return 0;
}

static void island_places_build(Island *is)
{
    U32 i, k;
    for (i = 0; i < PLACE_COUNT; i++)
    {
        const PlaceInfo *p = &PLACES[i];
        #define AT(kind, a, r, turn, scale) island_prop_add(is, kind, p->x + turn_sin(a) * (r), p->z + turn_cos(a) * (r), (a) + (turn), scale, p->zone)
        switch (p->kind)
        {
        case PLACE_TOWN:
            island_prop_add(is, PROP_GREATLAMP, p->x, p->z, 0, 1.0f, p->zone);
            for (k = 0; k < 14u; k++)
            {
                F32 a = (F32)k * TAU_F / 14.0f + 0.2f;
                if (!place_road_near(i, a, 0.045f)) AT(PROP_HOUSE, a, 33.0f + 5.0f * (F32)(k % 3u), PI_F, 0.95f + 0.12f * (F32)(k % 2u));
            }
            for (k = 0; k < 8u; k++) AT(PROP_LAMPPOST, (F32)k * TAU_F / 8.0f, 11.0f, 0, 1.0f);
            island_prop_add(is, PROP_STALL, p->x + 18, p->z + 5, -1.57f, 1.0f, p->zone);
            island_prop_add(is, PROP_STALL, p->x + 9, p->z + 17, 3.14f, 1.0f, p->zone);
            island_prop_add(is, PROP_FORGE, p->x - 20, p->z + 6, 1.57f, 1.0f, p->zone);
            island_prop_add(is, PROP_WELL, p->x - 8, p->z - 9, 0, 1.0f, p->zone);
            for (k = 0; k < 5u; k++) island_prop_add(is, PROP_CRATE, p->x + 20.0f + 1.5f * (F32)(k % 3u), p->z + 8.0f + 1.5f * (F32)(k / 3u), (F32)k, 0.8f, p->zone);
            for (k = 0; k < 6u; k++) island_prop_add(is, PROP_FENCE, p->x - 20.0f + 3.0f * (F32)k, p->z - 19.0f, 0, 1.0f, p->zone);
            break;
        case PLACE_CAMP:
            island_prop_add(is, PROP_GREATLAMP, p->x, p->z, 0, 0.7f, p->zone);
            for (k = 0; k < 9u; k++)
            {
                F32 a = (F32)k * TAU_F / 9.0f + 0.35f;
                if (!place_road_near(i, a, 0.07f)) AT(k % 3u == 0 ? PROP_HOUSE : PROP_TENT, a, 20.0f, PI_F, 0.9f);
            }
            for (k = 0; k < 5u; k++) AT(PROP_LAMPPOST, (F32)k * TAU_F / 5.0f + 0.3f, 12.5f, 0, 0.9f);
            AT(PROP_CAMPFIRE, 2.4f, 7.0f, 0, 1.0f);
            island_prop_add(is, PROP_FORGE, p->x + (i == AT_LASTBELL ? 13.0f : -13.0f), p->z - 5, 1.57f, 0.8f, p->zone);
            island_prop_add(is, PROP_STALL, p->x + (i == AT_LASTBELL ? -12.0f : 12.0f), p->z - 5, -1.57f, 0.9f, p->zone);
            break;
        case PLACE_BEACON:
            island_prop_add(is, PROP_BEACON, p->x, p->z, 0, 1.0f, p->zone);
            for (k = 0; k < 6u; k++) AT(PROP_STONE, (F32)k * TAU_F / 6.0f, 14.0f, 0, 1.0f);
            break;
        case PLACE_DESCENT:
            island_prop_add(is, PROP_GATE, p->x, p->z, 0, 1.0f, p->zone);
            for (k = 0; k < 4u; k++) AT(PROP_LAMPPOST, (F32)k * TAU_F / 4.0f + 0.785f, 10.0f, 0, 1.0f);
            for (k = 0; k < 5u; k++) AT(PROP_COLUMN, (F32)k * 0.55f + 2.05f, 9.0f, 0, 0.8f + 0.1f * (F32)(k % 3u));
            break;
        case PLACE_TOWER:
            island_prop_add(is, PROP_TOWER, p->x, p->z, 0, 1.0f, p->zone);
            for (k = 0; k < 12u; k++) if (k != 0u) AT(PROP_COLUMN, (F32)k * TAU_F / 12.0f, 27.0f, 0, 1.4f);
            for (k = 0; k < 2u; k++) island_prop_add(is, PROP_LAMPPOST, p->x + (k ? 6.0f : -6.0f), p->z + 18.0f, 0, 1.2f, p->zone);
            break;
        default:
            for (k = 0; k < 7u; k++)
            {
                F32 a = (F32)k * TAU_F / 7.0f + 0.5f, r = 11.0f + 9.0f * hash01(hash3(i, k, 3u));
                U32 kind = PROP_STONE;
                if (place_road_near(i, a, 0.05f)) continue;
                if (i == AT_SNUFFER_CAMP) kind = k % 2u ? PROP_TENT : PROP_CRATE;
                else if (i == AT_MOTHWOOD) kind = PROP_THISTLE;
                else if (i == AT_WRECKS) kind = k % 2u ? PROP_WRECK : PROP_RIB;
                else if (i == AT_CHAPEL) kind = k % 3u ? PROP_COLUMN : PROP_BELLTOWER;
                else if (i == AT_FORGE) kind = k % 2u ? PROP_FORGE : PROP_COLUMN;
                AT(kind, a, i == AT_WRECKS ? r + 12.0f : i == AT_OLDSTONES ? 10.0f : r, 0.7f * (F32)k, i == AT_OLDSTONES ? 2.0f : i == AT_MOTHWOOD ? 1.7f : 1.0f);
            }
            if (i != AT_OLDSTONES) AT(PROP_CAMPFIRE, 1.0f, 3.0f, 0, 1.0f);
            break;
        }
        #undef AT
    }
    /* lamps along the roads */
    for (i = 0; i < COUNT_OF(ROADS); i++)
    {
        const PlaceInfo *a = &PLACES[ROADS[i][0]], *b = &PLACES[ROADS[i][1]];
        F32 dx = b->x - a->x, dz = b->z - a->z, length = sqrtf(dx * dx + dz * dz), at;
        for (at = a->radius + 14.0f; at < length - b->radius - 8.0f; at += 38.0f)
        {
            F32 x = a->x + dx * at / length, z = a->z + dz * at / length, gx, gz, e;
            /* roads wind by noise: step sideways until just off the pavement */
            gx = -dz / length; gz = dx / length;
            for (e = -20.0f; e <= 20.0f; e += 1.0f)
            {
                U32 ix = (U32)((x + gx * e) / GRID_STEP), iz = (U32)((z + gz * e) / GRID_STEP);
                if (ix < GRID_N && iz < GRID_N && is->road[iz * GRID_N + ix] > 150u) break;
            }
            if (e > 20.0f) continue;
            x += gx * (e - 2.4f); z += gz * (e - 2.4f);
            if (island_height(is, x, z) > 0.4f) island_prop_add(is, PROP_LAMPPOST, x, z, 0, 1.0f, island_zone(x, z));
        }
    }
}

static void island_wild_props(Island *is)
{
    U32 cx, cz, k;
    for (cz = 4; cz < 188u; cz++) for (cx = 4; cx < 188u; cx++) for (k = 0; k < 2u; k++)
    {
        U32 h = hash3(cx, cz, 400u + k), ix, iz, zone, kind = PROP_NONE;
        F32 x = ((F32)cx + hash01(h)) * 8.0f, z = ((F32)cz + hash01(hash_u32(h + 1u))) * 8.0f, y, r = hash01(hash_u32(h + 2u)), scale, slope;
        F32 clump = noise2(x / 45.0f, z / 45.0f, 500u + k);
        ix = (U32)(x / GRID_STEP); iz = (U32)(z / GRID_STEP);
        y = is->height[iz * GRID_N + ix];
        if (is->road[iz * GRID_N + ix] > 20u) continue;
        slope = fabsf(is->height[iz * GRID_N + ix + 1u] - y) + fabsf(is->height[(iz + 1u) * GRID_N + ix] - y);
        zone = 0;
        { U32 q; for (q = 1; q < ZONE_COUNT; q++) if (is->land[iz * GRID_N + ix][q] > is->land[iz * GRID_N + ix][zone]) zone = q; }
        if (y < 0.5f) { if (zone == ZONE_BELFRY && y > -1.6f && r < 0.22f) kind = r < 0.012f ? PROP_BELLTOWER : r < 0.03f ? PROP_COLUMN : PROP_REED; else continue; }
        else if (slope > 3.4f) { if (r < 0.10f) kind = PROP_ROCK; }
        else switch (zone)
        {
        case ZONE_MOOR:    if (clump > 0.15f && r < 0.42f) kind = r < 0.26f ? PROP_PINE : PROP_BIRCH; else if (r > 0.80f) kind = PROP_BUSH; else if (r > 0.77f) kind = PROP_ROCK; break;
        case ZONE_THISTLE: if (r < 0.18f + 0.15f * clump) kind = PROP_THISTLE; else if (r < 0.45f) kind = PROP_THISTLE_SMALL; else if (r < 0.56f) kind = PROP_MUSHROOM; else if (r < 0.59f) kind = PROP_ROCK; break;
        case ZONE_SALT:    if (clump > 0.1f && r < 0.18f) kind = PROP_CRYSTAL; else if (r < 0.26f) kind = PROP_CRYSTAL_SMALL; else if (r < 0.275f) kind = PROP_RIB; else if (r < 0.30f) kind = PROP_ROCK; break;
        case ZONE_BELFRY:  if (r < 0.14f) kind = PROP_REED; else if (r < 0.20f) kind = PROP_DEADTREE; else if (r < 0.235f) kind = PROP_COLUMN; else if (r < 0.243f) kind = PROP_BELLTOWER; else if (r < 0.32f) kind = PROP_BUSH; break;
        default:           if (r < 0.07f) kind = PROP_DEADTREE; else if (r < 0.16f) kind = PROP_SLAG; else if (r < 0.19f) kind = PROP_VENT; else if (r < 0.25f) kind = PROP_ROCK; break;
        }
        if (kind == PROP_NONE) continue;
        { U32 q; for (q = 0; q < PLACE_COUNT; q++) if (dist2(x, z, PLACES[q].x, PLACES[q].z) < PLACES[q].radius * PLACES[q].radius) break; if (q < PLACE_COUNT) continue; }
        scale = 0.75f + 0.6f * hash01(hash_u32(h + 3u));
        if (kind == PROP_THISTLE) scale *= 1.0f + 0.7f * maxf(0.0f, clump);
        island_prop_add(is, kind, x, z, TAU_F * hash01(hash_u32(h + 4u)), scale, zone);
    }
}

static U32 island_cell(F32 x, F32 z)
{
    U32 cx = (U32)clampf(x / PROP_CELL, 0.0f, (F32)PROP_CELLS - 1.0f), cz = (U32)clampf(z / PROP_CELL, 0.0f, (F32)PROP_CELLS - 1.0f);
    return cz * PROP_CELLS + cx;
}

/* scratch: PROP_MAX props, only needed during the build */
static void island_build(Island *is, Prop *scratch)
{
    U32 x, z, i;
    for (i = 0; i < PLACE_COUNT; i++)
    {
        F32 y = 0; S32 a, b;
        for (b = -2; b <= 2; b++) for (a = -2; a <= 2; a++) y += island_wild_height(PLACES[i].x + 9.0f * (F32)a, PLACES[i].z + 9.0f * (F32)b);
        y /= 25.0f;
        is->place_y[i] = maxf(y, 3.0f);
    }
    is->place_y[AT_FIRST_LANTERN] = 38.0f;
    for (z = 0; z < GRID_N; z++) for (x = 0; x < GRID_N; x++)
    {
        U32 at = z * GRID_N + x;
        F32 wx = (F32)x * GRID_STEP, wz = (F32)z * GRID_STEP, h = island_wild_height(wx, wz), w[ZONE_COUNT], road, unused, pave;
        road = island_road(is, wx, wz, &unused);
        pave = 1.0f - stepf(2.4f, 5.0f, road);
        if (road < 12.0f) h = mixf(maxf(h, 0.9f), h, stepf(4.0f, 12.0f, road));     /* causeways stay dry */
        for (i = 0; i < PLACE_COUNT; i++)
        {
            F32 d = distance(wx, wz, PLACES[i].x, PLACES[i].z), r = PLACES[i].radius, near = i == AT_FIRST_LANTERN ? 3.4f : 2.1f;
            if (d < r * near)
            {
                h = mixf(is->place_y[i], h, stepf(r * 0.92f, r * near, d));
                if (PLACES[i].kind == PLACE_TOWN || PLACES[i].kind == PLACE_CAMP) pave = maxf(pave, 0.8f * (1.0f - stepf(r * 0.35f, r * 0.75f, d)));
                else pave = maxf(pave, 0.55f * (1.0f - stepf(r * 0.3f, r * 0.8f, d)));
            }
        }
        is->height[at] = h;
        is->road[at] = (U8)(pave * 255.0f);
        island_land(wx, wz, w);
        for (i = 0; i < ZONE_COUNT; i++) is->land[at][i] = (U8)(w[i] * 255.0f);
    }
    is->prop_count = 0;
    island_places_build(is);
    island_wild_props(is);
    /* counting sort by cell */
    for (i = 0; i <= PROP_CELLS * PROP_CELLS; i++) is->cell_first[i] = 0;
    for (i = 0; i < is->prop_count; i++) is->cell_first[island_cell(is->props[i].x, is->props[i].z) + 1u]++;
    for (i = 0; i < PROP_CELLS * PROP_CELLS; i++) is->cell_first[i + 1u] += is->cell_first[i];
    memcpy(scratch, is->props, is->prop_count * sizeof *scratch);
    for (i = 0; i < is->prop_count; i++) is->props[is->cell_first[island_cell(scratch[i].x, scratch[i].z)]++] = scratch[i];
    for (i = PROP_CELLS * PROP_CELLS; i > 0; i--) is->cell_first[i] = is->cell_first[i - 1u];
    is->cell_first[0] = 0;
}

/* ---- descents: rooms on a grid, made from a seed ---- */
#define DIG_N     48u
#define DIG_CELL  4.0f
#define DIG_ROOMS 12u
enum { ROOM_ENTRY, ROOM_PACK, ROOM_LEADER, ROOM_CHEST, ROOM_END };
typedef struct { U8 x, z, w, h, kind, order; } Room;     /* in cells */
typedef struct {
    U32 seed;
    U8 descent, depth, room_count, reserved;
    Room rooms[DIG_ROOMS];
    U8 open[DIG_N][DIG_N];                  /* 0 rock, 1 room, 2 passage */
} Dig;

static F32 room_x(const Room *r) { return ((F32)r->x + (F32)r->w * 0.5f) * DIG_CELL; }
static F32 room_z(const Room *r) { return ((F32)r->z + (F32)r->h * 0.5f) * DIG_CELL; }

static void dig_passage(Dig *d, const Room *a, const Room *b)
{
    U32 ax = a->x + a->w / 2u, az = a->z + a->h / 2u, bx = b->x + b->w / 2u, bz = b->z + b->h / 2u, i, k;
    for (i = ax < bx ? ax : bx; i <= (ax < bx ? bx : ax) + 1u; i++) for (k = 0; k < 2u; k++) if (!d->open[az + k][i]) d->open[az + k][i] = 2;
    for (i = az < bz ? az : bz; i <= (az < bz ? bz : az) + 1u; i++) for (k = 0; k < 2u; k++) if (!d->open[i][bx + k]) d->open[i][bx + k] = 2;
}

/* The field of a long watch, the same seen from either camp: rooms 0 and 1 are the camps, 2 to 4 hold the lamps. */
static void dig_watch(Dig *d)
{
    static const Room ROOMS[5] = { { 20, 5, 8, 6, ROOM_ENTRY, 0 }, { 20, 37, 8, 6, ROOM_ENTRY, 1 }, { 8, 20, 8, 8, ROOM_LEADER, 2 }, { 19, 19, 10, 10, ROOM_LEADER, 3 }, { 32, 20, 8, 8, ROOM_LEADER, 4 } };
    static const U8 WAYS[][4] = { { 11, 7, 26, 2 }, { 11, 7, 2, 34 }, { 35, 7, 2, 34 }, { 11, 39, 26, 2 }, { 23, 7, 2, 34 }, { 11, 23, 26, 2 }, { 15, 14, 18, 2 }, { 15, 32, 18, 2 }, { 15, 14, 2, 8 }, { 31, 14, 2, 8 }, { 15, 26, 2, 8 }, { 31, 26, 2, 8 } };
    U32 i, x, z, k;
    for (i = 0; i < COUNT_OF(WAYS); i++) for (z = 0; z < WAYS[i][3]; z++) for (x = 0; x < WAYS[i][2]; x++) d->open[WAYS[i][1] + z][WAYS[i][0] + x] = 2;
    for (i = 0; i < 5u; i++)
    {
        const Room *r = &d->rooms[i];
        d->rooms[i] = ROOMS[i];
        for (z = r->z; z < (U32)r->z + r->h; z++) for (x = r->x; x < (U32)r->x + r->w; x++) d->open[z][x] = 1;
        if (i >= 2u) for (k = 0; k < 4u; k++) d->open[k & 2u ? r->z + r->h - 3u : r->z + 2u][k & 1u ? r->x + r->w - 3u : r->x + 2u] = 0;
    }
    d->room_count = 5;
}
/* The hall of the last lamp: room 0 is the hall, 1 to 4 are where the dark comes from. */
#define DIG_HOLD 255u
static void dig_hold(Dig *d)
{
    static const Room ROOMS[5] = { { 18, 18, 12, 12, ROOM_ENTRY, 0 }, { 21, 9, 6, 4, ROOM_PACK, 1 }, { 21, 35, 6, 4, ROOM_PACK, 2 }, { 9, 21, 4, 6, ROOM_PACK, 3 }, { 35, 21, 4, 6, ROOM_PACK, 4 } };
    static const U8 WAYS[4][4] = { { 23, 13, 2, 5 }, { 23, 30, 2, 5 }, { 13, 23, 5, 2 }, { 30, 23, 5, 2 } };
    U32 i, x, z;
    for (i = 0; i < 4u; i++) for (z = 0; z < WAYS[i][3]; z++) for (x = 0; x < WAYS[i][2]; x++) d->open[WAYS[i][1] + z][WAYS[i][0] + x] = 2;
    for (i = 0; i < 5u; i++) { const Room *r = &ROOMS[i]; d->rooms[i] = *r; for (z = r->z; z < (U32)r->z + r->h; z++) for (x = r->x; x < (U32)r->x + r->w; x++) d->open[z][x] = 1; }
    for (i = 0; i < 4u; i++) d->open[i & 2u ? 27 : 20][i & 1u ? 27 : 20] = 0;       /* four pillars */
    d->room_count = 5;
}
static void dig_build(Dig *d, U32 seed, U32 descent, U32 depth)
{
    static const S32 step_x[4] = { 1, 0, -1, 0 }, step_z[4] = { 0, 1, 0, -1 };
    U8 used[4][4];
    U32 state = hash3(seed, descent, 99u), want = 6u + (depth > 6u), i, k, x, z, attempt, main_count = 0;
    U8 path[16][2];
    d->seed = seed; d->descent = (U8)descent; d->depth = (U8)depth; d->room_count = 0; d->reserved = 0;
    for (z = 0; z < DIG_N; z++) for (x = 0; x < DIG_N; x++) d->open[z][x] = 0;
    if (!depth) { dig_watch(d); return; }
    if (depth == DIG_HOLD) { dig_hold(d); return; }
    for (attempt = 0; attempt < 64u; attempt++)     /* a walk that never crosses itself */
    {
        for (z = 0; z < 4u; z++) for (x = 0; x < 4u; x++) used[z][x] = 0;
        x = rng_below(&state, 4); z = 0; main_count = 0;
        for (;;)
        {
            U32 turn = rng_below(&state, 4);
            used[z][x] = 1; path[main_count][0] = (U8)x; path[main_count][1] = (U8)z; main_count++;
            if (main_count == want) break;
            for (k = 0; k < 4u; k++)
            {
                S32 nx = (S32)x + step_x[(turn + k) & 3u], nz = (S32)z + step_z[(turn + k) & 3u];
                if (nx < 0 || nz < 0 || nx > 3 || nz > 3 || used[nz][nx]) continue;
                x = (U32)nx; z = (U32)nz;
                break;
            }
            if (k == 4u) break;
        }
        if (main_count == want) break;
    }
    for (i = 0; i < main_count; i++)
    {
        Room *r = &d->rooms[d->room_count++];
        U32 big = i == main_count - 1u || i == main_count / 2u;
        r->w = (U8)(big ? 9u : 6u + rng_below(&state, 3)); r->h = (U8)(big ? 9u : 6u + rng_below(&state, 3));
        r->x = (U8)(path[i][0] * 12u + 1u + rng_below(&state, 11u - r->w)); r->z = (U8)(path[i][1] * 12u + 1u + rng_below(&state, 11u - r->h));
        r->kind = (U8)(i == 0 ? ROOM_ENTRY : i == main_count - 1u ? ROOM_END : i == main_count / 2u ? ROOM_LEADER : ROOM_PACK);
        r->order = (U8)i;
    }
    /* up to two side rooms with chests */
    for (i = 1; i + 1u < main_count && d->room_count < main_count + 2u; i++) for (k = 0; k < 4u; k++)
    {
        S32 nx = (S32)path[i][0] + step_x[k], nz = (S32)path[i][1] + step_z[k];
        Room *r;
        if (nx < 0 || nz < 0 || nx > 3 || nz > 3 || used[nz][nx] || rng_below(&state, 3) == 0) continue;
        used[nz][nx] = 1;
        r = &d->rooms[d->room_count++];
        r->w = r->h = 5; r->x = (U8)(nx * 12 + 3); r->z = (U8)(nz * 12 + 3); r->kind = ROOM_CHEST; r->order = (U8)i;
        dig_passage(d, &d->rooms[i], r);
        break;
    }
    for (i = 0; i + 1u < main_count; i++) dig_passage(d, &d->rooms[i], &d->rooms[i + 1u]);
    for (i = 0; i < d->room_count; i++)
    {
        const Room *r = &d->rooms[i];
        for (z = r->z; z < (U32)r->z + r->h; z++) for (x = r->x; x < (U32)r->x + r->w; x++) d->open[z][x] = 1;
        if (r->w >= 7 && r->h >= 7)     /* four pillars to hide behind */
        {
            d->open[r->z + 2][r->x + 2] = 0; d->open[r->z + 2][r->x + r->w - 3] = 0;
            d->open[r->z + r->h - 3][r->x + 2] = 0; d->open[r->z + r->h - 3][r->x + r->w - 3] = 0;
        }
    }
}
static int dig_solid(const Dig *d, F32 x, F32 z)
{
    if (x < 0 || z < 0 || x >= (F32)DIG_N * DIG_CELL || z >= (F32)DIG_N * DIG_CELL) return 1;
    return d->open[(U32)(z / DIG_CELL)][(U32)(x / DIG_CELL)] == 0;
}

/* ---- finding the way in a descent ---- */
static int dig_step_toward(const Dig *d, F32 x, F32 z, F32 goal_x, F32 goal_z, F32 *out_x, F32 *out_z)
{
    static const S32 sx[4] = { 1, 0, -1, 0 }, sz[4] = { 0, 1, 0, -1 };
    U16 queue[DIG_N * DIG_N];
    U8 seen[DIG_N][DIG_N];
    U32 head = 0, tail = 0, cx = (U32)clampf(x / DIG_CELL, 0, DIG_N - 1), cz = (U32)clampf(z / DIG_CELL, 0, DIG_N - 1);
    U32 gx = (U32)clampf(goal_x / DIG_CELL, 0, DIG_N - 1), gz = (U32)clampf(goal_z / DIG_CELL, 0, DIG_N - 1), k;
    if ((cx == gx && cz == gz) || !d->open[gz][gx]) { *out_x = goal_x; *out_z = goal_z; return 1; }
    memset(seen, 0, sizeof seen);
    seen[gz][gx] = 1; queue[tail++] = (U16)(gz * DIG_N + gx);
    while (head < tail)     /* outward from the goal; the first cell that touches us is the way */
    {
        U32 qx = queue[head] % DIG_N, qz = queue[head] / DIG_N;
        head++;
        for (k = 0; k < 4u; k++)
        {
            U32 nx = qx + (U32)sx[k], nz = qz + (U32)sz[k];
            if (nx >= DIG_N || nz >= DIG_N || seen[nz][nx]) continue;
            if (nx == cx && nz == cz) { *out_x = ((F32)qx + 0.5f) * DIG_CELL; *out_z = ((F32)qz + 0.5f) * DIG_CELL; return 1; }
            if (!d->open[nz][nx]) continue;
            seen[nz][nx] = 1; queue[tail++] = (U16)(nz * DIG_N + nx);
        }
    }
    return 0;
}

#define BODY_RADIUS  0.45f

/* ---- space: the island, or one descent ---- */
typedef struct { const Island *island; const Dig *dig; } Space;     /* dig NULL: outside */

static F32 space_height(const Space *s, F32 x, F32 z) { return s->dig ? 0.0f : island_height(s->island, x, z); }

/* Pushes a round body out of whatever is solid. Returns nonzero if it touched something. */
static int space_push_out(const Space *s, F32 *x, F32 *z, F32 radius)
{
    int touched = 0;
    if (s->dig)
    {
        S32 cx = (S32)floorf(*x / DIG_CELL), cz = (S32)floorf(*z / DIG_CELL), i, k;
        for (k = -1; k <= 1; k++) for (i = -1; i <= 1; i++)
        {
            F32 lo_x = (F32)(cx + i) * DIG_CELL, lo_z = (F32)(cz + k) * DIG_CELL, nx, nz, d;
            if (!dig_solid(s->dig, lo_x + 1.0f, lo_z + 1.0f)) continue;
            nx = clampf(*x, lo_x, lo_x + DIG_CELL); nz = clampf(*z, lo_z, lo_z + DIG_CELL);
            d = dist2(*x, *z, nx, nz);
            if (d >= radius * radius || d <= 0.0f) continue;
            d = sqrtf(d);
            *x = nx + (*x - nx) * radius / d; *z = nz + (*z - nz) * radius / d;
            touched = 1;
        }
    }
    else
    {
        S32 cx = (S32)(*x / PROP_CELL), cz = (S32)(*z / PROP_CELL), a, b;
        for (b = cz - 1; b <= cz + 1; b++) for (a = cx - 1; a <= cx + 1; a++)
        {
            U32 i, cell;
            if (a < 0 || b < 0 || a >= (S32)PROP_CELLS || b >= (S32)PROP_CELLS) continue;
            cell = (U32)b * PROP_CELLS + (U32)a;
            for (i = s->island->cell_first[cell]; i < s->island->cell_first[cell + 1u]; i++)
            {
                const Prop *p = &s->island->props[i];
                F32 dx = *x - p->x, dz = *z - p->z, r;
                if (PROP_BOX[p->kind][0] > 0.0f)
                {
                    F32 hx = PROP_BOX[p->kind][0] * p->scale, hz = PROP_BOX[p->kind][1] * p->scale;
                    F32 sn = turn_sin(p->yaw), cs = turn_cos(p->yaw), lx, lz, nx, nz, d;
                    if (dx * dx + dz * dz > (hx + hz + radius) * (hx + hz + radius)) continue;
                    lx = dx * cs - dz * sn; lz = dx * sn + dz * cs;
                    if (p->kind == PROP_GATE && fabsf(lx) < 2.2f * p->scale) continue;      /* the doorway */
                    nx = clampf(lx, -hx, hx); nz = clampf(lz, -hz, hz);
                    d = (lx - nx) * (lx - nx) + (lz - nz) * (lz - nz);
                    if (d >= radius * radius) continue;
                    if (d <= 0.000001f)
                    {
                        if (hx - fabsf(lx) < hz - fabsf(lz)) lx = lx < 0 ? -hx - radius : hx + radius;
                        else lz = lz < 0 ? -hz - radius : hz + radius;
                    }
                    else { d = sqrtf(d); lx = nx + (lx - nx) * radius / d; lz = nz + (lz - nz) * radius / d; }
                    *x = p->x + lx * cs + lz * sn; *z = p->z - lx * sn + lz * cs;
                    touched = 1;
                    continue;
                }
                r = PROP_RADIUS[p->kind] * p->scale;
                if (r <= 0.0f) continue;
                r += radius;
                if (dx * dx + dz * dz >= r * r) continue;
                { F32 d = sqrtf(dx * dx + dz * dz + 0.0001f); *x = p->x + dx * r / d; *z = p->z + dz * r / d; }
                touched = 1;
            }
        }
    }
    return touched;
}

/* Nothing solid between two points? Only descents have walls that hide things. */
static int space_sees(const Space *s, F32 ax, F32 az, F32 bx, F32 bz)
{
    F32 d = distance(ax, az, bx, bz), t;
    if (!s->dig) return 1;
    for (t = 1.0f; t < d; t += 1.0f) if (dig_solid(s->dig, ax + (bx - ax) * t / d, az + (bz - az) * t / d)) return 0;
    return 1;
}

/* Room for a body to walk this far this way without touching anything? */
static int space_clear(const Space *s, F32 x, F32 z, F32 yaw, F32 far_off)
{
    F32 t;
    for (t = 0.8f; t <= far_off; t += 0.7f)
    {
        F32 px = x + sinf(yaw) * t, pz = z + cosf(yaw) * t, y;
        if (space_push_out(s, &px, &pz, BODY_RADIUS * 0.9f)) return 0;
        if (s->dig) continue;
        y = space_height(s, x, z);
        if (space_height(s, px, pz) - y > t * 1.1f + 0.3f) return 0;
    }
    return 1;
}

/* ---- movement ---- */
enum { MOVE_GO = 1, MOVE_JUMP = 2, MOVE_ROLL = 4 };
typedef struct { U16 move_yaw; U8 face; U8 buttons; } MoveInput;   /* one tick of one player's hands */
CHECK_SIZE(move_input_is_four_bytes, sizeof(MoveInput) == 4);

typedef struct {
    F32 x, y, z, vx, vz, vy;
    F32 dash_x, dash_z;             /* velocity while dash_time runs */
    F32 dash_time, roll_wait;
    U8 on_ground, swimming, rolling, jump_held;
} Motion;
CHECK_SIZE(motion_has_no_holes, sizeof(Motion) == 44);

#define RUN_SPEED    7.0f
#define ROLL_SPEED   15.0f
#define ROLL_TIME    0.36f
#define ROLL_WAIT    2.6f

static void motion_step(const Space *space, Motion *m, MoveInput in, F32 speed)
{
    F32 yaw = angle_unpack(in.move_yaw), dir_x = turn_sin(yaw), dir_z = turn_cos(yaw), want_x = 0, want_z = 0, ground, grip, nx, nz, ny;
    int go = (in.buttons & MOVE_GO) != 0 && speed > 0.0f, jump = (in.buttons & MOVE_JUMP) != 0 && speed > 0.0f;
    if (go) { want_x = dir_x * speed; want_z = dir_z * speed; }
    if (m->swimming) { want_x *= 0.6f; want_z *= 0.6f; }

    m->roll_wait = maxf(0.0f, m->roll_wait - TICK_DT);
    if ((in.buttons & MOVE_ROLL) && m->roll_wait <= 0.0f && m->dash_time <= 0.0f && speed > 0.0f && !m->swimming)
    {
        F32 f = go ? yaw : (F32)in.face * (TAU_F / 256.0f);
        m->dash_x = turn_sin(f) * ROLL_SPEED; m->dash_z = turn_cos(f) * ROLL_SPEED;
        m->dash_time = ROLL_TIME; m->roll_wait = ROLL_WAIT; m->rolling = 1;
    }
    if (m->dash_time > 0.0f)
    {
        m->dash_time -= TICK_DT;
        m->vx = m->dash_x; m->vz = m->dash_z;
        if (m->dash_time <= 0.0f) { m->dash_time = 0; m->rolling = 0; m->vx *= 0.35f; m->vz *= 0.35f; }
    }
    else
    {
        grip = (m->on_ground ? 70.0f : 22.0f) * TICK_DT;
        { F32 dx = want_x - m->vx, dz = want_z - m->vz, d = sqrtf(dx * dx + dz * dz);
          if (d <= grip) { m->vx = want_x; m->vz = want_z; } else { m->vx += dx * grip / d; m->vz += dz * grip / d; } }
    }

    if (jump && !m->jump_held && m->on_ground) { m->vy = 8.6f; m->on_ground = 0; }
    m->jump_held = (U8)jump;

    nx = m->x + m->vx * TICK_DT; nz = m->z + m->vz * TICK_DT;
    ground = space_height(space, m->x, m->z);
    /* too steep to walk up: slide along the slope instead */
    if (!space->dig && m->on_ground)
    {
        F32 run = sqrtf((nx - m->x) * (nx - m->x) + (nz - m->z) * (nz - m->z)), rise = space_height(space, nx, nz) - ground;
        if (run > 0.001f && rise > run * 1.35f)
        {
            F32 alt_x = space_height(space, nx, m->z) - ground, alt_z = space_height(space, m->x, nz) - ground;
            if (alt_x <= fabsf(nx - m->x) * 1.35f) nz = m->z;
            else if (alt_z <= fabsf(nz - m->z) * 1.35f) nx = m->x;
            else { nx = m->x; nz = m->z; }
        }
    }
    space_push_out(space, &nx, &nz, BODY_RADIUS);
    if (space->dig && dig_solid(space->dig, nx, nz)) { nx = m->x; nz = m->z; }
    nx = clampf(nx, 4.0f, ISLAND_SIZE - 4.0f); nz = clampf(nz, 4.0f, ISLAND_SIZE - 4.0f);
    m->x = nx; m->z = nz;

    ground = space_height(space, nx, nz);
    m->vy -= 24.0f * TICK_DT;
    ny = m->y + m->vy * TICK_DT;
    m->swimming = (U8)(!space->dig && ground < WATER_Y - 1.25f && ny < WATER_Y - 1.0f);
    if (m->swimming) { ny = mixf(m->y, WATER_Y - 1.15f, 0.25f); m->vy = 0; m->on_ground = 0; if (jump) m->on_ground = 0; }
    else if (ny <= ground || (m->on_ground && ny - ground < 0.55f && m->vy <= 0.0f)) { ny = ground; m->vy = 0; m->on_ground = 1; }
    else m->on_ground = 0;
    m->y = ny;
}

static void motion_init(Motion *m, F32 x, F32 y, F32 z)
{
    m->x = x; m->y = y; m->z = z; m->vx = m->vy = m->vz = 0;
    m->dash_x = m->dash_z = m->dash_time = m->roll_wait = 0;
    m->on_ground = 1; m->swimming = m->rolling = m->jump_held = 0;
}

#endif
