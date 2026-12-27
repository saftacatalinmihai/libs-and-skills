/* render.h - one frame: shadow, reflection, land, water, light, and the last touch on the whole picture. */
#ifndef TOLLMERE_RENDER_H
#define TOLLMERE_RENDER_H

#include <rlgl.h>
#include "shaders.h"

#define ITEMS_MAX   1024
#define LAMPS_MAX   12
#define WAKES_MAX   16
#define RINGS_MAX   8
#define SHADOW_SIZE 2048
#define WATER_LEVEL (-0.32f)

typedef struct Item { Mesh mesh; Matrix at; Vector4 tint; int echo; int boxed; BoundingBox box; } Item;     /* tint.w: how much the glowing parts glow */
typedef struct Sprite { Vector3 at; float size; Color color; } Sprite;

static struct {
    Shader land, depth, water, bright, blur, final; Material material;
    Texture2D noise, spark; Mesh water_mesh;
    RenderTexture2D scene, mirror, shadow, soft[2], bloom[2], wide[2]; int width, height;
    Item items[ITEMS_MAX]; int item_count;
    Sprite sprites[512]; int sprite_count;
    Sprite blots[256]; int blot_count;
    Vector4 lamps[LAMPS_MAX]; Vector3 lamp_colors[LAMPS_MAX]; int lamp_count;
    Vector4 wakes[WAKES_MAX]; int wake_count;
    Vector4 rings[RINGS_MAX]; int ring_next;
    float colourful, veil, quality; int plain; Vector3 sun;     /* plain: no reflections and no soft edges, for machines that cannot keep up */
} R;

static Shader shader_make(const char *vs, const char *fs)
{
    Shader s = LoadShaderFromMemory(vs, fs);
    s.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(s, "matModel");
    s.locs[SHADER_LOC_MAP_DIFFUSE] = GetShaderLocation(s, "texture0"); s.locs[SHADER_LOC_MAP_SPECULAR] = GetShaderLocation(s, "texture1"); s.locs[SHADER_LOC_MAP_NORMAL] = GetShaderLocation(s, "texture2");
    return s;
}
static void set1(Shader s, const char *name, float v) { SetShaderValue(s, GetShaderLocation(s, name), &v, SHADER_UNIFORM_FLOAT); }
static void set2(Shader s, const char *name, float x, float y) { float v[2]; v[0] = x; v[1] = y; SetShaderValue(s, GetShaderLocation(s, name), v, SHADER_UNIFORM_VEC2); }
static void set3(Shader s, const char *name, Vector3 v) { SetShaderValue(s, GetShaderLocation(s, name), &v, SHADER_UNIFORM_VEC3); }
static void set4(Shader s, const char *name, Vector4 v) { SetShaderValue(s, GetShaderLocation(s, name), &v, SHADER_UNIFORM_VEC4); }
static Vector4 v4(float x, float y, float z, float w) { Vector4 v; v.x = x; v.y = y; v.z = z; v.w = w; return v; }

static void render_init(void)
{
    int i, k, j; unsigned char *data = (unsigned char *)MemAlloc(256*256*4); Image image;
    /* four octaves of tiling value noise in each channel */
    for (j = 0; j < 4; j++) for (k = 0; k < 256; k++) for (i = 0; i < 256; i++)
    {
        float v = 0.0f, weight = 0.5f; int cells = 8, o;
        for (o = 0; o < 4; o++, cells *= 2, weight *= 0.5f)
        {
            float x = (float)i / 256.0f * (float)cells, y = (float)k / 256.0f * (float)cells; int x0 = (int)x, y0 = (int)y, x1 = (x0 + 1) % cells, y1 = (y0 + 1) % cells, s = j*101 + o*17; float fx = ease(0, 1, x - (float)x0), fy = ease(0, 1, y - (float)y0);
            v += weight * Lerp(Lerp(hash1(x0 + s, y0), hash1(x1 + s, y0), fx), Lerp(hash1(x0 + s, y1), hash1(x1 + s, y1), fx), fy);
        }
        data[(k*256 + i)*4 + j] = (unsigned char)Clamp((v - 0.47f)*255.0f*1.5f + 127.0f, 0, 255);
    }
    image.data = data; image.width = image.height = 256; image.mipmaps = 1; image.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    R.noise = LoadTextureFromImage(image); GenTextureMipmaps(&R.noise); SetTextureFilter(R.noise, TEXTURE_FILTER_TRILINEAR); SetTextureWrap(R.noise, TEXTURE_WRAP_REPEAT); MemFree(data);
    image = GenImageColor(64, 64, BLANK);
    for (k = 0; k < 64; k++) for (i = 0; i < 64; i++) { float d = sqrtf((i - 31.5f)*(i - 31.5f) + (k - 31.5f)*(k - 31.5f)) / 31.5f, a = d < 1.0f ? powf(1.0f - d, 2.2f) : 0.0f; Color c; c.r = c.g = c.b = 255; c.a = (unsigned char)(a * 255.0f); ImageDrawPixel(&image, i, k, c); }
    R.spark = LoadTextureFromImage(image); SetTextureFilter(R.spark, TEXTURE_FILTER_BILINEAR); UnloadImage(image);
    R.land = shader_make(world_vs, world_fs); R.depth = shader_make(world_vs, depth_fs); R.water = shader_make(water_vs, water_fs);
    R.bright = shader_make(screen_vs, bright_fs); R.blur = shader_make(screen_vs, blur_fs); R.final = shader_make(screen_vs, final_fs);
    R.material = LoadMaterialDefault(); R.water_mesh = GenMeshPlane(300, 300, 1, 1);
    R.shadow = LoadRenderTexture(SHADOW_SIZE, SHADOW_SIZE); SetTextureFilter(R.shadow.texture, TEXTURE_FILTER_POINT); SetTextureWrap(R.shadow.texture, TEXTURE_WRAP_CLAMP);
    R.width = R.height = 0; R.quality = 1.0f; R.ring_next = 0; for (i = 0; i < RINGS_MAX; i++) R.rings[i] = v4(0, 0, 100, 0);
}

static RenderTexture2D target_make(int w, int h) { RenderTexture2D t = LoadRenderTexture(w < 8 ? 8 : w, h < 8 ? 8 : h); SetTextureFilter(t.texture, TEXTURE_FILTER_BILINEAR); SetTextureWrap(t.texture, TEXTURE_WRAP_CLAMP); return t; }
static void render_resize(int w, int h)
{
    int k;
    if (w == R.width && h == R.height) return;
    if (R.width) { UnloadRenderTexture(R.scene); UnloadRenderTexture(R.mirror); for (k = 0; k < 2; k++) { UnloadRenderTexture(R.soft[k]); UnloadRenderTexture(R.bloom[k]); UnloadRenderTexture(R.wide[k]); } }
    R.width = w; R.height = h; R.scene = target_make(w, h); R.mirror = target_make(w/2, h/2);
    for (k = 0; k < 2; k++) { R.soft[k] = target_make(w/2, h/2); R.bloom[k] = target_make(w/4, h/4); R.wide[k] = target_make(w/12, h/12); }
}

static void render_begin(void) { R.item_count = R.sprite_count = R.blot_count = R.lamp_count = R.wake_count = 0; }
static void item_add(Mesh mesh, Matrix at, Vector4 tint, int echo) { Item *i; if (R.item_count >= ITEMS_MAX || !mesh.vertexCount) return; i = &R.items[R.item_count++]; i->mesh = mesh; i->at = at; i->tint = tint; i->echo = echo; i->boxed = 0; }
static void place_add(const Place *p) { int i; for (i = 0; i < p->tiles; i++) { int n = R.item_count; item_add(p->tile[i], MatrixIdentity(), v4(1, 1, 1, 1), 0); if (R.item_count > n) { R.items[n].boxed = 1; R.items[n].box = place_box(p, i); } } }
/* Outside, if all eight corners are beyond the same side of the view. */
static int box_seen(BoundingBox b, Matrix m)
{
    int i, k, out[4] = { 0, 0, 0, 0 };
    for (i = 0; i < 8; i++)
    {
        float x = i & 1 ? b.max.x : b.min.x, y = i & 2 ? b.max.y : b.min.y, z = i & 4 ? b.max.z : b.min.z, X = m.m0*x + m.m4*y + m.m8*z + m.m12, Y = m.m1*x + m.m5*y + m.m9*z + m.m13, W = m.m3*x + m.m7*y + m.m11*z + m.m15;
        out[0] += X < -W; out[1] += X > W; out[2] += Y < -W; out[3] += Y > W;
    }
    for (k = 0; k < 4; k++) if (out[k] == 8) return 0;
    return 1;
}
static void sprite_add(Vector3 at, float size, Color color) { Sprite *s; if (R.sprite_count >= 512) return; s = &R.sprites[R.sprite_count++]; s->at = at; s->size = size; s->color = color; }
static void blot_add(Vector3 at, float size, float strength) { Sprite *s; if (R.blot_count >= 256) return; s = &R.blots[R.blot_count++]; s->at = at; s->size = size; s->color = ColorAlpha(CLITERAL(Color){ 26, 14, 34, 255 }, strength); }
static void lamp_add(Vector3 at, float strength, Vector3 color) { if (R.lamp_count >= LAMPS_MAX) return; R.lamps[R.lamp_count] = v4(at.x, at.y, at.z, strength); R.lamp_colors[R.lamp_count++] = color; }
static void wake_add(float x, float z, float radius) { if (R.wake_count >= WAKES_MAX || radius <= 0.0f) return; R.wakes[R.wake_count++] = v4(x, z, radius, 0); }
static void ring_add(float x, float z, float strength) { R.rings[R.ring_next] = v4(x, z, 0, strength); R.ring_next = (R.ring_next + 1) % RINGS_MAX; }

static void items_draw(Shader shader, Matrix view_projection, int depth_only)
{
    int i, tint = GetShaderLocation(shader, "tint"), echo = GetShaderLocation(shader, "echo");
    SetShaderValueMatrix(shader, GetShaderLocation(shader, "viewProjection"), view_projection);
    R.material.shader = shader;
    for (i = 0; i < R.item_count; i++)
    {
        float e = (float)R.items[i].echo;
        if ((depth_only && R.items[i].echo) || (R.items[i].boxed && !box_seen(R.items[i].box, view_projection))) continue;
        if (!depth_only) { SetShaderValue(shader, tint, &R.items[i].tint, SHADER_UNIFORM_VEC4); SetShaderValue(shader, echo, &e, SHADER_UNIFORM_FLOAT); }
        DrawMesh(R.items[i].mesh, R.material, R.items[i].at);
    }
}
static void air_set(Shader s, Camera3D camera, float time, MarshalHandleHeader *look, float mist_from)
{
    float strength = look_get(look, "sun_strength");
    set3(s, "eye", camera.position); set3(s, "sunward", R.sun); set4(s, "sun", v4(1.0f, 0.80f, 0.60f, strength)); set3(s, "sky", v3(0.50f, 0.60f, 0.86f)); set3(s, "bounce", v3(0.42f, 0.32f, 0.34f));
    set4(s, "mist", v4(look_get(look, "mist"), look_get(look, "exposure"), 0, mist_from)); set1(s, "time", time); set1(s, "colourful", R.colourful);
    SetShaderValueV(s, GetShaderLocation(s, "wake"), R.wakes, SHADER_UNIFORM_VEC4, WAKES_MAX); SetShaderValueV(s, GetShaderLocation(s, "ring"), R.rings, SHADER_UNIFORM_VEC4, RINGS_MAX);
}
static void opaque_begin(void) { rlDrawRenderBatchActive(); rlEnableDepthTest(); rlEnableDepthMask(); rlDisableBackfaceCulling(); rlDisableColorBlend(); }
static void opaque_end(void) { rlEnableColorBlend(); rlDisableDepthTest(); }
static void picture_draw(Texture2D t, int w, int h) { Rectangle from, to; Vector2 o; from.x = 0; from.y = 0; from.width = (float)t.width; from.height = -(float)t.height; to.x = 0; to.y = 0; to.width = (float)w; to.height = (float)h; o.x = o.y = 0; DrawTexturePro(t, from, to, o, 0, WHITE); }
static void pass(RenderTexture2D to, Texture2D from, Shader s, float x, float y)
{
    set2(s, "texel", x, y); BeginTextureMode(to); rlDisableColorBlend(); BeginShaderMode(s); picture_draw(from, to.texture.width, to.texture.height); EndShaderMode(); rlEnableColorBlend(); EndTextureMode();
}
static void blur_both(RenderTexture2D pair[2]) { pass(pair[1], pair[0].texture, R.blur, 1.0f/(float)pair[0].texture.width, 0); pass(pair[0], pair[1].texture, R.blur, 0, 1.0f/(float)pair[0].texture.height); }

/* extra draws what glows and has no mesh (the rings), inside the 3D view. */
static void render_frame(Camera3D camera, const Place *place, float reach, float time, float dt, MarshalHandleHeader *look, void (*extra)(Camera3D))
{
    static Matrix light; static int turn; Matrix vp; int i; float h = look_get(look, "sun_height"), side = look_get(look, "sun_side"), away = Vector3Distance(camera.position, camera.target);
    R.sun = Vector3Normalize(v3(sinf(side)*cosf(h), sinf(h), cosf(side)*cosf(h)));
    for (i = 0; i < RINGS_MAX; i++) R.rings[i].z += dt;
    for (i = R.wake_count; i < WAKES_MAX; i++) R.wakes[i] = v4(0, 0, -100, 0);
    for (i = R.lamp_count; i < LAMPS_MAX; i++) { R.lamps[i] = v4(0, -50, 0, 0); R.lamp_colors[i] = v3(0, 0, 0); }

    if (!R.plain || turn++ % 5 == 0)
    {   /* the sun's view of what the camera looks at */
        Vector3 middle = v3(roundf(camera.target.x*8)/8, 0, roundf(camera.target.z*8)/8);
        light = MatrixMultiply(MatrixLookAt(Vector3Add(middle, Vector3Scale(R.sun, 40)), middle, v3(0, 1, 0)), MatrixOrtho(-reach, reach, -reach, reach, 1, 80));
        BeginTextureMode(R.shadow); ClearBackground(WHITE); opaque_begin(); set1(R.depth, "time", time); set1(R.depth, "mirror", 0); items_draw(R.depth, light, 1); opaque_end(); EndTextureMode();
    }
    air_set(R.land, camera, time, look, away*1.02f); air_set(R.water, camera, time, look, away*1.02f);
    SetShaderValueMatrix(R.land, GetShaderLocation(R.land, "shadowMatrix"), light);
    SetShaderValueV(R.land, GetShaderLocation(R.land, "lamp"), R.lamps, SHADER_UNIFORM_VEC4, LAMPS_MAX); SetShaderValueV(R.land, GetShaderLocation(R.land, "lampColor"), R.lamp_colors, SHADER_UNIFORM_VEC3, LAMPS_MAX);
    R.material.maps[0].texture = R.noise; R.material.maps[1].texture = R.shadow.texture;

    BeginTextureMode(R.mirror); ClearBackground(CLITERAL(Color){ 178, 188, 208, 255 }); DrawRectangleGradientV(0, 0, R.mirror.texture.width, R.mirror.texture.height, CLITERAL(Color){ 236, 196, 178, 255 }, CLITERAL(Color){ 126, 158, 200, 255 });
    BeginMode3D(camera); vp = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection()); opaque_begin(); set1(R.land, "mirror", 1); if (!R.plain) items_draw(R.land, vp, 0); opaque_end(); EndMode3D(); EndTextureMode();

    BeginTextureMode(R.scene); ClearBackground(CLITERAL(Color){ 190, 190, 204, 0 }); BeginMode3D(camera); vp = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
    opaque_begin(); set1(R.land, "mirror", 0); items_draw(R.land, vp, 0); opaque_end();
    rlEnableDepthTest(); rlDisableDepthMask();
    rlSetBlendFactorsSeparate(RL_SRC_ALPHA, RL_ONE_MINUS_SRC_ALPHA, RL_ZERO, RL_ONE, RL_FUNC_ADD, RL_FUNC_ADD); BeginBlendMode(BLEND_CUSTOM_SEPARATE);
    rlSetTexture(R.spark.id); rlBegin(RL_QUADS);
    for (i = 0; i < R.blot_count; i++)
    {
        Sprite *s = &R.blots[i]; rlColor4ub(s->color.r, s->color.g, s->color.b, s->color.a);
        rlTexCoord2f(0, 0); rlVertex3f(s->at.x - s->size, s->at.y, s->at.z - s->size); rlTexCoord2f(0, 1); rlVertex3f(s->at.x - s->size, s->at.y, s->at.z + s->size); rlTexCoord2f(1, 1); rlVertex3f(s->at.x + s->size, s->at.y, s->at.z + s->size); rlTexCoord2f(1, 0); rlVertex3f(s->at.x + s->size, s->at.y, s->at.z - s->size);
    }
    rlEnd(); rlSetTexture(0); rlDrawRenderBatchActive();
    set4(R.water, "bed", place->bed_frame); R.material.shader = R.water; R.material.maps[1].texture = R.mirror.texture; R.material.maps[2].texture = place->bed;
    SetShaderValueMatrix(R.water, GetShaderLocation(R.water, "viewProjection"), vp);
    DrawMesh(R.water_mesh, R.material, MatrixTranslate(camera.target.x, WATER_LEVEL, camera.target.z));
    EndBlendMode();
    BeginBlendMode(BLEND_ADDITIVE);
    for (i = 0; i < R.sprite_count; i++) DrawBillboard(camera, R.spark, R.sprites[i].at, R.sprites[i].size, R.sprites[i].color);
    if (extra != NULL) extra(camera);
    EndBlendMode(); rlEnableDepthMask(); rlDisableDepthTest(); EndMode3D(); EndTextureMode();

    if (!R.plain) { pass(R.soft[0], R.scene.texture, R.blur, 0.8f/(float)R.width, 0); blur_both(R.soft); blur_both(R.soft); }
    pass(R.bloom[0], R.scene.texture, R.bright, 1.0f/(float)R.width, 1.0f/(float)R.height); blur_both(R.bloom); blur_both(R.bloom);
    pass(R.wide[0], R.bloom[0].texture, R.blur, 1.0f/(float)R.bloom[0].texture.width, 0); blur_both(R.wide); blur_both(R.wide);

    set2(R.final, "texel", 1.0f/(float)R.width, 1.0f/(float)R.height); set1(R.final, "veil", R.veil); set1(R.final, "time", fmodf(time, 60.0f));
    set4(R.final, "look", v4(look_get(look, "bloom"), look_get(look, "tilt_shift"), look_get(look, "saturation"), look_get(look, "vignette")));
    ClearBackground(BLACK); rlDisableColorBlend(); BeginShaderMode(R.final);
    SetShaderValueTexture(R.final, GetShaderLocation(R.final, "soft"), R.plain ? R.scene.texture : R.soft[0].texture); SetShaderValueTexture(R.final, GetShaderLocation(R.final, "bloom"), R.bloom[0].texture); SetShaderValueTexture(R.final, GetShaderLocation(R.final, "wide"), R.wide[0].texture);
    picture_draw(R.scene.texture, GetScreenWidth(), GetScreenHeight()); EndShaderMode(); rlEnableColorBlend();
}
#endif
