/* Reads one model from a pack made by light_models.py, turns one of its bones and says what it found.
 *   cc -std=c89 -pedantic -Ilibs/light_models load_model.c -o load_model
 *   ./load_model models.pack robot */
#include <stdio.h>
#include <stdlib.h>
#define LIGHT_MODELS_IMPLEMENTATION
#include "light_models.h"

static unsigned char *file_read(const char *path, size_t *size)
{
    FILE *file = fopen(path, "rb"); unsigned char *data = NULL; long length;
    if (!file) return NULL;
    if (!fseek(file, 0, SEEK_END) && (length = ftell(file)) > 0 && !fseek(file, 0, SEEK_SET) && (data = (unsigned char *)malloc((size_t)length)) != NULL)
    {
        *size = (size_t)length;
        if (fread(data, 1, *size, file) != *size) { free(data); data = NULL; }
    }
    fclose(file); return data;
}

int main(int count, char **args)
{
    unsigned char *file; size_t size = 0; LmPack pack; LmModel model; LmPicture picture; LmBone bones[LM_BONES_MAX]; LmU32 at, i;
    LmVertex *verts, *bent; LmU16 *indices; void *scratch; const LmLevel *level; int ok;
    if (count < 3) { puts("load_model PACK NAME"); return 1; }
    file = file_read(args[1], &size);       /* must stay in memory as long as the pack is used */
    if (!file || !lm_open(&pack, file, size)) { printf("%s is not a pack of light models\n", args[1]); free(file); return 1; }
    at = lm_find(&pack, args[2]);
    if (at == LM_NONE || !lm_model(&pack, at, &model) || !lm_bones(&pack, &model, bones)) { printf("%s is not in it\n", args[2]); free(file); return 1; }

    level = &model.level[0];        /* the finest; model.level[model.levels - 1] is the one for far away */
    verts = (LmVertex *)malloc(level->verts * sizeof *verts); bent = (LmVertex *)malloc(level->verts * sizeof *bent);
    indices = (LmU16 *)malloc(level->indices * sizeof *indices); scratch = malloc(level->scratch);
    ok = verts && bent && indices && scratch && lm_level_read(&pack, &model, 0, verts, indices, scratch, level->scratch);
    free(scratch);      /* only needed while reading */
    if (ok)
    {
        printf("%s: %u triangles, %u corners, %u bones, %.2f high\n", model.name, level->indices / 3u, level->verts, model.bones, (double)model.span[1]);
        for (i = 0; i < pack.pictures; i++)     /* decode with stb_image or LoadImageFromMemory, then upload */
            if (lm_picture(&pack, i, &picture) && picture.kind == LM_PICTURE_COLOUR && picture.layer == model.layer) printf("its picture: %u bytes of JPEG, %u x %u\n", picture.size, pack.side, pack.side);
        if (model.bones)
        {
            LmF32 turns[LM_BONES_MAX * 4], matrices[LM_BONES_MAX * 12]; LmU32 last = model.bones - 1u;
            for (i = 0; i < model.bones; i++) { turns[i * 4u] = turns[i * 4u + 1u] = turns[i * 4u + 2u] = 0; turns[i * 4u + 3u] = 1; }      /* as it was made */
            turns[last * 4u] = 0.38268343f; turns[last * 4u + 3u] = 0.92387953f;        /* 45 degrees about x: sine and cosine of half of it */
            lm_pose(bones, model.bones, turns, matrices); lm_bend(matrices, verts, level->verts, bent);     /* always from the unbent ones */
            printf("%s turned by 45 degrees\n", bones[last].name);
        }
    }
    free(verts); free(bent); free(indices); free(file); return ok ? 0 : 1;
}
