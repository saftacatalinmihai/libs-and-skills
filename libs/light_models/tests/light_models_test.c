/* Reads a pack as a game would, then damages it in every way it can think of. Build with ASan and UBSan.
 *   light_models_test PACK          checks and fuzzing
 *   light_models_test PACK dump     every corner of every level as text, for light_models_test.py */
#include <stdio.h>
#include <stdlib.h>
#define LIGHT_MODELS_IMPLEMENTATION
#include "light_models.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static LmU32 rng = 2463534242u;
static LmU32 rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static void put_u32(LmU8 *p, LmU32 v) { p[0] = (LmU8)(v & 255u); p[1] = (LmU8)(v >> 8 & 255u); p[2] = (LmU8)(v >> 16 & 255u); p[3] = (LmU8)(v >> 24); }
static LmF32 gap(LmF32 a, LmF32 b) { return a > b ? a - b : b - a; }

/* Reads everything there is, into blocks of exactly the size asked for, so that ASan sees one byte too many. */
static LmU32 read_all(const LmPack *pack, int must, int dump)
{
    LmU32 i, k, n, good = 0; LmBone bones[LM_BONES_MAX]; LmPicture picture;
    for (i = 0; i < pack->pictures; i++) { CHECK(lm_picture(pack, i, &picture)); if (must) CHECK(picture.size > 4u && picture.jpeg[0] == 0xff && picture.jpeg[1] == 0xd8); }
    for (i = 0; i < pack->models; i++)
    {
        LmModel m; int ok; CHECK(lm_model(pack, i, &m)); ok = lm_bones(pack, &m, bones); CHECK(ok || !must);
        for (k = 0; k < m.levels; k++)
        {
            LmLevel *l = &m.level[k]; LmVertex *v; LmU16 *index; void *scratch;
            if (!must && l->scratch > 4000000u) continue;
            v = (LmVertex *)malloc(l->verts * sizeof *v); index = (LmU16 *)malloc(l->indices * sizeof *index); scratch = malloc(l->scratch); CHECK(v && index && scratch);
            CHECK(!lm_level_read(pack, &m, k, v, index, scratch, l->scratch - 1u));
            ok = lm_level_read(pack, &m, k, v, index, scratch, l->scratch); CHECK(ok || !must); good += (LmU32)ok;
            if (ok) for (n = 0; n < l->indices; n++) CHECK(index[n] < l->verts);
            if (ok && must) for (n = 0; n < l->verts; n++)
            {
                CHECK(v[n].weight[0] + v[n].weight[1] + v[n].weight[2] == (m.bones ? 255 : 0) && v[n].weight[3] == 0 && v[n].normal[3] >= 0);
                CHECK(v[n].x >= m.lo[0] - 1e-4f && v[n].x <= m.lo[0] + m.span[0] + 1e-4f && v[n].y >= m.lo[1] - 1e-4f && v[n].y <= m.lo[1] + m.span[1] + 1e-4f && v[n].z >= m.lo[2] - 1e-4f && v[n].z <= m.lo[2] + m.span[2] + 1e-4f);
            }
            if (dump) for (n = 0; n < l->indices; n++) { LmVertex *c = &v[index[n]]; printf("%s %u %.6f %.6f %.6f %d %d %d %d %u %u %u %u\n", m.name, k, (double)c->x, (double)c->y, (double)c->z, c->normal[0], c->normal[1], c->normal[2], c->normal[3], c->uv[0], c->uv[1], m.bones ? c->bone[0] : 0u, c->weight[0]); }
            free(v); free(index); free(scratch);
        }
        CHECK(!lm_level_read(pack, &m, m.levels, NULL, NULL, NULL, 0));
    }
    return good;
}

static void test_pose(void)
{
    LmBone b[2]; LmVertex v, o; LmF32 turns[8] = { 0, 0, 0, 1, 0, 0, 0, 1 }, m[24]; const LmF32 half = 0.70710678f;
    memset(b, 0, sizeof b); b[0].parent = LM_NONE; b[0].end[1] = 1; b[1].parent = 0; b[1].start[1] = 1; b[1].end[1] = 2;
    memset(&v, 0, sizeof v); v.y = 2; v.normal[1] = 126; v.bone[0] = 1; v.weight[0] = 255;
    lm_pose(b, 2, turns, m); lm_bend(m, &v, 1, &o); CHECK(gap(o.x, 0) < 1e-5f && gap(o.y, 2) < 1e-5f && o.normal[1] == 126);
    turns[6] = half; turns[7] = half;       /* a quarter turn about z at the elbow: up becomes -x */
    lm_pose(b, 2, turns, m); lm_bend(m, &v, 1, &o); CHECK(gap(o.x, -1) < 1e-5f && gap(o.y, 1) < 1e-5f && o.normal[0] <= -125);
    turns[2] = half; turns[3] = half;       /* and one at the shoulder, which carries the elbow along */
    lm_pose(b, 2, turns, m); lm_bend(m, &v, 1, &o); CHECK(gap(o.x, -1) < 1e-5f && gap(o.y, -1) < 1e-5f && o.normal[1] <= -125);
    memset(&v, 0, sizeof v); v.x = 3; v.normal[2] = 100;
    lm_bend(NULL, &v, 1, &o); CHECK(o.x == 3 && o.normal[2] == 100);
}

static void test_inflate(void)
{
    static const LmU8 STORED[] = { 0x78, 0x01, 1, 3, 0, 0xfc, 0xff, 'a', 'b', 'c', 0x02, 0x4d, 0x01, 0x27 };
    static const LmU8 FIXED[] = { 0x78, 0x9c, 0x4b, 0x4c, 0x4a, 0x06, 0x00, 0x02, 0x4d, 0x01, 0x27 };
    static const LmU8 TRAILING[] = { 0x78, 0x9c, 0x4b, 0x4c, 0x4a, 0x06, 0x00, 0x00, 0x02, 0x4d, 0x01, 0x27 };
    LmU8 out[3], bad[sizeof FIXED];
    CHECK(lm__inflate(STORED, sizeof STORED, out, 3) && !memcmp(out, "abc", 3)); memset(out, 0, 3); CHECK(lm__inflate(FIXED, sizeof FIXED, out, 3) && !memcmp(out, "abc", 3));
    CHECK(!lm__inflate(FIXED, sizeof FIXED, out, 2)); memcpy(bad, FIXED, sizeof bad); bad[10] ^= 1u; CHECK(!lm__inflate(bad, sizeof bad, out, 3));
    CHECK(!lm__inflate(TRAILING, sizeof TRAILING, out, 3));
}

int main(int count, char **args)
{
    FILE *file; long size; LmU8 *data, *copy; LmPack pack, zero; LmU32 i, k, opened = 0, good = 0, table;
    CHECK(count > 1); file = fopen(args[1], "rb"); CHECK(file); fseek(file, 0, SEEK_END); size = ftell(file); rewind(file); CHECK(size > 0);
    data = (LmU8 *)malloc((size_t)size); CHECK(data && fread(data, 1, (size_t)size, file) == (size_t)size); fclose(file);
    CHECK(lm_open(&pack, data, (size_t)size)); CHECK(read_all(&pack, 1, count > 2) > 0); if (count > 2) { free(data); return 0; }
    memset(&zero, 0, sizeof zero);
    CHECK(!lm_open(NULL, data, (size_t)size) && lm_find(&zero, "x") == LM_NONE && lm_find(&pack, NULL) == LM_NONE);
    CHECK(lm_find(&pack, "nobody") == LM_NONE && lm_find(&pack, "") == LM_NONE && lm_find(&pack, "a name that is far too long to be in any pack") == LM_NONE);
    for (i = 0; i < pack.models; i++) { LmModel m; CHECK(lm_model(&pack, i, &m) && lm_find(&pack, m.name) == i); }
    CHECK(!lm_model(&pack, pack.models, NULL) && !lm_picture(&pack, pack.pictures, NULL));
    test_pose(); test_inflate();

    CHECK(!lm_open(&pack, NULL, 0)); table = LM__HEAD + lm__u32(data + 12) * LM__PICTURE + lm__u32(data + 16) * LM__MODEL;
    for (i = 0; i < (LmU32)size; i += i < table ? 1u : 97u)     /* cut short, both as it is and with a size that fits */
    {
        copy = (LmU8 *)malloc(i + 1u); CHECK(copy); memcpy(copy, data, i); CHECK(!lm_open(&pack, copy, i));
        if (i >= 8u) { put_u32(copy + 4, i); if (lm_open(&pack, copy, i)) read_all(&pack, 0, 0); }
        free(copy);
    }
    copy = (LmU8 *)malloc((size_t)size); CHECK(copy);
    /* Invalid side, picture kind, sparse layer, and negative span must fail lm_open. */
    memcpy(copy, data, (size_t)size); put_u32(copy + 8, 0u); CHECK(!lm_open(&pack, copy, (size_t)size));
    memcpy(copy, data, (size_t)size); put_u32(copy + 8, 300u); CHECK(!lm_open(&pack, copy, (size_t)size));
    memcpy(copy, data, (size_t)size); put_u32(copy + LM__HEAD, 99u); CHECK(!lm_open(&pack, copy, (size_t)size));
    memcpy(copy, data, (size_t)size); put_u32(copy + LM__HEAD + 4u, 1u); CHECK(!lm_open(&pack, copy, (size_t)size));
    memcpy(copy, data, (size_t)size); put_u32(copy + LM__HEAD + lm__u32(data + 12) * LM__PICTURE + 60u, 0xbf800000u); CHECK(!lm_open(&pack, copy, (size_t)size));
    for (i = 0; i < 6000u; i++)
    {
        LmU32 hits = 1u + rnd() % 4u; memcpy(copy, data, (size_t)size);
        for (k = 0; k < hits; k++)
        {
            LmU32 at = rnd() % (i % 2u ? table : (LmU32)size);
            if (rnd() % 2u) copy[at] = (LmU8)(rnd() & 255u); else if (at + 4u <= (LmU32)size) put_u32(copy + at, rnd() % 3u ? rnd() % 64u : 0xffffffffu - rnd() % 64u);
        }
        if (lm_open(&pack, copy, (size_t)size)) { opened++; good += read_all(&pack, 0, 0); }
    }
    printf("light_models: pack read, 6000 damaged ones survived (%u opened, %u levels still whole)\n", opened, good); free(copy); free(data); return 0;
}
