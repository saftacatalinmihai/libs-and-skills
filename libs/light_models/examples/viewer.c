/* Shows the models of a pack with raylib 5.5: every level side by side, bending if there are bones.
 *
 *   viewer models.pack              left and right: model, space: stand still, W: triangles, drag: turn, wheel: nearer
 *   viewer models.pack out.png [name]       one picture, without staying open
 *
 * It bends and lights on the processor to stay short; a game would do both in its shaders. */
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#define LIGHT_MODELS_IMPLEMENTATION
#include "light_models.h"

typedef struct { Mesh mesh; LmVertex *verts, *bent; } Shown;
typedef struct { LmModel model; LmBone bones[LM_BONES_MAX]; Shown level[LM_LEVELS_MAX]; } Current;

static void show(const LmPack *pack, LmU32 index, Current *c)
{
    LmU32 i, k;
    memset(c, 0, sizeof *c); if (!lm_model(pack, index, &c->model) || !lm_bones(pack, &c->model, c->bones)) return;
    for (i = 0; i < c->model.levels; i++)
    {
        const LmLevel *l = &c->model.level[i]; Shown *s = &c->level[i]; void *scratch;
        if (l->indices > (LmU32)INT_MAX / (LmU32)sizeof(unsigned short)) continue;
        scratch = malloc(l->scratch);
        s->verts = malloc(l->verts * sizeof *s->verts);
        s->bent = malloc(l->verts * sizeof *s->bent);
        s->mesh.indices = MemAlloc(l->indices * (unsigned)sizeof(unsigned short));
        if (!scratch || !s->verts || !s->bent || !s->mesh.indices)
        {
            free(scratch); free(s->verts); free(s->bent); MemFree(s->mesh.indices);
            memset(s, 0, sizeof *s);
            continue;
        }
        if (lm_level_read(pack, &c->model, i, s->verts, s->mesh.indices, scratch, l->scratch))
        {
            Mesh *m = &s->mesh;
            m->vertices = MemAlloc(l->verts * 12u);
            m->texcoords = MemAlloc(l->verts * 8u);
            m->colors = MemAlloc(l->verts * 4u);
            if (m->vertices && m->texcoords && m->colors)
            {
                m->vertexCount = (int)l->verts;
                m->triangleCount = (int)l->indices / 3;
                for (k = 0; k < l->verts; k++) { m->texcoords[k * 2u] = (float)s->verts[k].uv[0] / 65535.0f; m->texcoords[k * 2u + 1u] = (float)s->verts[k].uv[1] / 65535.0f; }
                UploadMesh(m, true);
            }
            else
            {
                MemFree(m->vertices); MemFree(m->texcoords); MemFree(m->colors); MemFree(m->indices);
                free(s->verts); free(s->bent);
                memset(s, 0, sizeof *s);
            }
        }
        else
        {
            MemFree(s->mesh.indices); free(s->verts); free(s->bent);
            memset(s, 0, sizeof *s);
        }
        free(scratch);
    }
}

static void hide(Current *c) { LmU32 i; for (i = 0; i < c->model.levels; i++) { UnloadMesh(c->level[i].mesh); free(c->level[i].verts); free(c->level[i].bent); } }

static void bend(Current *c, float time)
{
    LmF32 turns[LM_BONES_MAX * 4], matrices[LM_BONES_MAX * 12]; LmU32 i, k; const Vector3 sun = Vector3Normalize((Vector3){ 0.5f, 0.8f, 0.7f });
    for (i = 0; i < c->model.bones; i++)        /* every bone sways a little, one side against the other */
    {
        const LmBone *b = &c->bones[i]; float angle = sinf(time * 2.0f + (b->start[0] < 0 ? PI : 0)) * (b->start[0] != 0 ? 0.3f : 0.05f);
        turns[i * 4u] = sinf(angle / 2); turns[i * 4u + 1u] = turns[i * 4u + 2u] = 0; turns[i * 4u + 3u] = cosf(angle / 2);
    }
    lm_pose(c->bones, c->model.bones, turns, matrices);
    for (i = 0; i < c->model.levels; i++)
    {
        Shown *s = &c->level[i]; Mesh *m = &s->mesh; if (!m->vertexCount) continue;
        if (c->model.bones) lm_bend(matrices, s->verts, (LmU32)m->vertexCount, s->bent); else memcpy(s->bent, s->verts, (size_t)m->vertexCount * sizeof *s->bent);
        for (k = 0; k < (LmU32)m->vertexCount; k++)
        {
            const LmVertex *v = &s->bent[k]; Vector3 n = Vector3Normalize((Vector3){ v->normal[0], v->normal[1], v->normal[2] }); float light = (0.7f + 0.8f * fmaxf(Vector3DotProduct(n, sun), 0)) * (0.35f + 0.65f * (float)v->normal[3] / 127.0f); unsigned char g = (unsigned char)(fminf(light, 1) * 255);
            m->vertices[k * 3u] = v->x; m->vertices[k * 3u + 1u] = v->y; m->vertices[k * 3u + 2u] = v->z; m->colors[k * 4u] = m->colors[k * 4u + 1u] = m->colors[k * 4u + 2u] = g; m->colors[k * 4u + 3u] = 255;
        }
        UpdateMeshBuffer(*m, 0, m->vertices, m->vertexCount * 12, 0); UpdateMeshBuffer(*m, 3, m->colors, m->vertexCount * 4, 0);
    }
}

int main(int count, char **args)
{
    const char *shot = count > 2 ? args[2] : NULL; int size = 0, moving = 1, wires = 0, frame = 0, exit_code = 0; unsigned char *file; LmPack pack; LmU32 i, at = 0; Current now; Texture2D *layers; Material material; float turn = 0.5f, away = 1.0f, time = 0;
    if (count < 2) { puts("viewer models.pack [out.png [name]]"); return 1; }
    file = LoadFileData(args[1], &size); if (!file || size <= 0 || !lm_open(&pack, file, (size_t)size) || !pack.models) { printf("%s is not a pack of light models\n", args[1]); if (file) UnloadFileData(file); return 1; }
    if (count > 3 && (at = lm_find(&pack, args[3])) == LM_NONE) { printf("%s is not in it\n", args[3]); UnloadFileData(file); return 1; }
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE | (shot ? FLAG_WINDOW_HIDDEN : 0)); SetTraceLogLevel(LOG_WARNING); InitWindow(1400, 700, "light_models"); SetTargetFPS(60);
    layers = calloc(pack.colour_layers ? pack.colour_layers : 1u, sizeof *layers);
    if (!layers) { UnloadFileData(file); CloseWindow(); return 1; }
    material = LoadMaterialDefault();
    for (i = 0; i < pack.pictures; i++)
    {
        LmPicture p; Image image; if (!lm_picture(&pack, i, &p) || p.kind != LM_PICTURE_COLOUR) continue;
        if (p.size > (LmU32)INT_MAX) continue;
        image = LoadImageFromMemory(".jpg", p.jpeg, (int)p.size);
        if (!image.data) continue;
        layers[p.layer] = LoadTextureFromImage(image); UnloadImage(image); GenTextureMipmaps(&layers[p.layer]); SetTextureFilter(layers[p.layer], TEXTURE_FILTER_TRILINEAR);
    }
    show(&pack, at, &now);
    while (!WindowShouldClose())
    {
        int sw = GetScreenWidth(), sh = GetScreenHeight();
        Camera3D camera = { 0 }; const LmModel *m = &now.model; float tall = fmaxf(m->span[1], 0.01f), wide = sqrtf(m->span[0] * m->span[0] + m->span[2] * m->span[2]) * 1.05f, whole = wide * (float)m->levels, reach;
        if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_LEFT)) { hide(&now); at = (at + (IsKeyPressed(KEY_RIGHT) ? 1u : pack.models - 1u)) % pack.models; show(&pack, at, &now); continue; }
        if (IsKeyPressed(KEY_SPACE)) moving = !moving;
        if (IsKeyPressed(KEY_W)) wires = !wires;
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) turn += GetMouseDelta().x * 0.01f;
        away = Clamp(away * powf(0.9f, GetMouseWheelMove()), 0.2f, 4.0f); if (moving) time += shot ? 0.35f : GetFrameTime();
        if (sw <= 0 || sh <= 0) { BeginDrawing(); EndDrawing(); continue; }
        bend(&now, time); reach = fmaxf(tall * 1.25f, whole * (float)sh / (float)sw) * away;
        camera.target = (Vector3){ 0, m->lo[1] + tall * 0.48f, 0 }; camera.position = (Vector3){ 0, camera.target.y + reach * 0.3f, reach * 1.85f }; camera.up = (Vector3){ 0, 1, 0 }; camera.fovy = reach; camera.projection = CAMERA_ORTHOGRAPHIC;
        rlSetClipPlanes(reach * 0.05, reach * 50.0);
        BeginDrawing(); ClearBackground((Color){ 30, 33, 39, 255 }); BeginMode3D(camera); material.maps[MATERIAL_MAP_DIFFUSE].texture = layers[m->layer];
        for (i = 0; i < m->levels; i++) if (now.level[i].mesh.vertexCount)
        {
            Matrix place = MatrixMultiply(MatrixRotateY(turn), MatrixTranslate(((float)i - (float)(m->levels - 1u) / 2.0f) * wide, 0, 0)); DrawMesh(now.level[i].mesh, material, place);
            if (wires)
            {
                Texture2D saved_tex = material.maps[MATERIAL_MAP_DIFFUSE].texture;
                Color saved_col = material.maps[MATERIAL_MAP_DIFFUSE].color;
                material.maps[MATERIAL_MAP_DIFFUSE].texture.id = rlGetTextureIdDefault();
                material.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ 255, 255, 255, 60 };
                rlEnableWireMode(); DrawMesh(now.level[i].mesh, material, place); rlDisableWireMode();
                material.maps[MATERIAL_MAP_DIFFUSE].texture = saved_tex;
                material.maps[MATERIAL_MAP_DIFFUSE].color = saved_col;
            }
        }
        EndMode3D(); DrawText(TextFormat("%s  %u/%u", m->name, at + 1u, pack.models), 16, 14, 24, RAYWHITE);
        for (i = 0; i < m->levels; i++) DrawText(TextFormat("%u triangles", m->level[i].indices / 3u), 16 + (int)i * sw / (int)m->levels, sh - 34, 20, LIGHTGRAY);
        EndDrawing();
        if (shot && ++frame == 3) { Image image = LoadImageFromScreen(); int ok = ExportImage(image, shot); UnloadImage(image); if (!ok) exit_code = 1; break; }
    }
    hide(&now); for (i = 0; i < pack.colour_layers; i++) UnloadTexture(layers[i]);
    free(layers); UnloadMaterial(material); UnloadFileData(file); CloseWindow(); return exit_code;
}
