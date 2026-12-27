/* scene.h - the island and the descents as pictures: ground, water, plants, houses, light. */

#define CHUNK_QUADS 32u
#define CHUNK_ROWS  33u
#define CHUNKS      24u
#define CHUNK_SIZE  64.0f
#define CHUNK_VERTS (CHUNK_ROWS * CHUNK_ROWS + 4u * CHUNK_ROWS)
#define LODS        4u
typedef struct { Buffer land, water; F32 lo, hi; } Chunk;

/* what is drawn besides the props the simulation knows */
enum { MORE_BLOOM = PROP_COUNT, MORE_ORE, MORE_CHEST, MORE_CHEST_OPEN, MORE_STAIR, MORE_SCONCE, MORE_PILASTER, MORE_BANNER, MORE_CHANDELIER, MORE_CANDLES, MORE_RUBBLE, MORE_GRASS, MORE_INN, MORE_COLD_LAMP, MORE_BELL, MORE_INN_FAR, MORE_FAR /* every prop once more, for far away */, MORE_COUNT = MORE_FAR + PROP_COUNT };
CHECK_SIZE(shapes_have_room, MORE_COUNT <= 96);
/* how far away a thing is still worth drawing, at scale 1 */
static const F32 PROP_SIGHT[PROP_COUNT] = {
    0, 480, 420, 110, 190, 420, 90, 120, 330, 110, 300, 80, 330, 260, 240, 130, 190, 520, 260, 160, 180, 700, 420, 2000, 700, 320, 600, 700, 260, 120, 90, 200
};

#define SIGHT_INSTANCES 24000u
#define GRASS_MAX       24000u
#define LIGHTS_MAX      256u
typedef struct { F32 x, y, z, radius; F32 r, g, b; } Lamp;

typedef struct {
    Island *island;
    Shapes shapes, parts;
    Chunk chunks[CHUNKS * CHUNKS]; Buffer sea;
    U32 ibo, index_first[LODS], index_count[LODS], index_flat[LODS];
    PropInstance *near_list, *sorted; U8 *near_kind; U32 near_count, first[MORE_COUNT + 1u];
    PropInstance *grass; U32 grass_count; F32 grass_x, grass_z, grass_reach;
    Lamp *lights; U32 light_count;                  /* offered this frame; the nearest sixteen shine */
    /* a descent */
    Dig dig; Buffer dig_mesh; U32 dig_seed, dig_theme; int inside, see_through; Prop dig_props[1400]; U32 dig_prop_count; Lamp dig_lamps[80]; U32 dig_lamp_count;
    F32 mood[ZONE_COUNT], hush, rain, wet;          /* smoothed; the ground dries slowly */
    F32 zone_flames[ZONE_COUNT];
    U32 seen_chunks, seen_props;
} Scene;

/* ---- ground ---- */
static const U8 GROUND[ZONE_COUNT][2][3] = {
    { { 92, 112, 58 },   { 138, 94, 122 } },        /* grass and heather */
    { { 52, 92, 70 },    { 74, 78, 108 } },
    { { 206, 194, 172 }, { 168, 190, 190 } },
    { { 84, 100, 76 },   { 98, 88, 74 } },
    { { 58, 50, 54 },    { 92, 60, 48 } },
};

/* the colour of a place, and which grounds meet there */
static void ground_color(const Island *is, U32 x, U32 z, F32 height, Vert *v)
{
    U8 *out = v->c;
    U32 at = z * GRID_N + x, i, k; F32 c[3] = { 0, 0, 0 }, sum = 0.001f, wx = (F32)x * GRID_STEP, wz = (F32)z * GRID_STEP;
    F32 patch = stepf(-0.10f, 0.32f, noise_layers(wx / 38.0f, wz / 38.0f, 611u, 3u)), sandy = 0;
    for (i = 0; i < ZONE_COUNT; i++) { F32 w = is->land[at][i]; if (w < 1) continue; sum += w; for (k = 0; k < 3u; k++) c[k] += w * mixf(GROUND[i][0][k], GROUND[i][1][k], patch); }
    for (k = 0; k < 3u; k++) c[k] /= sum;
    { static const F32 sand[3] = { 196, 176, 138 }; F32 beach = 1.0f - stepf(0.7f, 2.4f, height + 0.7f * noise2(wx / 9.0f, wz / 9.0f, 77u)); beach *= 1.0f - 0.65f * (F32)is->land[at][ZONE_BELFRY] / 255.0f; sandy = beach; for (k = 0; k < 3u; k++) c[k] = mixf(c[k], sand[k], beach) * (height < 0 ? maxf(0.45f, 1.0f + height * 0.07f) : 1.0f); }
    for (k = 0; k < 3u; k++) out[k] = (U8)clampf(c[k], 0, 255);
    out[3] = is->road[at]; for (i = 1; i < ZONE_COUNT; i++) v->paint[i - 1u] = (U8)((F32)is->land[at][i] / sum * 255.0f); v->uv[0] = (U16)(patch * 65535.0f); v->uv[1] = (U16)(clampf(sandy, 0, 1) * 65535.0f);
}

static void scene_indices(Scene *s)
{
    /* one index list a level: a grid of 32, 16, 8 or 4 squares, and a skirt that hides the seams */
    U16 *list = malloc(60000 * sizeof *list); U32 n = 0, lod, x, z, side;
    for (lod = 0; lod < LODS; lod++)
    {
        U32 step = 1u << lod;
        s->index_first[lod] = n;
        for (z = 0; z < CHUNK_QUADS; z += step) for (x = 0; x < CHUNK_QUADS; x += step)
        {
            U16 a = (U16)(z * CHUNK_ROWS + x), b = (U16)(a + step), c = (U16)(a + step * CHUNK_ROWS), d = (U16)(c + step);
            list[n++] = a; list[n++] = c; list[n++] = b; list[n++] = d; list[n++] = b; list[n++] = c;
        }
        s->index_flat[lod] = n - s->index_first[lod];       /* water shows what is behind it, so it goes without the skirt */
        for (side = 0; side < 4u; side++) for (x = 0; x < CHUNK_QUADS; x += step)
        {
            U32 y = x + step, skirt = CHUNK_ROWS * CHUNK_ROWS + side * CHUNK_ROWS;
            U16 a = (U16)(side == 0 ? x : side == 1 ? CHUNK_QUADS * CHUNK_ROWS + x : side == 2 ? x * CHUNK_ROWS : x * CHUNK_ROWS + CHUNK_QUADS), b = (U16)(side == 0 ? y : side == 1 ? CHUNK_QUADS * CHUNK_ROWS + y : side == 2 ? y * CHUNK_ROWS : y * CHUNK_ROWS + CHUNK_QUADS), c = (U16)(skirt + x), d = (U16)(skirt + y);
            if (side == 0 || side == 3) { list[n++] = a; list[n++] = b; list[n++] = c; list[n++] = b; list[n++] = d; list[n++] = c; }
            else { list[n++] = a; list[n++] = c; list[n++] = b; list[n++] = b; list[n++] = c; list[n++] = d; }
        }
        s->index_count[lod] = n - s->index_first[lod];
    }
    rlDisableVertexArray();
    s->ibo = rlLoadVertexBufferElement(list, (int)(n * sizeof *list), 0);
    free(list);
}

static void chunk_build(Scene *s, U32 cx, U32 cz, Vert *v)
{
    const Island *is = s->island; Chunk *c = &s->chunks[cz * CHUNKS + cx]; U32 x, z, side;
    c->lo = 1e9f; c->hi = -1e9f;
    for (z = 0; z < CHUNK_ROWS; z++) for (x = 0; x < CHUNK_ROWS; x++)
    {
        U32 gx = cx * CHUNK_QUADS + x, gz = cz * CHUNK_QUADS + z, l = gx ? gx - 1u : 0u, r = minu(gx + 1u, GRID_N - 1u), u = gz ? gz - 1u : 0u, d = minu(gz + 1u, GRID_N - 1u);
        F32 h = island_grid_height(is, gx, gz), nx = island_grid_height(is, l, gz) - island_grid_height(is, r, gz), nz = island_grid_height(is, gx, u) - island_grid_height(is, gx, d), ny = 4.0f, k = 126.0f / sqrtf(nx * nx + ny * ny + nz * nz);
        Vert *p = &v[z * CHUNK_ROWS + x];
        p->x = (F32)gx * GRID_STEP; p->y = h; p->z = (F32)gz * GRID_STEP; p->n[0] = (signed char)(nx * k); p->n[1] = (signed char)(ny * k); p->n[2] = (signed char)(nz * k); p->n[3] = (signed char)(is->land[gz * GRID_N + gx][ZONE_CINDER] / 2u * (h > 0.8f));
        ground_color(is, gx, gz, h, p);
        c->lo = minf(c->lo, h); c->hi = maxf(c->hi, h);
    }
    for (side = 0; side < 4u; side++) for (x = 0; x < CHUNK_ROWS; x++)
    {
        Vert p = v[side == 0 ? x : side == 1 ? CHUNK_QUADS * CHUNK_ROWS + x : side == 2 ? x * CHUNK_ROWS : x * CHUNK_ROWS + CHUNK_QUADS];
        p.y -= 5.0f; v[CHUNK_ROWS * CHUNK_ROWS + side * CHUNK_ROWS + x] = p;
    }
    c->land = buffer_make(v, CHUNK_VERTS); rlEnableVertexArray(c->land.vao); rlEnableVertexBufferElement(s->ibo); rlDisableVertexArray();
    if (c->lo > 0.6f) return;
    for (z = 0; z < CHUNK_VERTS; z++) { F32 depth = clampf(-v[z].y / 10.0f, 0, 1); v[z].c[0] = (U8)(depth * 255.0f); v[z].y = WATER_Y; v[z].n[0] = v[z].n[2] = 0; v[z].n[1] = 127; }
    for (z = CHUNK_ROWS * CHUNK_ROWS; z < CHUNK_VERTS; z++) v[z].y = WATER_Y - 0.02f;
    c->water = buffer_make(v, CHUNK_VERTS); rlEnableVertexArray(c->water.vao); rlEnableVertexBufferElement(s->ibo); rlDisableVertexArray();
}

static void sea_build(Scene *s)
{
    static const F32 e[4] = { -3000.0f, 0.0f, ISLAND_SIZE, 4536.0f }; Vert v[54]; U32 n = 0, x, z, i;
    for (z = 0; z < 3u; z++) for (x = 0; x < 3u; x++)
    {
        F32 q[6][2]; if (x == 1u && z == 1u) continue;
        q[0][0] = e[x]; q[0][1] = e[z]; q[1][0] = e[x]; q[1][1] = e[z + 1u]; q[2][0] = e[x + 1u]; q[2][1] = e[z]; q[3][0] = e[x + 1u]; q[3][1] = e[z + 1u]; q[4][0] = e[x + 1u]; q[4][1] = e[z]; q[5][0] = e[x]; q[5][1] = e[z + 1u];
        for (i = 0; i < 6u; i++) { Vert *p = &v[n++]; memset(p, 0, sizeof *p); p->x = q[i][0]; p->y = WATER_Y; p->z = q[i][1]; p->n[1] = 127; p->c[0] = 255; }
    }
    s->sea = buffer_make(v, n);
}

/* ---- shapes ---- */
static void shape_of(Build *b, U32 kind)
{
    switch (kind)
    {
    case PROP_PINE: shape_pine(b); break; case PROP_BIRCH: shape_birch(b); break; case PROP_BUSH: shape_bush(b); break; case PROP_ROCK: shape_rock(b, 255, 255, 255); break;
    case PROP_THISTLE: shape_thistle(b, 13); break; case PROP_THISTLE_SMALL: shape_thistle(b, 2.6f); break; case PROP_MUSHROOM: shape_mushroom(b); break; case PROP_CRYSTAL: shape_crystals(b, 1.0f); break;
    case PROP_CRYSTAL_SMALL: shape_crystals(b, 0.34f); break; case PROP_RIB: shape_rib(b); break; case PROP_REED: shape_reed(b); break; case PROP_COLUMN: shape_column(b); break; case PROP_DEADTREE: shape_deadtree(b); break;
    case PROP_SLAG: shape_slag(b, 0); break; case PROP_VENT: shape_slag(b, 1); break; case PROP_LAMPPOST: shape_lamppost(b); break; case PROP_HOUSE: shape_house(b); break; case PROP_TENT: shape_tent(b); break; case PROP_WELL: shape_well(b); break;
    case PROP_STALL: shape_stall(b); break; case PROP_BEACON: shape_beacon(b); break; case PROP_GATE: shape_gate(b); break; case PROP_TOWER: shape_tower(b); break; case PROP_GREATLAMP: shape_greatlamp(b); break; case PROP_STONE: shape_stone(b); break;
    case PROP_WRECK: shape_wreck(b); break; case PROP_BELLTOWER: shape_belltower(b); break; case PROP_FORGE: shape_forge(b); break; case PROP_FENCE: shape_fence(b); break; case PROP_CRATE: shape_crate(b); break; case PROP_CAMPFIRE: shape_campfire(b); break;
    case MORE_COLD_LAMP: shape_cold_lamp(b); break; case MORE_BELL: shape_quiet_bell(b); break;
    case MORE_BLOOM: shape_bloom(b); break; case MORE_ORE: shape_ore(b); break; case MORE_CHEST: shape_chest(b, 0); break; case MORE_CHEST_OPEN: shape_chest(b, 1); break; case MORE_STAIR: shape_stair(b); break;
    case MORE_SCONCE: shape_sconce(b); break; case MORE_PILASTER: shape_pilaster(b); break; case MORE_BANNER: shape_banner(b); break; case MORE_CHANDELIER: shape_chandelier(b); break; case MORE_CANDLES: shape_candles(b); break; case MORE_RUBBLE: shape_rubble(b); break;
    case MORE_INN: case MORE_INN_FAR: shape_inn(b); break; case MORE_GRASS: shape_grass(b); break;
    default: break;
    }
}
static void shapes_build(Shapes *s, const Art *art)
{
    Build all; U32 i;
    b_begin(&all, 200000);
    for (i = 0; i < MORE_COUNT; i++)
    {
        Build one; b_begin(&one, 8000); one.seed = i * 97u + 3u; one.art = art; one.far = i >= MORE_INN_FAR; shape_of(&one, i >= MORE_FAR ? i - MORE_FAR : i);
        s->first[i] = all.count; s->count[i] = one.count;
        if (all.count + one.count > all.capacity) { all.capacity = (all.count + one.count) * 2u; all.v = realloc(all.v, all.capacity * sizeof(Vert)); }
        memcpy(all.v + all.count, one.v, one.count * sizeof(Vert)); all.count += one.count; free(one.v);
    }
    shapes_load(s, all.v, all.count, MORE_COUNT); free(all.v);
}

/* The tint every plant gets, so that no two look the same; 128 leaves the shape's own colours. */
static PropInstance prop_instance(const Prop *p)
{
    PropInstance q; F32 v = (F32)p->tint / 255.0f; q.x = p->x; q.y = p->y; q.z = p->z; q.scale = p->scale; q.yaw = p->yaw;
    if (p->big) { q.tint[0] = q.tint[1] = q.tint[2] = 128; if (p->kind == PROP_HOUSE) { q.tint[0] = (U8)(112 + 30 * v); q.tint[1] = (U8)(116 + 16 * v); q.tint[2] = (U8)(136 - 26 * v); } }
    else { q.tint[0] = (U8)(108 + 42 * v); q.tint[1] = (U8)(118 + 18 * hash01(p->tint * 7u)); q.tint[2] = (U8)(136 - 30 * v); }
    q.tint[3] = 255;
    return q;
}

static void scene_init(Scene *s, Island *island, const Art *art)
{
    U32 x, z; Vert *v = malloc(CHUNK_VERTS * sizeof *v);
    s->island = island;
    s->near_list = malloc(SIGHT_INSTANCES * sizeof *s->near_list); s->sorted = malloc(SIGHT_INSTANCES * sizeof *s->sorted); s->near_kind = malloc(SIGHT_INSTANCES); s->grass = malloc(GRASS_MAX * sizeof *s->grass); s->lights = malloc(LIGHTS_MAX * sizeof *s->lights);
    shapes_build(&s->shapes, art); parts_build(&s->parts, art);
    scene_indices(s);
    for (z = 0; z < CHUNKS; z++) for (x = 0; x < CHUNKS; x++) chunk_build(s, x, z, v);
    sea_build(s); free(v);
    s->grass_x = -1e9f; for (x = 0; x < ZONE_COUNT; x++) s->mood[x] = 0; s->mood[0] = 1;
}

/* ---- a descent as a mesh ---- */
#define WALL_HIGH 7.0f
typedef struct { U8 floor[3], wall[3]; F32 rough; U8 lamp[3], fog[3]; } ThemeLook;
static const ThemeLook THEMES[DESCENT_COUNT] = {
    { { 112, 104, 126 }, { 104, 94, 120 }, 0.35f, { 255, 190, 110 }, { 34, 26, 48 } },
    { { 122, 146, 150 }, { 122, 158, 170 }, 0.9f, { 130, 226, 255 }, { 22, 42, 54 } },
    { { 96, 116, 106 }, { 86, 104, 100 }, 0.45f, { 190, 240, 170 }, { 18, 36, 38 } },
    { { 118, 92, 82 }, { 104, 78, 74 }, 0.7f, { 255, 150, 70 }, { 40, 20, 16 } },
};
static Vector3 dig_bend(F32 x, F32 y, F32 z, F32 rough) { F32 k = rough * (0.35f + 0.65f * y / WALL_HIGH); return v3(x + noise2((x + y * 0.7f) / 1.9f, (z - y * 0.4f) / 1.9f, 811u) * k, y, z + noise2((x - y * 0.5f) / 1.9f, (z + y * 0.8f) / 1.9f, 812u) * k); }
static void dig_vert(Build *b, Vector3 p, Vector3 n, F32 shade) { b_vert(b, p, n, shade); }

static void dig_put(Scene *s, U32 kind, F32 x, F32 z, F32 yaw, F32 scale, U32 h)
{
    Prop *p; if (s->dig_prop_count == COUNT_OF(s->dig_props)) return;
    p = &s->dig_props[s->dig_prop_count++]; p->kind = (U8)kind; p->x = x; p->z = z; p->y = 0; p->yaw = yaw; p->scale = scale; p->zone = 0; p->tint = (U8)h; p->big = 0;
}
static void scene_dig(Scene *s, U32 seed, U32 descent, U32 depth)
{
    Build b; U32 x, z, i, k, side; const ThemeLook *t = &THEMES[descent]; Dig *d = &s->dig;
    static const S32 sx[4] = { 0, 0, -1, 1 }, sz[4] = { -1, 1, 0, 0 };
    if (s->dig_mesh.vao && s->dig_seed == seed && s->dig_theme == descent && s->dig.depth == depth) return;
    buffer_free(&s->dig_mesh); dig_build(d, seed, descent, depth); s->dig_seed = seed; s->dig_theme = descent; s->dig_prop_count = s->dig_lamp_count = 0;
    b_begin(&b, 200000);
    for (z = 0; z < DIG_N; z++) for (x = 0; x < DIG_N; x++)
    {
        F32 x0 = (F32)x * DIG_CELL, z0 = (F32)z * DIG_CELL; U32 open = d->open[z][x];
        if (open)
        {
            U32 q, r; b_color(&b, t->floor[0], t->floor[1], t->floor[2]); b.color[3] = open == 1 ? 255 : 150;
            for (q = 0; q < 4u; q++) for (r = 0; r < 4u; r++)
            {
                F32 fx = x0 + (F32)q, fz = z0 + (F32)r, w[4]; U32 c; Vector3 up = v3(0, 1, 0);
                for (c = 0; c < 4u; c++) { F32 px = fx + (F32)(c & 1u), pz = fz + (F32)(c >> 1), dark = 1.0f; U32 e; for (e = 0; e < 8u; e++) { F32 a = (F32)e * 0.785f; if (dig_solid(d, px + sinf(a) * 1.3f, pz + cosf(a) * 1.3f)) dark -= 0.085f; } w[c] = dark; }
                dig_vert(&b, v3(fx, 0, fz), up, w[0]); dig_vert(&b, v3(fx, 0, fz + 1), up, w[2]); dig_vert(&b, v3(fx + 1, 0, fz), up, w[1]); dig_vert(&b, v3(fx + 1, 0, fz + 1), up, w[3]); dig_vert(&b, v3(fx + 1, 0, fz), up, w[1]); dig_vert(&b, v3(fx, 0, fz + 1), up, w[2]);
            }
        }
        else
        {
            int edge = 0; S32 a, c; U32 q, r;
            for (a = -1; a <= 1; a++) for (c = -1; c <= 1; c++) if ((S32)x + a >= 0 && (S32)z + c >= 0 && (S32)x + a < (S32)DIG_N && (S32)z + c < (S32)DIG_N && d->open[(S32)z + c][(S32)x + a]) edge = 1;
            if (!edge) continue;
            /* a dark floor under the wall, for when the view goes through it and the wall steps aside */
            b_color(&b, t->floor[0], t->floor[1], t->floor[2]); b.color[3] = 255;
            { Vector3 p[4], up = v3(0, 1, 0); for (k = 0; k < 4u; k++) p[k] = v3(x0 + 4 * (F32)(k & 1u), 0, z0 + 4 * (F32)(k >> 1)); dig_vert(&b, p[0], up, 0.5f); dig_vert(&b, p[2], up, 0.5f); dig_vert(&b, p[1], up, 0.5f); dig_vert(&b, p[3], up, 0.5f); dig_vert(&b, p[1], up, 0.5f); dig_vert(&b, p[2], up, 0.5f); }
            b_color(&b, t->wall[0] / 3u, t->wall[1] / 3u, t->wall[2] / 3u); b.color[3] = 0;
            for (q = 0; q < 4u; q++) for (r = 0; r < 4u; r++) { Vector3 p[4], up = v3(0, 1, 0); for (k = 0; k < 4u; k++) p[k] = dig_bend(x0 + (F32)(q + (k & 1u)), WALL_HIGH, z0 + (F32)(r + (k >> 1)), t->rough); dig_vert(&b, p[0], up, 0.7f); dig_vert(&b, p[2], up, 0.7f); dig_vert(&b, p[1], up, 0.7f); dig_vert(&b, p[3], up, 0.7f); dig_vert(&b, p[1], up, 0.7f); dig_vert(&b, p[2], up, 0.7f); }
        }
        if (!open) continue;
        for (side = 0; side < 4u; side++)
        {
            S32 nx = (S32)x + sx[side], nz = (S32)z + sz[side]; U32 q, r;
            if (nx >= 0 && nz >= 0 && nx < (S32)DIG_N && nz < (S32)DIG_N && d->open[nz][nx]) continue;
            b_color(&b, t->wall[0], t->wall[1], t->wall[2]); b.color[3] = 0;
            for (q = 0; q < 4u; q++) for (r = 0; r < 7u; r++)
            {
                Vector3 p[4], n; U32 c; F32 lit[4];
                for (c = 0; c < 4u; c++)
                {
                    F32 along = (F32)(q + (c & 1u)), y = (F32)(r + (c >> 1)), px, pz;
                    if (side == 0) { px = x0 + along; pz = z0; } else if (side == 1) { px = x0 + 4 - along; pz = z0 + 4; } else if (side == 2) { px = x0; pz = z0 + 4 - along; } else { px = x0 + 4; pz = z0 + along; }
                    p[c] = dig_bend(px, y, pz, t->rough); lit[c] = (y < 0.5f ? 0.62f : 1.0f) * (1.05f - 0.09f * y) * (((U32)y & 1u) && descent != 1 ? 0.88f : 1.0f);
                }
                n = v3_unit(v3_cross(v3_sub(p[1], p[0]), v3_sub(p[2], p[0])));
                dig_vert(&b, p[0], n, lit[0]); dig_vert(&b, p[1], n, lit[1]); dig_vert(&b, p[2], n, lit[2]); dig_vert(&b, p[3], n, lit[3]); dig_vert(&b, p[2], n, lit[2]); dig_vert(&b, p[1], n, lit[1]);
            }
        }
    }
    s->dig_mesh = buffer_make(b.v, b.count); free(b.v);
    /* furniture: along the walls, so that nobody walks through it */
    for (z = 1; z + 1u < DIG_N; z++) for (x = 1; x + 1u < DIG_N; x++) if (d->open[z][x])
    {
        U32 h = hash3(seed, z * DIG_N + x, 5u);
        for (side = 0; side < 4u; side++)
        {
            F32 r = hash01(hash2(h, side)), px, pz; Prop *p; U32 kind; static const U8 kinds[DESCENT_COUNT][6] = { { PROP_COLUMN, PROP_CRATE, PROP_STONE, PROP_CRATE, PROP_MUSHROOM, PROP_ROCK }, { PROP_CRYSTAL_SMALL, PROP_CRYSTAL_SMALL, PROP_CRYSTAL, PROP_ROCK, PROP_CRATE, PROP_RIB }, { PROP_REED, PROP_COLUMN, PROP_STONE, PROP_REED, PROP_CRATE, PROP_DEADTREE }, { PROP_SLAG, PROP_ROCK, PROP_SLAG, PROP_COLUMN, PROP_VENT, PROP_CRYSTAL_SMALL } };
            if (d->open[(S32)z + sz[side]][(S32)x + sx[side]]) continue;
            px = ((F32)x + 0.5f) * DIG_CELL; pz = ((F32)z + 0.5f) * DIG_CELL;
            if (((x + z) & 1u) && s->dig_theme != DESCENT_VAULT) dig_put(s, MORE_PILASTER, px + (F32)sx[side] * 1.95f + (F32)sz[side] * 2, pz + (F32)sz[side] * 1.95f - (F32)sx[side] * 2, atan2f(-(F32)sx[side], -(F32)sz[side]), 1, h);
            if (((x + z) % 3u) == 0 && s->dig_lamp_count < 80u)       /* a light on the wall */
            {
                dig_put(s, MORE_SCONCE, px + (F32)sx[side] * 2.0f, pz + (F32)sz[side] * 2.0f, atan2f(-(F32)sx[side], -(F32)sz[side]), 1, h);
                Lamp *l = &s->dig_lamps[s->dig_lamp_count++]; F32 w = 0.7f + 0.3f * hash01(h); l->x = px + (F32)sx[side] * 1.5f; l->z = pz + (F32)sz[side] * 1.5f; l->y = 2.95f; l->radius = 12; l->r = t->lamp[0] / 255.0f * w; l->g = t->lamp[1] / 255.0f * w; l->b = t->lamp[2] / 255.0f * w; continue;
            }
            if (r > 0.86f) { dig_put(s, s->dig_theme == DESCENT_VAULT ? MORE_CANDLES : MORE_BANNER, px + (F32)sx[side] * (s->dig_theme == DESCENT_VAULT ? 1.6f : 2.0f), pz + (F32)sz[side] * (s->dig_theme == DESCENT_VAULT ? 1.6f : 2.0f), atan2f(-(F32)sx[side], -(F32)sz[side]), 1, h); continue; }
            if (r > 0.76f) { dig_put(s, MORE_CANDLES, px + (F32)sx[side] * 1.65f, pz + (F32)sz[side] * 1.65f, (F32)h, 1, h); continue; }
            if (r > 0.62f) { dig_put(s, MORE_RUBBLE, px + (F32)sx[side] * 1.4f, pz + (F32)sz[side] * 1.4f, (F32)(h % 7u), 0.8f + r * 0.5f, h); continue; }
            if (r > 0.30f || s->dig_prop_count == COUNT_OF(s->dig_props)) continue;
            kind = kinds[descent][(U32)(r * 20.0f) % 6u]; p = &s->dig_props[s->dig_prop_count++]; p->kind = (U8)kind; p->x = px + (F32)sx[side] * 1.9f + (sz[side] ? (hash01(h + 9u) - 0.5f) * 3.0f : 0); p->z = pz + (F32)sz[side] * 1.9f + (sx[side] ? (hash01(h + 9u) - 0.5f) * 3.0f : 0); p->y = 0; p->yaw = 6.28f * hash01(h + 2u); p->scale = (kind == PROP_COLUMN ? 0.6f : kind == PROP_CRYSTAL || kind == PROP_SLAG || kind == PROP_ROCK ? 0.45f : kind == PROP_DEADTREE ? 0.5f : 0.7f) * (0.8f + 0.5f * hash01(h + 3u)); p->zone = 0; p->tint = (U8)h; p->big = 0;
        }
    }
    for (i = 0; i < d->room_count; i++) dig_put(s, MORE_CHANDELIER, room_x(&d->rooms[i]), room_z(&d->rooms[i]), (F32)i, d->rooms[i].kind == ROOM_END || d->rooms[i].kind == ROOM_LEADER ? 1.15f : 1.0f, i);
    for (i = 0; i < d->room_count && s->dig_lamp_count < 80u; i++) { const Room *r = &d->rooms[i]; Lamp *l = &s->dig_lamps[s->dig_lamp_count++]; l->x = room_x(r); l->z = room_z(r); l->y = 4.4f; l->radius = 15; l->r = t->lamp[0] / 230.0f; l->g = t->lamp[1] / 230.0f; l->b = t->lamp[2] / 230.0f; }
    for (i = 0; i < d->room_count; i++) if (d->rooms[i].kind == ROOM_END || d->rooms[i].kind == ROOM_LEADER) { const Room *r = &d->rooms[i]; for (k = 0; k < 4u && s->dig_lamp_count < 80u; k++) { Lamp *l = &s->dig_lamps[s->dig_lamp_count++]; F32 a = 0.785f + 1.5708f * (F32)k; l->x = room_x(r) + sinf(a) * 6; l->z = room_z(r) + cosf(a) * 6; l->y = 4.6f; l->radius = 16; l->r = t->lamp[0] / 255.0f; l->g = t->lamp[1] / 255.0f; l->b = t->lamp[2] / 255.0f; } }
}

/* ---- light ---- */
typedef struct { F32 at, sun[3], sky[3], earth[3], fog[3], zenith[3]; } Hour;
static const Hour HOURS[] = {
    { 0.00f, { 0.26f, 0.36f, 0.62f }, { 0.14f, 0.19f, 0.36f }, { 0.07f, 0.08f, 0.14f }, { 0.075f, 0.115f, 0.215f }, { 0.018f, 0.035f, 0.10f } },
    { 0.20f, { 0.24f, 0.32f, 0.56f }, { 0.15f, 0.19f, 0.36f }, { 0.08f, 0.09f, 0.15f }, { 0.11f, 0.13f, 0.24f }, { 0.025f, 0.045f, 0.13f } },
    { 0.255f, { 1.30f, 0.62f, 0.34f }, { 0.36f, 0.32f, 0.44f }, { 0.20f, 0.16f, 0.18f }, { 0.78f, 0.42f, 0.34f }, { 0.13f, 0.17f, 0.36f } },
    { 0.31f, { 1.75f, 1.25f, 0.78f }, { 0.46f, 0.48f, 0.58f }, { 0.28f, 0.23f, 0.20f }, { 0.72f, 0.62f, 0.56f }, { 0.16f, 0.30f, 0.56f } },
    { 0.42f, { 1.92f, 1.60f, 1.10f }, { 0.48f, 0.58f, 0.76f }, { 0.32f, 0.27f, 0.22f }, { 0.54f, 0.74f, 0.96f }, { 0.16f, 0.42f, 0.92f } },
    { 0.60f, { 1.95f, 1.54f, 0.98f }, { 0.48f, 0.55f, 0.70f }, { 0.33f, 0.27f, 0.21f }, { 0.64f, 0.73f, 0.84f }, { 0.17f, 0.40f, 0.82f } },
    { 0.70f, { 1.90f, 1.05f, 0.52f }, { 0.44f, 0.42f, 0.54f }, { 0.28f, 0.20f, 0.19f }, { 0.84f, 0.52f, 0.34f }, { 0.16f, 0.22f, 0.46f } },
    { 0.755f, { 1.15f, 0.42f, 0.24f }, { 0.32f, 0.27f, 0.42f }, { 0.17f, 0.13f, 0.17f }, { 0.58f, 0.27f, 0.28f }, { 0.09f, 0.10f, 0.28f } },
    { 0.82f, { 0.24f, 0.32f, 0.56f }, { 0.16f, 0.20f, 0.38f }, { 0.08f, 0.09f, 0.15f }, { 0.13f, 0.14f, 0.27f }, { 0.03f, 0.05f, 0.14f } },
    { 1.00f, { 0.26f, 0.36f, 0.62f }, { 0.14f, 0.19f, 0.36f }, { 0.07f, 0.08f, 0.14f }, { 0.075f, 0.115f, 0.215f }, { 0.018f, 0.035f, 0.10f } },
};
static const F32 ZONE_TINT[ZONE_COUNT][3] = { { 1.02f, 0.97f, 1.03f }, { 0.76f, 1.05f, 1.02f }, { 1.12f, 1.05f, 0.98f }, { 0.82f, 0.98f, 0.92f }, { 1.18f, 0.84f, 0.70f } };
static const F32 ZONE_FOG[ZONE_COUNT] = { 1.0f, 1.5f, 0.8f, 1.7f, 1.55f };
static const F32 ZONE_DIM[ZONE_COUNT] = { 1.0f, 0.90f, 1.08f, 0.88f, 0.85f };

/* The tables above were picked by eye as they look; light adds up only when it is linear. */
static void light_linear(View *v, F32 sun, F32 sky)
{
    U32 k; for (k = 0; k < 3u; k++) { v->sun_color[k] = powf(v->sun_color[k], 1.6f) * sun; v->sky_color[k] = powf(v->sky_color[k], 1.6f) * sky; v->earth_color[k] = powf(v->earth_color[k], 1.6f) * sky; v->fog_color[k] = powf(v->fog_color[k], 2.0f); v->zenith[k] = powf(v->zenith[k], 2.0f); }
}
/* day 0..1 with dawn at 0.25; hush 0..1 while the grey tide is in */
static void scene_light(Scene *s, View *v, F32 x, F32 z, F32 day, F32 hush, F32 rain, F32 dt)
{
    U32 i, k; const Hour *a = HOURS, *b = HOURS + 1; F32 t, tint[3] = { 0, 0, 0 }, thick = 0, dim = 0, turn, low, blend = dt > 5 ? 1 : clampf(dt * 0.7f, 0, 1);
    s->hush = mixf(s->hush, hush, blend);
    if (s->inside)
    {
        const ThemeLook *q = &THEMES[s->dig_theme];
        v->sun[0] = 0.32f; v->sun[1] = 0.90f; v->sun[2] = 0.29f; v->night = 0;
        for (k = 0; k < 3u; k++) { F32 c = q->lamp[k] / 255.0f, f = q->fog[k] / 255.0f; v->sun_color[k] = 0.42f + 0.42f * c; v->sky_color[k] = 0.32f + 1.1f * f; v->earth_color[k] = 0.18f + 0.16f * c; v->fog_color[k] = f * 0.55f; v->zenith[k] = f * 0.3f; }
        v->fog[0] = 0.020f; v->fog[1] = 0.12f; v->fog[2] = 0.0035f; v->fog[3] = 0; light_linear(v, 1.0f, 1.1f); return;
    }
    for (i = 0; i + 2u < COUNT_OF(HOURS) && day >= HOURS[i + 1u].at; i++) { } a = &HOURS[i]; b = &HOURS[i + 1u]; t = smooth01((day - a->at) / (b->at - a->at));
    { F32 w[ZONE_COUNT]; island_land(clampf(x, 0, ISLAND_SIZE), clampf(z, 0, ISLAND_SIZE), w); for (i = 0; i < ZONE_COUNT; i++) { s->mood[i] = mixf(s->mood[i], w[i], blend); thick += s->mood[i] * ZONE_FOG[i]; dim += s->mood[i] * ZONE_DIM[i]; for (k = 0; k < 3u; k++) tint[k] += s->mood[i] * ZONE_TINT[i][k]; } }
    v->night = 1.0f - stepf(0.23f, 0.29f, day) * (1.0f - stepf(0.73f, 0.80f, day));
    for (k = 0; k < 3u; k++)
    {
        static const F32 pale[5][3] = { { 0.60f, 0.82f, 0.90f }, { 0.44f, 0.62f, 0.76f }, { 0.27f, 0.31f, 0.36f }, { 0.40f, 0.57f, 0.66f }, { 0.22f, 0.31f, 0.44f } }; F32 h = s->hush * 0.85f;
        F32 day_part = 1.0f - 0.35f * v->night;
        v->sun_color[k] = mixf(mixf(a->sun[k], b->sun[k], t) * mixf(1, tint[k], 0.35f) * dim, pale[0][k], h); v->sky_color[k] = mixf(mixf(a->sky[k], b->sky[k], t) * tint[k] * (0.6f + 0.4f * dim), pale[1][k] * day_part, h);
        v->earth_color[k] = mixf(mixf(a->earth[k], b->earth[k], t) * tint[k], pale[2][k], h); v->fog_color[k] = mixf(mixf(a->fog[k], b->fog[k], t) * mixf(1, tint[k], 0.9f) * (0.55f + 0.45f * dim), pale[3][k] * day_part, h); v->zenith[k] = mixf(mixf(a->zenith[k], b->zenith[k], t) * mixf(1, tint[k], 0.7f), pale[4][k] * day_part, h);
    }
    v->fog[0] = (0.00125f + 0.0004f * v->night) * thick * (1 + 2.6f * s->hush); v->fog[1] = 0.055f; v->fog[2] = 0.0011f * (thick - 0.55f) * (1 + 1.2f * v->night) + 0.004f * s->hush; v->fog[3] = 0;
    /* rain: the sun goes, the grey comes down, and the ground turns dark and shiny */
    rain *= clampf(1 - s->mood[ZONE_SALT] * 1.4f, 0, 1) * (1 - 0.6f * s->mood[ZONE_CINDER]); s->wet = mixf(s->wet, rain, dt > 5 ? 1 : clampf(dt * (rain > s->wet ? 0.35f : 0.12f), 0, 1)); s->rain = mixf(s->rain, rain, blend); v->fog[3] = s->wet;
    { F32 r = s->rain * (1 - s->hush), grey = (v->fog_color[0] + v->fog_color[1] + v->fog_color[2]) / 3; for (k = 0; k < 3u; k++) { v->sun_color[k] *= 1 - 0.62f * r; v->sky_color[k] *= 1 - 0.12f * r; v->fog_color[k] = mixf(v->fog_color[k], grey * (k == 2u ? 0.86f : 0.76f), 0.7f * r); v->zenith[k] = mixf(v->zenith[k], grey * (k == 2u ? 0.66f : 0.54f), 0.75f * r); } v->fog[0] *= 1 + 0.9f * r; }
    /* the sun by day, the moon by night; both kept high enough for a usable shadow */
    turn = v->night > 0.5f ? (day > 0.5f ? day - 0.77f : day + 0.23f) / 0.47f : (day - 0.25f) / 0.5f; low = clampf(sinf(turn * PI_F), 0.0f, 1.0f);
    v->sun[0] = cosf(turn * PI_F); v->sun[1] = 0.20f + 0.95f * low; v->sun[2] = 0.42f; { F32 l = 1.0f / sqrtf(v->sun[0] * v->sun[0] + v->sun[1] * v->sun[1] + v->sun[2] * v->sun[2]); for (k = 0; k < 3u; k++) v->sun[k] *= l; }
    { F32 swap = minf(stepf(0.0f, 0.02f, fabsf(day - 0.26f)), stepf(0.0f, 0.02f, fabsf(day - 0.765f))); for (k = 0; k < 3u; k++) v->sun_color[k] *= 0.35f + 0.65f * swap; }
    light_linear(v, 1.12f + 0.6f * v->night, 1.75f + 1.3f * v->night);
}

/* ---- camera ---- */
static void scene_camera(View *v, Vector3 eye, Vector3 at, F32 fov, F32 aspect, F32 shadow_reach, U32 shadow_size)
{
    Vector3 up = v3(0, 1, 0), f = v3_unit(v3_sub(at, eye)), r = v3_unit(v3_cross(f, up)); Matrix look = MatrixLookAt(eye, at, up), lens = MatrixPerspective(fov, aspect, 0.25, 2600.0), sun_look, sun_lens; Vector3 c, sun = v3(v->sun[0], v->sun[1], v->sun[2]), sr, su; F32 texel, px, py;
    v->eye = eye; v->forward = f; v->right = r; v->up = v3_cross(r, f); v->tan_y = tanf(fov * 0.5f); v->tan_x = v->tan_y * aspect;
    v->view = MatrixMultiply(look, lens); view_planes(v);
    /* the shadow map looks at a point ahead of the player, in whole texels so that edges do not crawl */
    c = v3(at.x + f.x * shadow_reach * 0.45f, at.y, at.z + f.z * shadow_reach * 0.45f); sr = v3_unit(v3_cross(v3(0, 1, 0), sun)); su = v3_cross(sun, sr); texel = 2.0f * shadow_reach / (F32)shadow_size;
    px = c.x * sr.x + c.y * sr.y + c.z * sr.z; py = c.x * su.x + c.y * su.y + c.z * su.z; px = floorf(px / texel) * texel - px; py = floorf(py / texel) * texel - py;
    c = v3(c.x + sr.x * px + su.x * py, c.y + sr.y * px + su.y * py, c.z + sr.z * px + su.z * py);
    sun_look = MatrixLookAt(v3(c.x + sun.x * 160, c.y + sun.y * 160, c.z + sun.z * 160), c, v3(0, 1, 0)); sun_lens = MatrixOrtho(-shadow_reach, shadow_reach, -shadow_reach, shadow_reach, 1.0, 330.0);
    v->shadow_matrix = MatrixMultiply(sun_look, sun_lens);
}

static void scene_lamp(Scene *s, F32 x, F32 y, F32 z, F32 radius, F32 r, F32 g, F32 b)
{
    Lamp *l; if (s->light_count == LIGHTS_MAX) return;
    l = &s->lights[s->light_count++]; l->x = x; l->y = y; l->z = z; l->radius = radius; l->r = r; l->g = g; l->b = b;
}
static void scene_lamps_choose(Scene *s, View *v, F32 x, F32 z)
{
    U32 i, k; F32 rank[MAX_LAMPS];
    v->lamp_count = 0;
    for (i = 0; i < s->light_count; i++)
    {
        const Lamp *l = &s->lights[i]; F32 d = distance(l->x, l->z, x, z) - l->radius, q = d; U32 at;
        if (!view_sees(v, l->x, l->y, l->z, l->radius)) continue;
        for (at = v->lamp_count; at > 0 && rank[at - 1u] > q; at--) { }
        if (at == MAX_LAMPS) continue;
        if (v->lamp_count < MAX_LAMPS) v->lamp_count++;
        for (k = v->lamp_count - 1u; k > at; k--) { rank[k] = rank[k - 1u]; memcpy(v->lamps[k], v->lamps[k - 1u], 16); memcpy(v->lamp_colors[k], v->lamp_colors[k - 1u], 16); }
        rank[at] = q; v->lamps[at][0] = l->x; v->lamps[at][1] = l->y; v->lamps[at][2] = l->z; v->lamps[at][3] = l->radius; v->lamp_colors[at][0] = powf(l->r, 1.7f); v->lamp_colors[at][1] = powf(l->g, 1.7f); v->lamp_colors[at][2] = powf(l->b, 1.7f); v->lamp_colors[at][3] = 1;
    }
}

/* ---- props ---- */
static void scene_put(Scene *s, U32 kind, PropInstance q)
{
    if (s->near_count == SIGHT_INSTANCES) return;
    s->near_kind[s->near_count] = (U8)kind; s->near_list[s->near_count++] = q;
}
static void scene_put_simple(Scene *s, U32 kind, F32 x, F32 y, F32 z, F32 yaw, F32 scale)
{
    PropInstance q; q.x = x; q.y = y; q.z = z; q.yaw = yaw; q.scale = scale; q.tint[0] = q.tint[1] = q.tint[2] = 128; q.tint[3] = 255; scene_put(s, kind, q);
}
static void prop_lamp(Scene *s, const Prop *p, const View *v, F32 flicker)
{
    F32 n = 0.35f + 0.65f * v->night, k = p->scale;
    if (s->hush > 0.02f) n *= 1 - 0.55f * s->hush;
    switch (p->kind)
    {
    case PROP_LAMPPOST: scene_lamp(s, p->x, p->y + 3.2f * k, p->z, 13.0f, 1.9f * n, 1.25f * n, 0.6f * n); break;
    case PROP_CAMPFIRE: scene_lamp(s, p->x, p->y + 0.9f, p->z, 14.0f, 2.2f * n * flicker, 1.1f * n * flicker, 0.4f * n * flicker); break;
    case PROP_GREATLAMP: scene_lamp(s, p->x, p->y + 7.5f * k, p->z, 38.0f * k, 2.2f * n, 1.55f * n, 0.8f * n); break;
    case PROP_BEACON: { F32 f = s->zone_flames[p->zone]; if (f > 0) scene_lamp(s, p->x, p->y + 6.5f, p->z, 34.0f, 2.6f * n * f * flicker, 1.6f * n * f * flicker, 0.7f * n * f * flicker); break; }
    case PROP_VENT: scene_lamp(s, p->x, p->y + 1.0f, p->z, 7.0f, 1.5f * n * flicker, 0.55f * n * flicker, 0.18f * n); break;
    case PROP_FORGE: scene_lamp(s, p->x, p->y + 1.4f, p->z, 11.0f, 2.0f * n * flicker, 0.8f * n * flicker, 0.3f * n); break;
    case PROP_MUSHROOM: if (v->night > 0.3f && (p->tint & 3u) == 0) scene_lamp(s, p->x, p->y + 1.2f * k, p->z, 6.0f, 0.2f, 0.9f, 0.85f); break;
    case PROP_CRYSTAL: if (v->night > 0.3f) scene_lamp(s, p->x, p->y + 1.4f * k, p->z, 8.0f, 0.3f, 0.9f, 1.2f); break;
    case PROP_THISTLE: if ((p->tint & 3u) == 0) scene_lamp(s, p->x, p->y + 9.0f * k, p->z, 13.0f, 0.9f * n, 0.45f * n, 1.1f * n); break;
    case PROP_GATE: scene_lamp(s, p->x, p->y + 2.0f, p->z, 12.0f, 0.5f * n, 1.5f * n, 1.3f * n); break;
    default: break;
    }
}
static void scene_collect(Scene *s, const View *v, F32 x, F32 z, F32 sight)
{
    const Island *is = s->island; U32 i, cx, cz, at[MORE_COUNT + 1u]; F32 flicker = 0.9f + 0.1f * sinf(v->time * 11.0f) * sinf(v->time * 7.3f);
    if (s->inside)
    {
        for (i = 0; i < s->dig_prop_count; i++) { const Prop *p = &s->dig_props[i]; if ((p->kind == MORE_PILASTER || p->kind == MORE_BANNER) && dist2(p->x, p->z, v->eye.x, v->eye.z) < 3.0f * 3.0f) continue; if (dist2(p->x, p->z, v->eye.x, v->eye.z) < 90 * 90 && view_sees(v, p->x, p->y + 2, p->z, 5)) scene_put(s, p->kind, prop_instance(p)); }
        for (i = 0; i < s->dig_lamp_count; i++) { const Lamp *l = &s->dig_lamps[i]; scene_lamp(s, l->x, l->y, l->z, l->radius, l->r * 1.7f * flicker, l->g * 1.7f * flicker, l->b * 1.7f * flicker); }
        return;
    }
    for (cz = 0; cz < PROP_CELLS; cz++) for (cx = 0; cx < PROP_CELLS; cx++)
    {
        U32 cell = cz * PROP_CELLS + cx, from = is->cell_first[cell], to = is->cell_first[cell + 1u]; F32 mx = ((F32)cx + 0.5f) * PROP_CELL, mz = ((F32)cz + 0.5f) * PROP_CELL, d; int seen, near_shadow;
        if (from == to) continue;
        d = distance(mx, mz, v->eye.x, v->eye.z); if (d > 720.0f * sight + 20) { for (i = from; i < to; i++) { const Prop *p = &is->props[i]; if (p->kind == PROP_TOWER || (p->kind >= PROP_BEACON && d < 1000 && p->big)) scene_put(s, MORE_FAR + p->kind, prop_instance(p)); } continue; }
        seen = view_sees(v, mx, is->props[from].y + 6, mz, 24.0f); near_shadow = distance(mx, mz, x, z) < 75.0f;
        if (!seen && !near_shadow) continue;
        for (i = from; i < to; i++)
        {
            const Prop *p = &is->props[i]; U32 kind = p->kind;
            /* the eye may back into a tree or a rock; then it is better not there */
            if (d < 40 && PROP_RADIUS[kind] > 0 && kind != PROP_HOUSE && kind != PROP_TOWER && kind != PROP_BELLTOWER && dist2(p->x, p->z, v->eye.x, v->eye.z) < powf(PROP_RADIUS[kind] * p->scale + 1.0f, 2)) continue;
            if (d > PROP_SIGHT[kind] * sight * (0.7f + 0.3f * p->scale)) continue;
            if (kind == PROP_HOUSE && p->scale > 1.0f) kind = MORE_INN; if (d > (p->big ? 95.0f : 58.0f) * sight) kind = kind == MORE_INN ? MORE_INN_FAR : MORE_FAR + kind;
            scene_put(s, kind, prop_instance(p));
            if (d < 150.0f) prop_lamp(s, p, v, flicker);
        }
    }
    (void)at;
}
/* The slot after the last call holds everything in order of kind, ready for the video card. */
static void scene_sort(Scene *s)
{
    U32 i, at[MORE_COUNT + 1u];
    for (i = 0; i <= MORE_COUNT; i++) s->first[i] = 0;
    for (i = 0; i < s->near_count; i++) s->first[s->near_kind[i] + 1u]++;
    for (i = 0; i < MORE_COUNT; i++) s->first[i + 1u] += s->first[i];
    for (i = 0; i <= MORE_COUNT; i++) at[i] = s->first[i];
    for (i = 0; i < s->near_count; i++) s->sorted[at[s->near_kind[i]]++] = s->near_list[i];
    s->seen_props = s->near_count;
}

static void scene_grass(Scene *s, F32 x, F32 z, F32 reach)
{
    const Island *is = s->island; S32 ix, iz, n = (S32)((reach + 4) / 0.62f), bx, bz;
    if (reach < 1 || s->inside) { s->grass_count = 0; s->grass_x = -1e9f; return; }
    if (dist2(x, z, s->grass_x, s->grass_z) < 9.0f && s->grass_reach == reach) return;
    s->grass_x = x; s->grass_z = z; s->grass_reach = reach; s->grass_count = 0;
    bx = (S32)(x / 0.62f); bz = (S32)(z / 0.62f);
    for (iz = -n; iz <= n; iz++) for (ix = -n; ix <= n; ix++)
    {
        U32 h = hash3((U32)(bx + ix), (U32)(bz + iz), 21u), at, zone = 0, q; F32 gx = ((F32)(bx + ix) + hash01(h)) * 0.62f, gz = ((F32)(bz + iz) + hash01(hash_u32(h + 1u))) * 0.62f, y, clump, r = hash01(hash_u32(h + 2u)), much; PropInstance *g;
        if (dist2(gx, gz, x, z) > (reach + 4) * (reach + 4) || gx < 4 || gz < 4 || gx > ISLAND_SIZE - 4 || gz > ISLAND_SIZE - 4 || s->grass_count == GRASS_MAX) continue;
        at = (U32)(gz / GRID_STEP + 0.5f) * GRID_N + (U32)(gx / GRID_STEP + 0.5f); if (is->road[at] > 70u) continue;
        for (q = 1; q < ZONE_COUNT; q++) if (is->land[at][q] > is->land[at][zone]) zone = q;
        clump = noise2(gx / 7.0f, gz / 7.0f, 641u); much = zone == ZONE_SALT ? 0.05f + 0.2f * clump : zone == ZONE_CINDER ? 0.06f + 0.25f * clump : 0.82f + 0.5f * clump; if (r > much) continue;
        y = island_height(is, gx, gz); if (y < 0.9f) continue;
        if (fabsf(is->height[at + 1u] - is->height[at]) + fabsf(is->height[at + GRID_N] - is->height[at]) > 2.6f) continue;
        g = &s->grass[s->grass_count++]; g->x = gx; g->y = y - 0.04f; g->z = gz; g->yaw = hash01(h + 5u) * TAU_F; g->scale = (0.75f + 0.6f * r + 0.35f * maxf(0, clump)) * (zone == ZONE_BELFRY ? 1.05f : zone == ZONE_SALT || zone == ZONE_CINDER ? 0.7f : 1.0f);
        { static const U8 GROWS[ZONE_COUNT][4] = { { CARD_GRASS, CARD_GRASS, CARD_MEADOW, CARD_HEATHER }, { CARD_FERN, CARD_GRASS, CARD_FERN, CARD_FERN }, { CARD_GRASS, CARD_GRASS, CARD_GRASS, CARD_GRASS }, { CARD_GRASS, CARD_FERN, CARD_GRASS, CARD_GRASS }, { CARD_GRASS, CARD_HEATHER, CARD_GRASS, CARD_HEATHER } };
          static const U8 HUE[ZONE_COUNT][3] = { { 128, 126, 112 }, { 112, 124, 112 }, { 172, 164, 136 }, { 128, 124, 96 }, { 136, 96, 74 } };
          F32 patch = stepf(-0.10f, 0.32f, noise_layers(gx / 38.0f, gz / 38.0f, 611u, 3u)), v = 0.88f + 0.24f * hash01(h + 6u), which = hash01(h + 7u); U32 k, pick = which < 0.22f + 0.66f * patch && patch > 0.12f ? 3u : which > 0.93f ? 2u : which > 0.55f ? 1u : 0u; for (k = 0; k < 3u; k++) g->tint[k] = (U8)clampf((F32)HUE[zone][k] * v, 0, 255); g->tint[3] = GROWS[zone][pick]; }
    }
}

/* ---- drawing ---- */
static void draw_range(Gfx *g, U32 first, U32 indices, U32 count) { glDrawElementsInstanced(GL_TRIANGLES, (int)indices, GL_UNSIGNED_INT, (const void *)((size_t)first * 4u), (int)count); g->draws++; g->triangles += indices / 3u * count; }

static void draw_land(Scene *s, Gfx *g, int water, F32 shadow_x, F32 shadow_z, F32 shadow_reach)
{
    U32 x, z;
    for (z = 0; z < CHUNKS; z++) for (x = 0; x < CHUNKS; x++)
    {
        const Chunk *c = &s->chunks[z * CHUNKS + x]; const Buffer *b = water ? &c->water : &c->land; F32 mx = ((F32)x + 0.5f) * CHUNK_SIZE, mz = ((F32)z + 0.5f) * CHUNK_SIZE, d; U32 lod;
        if (!b->vao) continue;
        d = distance(mx, mz, g->v.eye.x, g->v.eye.z);
        if (shadow_reach > 0) { if (distance(mx, mz, shadow_x, shadow_z) > shadow_reach + 46) continue; }
        else { if (d > 1400 || (!water && c->hi < -3.5f)) continue; if (!view_sees(&g->v, mx, water ? 0 : (c->lo + c->hi) * 0.5f, mz, 46.0f + (water ? 0 : (c->hi - c->lo) * 0.5f))) continue; }
        lod = d < 130 ? 0 : d < 280 ? 1 : d < 560 ? 2 : 3; if (water) lod = minu(lod + 1u, 3u) - (lod ? 0u : 1u);
        rlEnableVertexArray(b->vao); rlDrawVertexArrayElements((int)s->index_first[lod], (int)(water ? s->index_flat[lod] : s->index_count[lod]), 0); g->draws++; g->triangles += s->index_count[lod] / 3u; s->seen_chunks++;
    }
    rlDisableVertexArray();
}

/* All props in two rounds, first what is solid, then what is cut out of a picture. */
static void draw_props(Scene *s, Gfx *g, U32 solid, U32 leaf, F32 near_x, F32 near_z, F32 reach)
{
    U32 k, round, first[MORE_COUNT + 1u]; static PropInstance pick[8192]; const PropInstance *list = s->sorted; U32 all = s->near_count; memcpy(first, s->first, sizeof first);
    if (reach > 0)      /* only what is close casts a shadow */
    {
        U32 i, m = 0; for (k = 0; k < MORE_COUNT; k++) { first[k] = m; if (k == MORE_GRASS || k == PROP_NONE) continue; for (i = s->first[k]; i < s->first[k + 1u] && m < COUNT_OF(pick); i++) if (dist2(s->sorted[i].x, s->sorted[i].z, near_x, near_z) < (reach + 12) * (reach + 12)) pick[m++] = s->sorted[i]; } first[MORE_COUNT] = m; list = pick; all = m;
    }
    if (!all) return;
    rlEnableVertexArray(s->shapes.vao); instances_put(g, list, all * (U32)sizeof(PropInstance));
    for (round = 0; round < 2u; round++)
    {
        const U32 *from = round ? s->shapes.leaf_first : s->shapes.first, *much = round ? s->shapes.leaf_count : s->shapes.count; shade_use(g, round ? leaf : solid);
        for (k = 1; k < MORE_COUNT; k++)
        {
            U32 n = first[k + 1u] - first[k], shape = k; if (!n) continue; if (reach > 0 && round && k < PROP_COUNT) shape = MORE_FAR + k;      /* a coarser crown is enough for a shadow */
            if (much[shape]) { prop_attributes(first[k] * (U32)sizeof(PropInstance)); draw_range(g, from[shape], much[shape], n); }
        }
    }
    rlDisableVertexArray();
}
static void draw_parts(Scene *s, Gfx *g, const Stage *st, U32 shader)
{
    U32 k; if (!st->count) return;
    shade_use(g, shader); rlEnableVertexArray(s->parts.vao); instances_put(g, st->sorted, st->count * (U32)sizeof(Part));
    for (k = 0; k < P_COUNT; k++) { U32 n = st->first[k + 1u] - st->first[k]; if (!n || !s->parts.count[k]) continue; part_attributes(st->first[k] * (U32)sizeof(Part)); draw_range(g, s->parts.first[k], s->parts.count[k], n); }
    rlDisableVertexArray();
}

/* Everybody who bends, one after the other: each has its own bones. */
static void draw_bodies(Gfx *g, const Stage *st, U32 shader, F32 x, F32 z, F32 reach)
{
    U32 i; const int *at = g->shades[shader].at; if (!st->bodies || !g->art.vao) return;
    rlEnableVertexArray(g->art.vao);
    for (i = 0; i < st->bodies; i++)
    {
        const Body *q = &st->body[i]; F32 dx = q->x - g->v.eye.x, dy = q->y - g->v.eye.y, dz = q->z - g->v.eye.z; int far = reach > 0 || dx * dx + dy * dy + dz * dz > (12 + 4 * q->size) * (12 + 4 * q->size); const Sculpt *m = &g->art.mesh[q->art][far && reach >= 0];
        if (reach > 0 ? dist2(q->x, q->z, x, z) > (reach + 4) * (reach + 4) : reach == 0 && !view_sees(&g->v, q->x, q->y + q->size * 0.4f, q->z, q->size)) continue; if (!m->indices) continue;
        rlSetUniform(at[UN_BONES], q->bone, RL_SHADER_UNIFORM_VEC4, (int)m->bones * 3); if (at[UN_PAINT] >= 0) { rlSetUniform(at[UN_PAINT], q->paints, RL_SHADER_UNIFORM_VEC4, 5); shade_vec4(g, shader, UN_C, (F32)m->layer, 0, 0, 0); }
        glDrawElements(GL_TRIANGLES, (int)m->indices, GL_UNSIGNED_INT, (const void *)((size_t)m->first * 4u)); g->draws++; g->triangles += m->indices / 3u;
    }
    rlDisableVertexArray();
}

static void scene_draw_shadows(Scene *s, Gfx *g, const Stage *st, F32 x, F32 z, F32 reach)
{
    /* the map may not stay bound for reading while it is written */
    rlDrawRenderBatchActive(); rlActiveTextureSlot(7); rlDisableTexture(); rlActiveTextureSlot(0); rlEnableFramebuffer(g->shadow_fbo); rlViewport(0, 0, (int)g->shadow_size, (int)g->shadow_size);
    rlEnableDepthTest(); rlEnableDepthMask(); rlClearScreenBuffers(); rlDisableColorBlend(); rlDisableBackfaceCulling();
    if (s->inside) { shade_use(g, SH_SHADOW_TERRAIN); }
    else { shade_use(g, SH_SHADOW_TERRAIN); draw_land(s, g, 0, x, z, reach); }
    draw_props(s, g, SH_SHADOW_PROP, SH_SHADOW_LEAF, x, z, reach);
    draw_parts(s, g, st, SH_SHADOW_PART); shade_use(g, SH_SHADOW_SKIN); draw_bodies(g, st, SH_SHADOW_SKIN, x, z, reach);
    rlEnableBackfaceCulling(); rlDisableShader(); rlDisableFramebuffer(); rlEnableColorBlend();
}

/* Everything solid, then sky and water. The scene target must be bound. */
static void scene_draw(Scene *s, Gfx *g, const Stage *st, F32 px, F32 py, F32 pz)
{
    const View *v = &g->v;
    s->seen_chunks = 0;
    rlEnableDepthTest(); rlEnableDepthMask(); rlDisableColorBlend(); rlEnableBackfaceCulling();
    if (s->inside) { shade_use(g, SH_TERRAIN); { static const U8 floors[DESCENT_COUNT] = { TILE_FLAG, TILE_SALT, TILE_FLAG, TILE_FLAG }, walls[DESCENT_COUNT] = { TILE_BLOCK, TILE_SALT, TILE_BLOCK, TILE_CLIFF }; shade_vec4(g, SH_TERRAIN, UN_A, 1, 0, floors[s->dig_theme], walls[s->dig_theme]); } rlEnableVertexArray(s->dig_mesh.vao); rlDrawVertexArray(0, (int)s->dig_mesh.count); rlDisableVertexArray(); g->draws++; g->triangles += s->dig_mesh.count / 3u; }
    shade_use(g, SH_PART); shade_vec4(g, SH_PART, UN_A, px, py + 1.1f, pz, 0); draw_parts(s, g, st, SH_PART);
    shade_use(g, SH_SKIN); shade_vec4(g, SH_SKIN, UN_A, px, py + 1.1f, pz, 0); draw_bodies(g, st, SH_SKIN, 0, 0, 0);
    rlDisableBackfaceCulling(); { U32 i; for (i = 0; i < 2u; i++) { U32 which = i ? SH_LEAF : SH_PROP; shade_use(g, which); shade_vec4(g, which, UN_A, px, py + 1.1f, pz, s->see_through ? 1.0f : 0.0f); } } draw_props(s, g, SH_PROP, SH_LEAF, 0, 0, 0);
    if (s->grass_count)
    {
        shade_use(g, SH_GRASS); shade_vec4(g, SH_GRASS, UN_A, px, py, pz, s->grass_reach); rlEnableVertexArray(s->shapes.vao); instances_put(g, s->grass, s->grass_count * (U32)sizeof(PropInstance)); prop_attributes(0); draw_range(g, s->shapes.leaf_first[MORE_GRASS], s->shapes.leaf_count[MORE_GRASS], s->grass_count); rlDisableVertexArray();
    }
    if (!s->inside)
    {
        rlEnableBackfaceCulling(); shade_use(g, SH_TERRAIN); shade_vec4(g, SH_TERRAIN, UN_A, 0, 0, 0, 0); draw_land(s, g, 0, 0, 0, 0); rlDisableBackfaceCulling();
        rlDisableDepthMask(); shade_use(g, SH_SKY); shade_vec4(g, SH_SKY, UN_A, v->right.x, v->right.y, v->right.z, v->tan_x); shade_vec4(g, SH_SKY, UN_B, v->up.x, v->up.y, v->up.z, v->tan_y); shade_vec4(g, SH_SKY, UN_C, v->forward.x, v->forward.y, v->forward.z, v->night * (1 - s->hush)); screen_draw(g);
        rlSetBlendFactorsSeparate(RL_SRC_ALPHA, RL_ONE_MINUS_SRC_ALPHA, RL_ZERO, RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD, RL_FUNC_ADD); rlSetBlendMode(RL_BLEND_CUSTOM_SEPARATE); rlEnableColorBlend();
        shade_use(g, SH_WATER); { static const F32 deep[ZONE_COUNT][3] = { { 0.10f, 0.26f, 0.34f }, { 0.06f, 0.30f, 0.30f }, { 0.12f, 0.44f, 0.50f }, { 0.08f, 0.22f, 0.20f }, { 0.16f, 0.20f, 0.24f } }; F32 c[3] = { 0, 0, 0 }; U32 i, k; for (i = 0; i < ZONE_COUNT; i++) for (k = 0; k < 3u; k++) c[k] += s->mood[i] * deep[i][k]; shade_vec4(g, SH_WATER, UN_A, c[0], c[1], c[2], 0); }
        draw_land(s, g, 1, 0, 0, 0); rlEnableVertexArray(s->sea.vao); rlDrawVertexArray(0, (int)s->sea.count); rlDisableVertexArray();
        rlSetBlendMode(RL_BLEND_ALPHA);
    }
    rlEnableDepthMask(); rlDisableShader();
}

/* Glow, light in the air, dark corners, colours and smooth edges, onto the screen. */
static void scene_finish(Gfx *g, U32 w, U32 h, F32 bloom, F32 saturation, F32 hurt, F32 hush, const F32 fade[4], int inside)
{
    const View *v = &g->v; int slot0 = 0, slot1 = 1; F32 tx = 1.0f / (F32)g->scene_w, ty = 1.0f / (F32)g->scene_h, ahead = v->sun[0] * v->forward.x + v->sun[1] * v->forward.y + v->sun[2] * v->forward.z, rays = 0, corners = g->quality ? 0.85f : 0.0f; U32 i;
    screen_pass(g, SH_BRIGHT, g->bloom[0], g->scene.texture.id, tx * 4, ty * 4, 0, 0);
    screen_pass(g, SH_BLUR, g->bloom[1], g->bloom[0].texture.id, tx * 4, 0, 0, 0); screen_pass(g, SH_BLUR, g->bloom[0], g->bloom[1].texture.id, 0, ty * 4, 0, 0);
    screen_pass(g, SH_BLUR, g->bloom[2], g->bloom[0].texture.id, tx * 16, 0, 0, 0); screen_pass(g, SH_BLUR, g->bloom[3], g->bloom[2].texture.id, 0, ty * 16, 0, 0);
    if (g->quality && !inside && ahead > 0.15f)
    {
        F32 sx = (v->sun[0] * v->right.x + v->sun[1] * v->right.y + v->sun[2] * v->right.z) / ahead / v->tan_x * 0.5f + 0.5f, sy = (v->sun[0] * v->up.x + v->sun[1] * v->up.y + v->sun[2] * v->up.z) / ahead / v->tan_y * 0.5f + 0.5f;
        rays = stepf(0.15f, 0.6f, ahead) * (1 - 0.6f * v->night) * (1 - hush); screen_pass(g, SH_RAYS, g->bloom[1], g->scene.texture.id, sx, sy, rays * 0.42f, 0);
    }
    if (g->quality) screen_pass(g, SH_CORNERS, g->corners, g->scene.texture.id, tx, ty, v->tan_x, v->tan_y);
    /* the wide glow and the rays are added into the narrow glow */
    BeginTextureMode(g->bloom[0]); rlDisableDepthTest(); rlEnableColorBlend(); BeginBlendMode(BLEND_ADDITIVE); for (i = 1; i < 4u; i += 2u) if (i == 3u || rays > 0) DrawTexturePro(g->bloom[i].texture, (Rectangle){ 0, 0, (F32)g->bloom[i].texture.width, -(F32)g->bloom[i].texture.height }, (Rectangle){ 0, 0, (F32)g->bloom[0].texture.width, (F32)g->bloom[0].texture.height }, (Vector2){ 0, 0 }, 0, WHITE); EndBlendMode(); EndTextureMode();
    rlDisableDepthTest(); rlDisableColorBlend(); rlViewport(0, 0, (int)w, (int)h); rlDisableBackfaceCulling();
    shade_use(g, SH_FINAL); shade_vec4(g, SH_FINAL, UN_A, tx, ty, bloom, saturation); shade_vec4(g, SH_FINAL, UN_B, hurt, hush, 0.45f, corners); shade_vec4(g, SH_FINAL, UN_C, fade[0], fade[1], fade[2], fade[3]); texture_use(2, GL_TEXTURE_2D, g->corners.texture.id, g->shades[SH_FINAL].at[UN_DEPTH]);
    rlActiveTextureSlot(0); rlEnableTexture(g->scene.texture.id); rlSetUniform(g->shades[SH_FINAL].at[UN_TEXTURE], &slot0, RL_SHADER_UNIFORM_INT, 1); rlActiveTextureSlot(1); rlEnableTexture(g->bloom[0].texture.id); rlSetUniform(g->shades[SH_FINAL].at[UN_TEXTURE2], &slot1, RL_SHADER_UNIFORM_INT, 1);
    screen_draw(g); rlDisableTexture(); rlActiveTextureSlot(0); rlDisableTexture(); rlDisableShader(); rlEnableColorBlend(); rlSetBlendMode(RL_BLEND_ALPHA);
}
