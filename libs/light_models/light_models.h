/*
 * light_models.h - Single-header reader for packs of light game models made by light_models.py
 *
 * Usage:
 *   In ONE C/C++ translation unit:
 *       #define LIGHT_MODELS_IMPLEMENTATION
 *       #include "light_models.h"
 *   Define LM_API as static beforehand to keep every function private to that file.
 *
 *   LmPack pack; LmModel fox; LmU32 at;
 *   if (!lm_open(&pack, file, file_size)) return 0;                 the file stays yours, and must stay in memory
 *   at = lm_find(&pack, "fox"); if (at == LM_NONE) return 0;
 *   lm_model(&pack, at, &fox);
 *   scratch = malloc(fox.level[0].scratch); verts = malloc(fox.level[0].verts * sizeof(LmVertex)); ...
 *   lm_level_read(&pack, &fox, 0, verts, indices, scratch, fox.level[0].scratch);
 *
 * Depends ONLY on the C standard library (stddef.h, string.h). Allocates nothing, keeps no state, and checks everything it reads,
 * so a damaged or hostile file gives 0, never a stray read. Pictures are handed over as JPEG bytes: decode them with
 * stb_image, raylib's LoadImageFromMemory, a browser, or whatever the program already has.
 * Compiles as C89 (-std=c89 -pedantic), later C, and C++.
 *
 * The file, all little-endian, offsets from its start:
 *   header    "LMP1", file size, side of a colour layer, pictures, models, 0
 *   pictures  kind, layer (0, 1, ... per kind), offset, size
 *   models    name[32], layer, levels, bones, offset of the bones, lowest corner[3], extent[3] (floats),
 *             4 x (offset, packed size, unpacked size, vertices, indices), has a mask, 0
 *   bones     name[16], parent (-1: none), start[3], end[3] (floats)
 *   levels    a zlib stream of: positions, uvs, normals, openness, indices, bone numbers, bone weights.
 *             Positions, uvs and indices are 16-bit differences to the one before, low bytes and high bytes apart.
 */
#ifndef LIGHT_MODELS_H
#define LIGHT_MODELS_H

#include <stddef.h>
#include <string.h>

#ifndef LM_API
#define LM_API
#endif

typedef unsigned char  LmU8;
typedef unsigned short LmU16;
typedef unsigned int   LmU32;
typedef float          LmF32;
typedef char lm_check_u16[sizeof(LmU16) == 2 ? 1 : -1];
typedef char lm_check_u32[sizeof(LmU32) == 4 ? 1 : -1];
typedef char lm_check_f32[sizeof(LmF32) == 4 ? 1 : -1];

#ifdef __cplusplus
extern "C" {
#endif

#define LM_NONE       0xffffffffu
#define LM_LEVELS_MAX 4u
#define LM_BONES_MAX  64u

typedef enum LmPictureKind {
    LM_PICTURE_COLOUR = 1,      /* sRGB */
    LM_PICTURE_MASK = 2         /* red, green and blue: the first, second and third mask rule of each model; half the side */
} LmPictureKind;

/* 28 bytes, ready for a vertex buffer. Texture coordinates have v 0 at the first row of the picture. */
typedef struct LmVertex {
    LmF32 x, y, z;
    signed char normal[4];      /* divide by 127 (normalized); writer emits even -126..126 and openness 0..124 (step 4) */
    LmU16 uv[2];                /* divide by 65535 (normalized), within the model's layer */
    LmU8 bone[4], weight[4];    /* three are used; weights add up to 255, or are all 0 in a model without bones */
} LmVertex;
typedef char lm_check_vertex[sizeof(LmVertex) == 28 ? 1 : -1];

typedef struct LmBone {
    char name[16];
    LmU32 parent;               /* always an earlier bone, or LM_NONE */
    LmF32 start[3], end[3];     /* it turns about its start */
} LmBone;

typedef struct LmLevel {
    LmU32 verts, indices;       /* verts is at most 65535; three indices for each triangle, counterclockwise from outside */
    LmU32 scratch;              /* bytes lm_level_read needs to work in */
    LmU32 at, size;
} LmLevel;

typedef struct LmModel {
    char name[32];
    LmU32 layer, levels, bones, bones_at;
    int has_mask;               /* the mask picture of the same layer says something about it */
    LmF32 lo[3], span[3];       /* every corner of every level lies within lo and lo + span */
    LmLevel level[LM_LEVELS_MAX];   /* the first is the finest */
} LmModel;

typedef struct LmPicture { LmU32 kind, layer, size; const LmU8 *jpeg; } LmPicture;

typedef struct LmPack {
    const LmU8 *data;
    LmU32 size, side, pictures, models;
    LmU32 colour_layers, mask_layers;
} LmPack;

/* Everything that returns int gives 1 when it worked and 0 when it did not. */
LM_API int lm_open(LmPack *pack, const void *data, size_t size);
LM_API LmU32 lm_find(const LmPack *pack, const char *name);             /* LM_NONE when there is none */
LM_API int lm_model(const LmPack *pack, LmU32 index, LmModel *out);
LM_API int lm_picture(const LmPack *pack, LmU32 index, LmPicture *out);
LM_API int lm_bones(const LmPack *pack, const LmModel *model, LmBone *out);      /* room for model->bones */
/* Room for level.verts, level.indices and level.scratch bytes. After a 0, what was written means nothing. */
LM_API int lm_level_read(const LmPack *pack, const LmModel *model, LmU32 level, LmVertex *verts, LmU16 *indices, void *scratch, size_t scratch_size);

/* One quaternion (x, y, z, w; of length 1) for each bone, in the model's axes and on top of its parent's turn, becomes one matrix of
   three rows and four columns for each bone. (0, 0, 0, 1) everywhere leaves the model as it was made. */
LM_API void lm_pose(const LmBone *bones, LmU32 count, const LmF32 *turns, LmF32 *matrices);
/* The same as a vertex shader would do; `in` and `out` may be the same array. */
LM_API void lm_bend(const LmF32 *matrices, const LmVertex *in, LmU32 count, LmVertex *out);

#ifdef __cplusplus
}
#endif
#endif /* LIGHT_MODELS_H */

#ifdef LIGHT_MODELS_IMPLEMENTATION
#ifndef LIGHT_MODELS_IMPLEMENTED
#define LIGHT_MODELS_IMPLEMENTED

#define LM__HEAD    24u
#define LM__PICTURE 16u
#define LM__MODEL   160u
#define LM__BONE    44u

static LmU32 lm__u32(const LmU8 *p) { return (LmU32)p[0] | (LmU32)p[1] << 8 | (LmU32)p[2] << 16 | (LmU32)p[3] << 24; }
static LmF32 lm__f32(const LmU8 *p) { LmU32 u = lm__u32(p); LmF32 f; memcpy(&f, &u, 4); return f; }
/* false for infinities and NaN too */
static int lm__sane(LmF32 f) { return f > -1e9f && f < 1e9f; }
static int lm__within(LmU32 at, LmU32 size, LmU32 whole) { return at <= whole && size <= whole - at; }

/* ---- zlib streams (RFC 1950 and 1951) ---- */

typedef struct LmBits { const LmU8 *in; LmU32 size, at, hold, held; int bad; } LmBits;
typedef struct LmCodes { LmU16 count[16], symbol[288]; } LmCodes;

static LmU32 lm__bits(LmBits *b, LmU32 want)       /* at most 16 */
{
    LmU32 value;
    while (b->held < want)
    {
        if (b->at >= b->size) { b->bad = 1; return 0; }
        b->hold |= (LmU32)b->in[b->at++] << b->held; b->held += 8u;
    }
    value = b->hold & ((1u << want) - 1u); b->hold >>= want; b->held -= want; return value;
}

/* Sorts the symbols by code length. Refuses sets with more codes than fit; unused codes fail when they are met. */
static int lm__codes(LmCodes *c, const LmU8 *lengths, LmU32 count)
{
    LmU32 i, room = 1; LmU16 start[16];
    for (i = 0; i < 16u; i++) c->count[i] = 0;
    for (i = 0; i < count; i++) c->count[lengths[i]]++;
    c->count[0] = 0;
    for (i = 1; i < 16u; i++) { room <<= 1; if (c->count[i] > room) return 0; room -= c->count[i]; }
    start[0] = start[1] = 0; for (i = 1; i < 15u; i++) start[i + 1u] = (LmU16)(start[i] + c->count[i]);
    for (i = 0; i < count; i++) if (lengths[i]) c->symbol[start[lengths[i]]++] = (LmU16)i;
    return 1;
}
static LmU32 lm__symbol(LmBits *b, const LmCodes *c)
{
    LmU32 length, code = 0, first = 0, index = 0;
    for (length = 1; length < 16u; length++)
    {
        code |= lm__bits(b, 1); if (b->bad) return 0;
        if (code < first + c->count[length]) return c->symbol[index + (code - first)];
        index += c->count[length]; first = (first + c->count[length]) << 1; code <<= 1;
    }
    b->bad = 1; return 0;
}

/* Fills exactly out_size bytes or gives 0. */
static int lm__inflate(const LmU8 *in, LmU32 size, LmU8 *out, LmU32 out_size)
{
    static const LmU16 LENGTH[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
    static const LmU8 LENGTH_BITS[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
    static const LmU16 BACK[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
    static const LmU8 BACK_BITS[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
    static const LmU8 ORDER[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
    LmBits b; LmCodes literal, distance; LmU8 lengths[320]; LmU32 to = 0, last, kind, i, n, s, back, a1 = 1, a2 = 0;
    if (size < 6u || (in[0] & 15u) != 8u || (in[0] >> 4) > 7u || ((LmU32)in[0] * 256u + in[1]) % 31u || (in[1] & 32u)) return 0;
    b.in = in; b.size = size - 4u; b.at = 2; b.hold = b.held = 0; b.bad = 0;
    do {
        last = lm__bits(&b, 1); kind = lm__bits(&b, 2); if (b.bad || kind == 3u) return 0;
        if (kind == 0)
        {
            b.hold = b.held = 0; if (b.size - b.at < 4u) return 0;
            n = (LmU32)b.in[b.at] | (LmU32)b.in[b.at + 1u] << 8; if ((n ^ 0xffffu) != ((LmU32)b.in[b.at + 2u] | (LmU32)b.in[b.at + 3u] << 8)) return 0;
            b.at += 4u; if (n > b.size - b.at || n > out_size - to) return 0;
            memcpy(out + to, b.in + b.at, n); b.at += n; to += n; continue;
        }
        if (kind == 1u)
        {
            for (i = 0; i < 288u; i++) lengths[i] = (LmU8)(i < 144u ? 8 : i < 256u ? 9 : i < 280u ? 7 : 8);
            lm__codes(&literal, lengths, 288); for (i = 0; i < 30u; i++) lengths[i] = 5; lm__codes(&distance, lengths, 30);
        }
        else
        {
            LmU32 literals = lm__bits(&b, 5) + 257u, distances = lm__bits(&b, 5) + 1u, given = lm__bits(&b, 4) + 4u;
            if (b.bad || literals > 286u || distances > 30u) return 0;
            for (i = 0; i < 19u; i++) lengths[i] = 0;
            for (i = 0; i < given; i++) lengths[ORDER[i]] = (LmU8)lm__bits(&b, 3);
            if (b.bad || !lm__codes(&literal, lengths, 19)) return 0;
            for (i = 0; i < literals + distances; )
            {
                LmU8 fill = 0; s = lm__symbol(&b, &literal); if (b.bad) return 0;
                if (s < 16u) { lengths[i++] = (LmU8)s; continue; }
                if (s == 16u) { if (!i) return 0; fill = lengths[i - 1u]; n = 3u + lm__bits(&b, 2); }
                else n = s == 17u ? 3u + lm__bits(&b, 3) : 11u + lm__bits(&b, 7);
                if (b.bad || n > literals + distances - i) return 0;
                while (n--) lengths[i++] = fill;
            }
            if (!lm__codes(&literal, lengths, literals) || !lm__codes(&distance, lengths + literals, distances)) return 0;
        }
        for (;;)
        {
            s = lm__symbol(&b, &literal); if (b.bad) return 0;
            if (s < 256u) { if (to >= out_size) return 0; out[to++] = (LmU8)s; continue; }
            if (s == 256u) break;
            s -= 257u; if (s >= 29u) return 0;
            n = LENGTH[s] + lm__bits(&b, LENGTH_BITS[s]); s = lm__symbol(&b, &distance); if (b.bad || s >= 30u) return 0;
            back = BACK[s] + lm__bits(&b, BACK_BITS[s]); if (b.bad || back > to || n > out_size - to) return 0;
            for (i = 0; i < n; i++, to++) out[to] = out[to - back];
        }
    } while (!last);
    if (to != out_size || b.at - (b.held >> 3) != b.size) return 0;
    for (i = 0; i < to; ) { n = to - i > 5552u ? 5552u : to - i; while (n--) { a1 += out[i++]; a2 += a1; } a1 %= 65521u; a2 %= 65521u; }
    in += size - 4u; return (a2 << 16 | a1) == ((LmU32)in[0] << 24 | (LmU32)in[1] << 16 | (LmU32)in[2] << 8 | (LmU32)in[3]);
}

/* ---- the pack ---- */

LM_API int lm_open(LmPack *pack, const void *data, size_t size)
{
    const LmU8 *p = (const LmU8 *)data; LmU32 i; LmPicture picture; LmModel model; LmBone bones[LM_BONES_MAX];
    if (!pack) return 0;
    memset(pack, 0, sizeof *pack);
    if (!p || size < LM__HEAD || size > 0xffffffffu || memcmp(p, "LMP1", 4) || lm__u32(p + 4) != (LmU32)size) return 0;
    pack->data = p; pack->size = (LmU32)size; pack->side = lm__u32(p + 8); pack->pictures = lm__u32(p + 12); pack->models = lm__u32(p + 16);
    if (pack->side < 64u || pack->side > 4096u || (pack->side & (pack->side - 1u)) != 0u || pack->pictures > 65535u || pack->models > 65535u || !lm__within(LM__HEAD, pack->pictures * LM__PICTURE + pack->models * LM__MODEL, pack->size)) { memset(pack, 0, sizeof *pack); return 0; }
    for (i = 0; i < pack->pictures; i++)
    {
        if (!lm_picture(pack, i, &picture)) { memset(pack, 0, sizeof *pack); return 0; }
        if (picture.kind == LM_PICTURE_COLOUR) { if (picture.layer != pack->colour_layers++) { memset(pack, 0, sizeof *pack); return 0; } }
        else if (picture.kind == LM_PICTURE_MASK) { if (picture.layer != pack->mask_layers++) { memset(pack, 0, sizeof *pack); return 0; } }
        else { memset(pack, 0, sizeof *pack); return 0; }
    }
    for (i = 0; i < pack->models; i++)
    {
        if (!lm_model(pack, i, &model) || (model.bones && !lm_bones(pack, &model, bones))) { memset(pack, 0, sizeof *pack); return 0; }
    }
    return 1;
}

LM_API int lm_picture(const LmPack *pack, LmU32 index, LmPicture *out)
{
    const LmU8 *p; LmU32 at;
    if (!pack || !pack->data || !out || index >= pack->pictures) return 0;
    p = pack->data + LM__HEAD + index * LM__PICTURE; out->kind = lm__u32(p); out->layer = lm__u32(p + 4); at = lm__u32(p + 8); out->size = lm__u32(p + 12);
    if ((out->kind != LM_PICTURE_COLOUR && out->kind != LM_PICTURE_MASK) || out->layer >= pack->pictures || !lm__within(at, out->size, pack->size)) return 0;
    out->jpeg = pack->data + at; return 1;
}

LM_API int lm_model(const LmPack *pack, LmU32 index, LmModel *out)
{
    const LmU8 *p; LmU32 i, each;
    if (!pack || !pack->data || !out || index >= pack->models) return 0;
    p = pack->data + LM__HEAD + pack->pictures * LM__PICTURE + index * LM__MODEL;
    memcpy(out->name, p, 32); out->layer = lm__u32(p + 32); out->levels = lm__u32(p + 36); out->bones = lm__u32(p + 40); out->bones_at = lm__u32(p + 44); out->has_mask = lm__u32(p + 152) != 0;
    if (out->name[31] || out->layer >= pack->colour_layers || (out->has_mask && out->layer >= pack->mask_layers) || !out->levels || out->levels > LM_LEVELS_MAX || out->bones > LM_BONES_MAX || !lm__within(out->bones_at, out->bones * LM__BONE, pack->size)) return 0;
    for (i = 0; i < 3u; i++) { out->lo[i] = lm__f32(p + 48 + i * 4u); out->span[i] = lm__f32(p + 60 + i * 4u); if (!lm__sane(out->lo[i]) || !(out->span[i] > 0.0f) || !lm__sane(out->span[i])) return 0; }
    each = out->bones ? 20u : 14u;
    for (i = 0; i < LM_LEVELS_MAX; i++)
    {
        const LmU8 *q = p + 72 + i * 20u; LmLevel *l = &out->level[i];
        l->at = lm__u32(q); l->size = lm__u32(q + 4); l->scratch = lm__u32(q + 8); l->verts = lm__u32(q + 12); l->indices = lm__u32(q + 16);
        if (i >= out->levels) { memset(l, 0, sizeof *l); continue; }
        if (!l->verts || l->verts > 65535u || !l->indices || l->indices > 0x3fffffffu || l->indices % 3u || l->scratch != l->verts * each + l->indices * 2u || !lm__within(l->at, l->size, pack->size)) return 0;
    }
    return 1;
}

LM_API LmU32 lm_find(const LmPack *pack, const char *name)
{
    LmU32 i; size_t length; const LmU8 *p;
    if (!pack || !pack->data || !name || !pack->models) return LM_NONE;
    length = strlen(name); p = pack->data + LM__HEAD + pack->pictures * LM__PICTURE;
    if (length < 32u) for (i = 0; i < pack->models; i++) if (!memcmp(p + i * LM__MODEL, name, length + 1u)) return i;
    return LM_NONE;
}

LM_API int lm_bones(const LmPack *pack, const LmModel *model, LmBone *out)
{
    LmU32 i, k;
    if (!pack || !pack->data || !model || (model->bones && !out)) return 0;
    if (model->bones > LM_BONES_MAX || !lm__within(model->bones_at, model->bones * LM__BONE, pack->size)) return 0;
    for (i = 0; i < model->bones; i++)
    {
        const LmU8 *p = pack->data + model->bones_at + i * LM__BONE;
        memcpy(out[i].name, p, 16); out[i].parent = lm__u32(p + 16); if (out[i].name[15] || (out[i].parent != LM_NONE && out[i].parent >= i)) return 0;
        for (k = 0; k < 3u; k++) { out[i].start[k] = lm__f32(p + 20 + k * 4u); out[i].end[k] = lm__f32(p + 32 + k * 4u); if (!lm__sane(out[i].start[k]) || !lm__sane(out[i].end[k])) return 0; }
    }
    return 1;
}

/* The next of a row of 16-bit differences: low bytes at p, high bytes `high` further on. */
#define LM__NEXT(sum, p, high) ((sum) = ((sum) + (LmU32)*(p) + ((LmU32)(p)[high] << 8)) & 0xffffu)

LM_API int lm_level_read(const LmPack *pack, const LmModel *model, LmU32 level, LmVertex *verts, LmU16 *indices, void *scratch, size_t scratch_size)
{
    const LmLevel *l; const LmU8 *p = (const LmU8 *)scratch; LmU32 i, k, n, sum;
    if (!pack || !pack->data || !model || !verts || !indices || !scratch || level >= model->levels) return 0;
    l = &model->level[level]; n = l->verts; if (scratch_size < l->scratch || !lm__inflate(pack->data + l->at, l->size, (LmU8 *)scratch, l->scratch)) return 0;
    for (k = 0; k < 3u; k++) for (i = 0, sum = 0; i < n; i++, p++)
    {
        LmF32 place;
        if (LM__NEXT(sum, p, n * 3u) > 65520u) return 0;
        place = model->lo[k] + model->span[k] * ((LmF32)sum / 65520.0f);
        if (k == 0) verts[i].x = place; else if (k == 1u) verts[i].y = place; else verts[i].z = place;
    }
    p += n * 3u; for (k = 0; k < 2u; k++) for (i = 0, sum = 0; i < n; i++, p++) verts[i].uv[k] = (LmU16)LM__NEXT(sum, p, n * 2u);
    p += n * 2u; for (k = 0; k < 3u; k++) for (i = 0; i < n; i++, p++) verts[i].normal[k] = (signed char)(*p < 128u ? (int)*p : (int)*p - 256);
    for (i = 0; i < n; i++, p++) verts[i].normal[3] = (signed char)(*p & 127u);
    for (i = 0, sum = 0; i < l->indices; i++, p++) { if (LM__NEXT(sum, p, l->indices) >= n) return 0; indices[i] = (LmU16)sum; }
    p += l->indices; for (i = 0; i < n; i++) { memset(verts[i].bone, 0, 4); memset(verts[i].weight, 0, 4); }
    if (model->bones)
    {
        for (k = 0; k < 3u; k++) for (i = 0; i < n; i++, p++) { if (*p >= model->bones) return 0; verts[i].bone[k] = *p; }
        for (k = 0; k < 3u; k++) for (i = 0; i < n; i++, p++) verts[i].weight[k] = *p;
        for (i = 0; i < n; i++) if ((LmU32)verts[i].weight[0] + (LmU32)verts[i].weight[1] + (LmU32)verts[i].weight[2] != 255u) return 0;
    }
    return 1;
}

/* ---- bending ---- */

LM_API void lm_pose(const LmBone *bones, LmU32 count, const LmF32 *turns, LmF32 *matrices)
{
    LmU32 i, r, c;
    if (!bones || !turns || !matrices) return;
    for (i = 0; i < count; i++)
    {
        const LmF32 *q = turns + i * 4u, *s = bones[i].start; LmF32 x = q[0], y = q[1], z = q[2], w = q[3], m[12], *out = matrices + i * 12u;
        m[0] = 1 - 2 * (y * y + z * z); m[1] = 2 * (x * y - z * w); m[2] = 2 * (x * z + y * w);
        m[4] = 2 * (x * y + z * w); m[5] = 1 - 2 * (x * x + z * z); m[6] = 2 * (y * z - x * w);
        m[8] = 2 * (x * z - y * w); m[9] = 2 * (y * z + x * w); m[10] = 1 - 2 * (x * x + y * y);
        for (r = 0; r < 3u; r++) m[r * 4u + 3u] = s[r] - (m[r * 4u] * s[0] + m[r * 4u + 1u] * s[1] + m[r * 4u + 2u] * s[2]);
        if (bones[i].parent == LM_NONE) { memcpy(out, m, sizeof m); continue; }
        for (r = 0; r < 3u; r++) for (c = 0; c < 4u; c++) { const LmF32 *up = matrices + bones[i].parent * 12u + r * 4u; out[r * 4u + c] = up[0] * m[c] + up[1] * m[4u + c] + up[2] * m[8u + c] + (c == 3u ? up[3] : 0.0f); }
    }
}

LM_API void lm_bend(const LmF32 *matrices, const LmVertex *in, LmU32 count, LmVertex *out)
{
    LmU32 i, k, c;
    if (!in || !out) return;
    for (i = 0; i < count; i++)
    {
        LmVertex v = in[i]; LmF32 m[12], n[3], most = 1e-9f;
        if (!matrices || (v.weight[0] == 0u && v.weight[1] == 0u && v.weight[2] == 0u)) { out[i] = v; continue; }
        for (c = 0; c < 12u; c++) { m[c] = 0; for (k = 0; k < 3u; k++) if (v.weight[k]) m[c] += matrices[v.bone[k] * 12u + c] * (LmF32)v.weight[k] / 255.0f; }
        out[i] = v; out[i].x = m[0] * v.x + m[1] * v.y + m[2] * v.z + m[3]; out[i].y = m[4] * v.x + m[5] * v.y + m[6] * v.z + m[7]; out[i].z = m[8] * v.x + m[9] * v.y + m[10] * v.z + m[11];
        for (k = 0; k < 3u; k++) { LmF32 a; n[k] = m[k * 4u] * (LmF32)v.normal[0] + m[k * 4u + 1u] * (LmF32)v.normal[1] + m[k * 4u + 2u] * (LmF32)v.normal[2]; a = n[k] < 0 ? -n[k] : n[k]; if (a > most) most = a; }
        if (most > 127.0f) for (k = 0; k < 3u; k++) n[k] *= 127.0f / most;      /* two turns that disagree shorten it, so shaders should normalize anyway */
        for (k = 0; k < 3u; k++) out[i].normal[k] = (signed char)((n[k] >= -127.0f && n[k] <= 127.0f) ? n[k] : 0.0f);
    }
}

#endif /* LIGHT_MODELS_IMPLEMENTED */
#endif /* LIGHT_MODELS_IMPLEMENTATION */
