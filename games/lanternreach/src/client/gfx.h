/* gfx.h - shaders, vertex buffers and render targets. The world is lit in linear light: one sun with a
   soft shadow, sixteen lamps, a sky that lights from above and shows in what is polished; then fog, a
   film curve, and glow in the alpha channel. Surfaces and models take their pictures from art.h. */

#if defined(PLATFORM_WEB)
#define GLSL_TOP "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\nprecision highp sampler2DArray;\nprecision highp sampler2DShadow;\n"
#else
#define GLSL_TOP "#version 330\n"
#endif
#define GL_BYTE_TYPE 0x1400

/* paint: layer, how (PAINT_*), how often a surface repeats (sixteenths a metre), how open the place is.
   For ground: how much forest, salt, marsh and ash; uv then holds heather and sand. */
typedef struct { F32 x, y, z; signed char n[4]; U8 c[4]; U16 uv[2]; U8 paint[4]; } Vert;      /* 28 bytes */
CHECK_SIZE(vert_is_28_bytes, sizeof(Vert) == 28);
/* What vertex alpha says: 128 plain, below it glows, above it sways in the wind. */
#define A_PLAIN 128u
typedef struct { F32 a[12]; } M34;                                               /* rows of a 3x4 matrix */
typedef struct { M34 m; U8 color[4], other[4], skin[4], hair[4]; } Part;         /* 64 bytes: one instance of a shape */
typedef struct { F32 x, y, z, scale, yaw; U8 tint[4]; } PropInstance;            /* 24 bytes */

enum {
    UN_VIEW, UN_SHADOW_MATRIX, UN_EYE, UN_SUN, UN_SUN_COLOR, UN_SKY_COLOR, UN_EARTH_COLOR, UN_FOG_COLOR, UN_FOG, UN_TIME, UN_SHADOW_MAP, UN_LIGHTS, UN_LIGHT_COLORS,
    UN_LIGHT_COUNT, UN_A, UN_B, UN_C, UN_TEXTURE, UN_TEXTURE2, UN_ZENITH, UN_TILES, UN_CARDS, UN_SKINS, UN_MASKS, UN_MEANS, UN_NIGHT, UN_BONES, UN_PAINT, UN_DEPTH, UN_COUNT
};
static const char *const UNIFORM_NAMES[UN_COUNT] = {
    "view", "shadow_matrix", "eye", "sun", "sun_color", "sky_color", "earth_color", "fog_color", "fog", "time", "shadow_map", "lights", "light_colors",
    "light_count", "ua", "ub", "uc", "texture0", "texture1", "zenith_color", "tiles", "cards", "skins", "masks", "means", "night", "bones", "paints", "depth_map"
};
typedef struct { U32 id; int at[UN_COUNT]; } Shade;

enum { SH_TERRAIN, SH_PROP, SH_PART, SH_SKIN, SH_LEAF, SH_GRASS, SH_WATER, SH_SKY, SH_SPRITE, SH_DECAL, SH_SHADOW_TERRAIN, SH_SHADOW_PROP, SH_SHADOW_PART, SH_SHADOW_SKIN, SH_SHADOW_LEAF, SH_BRIGHT, SH_BLUR, SH_CORNERS, SH_RAYS, SH_FINAL, SH_COUNT };

#define MAX_LAMPS 16

/* ---- GLSL shared by everything lit ---- */
#define GLSL_NOISE \
    "float hash21(vec2 p) { p = fract(p * vec2(0.1031, 0.1030)); p += dot(p, p.yx + 33.33); return fract((p.x + p.y) * p.x); }\n" \
    "float noise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(hash21(i), hash21(i + vec2(1, 0)), f.x), mix(hash21(i + vec2(0, 1)), hash21(i + vec2(1, 1)), f.x), f.y); }\n"
#define GLSL_FILM \
    "vec3 develop(vec3 c) { c *= 0.92; c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14); return pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)); }\n"
#define GLSL_WORLD \
    "uniform vec3 eye; uniform vec3 sun; uniform vec3 sun_color; uniform vec3 sky_color; uniform vec3 earth_color; uniform vec3 fog_color; uniform vec3 zenith_color; uniform float night;\n" \
    "uniform vec4 fog; uniform float time; uniform sampler2DShadow shadow_map; uniform mat4 shadow_matrix; uniform vec4 lights[16]; uniform vec4 light_colors[16]; uniform int light_count;\n" \
    GLSL_NOISE \
    "float shade_at(vec3 p, float slope) {\n" \
    "  vec4 q = shadow_matrix * vec4(p, 1.0); vec3 s = q.xyz * 0.5 + 0.5;\n" \
    "  if (s.x < 0.01 || s.x > 0.99 || s.y < 0.01 || s.y > 0.99 || s.z > 0.999) return 1.0;\n" \
    "  s.z -= 0.0007 + 0.0020 * (1.0 - clamp(slope, 0.0, 1.0)); float lit = 0.0; vec2 t = 1.35 / vec2(textureSize(shadow_map, 0));\n" \
    "#if QUALITY > 0\n" \
    "  for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) lit += texture(shadow_map, vec3(s.xy + vec2(x, y) * t, s.z)); lit /= 9.0;\n" \
    "#else\n" \
    "  lit = 0.25 * (texture(shadow_map, vec3(s.xy + vec2(-0.5, -0.5) * t, s.z)) + texture(shadow_map, vec3(s.xy + vec2(0.5, -0.5) * t, s.z)) + texture(shadow_map, vec3(s.xy + vec2(-0.5, 0.5) * t, s.z)) + texture(shadow_map, vec3(s.xy + vec2(0.5, 0.5) * t, s.z)));\n" \
    "#endif\n" \
    "  vec2 edge = smoothstep(0.38, 0.49, abs(s.xy - 0.5)); return mix(lit, 1.0, max(edge.x, edge.y)); }\n" \
    "vec3 sky_seen(vec3 r) { return mix(earth_color * 0.8, mix(fog_color, zenith_color, clamp(r.y * 1.3, 0.0, 1.0)), smoothstep(-0.25, 0.2, r.y)); }\n" \
    /* a: colour in linear light, gloss 0 dull to 1 polished, metal 0 or 1, open: how much of the sky a place sees, thin: light comes through from behind */ \
    "vec3 light_up(vec3 a, vec3 n, vec3 p, float gloss, float metal, float open, float thin) {\n" \
    "  float d = dot(n, sun), through = thin > 0.0 ? max(-d, 0.0) * thin : 0.0; float shadow = d > -0.05 || thin > 0.0 ? shade_at(p + n * (0.05 + 0.10 * (1.0 - abs(d))), abs(d)) : 0.0; vec3 v = normalize(eye - p);\n" \
    "  float rough = mix(0.92, 0.26, gloss), r2 = rough * rough, a2 = r2 * r2, nv = clamp(dot(n, v), 0.0, 1.0); vec3 f0 = mix(vec3(0.035), a, metal), body = a * (1.0 - metal * 0.92);\n" \
    "  vec3 l = body * (mix(earth_color, sky_color, n.y * 0.5 + 0.5) * open + sun_color * (max(d, 0.0) + through) * shadow * (0.6 + 0.4 * open));\n" \
    "  if (d > 0.0) { vec3 h = normalize(sun + v); float nh = max(dot(n, h), 0.0), lh = max(dot(sun, h), 0.1), q = nh * nh * (a2 - 1.0) + 1.0; l += f0 * sun_color * d * shadow * min(a2 / (4.0 * q * q * max(0.1, lh * lh) * (rough + 0.5)), 12.0); }\n" \
    "  float edge = pow(1.0 - nv, 5.0); vec3 fr = f0 + (max(vec3(1.0 - rough), f0) - f0) * edge; l += fr * sky_seen(reflect(-v, n)) * open * open * (0.35 + 0.65 * gloss);\n" \
    "  vec3 lamps = vec3(0.0); for (int i = 0; i < light_count; i++) { vec3 to = lights[i].xyz - p; float r = length(to), f = clamp(1.0 - r / lights[i].w, 0.0, 1.0); if (f <= 0.0) continue; to /= max(r, 0.01); float s = clamp(dot(n, to), 0.0, 1.0); f *= f; vec3 h = normalize(to + v); lamps += light_colors[i].rgb * f * (body * (0.25 + 0.75 * s) + f0 * s * pow(max(dot(n, h), 0.0), 4.0 + 90.0 * gloss) * (0.4 + 5.0 * gloss)); }\n" \
    "  return l + lamps * (0.4 + 0.6 * open); }\n" \
    "vec3 far_away(vec3 c, vec3 p) {\n" \
    "  vec3 to = p - eye; float d = length(to); vec3 dir = to / max(d, 0.001);\n" \
    "  float low = exp(-max(p.y, 0.0) * fog.y), f = 1.0 - exp(-pow(d * fog.x, 1.5)); f = max(f, (1.0 - exp(-d * fog.z)) * low);\n" \
    "  vec3 tint = fog_color + sun_color * 0.16 * pow(clamp(dot(dir, sun), 0.0, 1.0), 6.0); tint = mix(tint, zenith_color, clamp(dir.y * 1.2, 0.0, 0.6));\n" \
    "  return mix(c, tint, clamp(f, 0.0, 1.0)); }\n" GLSL_FILM \
    /* the light a height throws on its slope, without a second picture */ \
    "vec3 carved(vec3 n, vec3 p, float h, float deep) { vec3 x = dFdx(p), y = dFdy(p); float hx = dFdx(h), hy = dFdy(h); vec3 r1 = cross(y, n), r2 = cross(n, x); float det = dot(x, r1); return normalize(abs(det) * n - deep * sign(det) * (hx * r1 + hy * r2)); }\n"

#define GLSL_SWAY \
    "vec3 sway(vec3 p, float a, float time) { float s = max(a - 0.502, 0.0) * 2.0; float w = sin(time * 1.3 + p.x * 0.21 + p.z * 0.17) * 0.6 + sin(time * 2.9 + p.x * 0.7 - p.z * 0.4) * 0.25 + 0.3; return p + vec3(w * s * 0.55, 0.0, w * s * 0.3); }\n"

static const char *VS_TERRAIN = GLSL_TOP
    "layout(location=0) in vec3 at; layout(location=1) in vec4 normal; layout(location=2) in vec4 color; layout(location=8) in vec2 uv; layout(location=9) in vec4 paint; uniform mat4 view; out vec3 p; out vec3 n; out vec4 c; out float hot; out vec4 land; out vec2 more;\n"
    "void main() { p = at; n = normal.xyz; hot = normal.w; c = color; land = paint; more = uv; gl_Position = view * vec4(p, 1.0); }\n";
/* ua: 1 inside a descent, how much masonry, layer of its floor, layer of its walls */
static const char *FS_TERRAIN = GLSL_TOP
    "in vec3 p; in vec3 n; in vec4 c; in float hot; in vec4 land; in vec2 more; out vec4 result; uniform vec4 ua; uniform sampler2DArray tiles; uniform vec3 means[16];\n" GLSL_WORLD
    /* near by the picture itself, far away a large slow copy, so that the eye finds no pattern */
    "vec4 ground(float layer, float scale, float far) { vec4 a = texture(tiles, vec3(p.xz * scale, layer)); vec2 q = vec2(p.x * 0.83 - p.z * 0.56, p.x * 0.56 + p.z * 0.83) * scale * 0.21; vec4 b = texture(tiles, vec3(q, layer)); vec3 m = means[int(layer)]; return vec4(mix(a.rgb * (0.55 + 0.45 * b.rgb / m), b.rgb, far * 0.75), a.a); }\n"
    "void main() { vec3 m = normalize(n); float broad = noise(p.xz * 0.11), mid = noise(p.xz * 0.6 + 7.0), d = length(p - eye), far = smoothstep(25.0, 130.0, d);\n"
    /* a wall of a descent that stands right before the eye dissolves in a grain */
    "  if (ua.x > 0.5 && d < 2.6 && abs(m.y) < 0.7) { vec2 g = floor(mod(gl_FragCoord.xy, 4.0)); if (smoothstep(0.7, 2.6, d) < 0.06 + 0.94 * fract((g.x * 5.0 + g.y * 3.0 + g.x * g.y * 7.0 + 0.5) / 16.0)) discard; }\n"
    "  vec3 dx = dFdx(p), dy = dFdy(p); vec4 t; float gloss = 0.0, open = 1.0, road = 0.0, steep = 0.0;\n"
    "  if (ua.x > 0.5) {\n"
    "    steep = 1.0 - smoothstep(0.60, 0.75, m.y); bool side = abs(m.x) > abs(m.z); vec2 w = steep > 0.5 ? (side ? p.zy : p.xy) * 0.27 : p.xz * 0.25, wx = steep > 0.5 ? (side ? dx.zy : dx.xy) * 0.27 : dx.xz * 0.25, wy = steep > 0.5 ? (side ? dy.zy : dy.xy) * 0.27 : dy.xz * 0.25; float layer = steep > 0.5 ? ua.w : ua.z;\n"
    "    t = textureGrad(tiles, vec3(w, layer), wx, wy); t.rgb = c.rgb * t.rgb / means[int(layer)] * (0.85 + 0.3 * mid); gloss = 0.12 + 0.30 * (1.0 - steep) * smoothstep(0.35, 0.7, broad); open = steep > 0.5 ? clamp(0.55 + p.y * 0.12, 0.0, 1.0) : 1.0; if (steep < 0.5) { bool glass = ua.z > 4.5 && ua.z < 5.5; t.rgb *= (0.78 + 0.34 * broad) * (glass ? 0.74 : 0.94); if (glass) gloss = 0.35 + 0.45 * smoothstep(0.35, 0.7, broad); } }\n"
    "  else {\n"
    /* the two kinds of ground that matter most here, the higher stones of one through the lower of the other */
    "    float w[7]; w[0] = max(1.0 - dot(land, vec4(1.0)), 0.0); w[1] = w[0] * more.x * 1.25; w[0] *= 1.0 - more.x; w[2] = land.x; w[3] = land.y; w[4] = land.z; w[5] = land.w; for (int i = 0; i < 6; i++) w[i] *= 1.0 - more.y; w[6] = more.y * 1.15;\n"
    "    int a = 0, b = 1; if (w[1] > w[0]) { a = 1; b = 0; } for (int i = 2; i < 7; i++) if (w[i] > w[a]) { b = a; a = i; } else if (w[i] > w[b]) b = i;\n"
    "    float layer[7]; layer[0] = 0.0; layer[1] = 1.0; layer[2] = 2.0; layer[3] = 5.0; layer[4] = 7.0; layer[5] = 6.0; layer[6] = 12.0; float size[7]; size[0] = 0.23; size[1] = 0.21; size[2] = 0.21; size[3] = 0.13; size[4] = 0.20; size[5] = 0.15; size[6] = 0.25;\n"
    "    vec4 one = ground(layer[a], size[a], far), two = ground(layer[b], size[b], far); if (a == 6) one.rgb *= vec3(1.02, 0.86, 0.66); if (b == 6) two.rgb *= vec3(1.02, 0.86, 0.66); if (a == 0) one.rgb *= vec3(0.72, 0.76, 0.76); if (b == 0) two.rgb *= vec3(0.72, 0.76, 0.76); if (a == 3) one.rgb *= vec3(0.72, 0.73, 0.75) * (0.82 + 0.36 * noise(p.xz * 0.035)); if (b == 3) two.rgb *= vec3(0.72, 0.73, 0.75) * (0.82 + 0.36 * noise(p.xz * 0.035));\n"
    "    float k = smoothstep(-0.22, 0.22, w[a] + one.a * 0.55 - w[b] - two.a * 0.55 + (mid - 0.5) * 0.25); t = mix(two, one, k); t.rgb *= (0.74 + 0.34 * broad + 0.18 * mid) * mix(vec3(1.0), c.rgb * 2.0, 0.30);\n"
    "    steep = 1.0 - smoothstep(0.66, 0.80, m.y + (mid - 0.5) * 0.14 + (t.a - 0.5) * 0.16);\n"
    "    if (steep > 0.0) { bool side = abs(m.x) > abs(m.z); vec2 u = (side ? p.zy : p.xy) * 0.105; vec4 r = textureGrad(tiles, vec3(u, 4.0), (side ? dx.zy : dx.xy) * 0.105, (side ? dy.zy : dy.xy) * 0.105); r.rgb *= 0.75 + 0.5 * noise(vec2(p.y * 0.5, (p.x + p.z) * 0.05)); r.rgb *= mix(vec3(1.0), vec3(0.62, 0.52, 0.52), land.w); r.rgb *= mix(vec3(1.0), vec3(1.5, 1.45, 1.35), land.y); t = mix(t, r, steep); }\n"
    "    road = c.a * (1.0 - steep); if (road > 0.08) { vec4 s = ground(3.0, 0.40, far); s.rgb *= 0.74 + 0.30 * broad; float e = smoothstep(0.40, 0.62, road + (s.a - 0.5) * 0.5 + (mid - 0.5) * 0.3); t = mix(t, s, e); road = e; } }\n"
    "  t.rgb *= t.rgb; float carve = 1.0 - smoothstep(12.0, 60.0, d);\n"
    "#if QUALITY > 0\n"
    "  if (carve > 0.0) m = carved(m, p, t.a * carve, 0.11);\n"
    "#endif\n"
    "  open *= mix(1.0, 0.62 + 0.75 * t.a, carve * 0.9);\n"
    /* the mountain still glows in its cracks: the seams between cells, in patches, breathing */
    "  float glow = 0.0; vec3 o; if (hot > 0.05) { float fine = noise(p.xz * 3.1); vec2 w = p.xz * 0.17 + (vec2(mid, noise(p.zx * 0.6)) - 0.5) * 0.55 + (fine - 0.5) * 0.06, i = floor(w), near = vec2(9.0); for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { vec2 g = i + vec2(x, y); float e = length(g + 0.15 + 0.7 * vec2(hash21(g), hash21(g + 17.3)) - w); if (e < near.x) near = vec2(e, near.x); else near.y = min(near.y, e); }\n"
    "    float gap = near.y - near.x, patch_ = smoothstep(0.54, 0.74, noise(p.xz * 0.028 + 5.0)) * hot * (1.0 - road) * (1.0 - steep * 0.7), dim = clamp(d / 160.0, 0.0, 1.0); float seam = (1.0 - smoothstep(0.012, 0.060 + 0.08 * dim, gap)) * patch_, crust = (1.0 - smoothstep(0.05, 0.32, gap)) * patch_;\n"
    "    t.rgb *= 1.0 - 0.55 * crust; glow = seam * (0.72 + 0.28 * sin(time * 0.7 + p.x * 0.13 + p.z * 0.09)); }\n"
    "  float pool = fog.w * (1.0 - steep) * smoothstep(0.35, 0.75, mid + 0.25 * road - (t.a - 0.5) * 0.4); t.rgb *= 1.0 - fog.w * 0.45;"
    /* the salt keeps a film of water that shows the sky */
    "  if (ua.x < 0.5 && land.y > 0.4) { float wet = smoothstep(0.52, 0.62, noise(p.xz * 0.043 + 3.0) + (0.5 - t.a) * 0.22 + (mid - 0.5) * 0.06) * smoothstep(0.4, 0.8, land.y) * smoothstep(0.985, 0.998, normalize(n).y) * (1.0 - road); t.rgb *= mix(vec3(1.0), vec3(0.42, 0.55, 0.60), wet); pool = max(pool, wet); }"
    "   gloss = max(gloss, fog.w * (0.45 + 0.5 * pool)); o = light_up(t.rgb, mix(m, vec3(0.0, 1.0, 0.0), pool * 0.8), p, gloss, 0.0, open, 0.0); if (pool > 0.01) { vec3 v = normalize(eye - p); o = mix(o, sky_seen(vec3(-v.x, v.y, -v.z)), pool * (0.12 + 0.75 * pow(1.0 - clamp(v.y, 0.0, 1.0), 2.5))); }\n"
    "  o += vec3(6.0, 0.9, 0.08) * glow + vec3(2.4, 1.3, 0.06) * glow * glow; result = vec4(develop(far_away(o, p)), glow * 0.75 * exp(-d * fog.x)); }\n";

/* What stands between the eye and the hero (ua) dissolves in a grain, so that neither a wood nor a giant is a wall */
#define GLSL_ASIDE "void stand_aside(vec3 p, float least) { vec3 to = ua.xyz - eye, q = p - eye; float t = dot(q, to) / dot(to, to); if (t < 0.93) { vec3 off = q - to * clamp(t, 0.0, 1.0); float r = length(off * vec3(1.0, 0.55, 1.0)), seen = max(smoothstep(0.35 + 0.5 * t, 0.9 + 0.9 * t, r) , 0.0) * smoothstep(0.7, 2.6, length(q)); vec2 d = floor(mod(gl_FragCoord.xy, 4.0)); float grain = fract((d.x * 5.0 + d.y * 3.0 + d.x * d.y * 7.0 + 0.5) / 16.0); seen = max(seen, least); if (seen < 0.06 + 0.93 * grain) discard; } }\n"

#define GLSL_SOLID_OUT "out vec3 p; out vec3 n; out vec4 c; out vec2 pic; out vec3 place_in; out vec3 side_in; out float open_in; flat out vec3 how; flat out vec4 cloth; flat out vec4 skin; flat out vec4 hair; flat out vec4 o;\n"
#define GLSL_SHAPE_IN "layout(location=0) in vec3 at; layout(location=1) in vec4 normal; layout(location=2) in vec4 color; layout(location=8) in vec2 uv; layout(location=9) in vec4 paint;\n"
static const char *VS_PROP = GLSL_TOP GLSL_SHAPE_IN
    "layout(location=3) in vec4 place; layout(location=4) in float yaw; layout(location=5) in vec4 tint;\n"
    "uniform mat4 view; uniform float time;\n" GLSL_SOLID_OUT GLSL_SWAY
    "void main() { float s = sin(yaw), k = cos(yaw); vec3 q = at * place.w; p = vec3(q.x * k + q.z * s, q.y, -q.x * s + q.z * k) + place.xyz; n = vec3(normal.x * k + normal.z * s, normal.y, -normal.x * s + normal.z * k);\n"
    "  p = sway(p, color.a, time); c = vec4(color.rgb * tint.rgb * 2.0, max(0.502 - color.a, 0.0) * 2.0 * tint.a); pic = uv; place_in = q; side_in = normal.xyz; open_in = paint.w; how = floor(paint.xyz * 255.0 + 0.5); cloth = skin = hair = o = vec4(0.0); gl_Position = view * vec4(p, 1.0); }\n";
/* A part: any shape with its own matrix. color.a: glow; other.x: shine, other.y: fade toward white (hurt), other.z: rim of light, other.w: dissolves before the hero.
   On a model the colours are those of its cloth, skin and hair; skin.a says that they count. */
static const char *VS_PART = GLSL_TOP GLSL_SHAPE_IN
    "layout(location=3) in vec4 r0; layout(location=4) in vec4 r1; layout(location=5) in vec4 r2; layout(location=6) in vec4 tint; layout(location=7) in vec4 other; layout(location=10) in vec4 skin_color; layout(location=11) in vec4 hair_color;\n"
    "uniform mat4 view;\n" GLSL_SOLID_OUT
    "void main() { vec4 q = vec4(at, 1.0); p = vec3(dot(r0, q), dot(r1, q), dot(r2, q)); vec3 m = normal.xyz;\n"
    "  vec3 a = cross(r1.xyz, r2.xyz), b = cross(r2.xyz, r0.xyz), d = cross(r0.xyz, r1.xyz); n = vec3(dot(a, m), dot(b, m), dot(d, m));\n"
    "  if (dot(r0.xyz, a) < 0.0) n = -n; bool model = paint.y > 1.5 / 255.0 && skin_color.a > 0.5; c = color.a < 0.25 ? vec4(color.rgb, 0.0) : vec4(color.rgb * (model ? vec3(1.0) : tint.rgb) * 2.0, tint.a); o = other; pic = uv; place_in = at * vec3(length(vec3(r0.x, r1.x, r2.x)), length(vec3(r0.y, r1.y, r2.y)), length(vec3(r0.z, r1.z, r2.z))); side_in = m; open_in = paint.w; how = floor(paint.xyz * 255.0 + 0.5); cloth = vec4(tint.rgb, model ? 1.0 : 0.0); skin = skin_color; hair = hair_color; gl_Position = view * vec4(p, 1.0); }\n";
/* A body that bends. paints: cloth, skin, hair (alpha of the first: how many colours count), then shine, hurt, rim, aside; then tint and glow. ua.xyz as for parts, uc.x: layer */
#define GLSL_BEND "uniform vec4 bones[48]; void bend(vec3 at, vec3 m, vec4 bone, vec4 weight, out vec3 p, out vec3 n) { vec4 r0 = vec4(0.0), r1 = vec4(0.0), r2 = vec4(0.0); for (int i = 0; i < 3; i++) { int b = int(bone[i] + 0.5) * 3; r0 += bones[b] * weight[i]; r1 += bones[b + 1] * weight[i]; r2 += bones[b + 2] * weight[i]; } vec4 q = vec4(at, 1.0); p = vec3(dot(r0, q), dot(r1, q), dot(r2, q)); n = vec3(dot(r0.xyz, m), dot(r1.xyz, m), dot(r2.xyz, m)); }\n"
static const char *VS_SKIN = GLSL_TOP
    "layout(location=0) in vec3 at; layout(location=1) in vec4 normal; layout(location=2) in vec2 uv; layout(location=3) in vec4 bone; layout(location=4) in vec4 weight; uniform mat4 view; uniform vec4 paints[5]; uniform vec4 uc;\n" GLSL_SOLID_OUT GLSL_BEND
    "void main() { bend(at, normal.xyz, bone, weight, p, n); c = paints[4]; o = paints[3]; pic = uv; place_in = at; side_in = normal.xyz; open_in = normal.w; how = vec3(uc.x, 2.0, 0.0); cloth = paints[0]; skin = paints[1]; hair = paints[2]; gl_Position = view * vec4(p, 1.0); }\n";
/* One light for props, parts and bodies */
static const char *FS_SOLID = GLSL_TOP
    "in vec3 p; in vec3 n; in vec4 c; in vec2 pic; in vec3 place_in; in vec3 side_in; in float open_in; flat in vec3 how; flat in vec4 cloth; flat in vec4 skin; flat in vec4 hair; flat in vec4 o; out vec4 result; uniform vec4 ua; uniform sampler2DArray tiles; uniform sampler2DArray skins; uniform sampler2DArray masks; uniform vec3 means[16];\n" GLSL_WORLD GLSL_ASIDE
    "void main() { if (ua.w > 0.5) stand_aside(p, 0.0); else if (o.w > 0.5) stand_aside(p, 0.3);\n"
    "  vec3 m = normalize(n); if (!gl_FrontFacing) m = -m; float gloss = o.x * 0.75, metal = o.x * 0.6, glow = c.a, d = length(p - eye), high = 0.5, deep = 0.0; vec3 a = c.rgb * c.rgb; vec2 ux = dFdx(pic), uy = dFdy(pic); vec3 qx = dFdx(place_in), qy = dFdy(place_in);\n"
    "  if (how.y > 1.5) { vec4 t = textureGrad(skins, vec3(pic, how.x), ux, uy); vec3 b = t.rgb * t.rgb * 1.3; if (cloth.a > 0.5) { vec3 k = textureGrad(masks, vec3(pic, how.x), ux, uy).rgb; float l = dot(t.rgb, vec3(0.34, 0.42, 0.24)); b = mix(b, cloth.rgb * cloth.rgb * min(l * l * 11.0, 1.7), k.r); b = mix(b, skin.rgb * skin.rgb * (0.25 + 0.75 * b / vec3(0.50, 0.27, 0.18)), k.g); b = mix(b, hair.rgb * hair.rgb * min(l * 4.6, 2.2), k.b); }\n"
    "    a = c.rgb * b; float s = min(t.a * 2.0, 1.0); if (t.a > 0.51) { float g = (t.a - 0.5) * 2.0; glow = max(glow, g); s = 0.0; } else { gloss = max(gloss, 0.10 + 0.62 * s); metal = max(metal, smoothstep(0.35, 0.8, s) * 0.85); } high = dot(t.rgb, vec3(0.33)); deep = 0.006 * clamp(1.0 - d / 7.0, 0.0, 1.0);"
    /* what is large needs a finer grain than its one picture has */
    "    if (how.z > 0.5) { vec3 e = abs(side_in); vec2 u, x, y; if (e.y > max(e.x, e.z)) { u = place_in.xz; x = qx.xz; y = qy.xz; } else if (e.x > e.z) { u = place_in.zy; x = qx.zy; y = qy.zy; } else { u = place_in.xy; x = qx.xy; y = qy.xy; } float l = how.z - 1.0; vec4 f = textureGrad(tiles, vec3(u * 0.34, l), x * 0.34, y * 0.34); float g = dot(f.rgb, vec3(0.33)) / dot(means[int(l)], vec3(0.33)); a *= mix(1.0, g * g, 0.75 * (1.0 - glow)); high = f.a; deep = 0.03; } }\n"
    "  else if (how.y > 0.5) { vec3 e = abs(side_in); float s = how.z / 64.0; vec2 u, x, y; if (e.y > max(e.x, e.z)) { u = place_in.xz; x = qx.xz; y = qy.xz; } else if (e.x > e.z) { u = place_in.zy; x = qx.zy; y = qy.zy; } else { u = place_in.xy; x = qx.xy; y = qy.xy; } vec4 t = textureGrad(tiles, vec3(u * s, how.x), x * s, y * s); vec3 b = t.rgb / means[int(how.x)]; a *= b * b; high = t.a; deep = 0.03; if (how.x > 13.5 && how.x < 14.5) { gloss = max(gloss, 0.55); metal = max(metal, 0.8); } }\n"
    "  float open = open_in;\n"
    "#if QUALITY > 0\n"
    "  if (deep > 0.0 && d < 30.0) m = carved(m, p, high, deep * (1.0 - d / 30.0));\n"
    "#endif\n"
    "  gloss = max(gloss, fog.w * 0.55 * max(m.y, 0.0)); vec3 r = light_up(a, m, p, gloss, metal, open, 0.0) * (1.0 - glow * 0.7) + a * glow * mix(1.6, 4.2, night);\n"
    "  vec3 v = normalize(eye - p); float rim = pow(1.0 - clamp(dot(m, v), 0.0, 1.0), 3.0); r += rim * (0.30 * sky_color * open * (0.3 + a) + o.z * vec3(3.0, 1.9, 0.7)); r = mix(r, vec3(1.8, 1.5, 1.3), o.y * 0.30);\n"
    "  result = vec4(develop(far_away(r, p)), min(glow * 0.75 * (0.35 + 0.65 * night) + o.z * rim * 0.4, 1.0) * exp(-d * fog.x)); }\n";

/* Leaves: flat pictures with holes, lit as a round crown and from behind */
static const char *VS_LEAF = GLSL_TOP GLSL_SHAPE_IN
    "layout(location=3) in vec4 place; layout(location=4) in float yaw; layout(location=5) in vec4 tint; uniform mat4 view; uniform float time; out vec3 p; out vec3 n; out vec3 c; out vec2 pic; out float open_in; flat out float layer;\n" GLSL_SWAY
    "void main() { float s = sin(yaw), k = cos(yaw); vec3 q = at * place.w; p = vec3(q.x * k + q.z * s, q.y, -q.x * s + q.z * k) + place.xyz; n = vec3(normal.x * k + normal.z * s, normal.y, -normal.x * s + normal.z * k);\n"
    "  p = sway(p, color.a, time); p.y += sin(time * 2.3 + p.x * 1.7 + p.z * 1.3) * 0.03 * step(0.51, color.a); c = color.rgb * tint.rgb * 2.0; pic = uv; open_in = paint.w; layer = floor(paint.x * 255.0 + 0.5); gl_Position = view * vec4(p, 1.0); }\n";
/* a small copy of a picture loses its thin parts; the farther the copy, the lower the edge is set */
#define GLSL_CUT "float holes(vec2 q, float alpha, float side) { vec2 x = dFdx(q) * side, y = dFdy(q) * side; float mip = max(0.5 * log2(max(dot(x, x), dot(y, y)) + 0.0001), 0.0); return alpha * (1.0 + mip * 0.28); }\n"
static const char *FS_LEAF = GLSL_TOP
    "in vec3 p; in vec3 n; in vec3 c; in vec2 pic; in float open_in; flat in float layer; out vec4 result; uniform vec4 ua; uniform sampler2DArray cards;\n" GLSL_WORLD GLSL_ASIDE GLSL_CUT
    "void main() { vec4 t = texture(cards, vec3(pic, layer)); if (holes(pic, t.a, float(textureSize(cards, 0).x)) < 0.5) discard; if (ua.w > 0.5) stand_aside(p, 0.0);\n"
    "  vec3 a = t.rgb * t.rgb * c * c * 1.25; vec3 o = light_up(a, normalize(n), p, 0.18, 0.0, open_in, 0.55); result = vec4(develop(far_away(o, p)), 0.0); }\n";

static const char *VS_GRASS = GLSL_TOP GLSL_SHAPE_IN
    "layout(location=3) in vec4 place; layout(location=4) in float yaw; layout(location=5) in vec4 tint;\n"
    "uniform mat4 view; uniform float time; uniform vec4 ua; uniform vec3 eye; out vec3 p; out vec3 c; out vec2 pic; out float up; flat out float layer;\n"
    "void main() { float s = sin(yaw), k = cos(yaw), grow = clamp((ua.w - distance(place.xyz, ua.xyz)) / 9.0, 0.0, 1.0); vec3 q = at * place.w * mix(0.3, 1.0, smoothstep(1.2, 5.5, distance(place.xz, eye.xz))) * vec3(1.0, grow, 1.0); p = vec3(q.x * k + q.z * s, q.y, -q.x * s + q.z * k) + place.xyz;\n"
    "  float w = sin(time * 1.6 + p.x * 0.35 + p.z * 0.2) * 0.5 + sin(time * 3.7 + p.x * 1.1) * 0.2 + 0.25; p.xz += vec2(w * 0.26, w * 0.13) * at.y * at.y; vec2 off = p.xz - ua.xz; float push = clamp(1.0 - length(off) / 1.1, 0.0, 1.0); p.xz += normalize(off + 0.001) * push * at.y * 0.7;\n"
    "  c = tint.rgb * 2.0; pic = uv; up = at.y; layer = floor(tint.a * 255.0 + 0.5); gl_Position = view * vec4(p, 1.0); }\n";
static const char *FS_GRASS = GLSL_TOP
    "in vec3 p; in vec3 c; in vec2 pic; in float up; flat in float layer; out vec4 result; uniform sampler2DArray cards;\n" GLSL_WORLD GLSL_CUT
    "void main() { vec4 t = texture(cards, vec3(pic, layer)); if (holes(pic, t.a, float(textureSize(cards, 0).x)) < 0.45) discard; vec3 a = t.rgb * t.rgb * c * c * 0.60; a = mix(vec3(dot(a, vec3(0.3, 0.6, 0.1))), a, 0.85); vec3 o = light_up(a, normalize(vec3(0.05, 1.0, 0.05)), p, 0.1, 0.0, 0.35 + 0.75 * clamp(up, 0.0, 0.87), 0.0); o += a * sun_color * 0.35 * pow(clamp(dot(normalize(p - eye), sun), 0.0, 1.0), 3.0) * up; result = vec4(develop(far_away(o, p)), 0.0); }\n";

static const char *VS_WATER = GLSL_TOP
    "layout(location=0) in vec3 at; layout(location=1) in vec3 normal; layout(location=2) in vec4 color; uniform mat4 view; uniform float time; out vec3 p; out float deep;\n"
    "void main() { p = at; p.y += sin(time * 0.9 + p.x * 0.18) * 0.05 + sin(time * 1.3 + p.z * 0.23) * 0.05; deep = color.r; gl_Position = view * vec4(p, 1.0); }\n";
static const char *FS_WATER = GLSL_TOP
    "in vec3 p; in float deep; out vec4 result; uniform vec4 ua;\n" GLSL_WORLD
    "float swell(vec2 u, float t) { return noise(u * 0.22 + vec2(t * 0.16, t * 0.11)) * 1.1 + noise(u * 0.55 + vec2(-t * 0.31, t * 0.2)) * 0.8 + 0.5 * noise(u * 1.3 - vec2(t * 0.4, -t * 0.3)) + 0.22 * noise(u * 3.1 + vec2(t * 0.7, t * 0.5)); }\n"
    "void main() { vec2 u = p.xz; float t = time; float a = swell(u, t), b = swell(u + vec2(0.3, 0.0), t), c = swell(u + vec2(0.0, 0.3), t);\n"
    "  float d = length(p - eye), soft = clamp(1.0 - d / 320.0, 0.10, 1.0); vec3 n = normalize(vec3((a - b) * 0.75 * soft, 1.0, (a - c) * 0.75 * soft)), v = normalize(eye - p), r = reflect(-v, n); r.y = abs(r.y);\n"
    "  float f = 0.03 + 0.97 * pow(1.0 - max(dot(n, v), 0.0), 5.0); vec3 sky = mix(fog_color, zenith_color, clamp(r.y * 1.6, 0.0, 1.0)), tint = ua.rgb * ua.rgb; float lit = shade_at(p, 1.0); vec3 body = mix(tint * 3.4, tint * 0.9, smoothstep(0.02, 0.45, deep)) * (sky_color + sun_color * 0.55 * max(sun.y, 0.0) * lit); body += tint * sun_color * 1.6 * smoothstep(1.35, 2.2, a) * (1.0 - smoothstep(0.1, 0.6, deep)) * lit;\n"
    "  vec3 o = mix(body, sky, f); float rs = max(dot(r, sun), 0.0); o += sun_color * (pow(rs, 900.0) * 26.0 + pow(rs, 90.0) * 0.5) * lit; for (int i = 0; i < light_count; i++) { vec3 to = lights[i].xyz - p; float q = length(to); o += light_colors[i].rgb * pow(max(dot(r, to / q), 0.0), 60.0) * clamp(1.0 - q / (lights[i].w * 2.5), 0.0, 1.0) * 1.6; }\n"
    "  float lace = noise(u * 1.7 + t * 0.25) * 0.6 + noise(u * 5.1 - t * 0.35) * 0.4; float edge = 1.0 - smoothstep(0.0, 0.075, deep + (lace - 0.5) * 0.09); float wave = smoothstep(0.62, 0.95, sin(deep * 95.0 - t * 1.3 + noise(u * 0.4) * 5.0)) * (1.0 - smoothstep(0.03, 0.16, deep)) * smoothstep(0.35, 0.7, lace); o = mix(o, (sky_color + sun_color * max(sun.y, 0.0) * lit) * 0.75, clamp(edge * 0.7 * smoothstep(0.25, 0.65, lace) + wave * 0.55, 0.0, 1.0));\n"
    "  o = mix(far_away(o, p), fog_color, smoothstep(300.0, 1500.0, d)); float seen = mix(0.45, 0.96, smoothstep(0.0, 0.26, deep)); result = vec4(develop(o), max(seen, f)); }\n";

static const char *VS_SKY = GLSL_TOP "layout(location=0) in vec3 at; out vec2 q; void main() { q = at.xy; gl_Position = vec4(at.xy, 0.9999, 1.0); }\n";
static const char *FS_SKY = GLSL_TOP
    "in vec2 q; out vec4 result; uniform mat4 view; uniform vec4 ua; uniform vec4 ub; uniform vec4 uc;\n" GLSL_WORLD
    /* ua: right and width, ub: up and height, uc: forward and how much night */
    "float cloud(vec2 p) { float s = 0.0, k = 0.5; mat2 r = mat2(1.6, 1.2, -1.2, 1.6); for (int i = 0; i < CLOUDS; i++) { s += noise(p) * k; p = r * p + 3.1; k *= 0.5; } return s; }\n"
    "void main() { vec3 d = normalize(uc.xyz + ua.xyz * q.x * ua.w + ub.xyz * q.y * ub.w); float h = max(d.y, 0.0);\n"
    "  vec3 c = mix(fog_color, zenith_color, pow(clamp(h * 1.2, 0.0, 1.0), 0.6)); float s = max(dot(d, sun), 0.0); float glow = 0.0;\n"
    "  c += sun_color * (0.16 * pow(s, 6.0) + 0.12 * pow(s, 40.0)) * (1.0 - 0.6 * h); float size = mix(0.9994, 0.99925, uc.w); float body = smoothstep(size, size + 0.0004, s); glow = body * 0.9 + pow(s, 260.0) * 0.3 + pow(s, 24.0) * 0.05 * (1.0 - uc.w);\n"
    "  if (uc.w > 0.02 && d.y > 0.0) { vec2 g = d.xz / (0.25 + d.y) * 64.0; vec2 id = floor(g); float r = hash21(id); vec2 o = fract(g) - 0.5 - (vec2(hash21(id + 7.0), hash21(id + 13.0)) - 0.5) * 0.6; float star = smoothstep(0.10 * r, 0.0, length(o)) * step(0.78, r) * (0.6 + 0.4 * sin(time * 2.0 + r * 90.0)); c += vec3(0.8, 0.88, 1.0) * star * star * 1.6 * uc.w * smoothstep(0.02, 0.25, d.y);\n"
    "    float band = exp(-pow(dot(d, normalize(vec3(0.6, 0.25, -0.5))) * 3.2, 2.0)); float dust = noise(d.xz * 7.0 + d.y * 4.0) * 0.6 + noise(d.xz * 19.0 - d.y * 9.0) * 0.4; c += vec3(0.05, 0.07, 0.14) * band * uc.w * dust * 0.8; }\n"
    "  c += sun_color * body * mix(9.0, 3.0, uc.w);\n"
    "  if (d.y > 0.012) { vec2 p = d.xz / (d.y + 0.16) * 1.05 + vec2(time * 0.006, time * 0.003); float e = cloud(p), low = 0.47 - 0.30 * fog.w; float k = smoothstep(low, low + 0.20, e); float to_sun = cloud(p + sun.xz * 0.16); float thick = smoothstep(low, low + 0.42, to_sun); float silver = pow(s, 8.0) * (1.0 - smoothstep(0.0, 0.9, k)) ;\n"
    "    vec3 bright = sun_color * 0.62 + sky_color * 0.9, dark = mix(fog_color, sky_color, 0.6) * 0.62; vec3 light = mix(bright, dark, thick * (0.72 + 0.28 * e)) + sun_color * silver * 1.4; float shown = k * smoothstep(0.012, 0.16, d.y) * 0.92; c = mix(c, light, shown); glow *= 1.0 - shown * 0.95; }\n"
    "  c = mix(c, fog_color, clamp(fog.z * 45.0, 0.0, 0.96) * exp(-h * 2.0)); result = vec4(develop(c), glow); }\n";
/* Sprites: particles, flames, glows. shape in tint2.x: 0 soft dot, 1 spark, 2 ring, 3 flame, 4 beam, 5 star, 6 smoke */
static const char *VS_SPRITE = GLSL_TOP
    "layout(location=0) in vec3 at; layout(location=3) in vec4 place; layout(location=4) in vec4 stretch; layout(location=5) in vec4 tint; layout(location=6) in vec4 kind;\n"
    "uniform mat4 view; uniform vec4 ua; uniform vec4 ub; out vec2 q; out vec4 c; out vec4 k; out float far;\n"
    "void main() { q = at.xy; c = tint; k = kind; vec3 r = ua.xyz, u = ub.xyz; float l = length(stretch.xyz); vec3 p;\n"
    "  if (l > 0.001) { vec3 along = stretch.xyz / l; vec3 side = normalize(cross(along, cross(r, u)) + vec3(0.0001)); p = place.xyz + side * at.x * place.w + along * at.y * (place.w + l); }\n"
    "  else { float s = sin(stretch.w), o = cos(stretch.w); p = place.xyz + (r * (at.x * o - at.y * s) + u * (at.x * s + at.y * o)) * place.w; }\n"
    "  gl_Position = view * vec4(p, 1.0); far = gl_Position.w; }\n";
static const char *FS_SPRITE = GLSL_TOP
    "in vec2 q; in vec4 c; in vec4 k; in float far; out vec4 result; uniform float time; uniform vec4 fog;\n"
    "float h2(vec2 p) { p = fract(p * vec2(0.1031, 0.1030)); p += dot(p, p.yx + 33.33); return fract((p.x + p.y) * p.x); } float ns(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h2(i), h2(i + vec2(1, 0)), f.x), mix(h2(i + vec2(0, 1)), h2(i + vec2(1, 1)), f.x), f.y); }\n"
    "void main() { float r = length(q), a = 0.0; int s = int(k.x * 255.0 + 0.5); vec3 col = c.rgb;\n"
    "  if (s == 0) { a = max(1.0 - r, 0.0); a *= a; } else if (s == 1) { a = max(1.0 - r, 0.0); a = a * a * a * 1.4; col = mix(col, vec3(1.0), a * 0.35); }\n"
    "  else if (s == 2) { a = smoothstep(0.24, 0.0, abs(r - 0.76)); a *= 0.9; }\n"
    "  else if (s == 3) { vec2 p = vec2(q.x, q.y * 0.5 + 0.5); float n = ns(vec2(p.x * 3.0 + k.y * 50.0, p.y * 2.6 - time * 2.4)) * 0.7 + ns(vec2(p.x * 7.0, p.y * 6.0 - time * 4.3 + k.y * 20.0)) * 0.3; float w = (1.0 - p.y) * 0.62 * smoothstep(0.0, 0.18, p.y + 0.08); a = smoothstep(w, w * 0.25, abs(p.x + (n - 0.5) * 0.55 * p.y)) * smoothstep(1.0, 0.55, p.y + (1.0 - n) * 0.45); col = mix(c.rgb, vec3(1.0, 0.95, 0.75), smoothstep(0.55, 0.05, p.y + abs(p.x) * 1.3)); }\n"
    "  else if (s == 4) { a = pow(max(1.0 - abs(q.x), 0.0), 2.2) * smoothstep(1.0, 0.2, q.y) * smoothstep(-1.0, -0.86, q.y); col = mix(col, vec3(1.0), pow(max(1.0 - abs(q.x) * 2.5, 0.0), 2.0) * 0.7); }\n"
    "  else if (s == 5) { vec2 b = abs(q); a = max(1.0 - r, 0.0) * (0.06 / (b.x + 0.05) + 0.06 / (b.y + 0.05)) * 0.7; col = mix(col, vec3(1.0), clamp(a * 0.5, 0.0, 1.0)); }\n"
    "  else { float n = ns(q * 2.2 + k.y * 40.0 + time * 0.12); a = smoothstep(1.0, 0.2, r + (n - 0.5) * 0.8) * 0.55; col *= 0.75 + 0.5 * n; }\n"
    "  a = clamp(a, 0.0, 1.0) * c.a * exp(-far * fog.x * 0.9) * smoothstep(0.25, s == 3 || s == 4 ? 1.1 : 3.5, far); if (a < 0.004) discard; result = vec4(col * a, s == 6 ? a * 0.92 : a * max(k.z, s == 1 ? 0.6 : 0.3)); }\n";

/* Things painted on the ground. ua unused; vertex color carries the tint, normal.xy the place inside the shape (-1..1), alpha strength */
static const char *VS_DECAL = GLSL_TOP
    "layout(location=0) in vec3 at; layout(location=1) in vec4 inside; layout(location=2) in vec4 color; uniform mat4 view; out vec4 q; out vec4 c; out float far; void main() { q = inside; c = color; gl_Position = view * vec4(at, 1.0); gl_Position.z -= 0.0006 * gl_Position.w; far = gl_Position.w; }\n";
/* inside: x across (-1..1 or angle), y 0 at the start to 1 at the rim, z how full (0..1), w kind (0 warning, 0.5 ring, 1 soft) */
static const char *FS_DECAL = GLSL_TOP
    "in vec4 q; in vec4 c; in float far; out vec4 result; uniform float time; uniform vec4 fog;\n"
    "void main() { float a = 0.0, g = 0.0; vec3 col = c.rgb; if (q.w < 0.25) { float rim = max(smoothstep(0.90, 0.985, q.y), smoothstep(0.90, 0.985, abs(q.x))); float full = step(q.y, q.z); float front = smoothstep(0.10, 0.0, abs(q.y - q.z)); a = 0.20 + full * 0.28 + rim * 0.6 + front * 0.4; float strip = step(0.5, fract((q.y * 5.0 - time * 1.1))); a += strip * 0.05; col = mix(col, vec3(1.0, 0.93, 0.75), front * 0.6 + rim * 0.25); g = 0.35 + front * 0.4 + rim * 0.3; }\n"
    "  else if (q.w < 0.75) { a = smoothstep(0.0, 0.25, q.y) * smoothstep(1.0, 0.75, q.y); float dash = 0.75 + 0.25 * step(0.35, fract(q.x * 6.0 + time * 0.25)); a *= dash; g = 0.45; }\n"
    "  else { a = (1.0 - q.y) * (1.0 - q.y); g = q.z; } a = clamp(a, 0.0, 1.0) * c.a * exp(-far * fog.x); result = vec4(col * a, a * 0.8); }\n";

static const char *VS_SHADOW_TERRAIN = GLSL_TOP "layout(location=0) in vec3 at; uniform mat4 view; void main() { gl_Position = view * vec4(at, 1.0); }\n";
static const char *VS_SHADOW_PROP = GLSL_TOP
    "layout(location=0) in vec3 at; layout(location=2) in vec4 color; layout(location=3) in vec4 place; layout(location=4) in float yaw; uniform mat4 view; uniform float time;\n" GLSL_SWAY
    "void main() { float s = sin(yaw), k = cos(yaw); vec3 q = at * place.w; vec3 p = vec3(q.x * k + q.z * s, q.y, -q.x * s + q.z * k) + place.xyz; gl_Position = view * vec4(sway(p, color.a, time), 1.0); }\n";
static const char *VS_SHADOW_LEAF = GLSL_TOP GLSL_SHAPE_IN
    "layout(location=3) in vec4 place; layout(location=4) in float yaw; uniform mat4 view; uniform float time; out vec2 pic; flat out float layer;\n" GLSL_SWAY
    "void main() { float s = sin(yaw), k = cos(yaw); vec3 q = at * place.w; vec3 p = vec3(q.x * k + q.z * s, q.y, -q.x * s + q.z * k) + place.xyz; pic = uv; layer = floor(paint.x * 255.0 + 0.5); gl_Position = view * vec4(sway(p, color.a, time), 1.0); }\n";
static const char *FS_SHADOW_LEAF = GLSL_TOP "in vec2 pic; flat in float layer; out vec4 result; uniform sampler2DArray cards; void main() { if (texture(cards, vec3(pic, layer)).a < 0.4) discard; result = vec4(1.0); }\n";
static const char *VS_SHADOW_PART = GLSL_TOP
    "layout(location=0) in vec3 at; layout(location=3) in vec4 r0; layout(location=4) in vec4 r1; layout(location=5) in vec4 r2; uniform mat4 view; void main() { vec4 q = vec4(at, 1.0); gl_Position = view * vec4(dot(r0, q), dot(r1, q), dot(r2, q), 1.0); }\n";
static const char *VS_SHADOW_SKIN = GLSL_TOP
    "layout(location=0) in vec3 at; layout(location=3) in vec4 bone; layout(location=4) in vec4 weight; uniform mat4 view;\n" GLSL_BEND "void main() { vec3 p, n; bend(at, vec3(0.0, 1.0, 0.0), bone, weight, p, n); gl_Position = view * vec4(p, 1.0); }\n";
static const char *FS_NOTHING = GLSL_TOP "out vec4 result; void main() { result = vec4(1.0); }\n";

static const char *VS_SCREEN = GLSL_TOP "layout(location=0) in vec3 at; out vec2 uv; void main() { uv = at.xy * 0.5 + 0.5; gl_Position = vec4(at.xy, 0.0, 1.0); }\n";
static const char *FS_BRIGHT = GLSL_TOP
    "in vec2 uv; out vec4 result; uniform sampler2D texture0; uniform vec4 ua; void main() { vec3 s = vec3(0.0); for (int i = 0; i < 4; i++) { vec4 c = texture(texture0, uv + (vec2(i & 1, i >> 1) - 0.5) * ua.xy); float l = max(c.r, max(c.g, c.b)); s += c.rgb * (min(c.a, 0.8) + max(l - 0.90, 0.0) * 1.2); } s *= 0.25; result = vec4(s / (1.0 + 0.35 * max(s.r, max(s.g, s.b))), 1.0); }\n";
static const char *FS_BLUR = GLSL_TOP
    "in vec2 uv; out vec4 result; uniform sampler2D texture0; uniform vec4 ua; void main() { vec3 s = texture(texture0, uv).rgb * 0.227; s += (texture(texture0, uv + ua.xy * 1.385).rgb + texture(texture0, uv - ua.xy * 1.385).rgb) * 0.316; s += (texture(texture0, uv + ua.xy * 3.23).rgb + texture(texture0, uv - ua.xy * 3.23).rgb) * 0.0703; result = vec4(s, 1.0); }\n";
/* Where things meet, light is scarce: how far the neighbours of a point stand out in front of it.
   ua: texel of the depth, tangent of half the view across and up. ub: near, far. Red: open, green: depth for the blur */
static const char *FS_CORNERS = GLSL_TOP
    "in vec2 uv; out vec4 result; uniform sampler2D depth_map; uniform vec4 ua; uniform vec4 ub; float far(vec2 q) { float z = textureLod(depth_map, q, 0.0).r * 2.0 - 1.0; return 2.0 * ub.x * ub.y / (ub.y + ub.x - z * (ub.y - ub.x)); } vec3 place(vec2 q) { float z = far(q); return vec3((q * 2.0 - 1.0) * ua.zw * z, z); }\n"
    "void main() { vec3 p = place(uv); if (p.z > 120.0) { result = vec4(1.0); return; } vec3 l = p - place(uv - vec2(ua.x, 0.0)), r = place(uv + vec2(ua.x, 0.0)) - p, u = p - place(uv - vec2(0.0, ua.y)), d = place(uv + vec2(0.0, ua.y)) - p; vec3 n = normalize(cross(abs(l.z) < abs(r.z) ? l : r, abs(u.z) < abs(d.z) ? u : d)); if (dot(n, p) > 0.0) n = -n;\n"
    "  float grain = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))), reach = 0.85, s = 0.0; vec2 size = reach / (p.z * ua.zw) * 0.5; size = min(size, vec2(0.16)); for (int i = 0; i < 9; i++) { float a = (float(i) + grain) * 2.39996, k = sqrt((float(i) + 0.6) / 9.0); vec3 v = place(uv + vec2(cos(a), sin(a)) * k * size) - p; float q = dot(v, v); s += max(dot(v, n) - 0.02 * p.z * 0.12 - 0.015, 0.0) / (q + 0.03) * max(1.0 - q / (reach * reach), 0.0); }\n"
    "  float open = clamp(1.0 - s * 0.36, 0.0, 1.0); result = vec4(mix(open, 1.0, smoothstep(50.0, 120.0, p.z)), p.z / 255.0, 0.0, 1.0); }\n";
/* Light in the air: the bright sky, drawn out away from the sun. ua.xy: where the sun is, z: how much */
static const char *FS_RAYS = GLSL_TOP
    "in vec2 uv; out vec4 result; uniform sampler2D texture0; uniform sampler2D depth_map; uniform vec4 ua; void main() { vec2 to = (ua.xy - uv); float r = length(to * vec2(1.6, 1.0)); vec2 step_ = to / 18.0 * 0.85; float g = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); vec2 q = uv + step_ * g; float k = 1.0; vec3 s = vec3(0.0); for (int i = 0; i < 18; i++) { float open = step(0.99995, textureLod(depth_map, q, 0.0).r); vec4 c = textureLod(texture0, q, 0.0); s += c.rgb * open * (0.25 + 2.0 * c.a) * k; k *= 0.94; q += step_; } result = vec4(s / 18.0 * ua.z * exp(-r * 1.5), 1.0); }\n";
/* ua: texel, bloom, saturation. ub: hurt, hush, dark edges, how much of the corners. uc: fade. texture1: glow, depth_map: corners */
static const char *FS_FINAL = GLSL_TOP
    "in vec2 uv; out vec4 result; uniform sampler2D texture0; uniform sampler2D texture1; uniform sampler2D depth_map; uniform vec4 ua; uniform vec4 ub; uniform vec4 uc; uniform float time;\n"
    "float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }\n"
    "vec3 smoothed(vec2 u) { vec2 t = ua.xy; vec3 m = texture(texture0, u).rgb; vec3 pa = texture(texture0, u + vec2(-t.x, -t.y)).rgb, pb = texture(texture0, u + vec2(t.x, -t.y)).rgb, pc = texture(texture0, u + vec2(-t.x, t.y)).rgb, pd = texture(texture0, u + t).rgb; float a = luma(pa), b = luma(pb), c = luma(pc), d = luma(pd), e = luma(m);\n"
    "  float lo = min(e, min(min(a, b), min(c, d))), hi = max(e, max(max(a, b), max(c, d))); if (hi - lo < max(0.05, hi * 0.14)) return clamp(m + (m - (pa + pb + pc + pd) * 0.25) * 0.45, 0.0, 1.0); vec2 dir = vec2(-((a + b) - (c + d)), (a + c) - (b + d)); float r = max((a + b + c + d) * 0.03, 0.008), k = 1.0 / (min(abs(dir.x), abs(dir.y)) + r); dir = clamp(dir * k, -8.0, 8.0) * t;\n"
    "  vec3 p = 0.5 * (texture(texture0, u + dir * (1.0 / 3.0 - 0.5)).rgb + texture(texture0, u + dir * (2.0 / 3.0 - 0.5)).rgb), q = p * 0.5 + 0.25 * (texture(texture0, u - dir * 0.5).rgb + texture(texture0, u + dir * 0.5).rgb); float l = luma(q); return l < lo || l > hi ? p : q; }\n"
    "void main() { vec3 c = smoothed(uv);\n"
    "#if QUALITY > 0\n"
    "  if (ub.w > 0.0) { vec2 t = ua.xy * 2.0; vec4 m = texture(depth_map, uv); float s = m.r, w = 1.0; for (int i = 0; i < 8; i++) { vec2 o = vec2(float(i % 3) - 1.0, float(i / 3) - 1.0); if (i == 4) o = vec2(1.0, 1.0); vec4 q = texture(depth_map, uv + o * t * 1.5); float k = exp(-abs(q.g - m.g) * 255.0 / (0.3 + m.g * 20.0)); s += q.r * k; w += k; } float open = mix(1.0, s / w, ub.w); float l = luma(c); c *= mix(vec3(open), vec3(1.0), l * l * 0.6); }\n"
    "#endif\n"
    "  vec3 halo = min(texture(texture1, uv).rgb * ua.z, vec3(0.9)); c = c + halo * (1.0 - clamp(c, 0.0, 1.0) * 0.85); float l = luma(c); c = mix(vec3(l), c, ua.w * (1.0 - ub.y * 0.25)); c = mix(c, c * c * (3.0 - 2.0 * c), 0.14); c *= mix(vec3(0.965, 0.99, 1.045), vec3(1.03, 1.0, 0.955), smoothstep(0.1, 0.8, l));\n"
    "  vec2 q = uv - 0.5; float edge = dot(q, q); c *= 1.0 - edge * ub.z; c = mix(c, vec3(0.7, 0.06, 0.04), clamp(edge * 2.2 - 0.25, 0.0, 1.0) * ub.x); c = mix(c, uc.rgb, uc.w); c += (fract(sin(dot(uv + time * 0.001, vec2(12.9898, 78.233))) * 43758.5453) - 0.5) * 0.012; result = vec4(c, 1.0); }\n";

/* the film curve of the shaders, for colours that are set from here */
static void develop(const F32 c[3], U8 out[3]) { U32 k; for (k = 0; k < 3u; k++) { F32 x = c[k] * 0.92f; x = x * (2.51f * x + 0.03f) / (x * (2.43f * x + 0.59f) + 0.14f); out[k] = (U8)(powf(clampf(x, 0, 1), 1.0f / 2.2f) * 255.0f); } }

static U32 shade_part(const char *text, U32 kind, U32 quality)      /* the picture setting goes in right after the version */
{
    const char *line = strchr(text, '\n') + 1; size_t head = (size_t)(line - text), size = strlen(text) + 80u; char *full = malloc(size); U32 id;
    memcpy(full, text, head); snprintf(full + head, size - head, "#define QUALITY %u\n#define CLOUDS %u\n%s", quality, quality ? 5u : 4u, line); id = rlLoadShader(full, (int)kind); free(full); return id;
}
static void shade_make(Shade *s, const char *vs, const char *fs, const char *name, U32 quality)
{
    U32 i, v = shade_part(vs, RL_VERTEX_SHADER, quality), f = shade_part(fs, RL_FRAGMENT_SHADER, quality);
    s->id = v && f ? rlLoadShaderProgramEx(v, f) : 0u;
    if (!s->id) TraceLog(LOG_ERROR, "shader %s did not build", name);
    for (i = 0; i < UN_COUNT; i++) s->at[i] = s->id ? rlGetLocationUniform(s->id, UNIFORM_NAMES[i]) : -1;
}

typedef struct {
    Matrix view, shadow_matrix; Vector3 eye, right, up, forward; F32 tan_x, tan_y;
    F32 sun[3], sun_color[3], sky_color[3], earth_color[3], fog_color[3], zenith[3], fog[4], time, night;
    F32 lamps[MAX_LAMPS][4], lamp_colors[MAX_LAMPS][4]; U32 lamp_count;
    F32 planes[6][4];
} View;

typedef struct { U32 vao, vbo, ibo, count; } Buffer;            /* static vertices, or a dynamic pool of them */
#define SHAPES_MAX 128u
typedef struct { U32 vao, vbo, ibo, first[SHAPES_MAX], count[SHAPES_MAX], leaf_first[SHAPES_MAX], leaf_count[SHAPES_MAX]; } Shapes;     /* ranges of indices: what is solid, what has holes */

typedef struct {
    Shade shades[SH_COUNT]; Art art; U32 quality;
    U32 shadow_fbo, shadow_texture, shadow_size, shadow_turn; Matrix shadow_seen; F32 shadow_x, shadow_z;   /* the way the map was drawn last */
    RenderTexture2D scene, bloom[4], corners; U32 scene_w, scene_h;
    Buffer screen;                                              /* one big triangle pair in -1..1 */
    U32 instance_vbo[6]; U32 instance_bytes[6], instance_next;  /* taken in turn, so the driver need not wait */
    View v;
    U32 draws, triangles;
} Gfx;

static void vert_attributes(void)
{
    rlSetVertexAttribute(0, 3, RL_FLOAT, 0, sizeof(Vert), 0); rlEnableVertexAttribute(0);
    rlSetVertexAttribute(1, 4, GL_BYTE_TYPE, 1, sizeof(Vert), 12); rlEnableVertexAttribute(1);
    rlSetVertexAttribute(2, 4, RL_UNSIGNED_BYTE, 1, sizeof(Vert), 16); rlEnableVertexAttribute(2);
    rlSetVertexAttribute(8, 2, 0x1403, 1, sizeof(Vert), 20); rlEnableVertexAttribute(8);
    rlSetVertexAttribute(9, 4, RL_UNSIGNED_BYTE, 1, sizeof(Vert), 24); rlEnableVertexAttribute(9);
}
static Buffer buffer_make(const Vert *v, U32 count)
{
    Buffer b;
    b.vao = rlLoadVertexArray(); rlEnableVertexArray(b.vao);
    b.vbo = rlLoadVertexBuffer(v, (int)(count * sizeof *v), v == NULL); b.ibo = 0; b.count = count;
    vert_attributes();
    rlDisableVertexArray();
    return b;
}
static void buffer_free(Buffer *b) { if (b->vao) rlUnloadVertexArray(b->vao); if (b->vbo) rlUnloadVertexBuffer(b->vbo); b->vao = b->vbo = b->count = 0; }

static int cmp_u32(const void *a, const void *b) { U32 x = *(const U32 *)a, y = *(const U32 *)b; return x < y ? -1 : x > y; }
/* Loose triangles become corners used many times over: far less work for the video card. The ranges in s
   count corners when they come in and indices when they go out; leaves are told apart by their paint. */
static void shapes_load(Shapes *s, const Vert *v, U32 count, U32 kinds)
{
    U32 *index = malloc((count + 1u) * sizeof *index), room = 1, *slot, i, k, n = 0, unique = 0, pass; Vert *own = malloc((count + 1u) * sizeof *own); while (room < count * 2u + 16u) room *= 2u; slot = malloc(room * sizeof *slot); memset(slot, 0xFF, room * sizeof *slot);
    for (k = 0; k < kinds; k++)
    {
        U32 from = s->first[k], to = from + s->count[k];
        for (pass = 0; pass < 2u; pass++)
        {
            U32 begin = n;
            for (i = from; i < to; i++)
            {
                const U32 *w = (const U32 *)(const void *)&v[i]; U32 h = k + 1u, q; if ((v[i].paint[1] == PAINT_CARD) != (int)pass) continue;
                for (q = 0; q < sizeof(Vert) / 4u; q++) h = (h ^ w[q]) * 0x9E3779B1u ^ h >> 15; h &= room - 1u;
                while (slot[h] != 0xFFFFFFFFu && memcmp(&own[slot[h]], &v[i], sizeof(Vert))) h = (h + 1u) & (room - 1u);
                if (slot[h] == 0xFFFFFFFFu) { slot[h] = unique; own[unique++] = v[i]; } index[n++] = slot[h];
            }
            if (pass) { s->leaf_first[k] = begin; s->leaf_count[k] = n - begin; } else { s->first[k] = begin; s->count[k] = n - begin; }
        }
    }
    { Buffer b = buffer_make(own, unique); s->vao = b.vao; s->vbo = b.vbo; }
    rlEnableVertexArray(s->vao); glGenBuffers(1, &s->ibo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s->ibo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, (long)(n * sizeof *index), index, GL_STATIC_DRAW); rlDisableVertexArray(); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    TraceLog(LOG_INFO, "shapes: %u kinds, %u triangles, %u corners", kinds, n / 3u, unique); free(index); free(slot); free(own);
}

static void texture_use(U32 slot, U32 kind, U32 id, int at) { int s = (int)slot; if (at < 0) return; glActiveTexture(GL_TEXTURE0 + slot); glBindTexture(kind, id); glUniform1i(at, s); glActiveTexture(GL_TEXTURE0); }
static void shade_use(Gfx *g, U32 which)
{
    const Shade *s = &g->shades[which]; const View *v = &g->v; int count = (int)v->lamp_count;
    const int *at = s->at;
    rlEnableShader(s->id);
    if (at[UN_VIEW] >= 0) rlSetUniformMatrix(at[UN_VIEW], which >= SH_SHADOW_TERRAIN && which <= SH_SHADOW_LEAF ? v->shadow_matrix : v->view);
    if (at[UN_TIME] >= 0) rlSetUniform(at[UN_TIME], &v->time, RL_SHADER_UNIFORM_FLOAT, 1);
    if (at[UN_FOG] >= 0) rlSetUniform(at[UN_FOG], v->fog, RL_SHADER_UNIFORM_VEC4, 1);
    if (at[UN_EYE] >= 0) rlSetUniform(at[UN_EYE], &v->eye, RL_SHADER_UNIFORM_VEC3, 1);
    texture_use(3, GL_TEXTURE_2D_ARRAY, g->art.tiles, at[UN_TILES]); texture_use(4, GL_TEXTURE_2D_ARRAY, g->art.cards, at[UN_CARDS]); texture_use(5, GL_TEXTURE_2D_ARRAY, g->art.skins, at[UN_SKINS]); texture_use(6, GL_TEXTURE_2D_ARRAY, g->art.masks, at[UN_MASKS]);
    if (at[UN_MEANS] >= 0) rlSetUniform(at[UN_MEANS], g->art.means, RL_SHADER_UNIFORM_VEC3, TILE_COUNT);
    if (at[UN_SUN] < 0) return;
    rlSetUniform(at[UN_SUN], v->sun, RL_SHADER_UNIFORM_VEC3, 1); rlSetUniform(at[UN_SUN_COLOR], v->sun_color, RL_SHADER_UNIFORM_VEC3, 1); if (at[UN_NIGHT] >= 0) rlSetUniform(at[UN_NIGHT], &v->night, RL_SHADER_UNIFORM_FLOAT, 1);
    rlSetUniform(at[UN_SKY_COLOR], v->sky_color, RL_SHADER_UNIFORM_VEC3, 1); rlSetUniform(at[UN_EARTH_COLOR], v->earth_color, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(at[UN_FOG_COLOR], v->fog_color, RL_SHADER_UNIFORM_VEC3, 1); rlSetUniform(at[UN_ZENITH], v->zenith, RL_SHADER_UNIFORM_VEC3, 1);
    if (at[UN_SHADOW_MAP] >= 0) { rlSetUniformMatrix(at[UN_SHADOW_MATRIX], v->shadow_matrix); texture_use(7, GL_TEXTURE_2D, g->shadow_texture, at[UN_SHADOW_MAP]); }
    if (at[UN_LIGHT_COUNT] >= 0)
    {
        rlSetUniform(at[UN_LIGHT_COUNT], &count, RL_SHADER_UNIFORM_INT, 1);
        if (count) { rlSetUniform(at[UN_LIGHTS], v->lamps, RL_SHADER_UNIFORM_VEC4, count); rlSetUniform(at[UN_LIGHT_COLORS], v->lamp_colors, RL_SHADER_UNIFORM_VEC4, count); }
    }
}

static void shade_vec4(const Gfx *g, U32 which, U32 uniform, F32 x, F32 y, F32 z, F32 w)
{
    F32 v[4]; v[0] = x; v[1] = y; v[2] = z; v[3] = w;
    if (g->shades[which].at[uniform] >= 0) rlSetUniform(g->shades[which].at[uniform], v, RL_SHADER_UNIFORM_VEC4, 1);
}

/* Puts instance data into the next buffer of the ring and leaves it bound. */
static void instances_put(Gfx *g, const void *data, U32 bytes)
{
    U32 i = g->instance_next++ % COUNT_OF(g->instance_vbo);
    if (g->instance_bytes[i] < bytes)
    {
        if (g->instance_vbo[i]) rlUnloadVertexBuffer(g->instance_vbo[i]);
        g->instance_bytes[i] = bytes * 2u + 65536u;
        g->instance_vbo[i] = rlLoadVertexBuffer(NULL, (int)g->instance_bytes[i], 1);
    }
    rlUpdateVertexBuffer(g->instance_vbo[i], data, (int)bytes, 0);
    rlEnableVertexBuffer(g->instance_vbo[i]);
}
static void prop_attributes(U32 offset)
{
    rlSetVertexAttribute(3, 4, RL_FLOAT, 0, sizeof(PropInstance), (int)offset); rlEnableVertexAttribute(3); rlSetVertexAttributeDivisor(3, 1);
    rlSetVertexAttribute(4, 1, RL_FLOAT, 0, sizeof(PropInstance), (int)offset + 16); rlEnableVertexAttribute(4); rlSetVertexAttributeDivisor(4, 1);
    rlSetVertexAttribute(5, 4, RL_UNSIGNED_BYTE, 1, sizeof(PropInstance), (int)offset + 20); rlEnableVertexAttribute(5); rlSetVertexAttributeDivisor(5, 1);
}
static void part_attributes(U32 offset)
{
    U32 i;
    for (i = 0; i < 3u; i++) { rlSetVertexAttribute(3 + i, 4, RL_FLOAT, 0, sizeof(Part), (int)(offset + i * 16u)); rlEnableVertexAttribute(3 + i); rlSetVertexAttributeDivisor(3 + i, 1); }
    for (i = 0; i < 4u; i++) { U32 at = i < 2u ? 6u + i : 8u + i; rlSetVertexAttribute(at, 4, RL_UNSIGNED_BYTE, 1, sizeof(Part), (int)(offset + 48u + i * 4u)); rlEnableVertexAttribute(at); rlSetVertexAttributeDivisor(at, 1); }
}

static void gfx_shades(Gfx *g)      /* also after the code was swapped, so that a changed shader shows */
{
    static const struct { U32 which; const char *const *vs, *const *fs; const char *name; } ALL[] = {
        { SH_TERRAIN, &VS_TERRAIN, &FS_TERRAIN, "terrain" }, { SH_PROP, &VS_PROP, &FS_SOLID, "prop" }, { SH_PART, &VS_PART, &FS_SOLID, "part" }, { SH_SKIN, &VS_SKIN, &FS_SOLID, "skin" }, { SH_LEAF, &VS_LEAF, &FS_LEAF, "leaf" },
        { SH_GRASS, &VS_GRASS, &FS_GRASS, "grass" }, { SH_WATER, &VS_WATER, &FS_WATER, "water" }, { SH_SKY, &VS_SKY, &FS_SKY, "sky" }, { SH_SPRITE, &VS_SPRITE, &FS_SPRITE, "sprite" }, { SH_DECAL, &VS_DECAL, &FS_DECAL, "decal" },
        { SH_SHADOW_TERRAIN, &VS_SHADOW_TERRAIN, &FS_NOTHING, "terrain shadow" }, { SH_SHADOW_PROP, &VS_SHADOW_PROP, &FS_NOTHING, "prop shadow" }, { SH_SHADOW_PART, &VS_SHADOW_PART, &FS_NOTHING, "part shadow" }, { SH_SHADOW_SKIN, &VS_SHADOW_SKIN, &FS_NOTHING, "skin shadow" }, { SH_SHADOW_LEAF, &VS_SHADOW_LEAF, &FS_SHADOW_LEAF, "leaf shadow" },
        { SH_BRIGHT, &VS_SCREEN, &FS_BRIGHT, "bright" }, { SH_BLUR, &VS_SCREEN, &FS_BLUR, "blur" }, { SH_CORNERS, &VS_SCREEN, &FS_CORNERS, "corners" }, { SH_RAYS, &VS_SCREEN, &FS_RAYS, "rays" }, { SH_FINAL, &VS_SCREEN, &FS_FINAL, "final" } }; U32 i;
    for (i = 0; i < SH_COUNT; i++) if (g->shades[i].id) { rlUnloadShaderProgram(g->shades[i].id); g->shades[i].id = 0; }
    for (i = 0; i < COUNT_OF(ALL); i++) shade_make(&g->shades[ALL[i].which], *ALL[i].vs, *ALL[i].fs, ALL[i].name, g->quality);
}
static void gfx_init(Gfx *g)
{
    static const Vert corners[6] = { { .x = -1, .y = -1 }, { .x = 1, .y = -1 }, { .x = 1, .y = 1 }, { .x = -1, .y = -1 }, { .x = 1, .y = 1 }, { .x = -1, .y = 1 } };
    gfx_shades(g); art_open(&g->art, g->quality == 0);
    g->screen = buffer_make(corners, 6);
}
/* The picture setting changes how much the shaders do and how large the pictures are. */
static void gfx_quality(Gfx *g, U32 quality)
{
    if (g->quality == quality) return;
    g->quality = quality; gfx_shades(g); if (g->art.halved != (quality == 0)) art_pictures(&g->art, quality == 0);
}
static void gfx_shadow_size(Gfx *g, U32 size)
{
    if (g->shadow_size == size) return;
    if (g->shadow_fbo) { rlUnloadFramebuffer(g->shadow_fbo); rlUnloadTexture(g->shadow_texture); }
    g->shadow_size = size; g->shadow_turn = 0;
    g->shadow_fbo = rlLoadFramebuffer(); g->shadow_texture = rlLoadTextureDepth((int)size, (int)size, 0);
    glBindTexture(GL_TEXTURE_2D, g->shadow_texture); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); glBindTexture(GL_TEXTURE_2D, 0);
    rlEnableFramebuffer(g->shadow_fbo);
    rlFramebufferAttach(g->shadow_fbo, g->shadow_texture, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    if (!rlFramebufferComplete(g->shadow_fbo)) TraceLog(LOG_WARNING, "no shadow map");
    rlDisableFramebuffer();
}
static RenderTexture2D target_make(U32 w, U32 h, int depth)     /* depth: kept as a texture, for what is drawn over the picture later */
{
    RenderTexture2D t; memset(&t, 0, sizeof t); t.id = rlLoadFramebuffer(); t.texture.id = rlLoadTexture(NULL, (int)w, (int)h, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1); t.texture.width = (int)w; t.texture.height = (int)h; t.texture.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8; t.texture.mipmaps = 1;
    rlFramebufferAttach(t.id, t.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    if (depth) { t.depth.id = rlLoadTextureDepth((int)w, (int)h, 0); t.depth.width = (int)w; t.depth.height = (int)h; rlFramebufferAttach(t.id, t.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0); }
    if (!rlFramebufferComplete(t.id)) TraceLog(LOG_WARNING, "a picture of %ux%u could not be made", w, h);
    rlDisableFramebuffer(); SetTextureFilter(t.texture, TEXTURE_FILTER_BILINEAR); SetTextureWrap(t.texture, TEXTURE_WRAP_CLAMP); return t;
}
static void target_free(RenderTexture2D *t) { if (t->texture.id) rlUnloadTexture(t->texture.id); if (t->depth.id) rlUnloadTexture(t->depth.id); if (t->id) glDeleteFramebuffers(1, &t->id); memset(t, 0, sizeof *t); }
static void gfx_targets(Gfx *g, U32 w, U32 h)
{
    U32 i;
    if (g->scene_w == w && g->scene_h == h) return;
    if (g->scene_w) { target_free(&g->scene); target_free(&g->corners); for (i = 0; i < 4u; i++) target_free(&g->bloom[i]); }
    g->scene_w = w; g->scene_h = h; g->scene = target_make(w, h, 1); g->corners = target_make(maxu(1, w / 2u), maxu(1, h / 2u), 0);
    for (i = 0; i < 4u; i++) { U32 d = i < 2u ? 4u : 16u; g->bloom[i] = target_make(maxu(1, w / d), maxu(1, h / d), 0); }
}
static void screen_draw(Gfx *g) { rlEnableVertexArray(g->screen.vao); rlDrawVertexArray(0, 6); rlDisableVertexArray(); }

/* One full-screen step from a texture into a target. */
static void screen_pass(Gfx *g, U32 which, RenderTexture2D target, U32 source, F32 x, F32 y, F32 z, F32 w)
{
    int slot = 0;
    BeginTextureMode(target);
    rlDisableDepthTest(); rlDisableColorBlend(); rlDisableDepthMask();
    shade_use(g, which); shade_vec4(g, which, UN_A, x, y, z, w); if (which == SH_CORNERS) shade_vec4(g, which, UN_B, 0.25f, 2600.0f, 0, 0); texture_use(2, GL_TEXTURE_2D, g->scene.depth.id, g->shades[which].at[UN_DEPTH]);
    rlActiveTextureSlot(0); rlEnableTexture(source); rlSetUniform(g->shades[which].at[UN_TEXTURE], &slot, RL_SHADER_UNIFORM_INT, 1);
    screen_draw(g);
    rlDisableTexture(); rlDisableShader(); rlEnableColorBlend();
    EndTextureMode();
}

/* ---- matrices ---- */
static M34 m34_one(void) { M34 m = { { 1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0 } }; return m; }
static M34 m34_mul(const M34 *p, const M34 *q)
{
    M34 r; U32 i;
    for (i = 0; i < 3u; i++)
    {
        const F32 *a = p->a + i * 4u;
        r.a[i * 4u] = a[0] * q->a[0] + a[1] * q->a[4] + a[2] * q->a[8];
        r.a[i * 4u + 1u] = a[0] * q->a[1] + a[1] * q->a[5] + a[2] * q->a[9];
        r.a[i * 4u + 2u] = a[0] * q->a[2] + a[1] * q->a[6] + a[2] * q->a[10];
        r.a[i * 4u + 3u] = a[0] * q->a[3] + a[1] * q->a[7] + a[2] * q->a[11] + a[3];
    }
    return r;
}
static M34 m34_move(M34 m, F32 x, F32 y, F32 z)
{
    U32 i;
    for (i = 0; i < 12u; i += 4u) m.a[i + 3u] += m.a[i] * x + m.a[i + 1u] * y + m.a[i + 2u] * z;
    return m;
}
static M34 m34_scale(M34 m, F32 x, F32 y, F32 z) { U32 i; for (i = 0; i < 12u; i += 4u) { m.a[i] *= x; m.a[i + 1u] *= y; m.a[i + 2u] *= z; } return m; }
static M34 m34_turn_x(M34 m, F32 t) { F32 s = sinf(t), c = cosf(t); U32 i; for (i = 0; i < 12u; i += 4u) { F32 y = m.a[i + 1u], z = m.a[i + 2u]; m.a[i + 1u] = y * c + z * s; m.a[i + 2u] = z * c - y * s; } return m; }
static M34 m34_turn_y(M34 m, F32 t) { F32 s = sinf(t), c = cosf(t); U32 i; for (i = 0; i < 12u; i += 4u) { F32 x = m.a[i], z = m.a[i + 2u]; m.a[i] = x * c - z * s; m.a[i + 2u] = z * c + x * s; } return m; }
static M34 m34_turn_z(M34 m, F32 t) { F32 s = sinf(t), c = cosf(t); U32 i; for (i = 0; i < 12u; i += 4u) { F32 x = m.a[i], y = m.a[i + 1u]; m.a[i] = x * c + y * s; m.a[i + 1u] = y * c - x * s; } return m; }
static Vector3 m34_point(const M34 *m, F32 x, F32 y, F32 z)
{
    Vector3 p; const F32 *a = m->a;
    p.x = a[0] * x + a[1] * y + a[2] * z + a[3]; p.y = a[4] * x + a[5] * y + a[6] * z + a[7]; p.z = a[8] * x + a[9] * y + a[10] * z + a[11];
    return p;
}

/* ---- what the camera can see ---- */
static void view_planes(View *v)
{
    const Matrix *m = &v->view; U32 i;
    F32 r[4][4] = { { m->m0, m->m4, m->m8, m->m12 }, { m->m1, m->m5, m->m9, m->m13 }, { m->m2, m->m6, m->m10, m->m14 }, { m->m3, m->m7, m->m11, m->m15 } };
    for (i = 0; i < 6u; i++)
    {
        F32 sign = i & 1u ? -1.0f : 1.0f, length; U32 k;
        for (k = 0; k < 4u; k++) v->planes[i][k] = r[3][k] + sign * r[i / 2u][k];
        length = sqrtf(v->planes[i][0] * v->planes[i][0] + v->planes[i][1] * v->planes[i][1] + v->planes[i][2] * v->planes[i][2]);
        for (k = 0; k < 4u; k++) v->planes[i][k] /= length;
    }
}
static int view_sees(const View *v, F32 x, F32 y, F32 z, F32 radius)
{
    U32 i;
    for (i = 0; i < 5u; i++) if (v->planes[i][0] * x + v->planes[i][1] * y + v->planes[i][2] * z + v->planes[i][3] < -radius) return 0;
    return 1;
}
