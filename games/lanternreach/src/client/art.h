/* art.h - the painted and sculpted things of art.pack (made by tools/art): tiling surfaces, leaves and
   grass, and models with one picture each. Pictures live in four array textures, so that a whole street
   is drawn without changing a texture. */
#if defined(PLATFORM_WEB)
#include <GLES3/gl3.h>
#else
#include "external/glad.h"
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_SUPPORT_ZLIB
#define STBI_NO_STDIO
#include "external/stb_image.h"

enum { TILE_GRASS, TILE_HEATH, TILE_FOREST, TILE_COBBLE, TILE_CLIFF, TILE_SALT, TILE_ASH, TILE_MARSH, TILE_FLAG, TILE_BLOCK, TILE_SHINGLE, TILE_PLANK, TILE_PLASTER, TILE_BARK, TILE_STEEL, TILE_CLOTH, TILE_COUNT };
enum { CARD_AUTUMN, CARD_GREEN, CARD_FIR, CARD_GRASS, CARD_HEATHER, CARD_FERN, CARD_MEADOW, CARD_IVY, CARD_COUNT };
/* how a vertex is painted: with its own colour, a surface laid on by place, or its model's picture */
enum { PAINT_PLAIN, PAINT_TILE, PAINT_SKIN, PAINT_CARD };

#define ART_MODELS \
    X(bulwark) X(duelist) X(mage) X(healer) X(worker) X(herbalist) X(head0) X(head1) X(head2) X(head3) X(head4) X(head5) X(helm) X(hat) X(hood) \
    X(maul) X(knife) X(staff) X(bellmace) X(door) X(lantern) X(snuffer) X(whisperer) X(sporeling) X(saltwalker) X(ringer) X(captain) X(keeper) \
    X(boar) X(hare) X(cat) X(hound) X(stag) X(briarback) X(kiln) X(hushmaw) X(warden) X(glasswright) X(choirless) X(hushling) X(knell) X(moth) X(gull) X(crab) X(eel) \
    X(house) X(inn) X(tower) X(greatlamp) X(stall) X(tent) X(forge) X(well) X(gate) X(beacon) X(belltower) X(wreck) X(goods) X(chest) X(lamppost) X(pillar) \
    X(rock) X(crystal) X(oak) X(thistle) X(mushroom) X(stone)
enum {
#define X(name) ART_##name,
    ART_MODELS
#undef X
    ART_COUNT
};
static const char *const ART_NAMES[ART_COUNT] = {
#define X(name) #name,
    ART_MODELS
#undef X
};

#define BONES_MAX 16u
typedef struct { F32 x, y, z; signed char n[4]; U16 uv[2]; U8 bone[4], weight[4]; } SkinVert;     /* 28 bytes; n[3]: how open the place is */
CHECK_SIZE(skin_vert_is_28_bytes, sizeof(SkinVert) == 28);
typedef struct {
    SkinVert *v; U32 *index; U32 verts, indices, bones, layer, first; F32 bone[BONES_MAX][2][3], lo[3], span[3];      /* first: where its indices begin in the common buffer */
} Sculpt;
typedef struct {
    U32 tiles, cards, skins, masks; F32 means[TILE_COUNT][3]; U32 skin_layers, mask_layers, halved;
    Sculpt mesh[ART_COUNT][2];        /* near and far */
    U32 vao, vbo, ibo;              /* every shape that bends */
    U8 *file; U32 size; int ready;
} Art;

typedef struct { char name[16]; U32 kind, layer, at, size, more[3]; } ArtEntry;
enum { IN_TILE = 1, IN_CARD, IN_CARD_SHAPE, IN_SKIN, IN_SHINE, IN_MASK, IN_NEAR, IN_FAR };

/* ---- pictures ---- */
static U8 *art_picture(const Art *a, const ArtEntry *e, U32 channels, U32 side)
{
    int w = 0, h = 0, n; U8 *p = stbi_load_from_memory(a->file + e->at, (int)e->size, &w, &h, &n, (int)channels);
    if (p && ((U32)w != side || (U32)h != side)) { TraceLog(LOG_ERROR, "art: %s is %ix%i, not %u", e->name, w, h, side); stbi_image_free(p); p = NULL; }
    return p;
}
static void art_halve(U8 *p, U32 side)
{
    U32 x, y, k, half = side / 2u;
    for (y = 0; y < half; y++) for (x = 0; x < half; x++) for (k = 0; k < 4u; k++) p[(y * half + x) * 4u + k] = (U8)((p[(y * 2u * side + x * 2u) * 4u + k] + p[(y * 2u * side + x * 2u + 1u) * 4u + k] + p[((y * 2u + 1u) * side + x * 2u) * 4u + k] + p[((y * 2u + 1u) * side + x * 2u + 1u) * 4u + k] + 2u) / 4u);
}
static U32 art_array(U32 side, U32 layers, int repeat, int sharp)
{
    U32 t = 0; F32 most = 0; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D_ARRAY, t);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, (int)side, (int)side, (int)layers, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    while (glGetError() != GL_NO_ERROR) { }
    glGetFloatv(0x84FF, &most); if (glGetError() == GL_NO_ERROR && sharp && most >= 2) glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE, minf(most, repeat ? 4 : 2)); while (glGetError() != GL_NO_ERROR) { }     /* sharper at a flat angle, where the card can */
    return t;
}
static void art_layer(U32 layer, U32 side, const U8 *rgba) { glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, (int)layer, (int)side, (int)side, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba); }

static const ArtEntry *art_entries(const Art *a, U32 *count) { memcpy(count, a->file + 4, 4); return (const ArtEntry *)(const void *)(a->file + 8); }

/* Puts every picture on the video card; the skins half as large on the fast setting. */
static void art_pictures(Art *a, int half)
{
    U32 i, k, n, p; const ArtEntry *e = art_entries(a, &n); U32 tile = 512u, skin = half ? 512u : 1024u, mask = half ? 256u : 512u;
    if (!a->ready) return;
    if (a->tiles) { U32 old[4]; old[0] = a->tiles; old[1] = a->cards; old[2] = a->skins; old[3] = a->masks; glDeleteTextures(4, old); }
    a->halved = (U32)half; a->skin_layers = a->mask_layers = 0;
    for (i = 0; i < n; i++) { if (e[i].kind == IN_SKIN) a->skin_layers = maxu(a->skin_layers, e[i].layer + 1u); if (e[i].kind == IN_MASK) a->mask_layers = maxu(a->mask_layers, e[i].layer + 1u); }
    for (k = 0; k < 4u; k++)
    {
        static const U32 WANT[4] = { IN_TILE, IN_CARD, IN_SKIN, IN_MASK }; U32 side = k == 0u ? 512u : k == 1u ? 512u : k == 2u ? 1024u : 512u, layers = k == 0u ? TILE_COUNT : k == 1u ? CARD_COUNT : k == 2u ? a->skin_layers : a->mask_layers, t = art_array(k == 0u ? tile : k == 1u ? tile : k == 2u ? skin : mask, layers, k == 0u, k < 2u || !half);
        for (i = 0; i < n; i++)
        {
            U8 *c, *g = NULL; if (e[i].kind != WANT[k]) continue;
            c = art_picture(a, &e[i], 4, side); if (!c) continue;
            if (k == 0u)        /* the height of a surface is how light it is, and its mean lets us repaint it */
            {
                U64 sum[3] = { 0, 0, 0 }; F32 mean; for (p = 0; p < side * side; p++) { U32 q; for (q = 0; q < 3u; q++) sum[q] += c[p * 4u + q]; }
                for (p = 0; p < 3u; p++) a->means[e[i].layer][p] = (F32)sum[p] / (F32)(side * side) / 255.0f;
                mean = (a->means[e[i].layer][0] + a->means[e[i].layer][1] + a->means[e[i].layer][2]) * 85.0f;
                for (p = 0; p < side * side; p++) { F32 l = (F32)(c[p * 4u] + c[p * 4u + 1u] + c[p * 4u + 2u]) / 3.0f; c[p * 4u + 3u] = (U8)clampf(128.0f + (l - mean) * 1.3f, 0, 255); }
            }
            if (k == 1u && i + 1u < n) { g = art_picture(a, &e[i + 1u], 1, side); if (g) for (p = 0; p < side * side; p++) c[p * 4u + 3u] = g[p]; }
            if (k == 2u && i + 1u < n) { g = art_picture(a, &e[i + 1u], 1, side / 2u); if (g) for (p = 0; p < side * side; p++) c[p * 4u + 3u] = g[p / side / 2u * (side / 2u) + p % side / 2u]; }
            if (g) stbi_image_free(g);
            if (half && k > 1u) art_halve(c, side);
            art_layer(e[i].layer, half && k > 1u ? side / 2u : side, c); stbi_image_free(c);
        }
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY); glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        if (k == 0u) a->tiles = t; else if (k == 1u) a->cards = t; else if (k == 2u) a->skins = t; else a->masks = t;
    }
}

/* ---- shapes ---- */
static const U8 *art_sums(const U8 *p, U32 count, U32 wide, U16 *out)      /* low bytes, high bytes, each the difference to the one before */
{
    U32 i, k; for (k = 0; k < wide; k++) { U16 at = 0; for (i = 0; i < count; i++) { at = (U16)(at + p[k * count + i] + ((U32)p[(wide + k) * count + i] << 8)); out[i * wide + k] = at; } }
    return p + count * wide * 2u;
}
static int art_mesh(Sculpt *m, const U8 *data, U32 size)
{
    const U8 *p = data; U32 i, k, head[4]; U16 *w; F32 *lo = m->lo, *span = m->span; if (size < 40u) return 0;
    memcpy(head, p, 16); memcpy(lo, p + 16, 12); memcpy(span, p + 28, 12); p += 40; m->verts = head[0]; m->indices = head[1]; m->bones = head[2]; m->layer = head[3];
    if (m->verts > 65535u || m->bones > BONES_MAX || size != 40u + m->bones * 24u + m->verts * (14u + (m->bones ? 6u : 0u)) + m->indices * 2u) return 0;
    memcpy(m->bone, p, m->bones * 24u); p += m->bones * 24u; m->v = calloc(m->verts, sizeof *m->v); m->index = malloc(m->indices * sizeof *m->index); w = malloc((maxu(m->verts * 3u, m->indices) + 1u) * sizeof *w);
    p = art_sums(p, m->verts, 3, w); for (i = 0; i < m->verts; i++) { m->v[i].x = lo[0] + span[0] * (F32)w[i * 3u] / 65520.0f; m->v[i].y = lo[1] + span[1] * (F32)w[i * 3u + 1u] / 65520.0f; m->v[i].z = lo[2] + span[2] * (F32)w[i * 3u + 2u] / 65520.0f; }
    p = art_sums(p, m->verts, 2, w); for (i = 0; i < m->verts; i++) { m->v[i].uv[0] = w[i * 2u]; m->v[i].uv[1] = w[i * 2u + 1u]; }
    for (k = 0; k < 3u; k++) for (i = 0; i < m->verts; i++) m->v[i].n[k] = (signed char)*p++;
    for (i = 0; i < m->verts; i++) m->v[i].n[3] = (signed char)(*p++ / 2u);
    p = art_sums(p, m->indices, 1, w); for (i = 0; i < m->indices; i++) m->index[i] = minu(w[i], m->verts - 1u);
    if (m->bones) { for (k = 0; k < 3u; k++) for (i = 0; i < m->verts; i++) m->v[i].bone[k] = (U8)minu(*p++, m->bones - 1u); for (k = 0; k < 3u; k++) for (i = 0; i < m->verts; i++) m->v[i].weight[k] = *p++; }
    free(w); return 1;
}
static void art_shapes(Art *a)
{
    U32 i, k, n, verts = 0, indices = 0, vat = 0, iat = 0; const ArtEntry *e = art_entries(a, &n); SkinVert *v; U32 *index;
    for (i = 0; i < n; i++) if (e[i].kind == IN_NEAR || e[i].kind == IN_FAR)
    {
        int size = 0; char *data; for (k = 0; k < ART_COUNT && strcmp(ART_NAMES[k], e[i].name); k++) { } if (k == ART_COUNT) { TraceLog(LOG_WARNING, "art: nobody knows %s", e[i].name); continue; }
        data = stbi_zlib_decode_malloc_guesssize((const char *)a->file + e[i].at, (int)e[i].size, (int)e[i].more[0] + 64, &size);
        if (!data || (U32)size != e[i].more[0] || !art_mesh(&a->mesh[k][e[i].kind == IN_FAR], (const U8 *)data, (U32)size)) TraceLog(LOG_ERROR, "art: %s is damaged", e[i].name);
        stbi_image_free(data);
    }
    for (k = 0; k < ART_COUNT; k++) for (i = 0; i < 2u; i++) if (a->mesh[k][i].bones) { verts += a->mesh[k][i].verts; indices += a->mesh[k][i].indices; }
    v = malloc((verts + 1u) * sizeof *v); index = malloc((indices + 1u) * sizeof *index);
    for (k = 0; k < ART_COUNT; k++) for (i = 0; i < 2u; i++)
    {
        Sculpt *m = &a->mesh[k][i]; U32 q; if (!m->bones) continue;
        memcpy(v + vat, m->v, m->verts * sizeof *v); for (q = 0; q < m->indices; q++) index[iat + q] = m->index[q] + vat; m->first = iat; vat += m->verts; iat += m->indices;
    }
    a->vao = rlLoadVertexArray(); rlEnableVertexArray(a->vao); a->vbo = rlLoadVertexBuffer(v, (int)(verts * sizeof *v), 0);
    rlSetVertexAttribute(0, 3, RL_FLOAT, 0, sizeof(SkinVert), 0); rlSetVertexAttribute(1, 4, 0x1400, 1, sizeof(SkinVert), 12); rlSetVertexAttribute(2, 2, 0x1403, 1, sizeof(SkinVert), 16); rlSetVertexAttribute(3, 4, RL_UNSIGNED_BYTE, 0, sizeof(SkinVert), 20); rlSetVertexAttribute(4, 4, RL_UNSIGNED_BYTE, 1, sizeof(SkinVert), 24);
    for (i = 0; i < 5u; i++) rlEnableVertexAttribute(i);
    glGenBuffers(1, &a->ibo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, a->ibo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, (long)(indices * sizeof *index), index, GL_STATIC_DRAW);
    rlDisableVertexArray(); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0); free(v); free(index);
}

static void art_open(Art *a, int half)
{
    static const char *const PLACES[] = { "/assets/art.pack", "assets/art.pack", "../assets/art.pack" }; U32 i, n; int size = 0;
    for (i = 0; i < COUNT_OF(PLACES) && !a->file; i++) { if (FileExists(PLACES[i])) a->file = LoadFileData(PLACES[i], &size); if (!a->file) { const char *p = TextFormat("%s%s", GetApplicationDirectory(), PLACES[i]); if (FileExists(p)) a->file = LoadFileData(p, &size); } }
    a->size = (U32)size; if (!a->file || size < 8 || memcmp(a->file, "LRA2", 4)) { TraceLog(LOG_ERROR, "art.pack is missing"); return; }
    { const ArtEntry *e = art_entries(a, &n); if (n > 4096u || 8u + n * sizeof(ArtEntry) > a->size) return; for (i = 0; i < n; i++) if (e[i].at > a->size || e[i].size > a->size - e[i].at || e[i].name[15]) return; }
    a->ready = 1; art_pictures(a, half); art_shapes(a);
}
