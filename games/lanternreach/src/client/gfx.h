/* gfx.h - shaders, vertex buffers and render targets. Everything the world is drawn with:
   vertex-coloured shapes, one sun with a shadow, sixteen lamps, fog, and glow in the alpha channel. */

#if defined(PLATFORM_WEB)
#define GLSL_TOP "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n"
#else
#define GLSL_TOP "#version 330\n"
#endif
#define GL_BYTE_TYPE 0x1400

typedef struct { F32 x, y, z; signed char n[4]; U8 c[4]; } Vert;                 /* 20 bytes */
CHECK_SIZE(vert_is_twenty_bytes, sizeof(Vert) == 20);
/* What vertex alpha says: 128 plain, below it glows, above it sways in the wind. */
#define A_PLAIN 128u
typedef struct { F32 a[12]; } M34;                                               /* rows of a 3x4 matrix */
typedef struct { M34 m; U8 color[4], other[4]; } Part;                           /* 56 bytes: one instance of a shape */
typedef struct { F32 x, y, z, scale, yaw; U8 tint[4]; } PropInstance;            /* 24 bytes */

enum {
    UN_VIEW, UN_SHADOW_MATRIX, UN_EYE, UN_SUN, UN_SUN_COLOR, UN_SKY_COLOR, UN_EARTH_COLOR, UN_FOG_COLOR, UN_FOG, UN_TIME, UN_SHADOW_MAP, UN_LIGHTS, UN_LIGHT_COLORS,
    UN_LIGHT_COUNT, UN_A, UN_B, UN_C, UN_TEXTURE, UN_TEXTURE2, UN_ZENITH, UN_COUNT
};
static const char *const UNIFORM_NAMES[UN_COUNT] = {
    "view", "shadow_matrix", "eye", "sun", "sun_color", "sky_color", "earth_color", "fog_color", "fog", "time", "shadow_map", "lights", "light_colors",
    "light_count", "ua", "ub", "uc", "texture0", "texture1", "zenith_color"
};
typedef struct { U32 id; int at[UN_COUNT]; } Shade;

enum { SH_TERRAIN, SH_PROP, SH_PART, SH_GRASS, SH_WATER, SH_SKY, SH_SPRITE, SH_DECAL, SH_SHADOW_TERRAIN, SH_SHADOW_PROP, SH_SHADOW_PART, SH_BRIGHT, SH_BLUR, SH_FINAL, SH_COUNT };

#define MAX_LAMPS 16

/* ---- GLSL shared by everything lit ---- */
#define GLSL_WORLD \
    "uniform vec3 eye; uniform vec3 sun; uniform vec3 sun_color; uniform vec3 sky_color; uniform vec3 earth_color; uniform vec3 fog_color; uniform vec3 zenith_color;\n" \
    "uniform vec4 fog; uniform float time; uniform sampler2D shadow_map; uniform mat4 shadow_matrix; uniform vec4 lights[16]; uniform vec4 light_colors[16]; uniform int light_count;\n" \
    "float hash21(vec2 p) { p = fract(p * vec2(0.1031, 0.1030)); p += dot(p, p.yx + 33.33); return fract((p.x + p.y) * p.x); }\n" \
    "float noise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(hash21(i), hash21(i + vec2(1, 0)), f.x), mix(hash21(i + vec2(0, 1)), hash21(i + vec2(1, 1)), f.x), f.y); }\n" \
    "float shade_at(vec3 p, float slope) {\n" \
    "  vec4 q = shadow_matrix * vec4(p, 1.0); vec3 s = q.xyz * 0.5 + 0.5;\n" \
    "  if (s.x < 0.01 || s.x > 0.99 || s.y < 0.01 || s.y > 0.99 || s.z > 0.999) return 1.0;\n" \
    "  float bias = 0.0011 + 0.0022 * (1.0 - clamp(slope, 0.0, 1.0)), lit = 0.0; vec2 t = 1.0 / vec2(textureSize(shadow_map, 0));\n" \
    "  for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) lit += texture(shadow_map, s.xy + vec2(x, y) * t * 1.2).r + bias < s.z ? 0.0 : 1.0;\n" \
    "  vec2 edge = smoothstep(0.38, 0.49, abs(s.xy - 0.5)); return mix(lit / 9.0, 1.0, max(edge.x, edge.y)); }\n" \
    "vec3 light_up(vec3 albedo, vec3 n, vec3 p, float shine) {\n" \
    "  float d = dot(n, sun); float shadow = d > -0.1 ? shade_at(p + n * 0.06, d) : 0.0; vec3 v = normalize(eye - p);\n" \
    "  vec3 l = mix(earth_color, sky_color, n.y * 0.5 + 0.5) + sun_color * clamp(d * 0.9 + 0.1, 0.0, 1.0) * shadow;\n" \
    "  vec3 gloss = sun_color * pow(max(dot(n, normalize(sun + v)), 0.0), 40.0) * shadow * shine;\n" \
    "  vec3 lamps = vec3(0.0); for (int i = 0; i < light_count; i++) { vec3 to = lights[i].xyz - p; float r = length(to), f = clamp(1.0 - r / lights[i].w, 0.0, 1.0); lamps += light_colors[i].rgb * f * f * (0.35 + 0.65 * clamp(dot(n, to / max(r, 0.01)), 0.0, 1.0)); } l += lamps / (1.0 + 0.45 * max(lamps.r, max(lamps.g, lamps.b)));\n" \
    "  float rim = pow(1.0 - clamp(dot(n, v), 0.0, 1.0), 3.0); return albedo * l + gloss + rim * sky_color * 0.18 * (0.4 + albedo); }\n" \
    "vec3 far_away(vec3 c, vec3 p) {\n" \
    "  vec3 to = p - eye; float d = length(to); vec3 dir = to / max(d, 0.001);\n" \
    "  float low = exp(-max(p.y, 0.0) * fog.y), f = 1.0 - exp(-pow(d * fog.x, 1.5)); f = max(f, (1.0 - exp(-d * fog.z)) * low);\n" \
    "  vec3 tint = mix(fog_color, fog_color * 0.55 + sun_color * 0.45, pow(clamp(dot(dir, sun), 0.0, 1.0), 6.0) * 0.6); tint = mix(tint, zenith_color, clamp(dir.y * 1.2, 0.0, 0.6));\n" \
    "  return mix(c, tint, clamp(f, 0.0, 1.0)); }\n" \
    "vec3 develop(vec3 c) { c *= 0.66; return clamp((c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0); }\n"

#define GLSL_SWAY \
    "vec3 sway(vec3 p, float a, float time) { float s = max(a - 0.502, 0.0) * 2.0; float w = sin(time * 1.3 + p.x * 0.21 + p.z * 0.17) * 0.6 + sin(time * 2.9 + p.x * 0.7 - p.z * 0.4) * 0.25 + 0.3; return p + vec3(w * s * 0.55, 0.0, w * s * 0.3); }\n"

static const char *VS_TERRAIN = GLSL_TOP
    "layout(location=0) in vec3 at; layout(location=1) in vec4 normal; layout(location=2) in vec4 color; uniform mat4 view; out vec3 p; out vec3 n; out vec4 c; out float hot;\n"
    "void main() { p = at; n = normal.xyz; hot = normal.w; c = color; gl_Position = view * vec4(p, 1.0); }\n";
static const char *FS_TERRAIN = GLSL_TOP
    "in vec3 p; in vec3 n; in vec4 c; in float hot; out vec4 result; uniform vec4 ua;\n" GLSL_WORLD
    "void main() { vec3 m = normalize(n); float broad = noise(p.xz * 0.11), mid = noise(p.xz * 0.6 + 7.0), fine = noise(p.xz * 3.1), d = length(p - eye);\n"
    /* a wall of a descent that stands right before the eye dissolves in a grain */
    "  if (ua.x > 0.5 && d < 2.6 && abs(m.y) < 0.7) { vec2 g = floor(mod(gl_FragCoord.xy, 4.0)); if (smoothstep(0.7, 2.6, d) < 0.06 + 0.94 * fract((g.x * 5.0 + g.y * 3.0 + g.x * g.y * 7.0 + 0.5) / 16.0)) discard; }\n"
    "  vec3 a = c.rgb * (0.80 + 0.22 * broad + 0.16 * mid + 0.16 * mix(fine, 0.5, clamp(d / 90.0, 0.0, 1.0)));\n"
    "  float road = smoothstep(0.42, 0.62, c.a + (mid - 0.5) * 0.35 + (fine - 0.5) * 0.12);\n"
    "  vec2 cell = p.xz * vec2(0.95, 1.5) + vec2(noise(p.xz * 0.9), noise(p.zx * 0.9)) * 0.45; cell.x += floor(cell.y) * 0.47 + 0.25 * hash21(vec2(floor(cell.y), 3.0)); vec2 k = abs(fract(cell) - 0.5); k = max(k - 0.34, 0.0) / vec2(1.0, 0.72); float tone = hash21(floor(cell)); float stone = (1.0 - smoothstep(0.075, 0.155, length(k) + (fine - 0.5) * 0.03)) * (0.72 + 0.5 * tone);\n"
    "  vec3 path = mix(vec3(0.27, 0.24, 0.20), mix(vec3(0.60, 0.54, 0.47), vec3(0.52, 0.53, 0.57), fract(tone * 7.0)), stone) * (0.82 + 0.3 * fine) * mix(vec3(1.0), c.rgb * 2.2, ua.x); a = mix(a, path, road);\n"
    "  float salt = smoothstep(0.60, 0.72, min(c.r, min(c.g, c.b))) * (1.0 - road) * (1.0 - ua.x) * clamp(1.2 - d / 110.0, 0.0, 1.0); if (salt > 0.01) { vec2 w = p.xz * 0.34 + (vec2(mid, broad) - 0.5) * 0.5, i = floor(w), near = vec2(9.0); for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { vec2 g = i + vec2(x, y); float e = length(g + 0.15 + 0.7 * vec2(hash21(g), hash21(g + 31.7)) - w); if (e < near.x) near = vec2(e, near.x); else near.y = min(near.y, e); } float ridge = 1.0 - smoothstep(0.0, 0.09, near.y - near.x); a *= 1.0 - 0.10 * salt * smoothstep(0.05, 0.5, near.x) ; a = mix(a, a * vec3(0.62, 0.72, 0.78), 0.75 * salt * ridge); }\n"
    "  float steep = 1.0 - smoothstep(0.66, 0.82, m.y + (mid - 0.5) * 0.12); float strata = noise(vec2(p.y * 1.6 + broad * 3.0, (p.x + p.z) * 0.06));\n"
    "  vec3 rock = mix(vec3(0.34, 0.32, 0.34), vec3(0.52, 0.48, 0.45), strata) * mix(vec3(0.55 + 0.75 * dot(c.rgb, vec3(0.5)) + 0.25 * fine), c.rgb * (2.2 + 0.5 * fine), ua.x); a = mix(a, rock, steep);\n"
    "  if (ua.y > 0.0 && steep > 0.5) { vec2 w = vec2(abs(n.x) > abs(n.z) ? p.z : p.x, p.y) / vec2(1.05, 0.5) + (vec2(fine, mid) - 0.5) * 0.10; w.x += floor(w.y) * 0.5 + 0.2 * hash21(vec2(floor(w.y), 9.0)); vec2 e = abs(fract(w) - 0.5); float gap = max(smoothstep(0.455, 0.49, e.x), smoothstep(0.41, 0.47, e.y)); float t = hash21(floor(w)); float lip = smoothstep(0.30, 0.45, fract(w.y) - 0.5);\n"
    "    a *= mix(1.0, (0.72 + 0.55 * t) * (1.0 - 0.62 * gap) + 0.16 * lip * (1.0 - gap), ua.y); }\n"
    "  float bump = noise(p.xz * 2.2) - noise(p.xz * 2.2 + vec2(0.35, 0.2)); m = normalize(m + vec3(bump, 0.0, bump) * 0.28 * clamp(1.0 - d / 70.0, 0.0, 1.0));\n"
    /* the mountain still glows in its cracks: the seams between cells, in patches, breathing */
    "  float glow = 0.0; vec3 o; if (hot > 0.05) { vec2 w = p.xz * 0.17 + (vec2(mid, noise(p.zx * 0.6)) - 0.5) * 0.55 + (fine - 0.5) * 0.06, i = floor(w), near = vec2(9.0); for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { vec2 g = i + vec2(x, y); float e = length(g + 0.15 + 0.7 * vec2(hash21(g), hash21(g + 17.3)) - w); if (e < near.x) near = vec2(e, near.x); else near.y = min(near.y, e); }\n"
    "    float gap = near.y - near.x, patch_ = smoothstep(0.54, 0.74, noise(p.xz * 0.028 + 5.0)) * hot * (1.0 - road) * (1.0 - steep * 0.7), far = clamp(d / 160.0, 0.0, 1.0); float seam = (1.0 - smoothstep(0.012, 0.060 + 0.08 * far, gap)) * patch_, crust = (1.0 - smoothstep(0.05, 0.32, gap)) * patch_;\n"
    "    a *= 1.0 - 0.55 * crust; glow = seam * (0.72 + 0.28 * sin(time * 0.7 + p.x * 0.13 + p.z * 0.09)); }\n"
    "  float pool = fog.w * (1.0 - steep) * smoothstep(0.35, 0.75, mid + 0.25 * road); a *= 1.0 - fog.w * 0.30; o = light_up(a, m, p, 0.02 + 0.10 * fog.w); if (pool > 0.01) { vec3 v = normalize(eye - p); o = mix(o, mix(fog_color, zenith_color, 0.4) * 0.9, pool * (0.10 + 0.55 * pow(1.0 - clamp(v.y, 0.0, 1.0), 3.0))); }\n"
    "  o += vec3(2.4, 0.50, 0.08) * glow + vec3(0.9, 0.62, 0.06) * glow * glow; result = vec4(develop(far_away(o, p)), glow * 0.75 * exp(-d * fog.x)); }\n";

static const char *VS_PROP = GLSL_TOP
    "layout(location=0) in vec3 at; layout(location=1) in vec3 normal; layout(location=2) in vec4 color; layout(location=3) in vec4 place; layout(location=4) in float yaw; layout(location=5) in vec4 tint;\n"
    "uniform mat4 view; uniform float time; out vec3 p; out vec3 n; out vec4 c;\n" GLSL_SWAY
    "void main() { float s = sin(yaw), k = cos(yaw); vec3 q = at * place.w; p = vec3(q.x * k + q.z * s, q.y, -q.x * s + q.z * k) + place.xyz; n = vec3(normal.x * k + normal.z * s, normal.y, -normal.x * s + normal.z * k);\n"
    "  p = sway(p, color.a, time); c = vec4(color.rgb * tint.rgb * 2.0, max(0.502 - color.a, 0.0) * 2.0 * tint.a); gl_Position = view * vec4(p, 1.0); }\n";
/* What stands between the eye and the hero (ua) dissolves in a grain, so that neither a wood nor a giant is a wall */
#define GLSL_ASIDE "void stand_aside(vec3 p, float least) { vec3 to = ua.xyz - eye, q = p - eye; float t = dot(q, to) / dot(to, to); if (t < 0.93) { vec3 off = q - to * clamp(t, 0.0, 1.0); float r = length(off * vec3(1.0, 0.55, 1.0)), seen = max(smoothstep(0.35 + 0.5 * t, 0.9 + 0.9 * t, r) , 0.0) * smoothstep(0.7, 2.6, length(q)); vec2 d = floor(mod(gl_FragCoord.xy, 4.0)); float grain = fract((d.x * 5.0 + d.y * 3.0 + d.x * d.y * 7.0 + 0.5) / 16.0); seen = max(seen, least); if (seen < 0.06 + 0.93 * grain) discard; } }\n"
static const char *FS_PROP = GLSL_TOP
    "in vec3 p; in vec3 n; in vec4 c; out vec4 result; uniform vec4 ua;\n" GLSL_WORLD GLSL_ASIDE
    "void main() { if (ua.w > 0.5) stand_aside(p, 0.0);\n"
    "  vec3 m = normalize(n); if (!gl_FrontFacing) m = -m; float g = c.a; vec3 a = c.rgb * (0.93 + 0.14 * noise(p.xz * 2.0 + p.y * 2.3)); vec3 o = light_up(a, m, p, 0.06) * (1.0 - g) + c.rgb * g * 1.9;\n"
    "  result = vec4(develop(far_away(o, p)), g * 0.85 * exp(-length(p - eye) * fog.x * 0.8)); }\n";

/* A part: any shape with its own matrix. color.a: glow; other.x: shine, other.y: fade toward white (hurt), other.z: rim of light, other.w: dissolves before the hero */
static const char *VS_PART = GLSL_TOP
    "layout(location=0) in vec3 at; layout(location=1) in vec3 normal; layout(location=2) in vec4 color; layout(location=3) in vec4 r0; layout(location=4) in vec4 r1; layout(location=5) in vec4 r2; layout(location=6) in vec4 tint; layout(location=7) in vec4 other;\n"
    "uniform mat4 view; out vec3 p; out vec3 n; out vec4 c; out vec4 o;\n"
    "void main() { vec4 q = vec4(at, 1.0); p = vec3(dot(r0, q), dot(r1, q), dot(r2, q));\n"
    "  vec3 a = cross(r1.xyz, r2.xyz), b = cross(r2.xyz, r0.xyz), d = cross(r0.xyz, r1.xyz); n = vec3(dot(a, normal), dot(b, normal), dot(d, normal));\n"
    "  if (dot(r0.xyz, a) < 0.0) n = -n; c = color.a < 0.25 ? vec4(color.rgb, 0.0) : vec4(color.rgb * tint.rgb * 2.0, tint.a); o = other; gl_Position = view * vec4(p, 1.0); }\n";
static const char *FS_PART = GLSL_TOP
    "in vec3 p; in vec3 n; in vec4 c; in vec4 o; out vec4 result; uniform vec4 ua;\n" GLSL_WORLD GLSL_ASIDE
    "void main() { if (o.w > 0.5) stand_aside(p, 0.3); vec3 m = normalize(n); if (!gl_FrontFacing) m = -m; float g = c.a; vec3 v = normalize(eye - p); vec3 r = light_up(c.rgb, m, p, o.x * 1.4) * (1.0 - g) + c.rgb * g * 1.8;\n"
    "  float rim = pow(1.0 - clamp(dot(m, v), 0.0, 1.0), 2.2); r += rim * (0.22 * sky_color + o.z * vec3(1.6, 1.1, 0.5)); r = mix(r, vec3(1.6), o.y * 0.7);\n"
    "  result = vec4(develop(far_away(r, p)), min(g * 0.8 + o.z * rim * 0.4, 1.0) * exp(-length(p - eye) * fog.x)); }\n";

static const char *VS_GRASS = GLSL_TOP
    "layout(location=0) in vec3 at; layout(location=1) in vec3 normal; layout(location=2) in vec4 color; layout(location=3) in vec4 place; layout(location=4) in float yaw; layout(location=5) in vec4 tint;\n"
    "uniform mat4 view; uniform float time; uniform vec4 ua; uniform vec3 eye; out vec3 p; out vec4 c;\n"
    "void main() { float s = sin(yaw), k = cos(yaw), grow = clamp((ua.w - distance(place.xyz, ua.xyz)) / 9.0, 0.0, 1.0); vec3 q = at * place.w * mix(0.3, 1.0, smoothstep(1.2, 5.5, distance(place.xz, eye.xz))) * vec3(1.0, grow, 1.0); p = vec3(q.x * k + q.z * s, q.y, -q.x * s + q.z * k) + place.xyz;\n"
    "  float w = sin(time * 1.6 + p.x * 0.35 + p.z * 0.2) * 0.5 + sin(time * 3.7 + p.x * 1.1) * 0.2 + 0.25; p.xz += vec2(w * 0.32, w * 0.16) * at.y * at.y; vec2 off = p.xz - ua.xz; float push = clamp(1.0 - length(off) / 1.1, 0.0, 1.0); p.xz += normalize(off + 0.001) * push * at.y * 0.7;\n"
    "  c = vec4(color.rgb * tint.rgb * 2.0, at.y); gl_Position = view * vec4(p, 1.0); }\n";
static const char *FS_GRASS = GLSL_TOP
    "in vec3 p; in vec4 c; out vec4 result;\n" GLSL_WORLD
    "void main() { vec3 a = c.rgb * (0.55 + 0.6 * c.a); vec3 o = light_up(a, normalize(vec3(0.05, 1.0, 0.05)), p, 0.0); result = vec4(develop(far_away(o, p)), 0.0); }\n";

static const char *VS_WATER = GLSL_TOP
    "layout(location=0) in vec3 at; layout(location=1) in vec3 normal; layout(location=2) in vec4 color; uniform mat4 view; uniform float time; out vec3 p; out float deep;\n"
    "void main() { p = at; p.y += sin(time * 0.9 + p.x * 0.18) * 0.05 + sin(time * 1.3 + p.z * 0.23) * 0.05; deep = color.r; gl_Position = view * vec4(p, 1.0); }\n";
static const char *FS_WATER = GLSL_TOP
    "in vec3 p; in float deep; out vec4 result; uniform vec4 ua;\n" GLSL_WORLD
    "void main() { vec2 u = p.xz; float t = time; float a = noise(u * 0.55 + vec2(t * 0.35, t * 0.2)) + 0.6 * noise(u * 1.3 - vec2(t * 0.4, -t * 0.3)), b = noise(u * 0.55 + vec2(0.4 + t * 0.35, t * 0.2)) + 0.6 * noise(u * 1.3 + vec2(0.35, 0.0) - vec2(t * 0.4, -t * 0.3)), c = noise(u * 0.55 + vec2(t * 0.35, 0.4 + t * 0.2)) + 0.6 * noise(u * 1.3 + vec2(0.0, 0.35) - vec2(t * 0.4, -t * 0.3));\n"
    "  float d = length(p - eye), soft = clamp(1.0 - d / 260.0, 0.08, 1.0); vec3 n = normalize(vec3((a - b) * 0.55 * soft, 1.0, (a - c) * 0.55 * soft)), v = normalize(eye - p), r = reflect(-v, n);\n"
    "  float f = 0.05 + 0.95 * pow(1.0 - max(dot(n, v), 0.0), 4.0); vec3 sky = mix(fog_color, zenith_color, clamp(r.y * 1.6, 0.0, 1.0)); vec3 body = mix(ua.rgb * 1.7, ua.rgb * 0.55, smoothstep(0.02, 0.45, deep)) * (sky_color + sun_color * 0.5 * max(sun.y, 0.0));\n"
    "  vec3 o = mix(body, sky, f) + sun_color * pow(max(dot(r, sun), 0.0), 420.0) * 2.4 * smoothstep(0.42, 0.8, noise(u * 5.3 + vec2(t * 0.9, -t * 0.7)) * 0.6 + noise(u * 11.0 - vec2(t * 0.8, t * 0.6)) * 0.4); for (int i = 0; i < light_count; i++) { vec3 to = lights[i].xyz - p; float q = length(to); o += light_colors[i].rgb * pow(max(dot(r, to / q), 0.0), 60.0) * clamp(1.0 - q / (lights[i].w * 2.5), 0.0, 1.0) * 1.2; }\n"
    "  float edge = 1.0 - smoothstep(0.0, 0.085, deep + (noise(u * 1.7 + t * 0.25) - 0.5) * 0.06); float wave = smoothstep(0.55, 0.9, sin(deep * 95.0 - t * 1.5 + noise(u * 0.4) * 5.0)) * (1.0 - smoothstep(0.04, 0.2, deep)); o += (sky_color + sun_color * 0.6) * max(edge * 0.55, wave * 0.28);\n"
    "  o = mix(far_away(o, p), fog_color, smoothstep(300.0, 1500.0, d)); float seen = mix(0.55, 0.94, smoothstep(0.0, 0.3, deep)); result = vec4(develop(o), max(seen, f)); }\n";

static const char *VS_SKY = GLSL_TOP "layout(location=0) in vec3 at; out vec2 q; void main() { q = at.xy; gl_Position = vec4(at.xy, 0.9999, 1.0); }\n";
static const char *FS_SKY = GLSL_TOP
    "in vec2 q; out vec4 result; uniform mat4 view; uniform vec4 ua; uniform vec4 ub; uniform vec4 uc;\n" GLSL_WORLD
    /* ua: right and width, ub: up and height, uc: forward and how much night */
    "float cloud(vec2 p) { return noise(p) * 0.5 + noise(p * 2.1 + 3.0) * 0.27 + noise(p * 4.3 + 9.0) * 0.15 + noise(p * 8.7) * 0.08; }\n"
    "void main() { vec3 d = normalize(uc.xyz + ua.xyz * q.x * ua.w + ub.xyz * q.y * ub.w); float h = max(d.y, 0.0);\n"
    "  vec3 c = mix(fog_color, zenith_color, pow(clamp(h * 1.25, 0.0, 1.0), 0.62)); float s = max(dot(d, sun), 0.0); float glow = 0.0; vec3 disc = sun_color;\n"
    "  c = mix(c, fog_color * 0.55 + sun_color * 0.45, pow(s, 7.0) * 0.55 * (1.0 - h)); float size = mix(0.9994, 0.99925, uc.w); float body = smoothstep(size, size + 0.0004, s); c += disc * (pow(s, 380.0) * 0.45 + body * 2.0); glow = body * 0.8 + pow(s, 200.0) * 0.25;\n"
    "  if (uc.w > 0.02 && d.y > 0.0) { vec3 a = abs(d); vec2 g = d.xz / (0.25 + d.y) * 64.0; vec2 id = floor(g); float r = hash21(id); vec2 o = fract(g) - 0.5 - (vec2(hash21(id + 7.0), hash21(id + 13.0)) - 0.5) * 0.6; float star = smoothstep(0.10 * r, 0.0, length(o)) * step(0.80, r) * (0.6 + 0.4 * sin(time * 2.0 + r * 90.0)); c += vec3(0.8, 0.88, 1.0) * star * uc.w * smoothstep(0.02, 0.25, d.y);\n"
    "    float band = exp(-pow(dot(d, normalize(vec3(0.6, 0.25, -0.5))) * 3.2, 2.0)); c += vec3(0.16, 0.20, 0.34) * band * uc.w * noise(d.xz * 7.0 + d.y * 4.0) * 0.5; }\n"
    "  if (d.y > 0.015) { vec2 p = d.xz / (d.y + 0.12) * 1.15 + vec2(time * 0.006, time * 0.003); float k = smoothstep(0.50 - 0.42 * fog.w, 0.78 - 0.36 * fog.w, cloud(p)); float thick = smoothstep(0.5, 0.95, cloud(p + sun.xz * 0.12)); vec3 light = mix(sky_color * 0.9 + sun_color * 0.55, fog_color * 0.75, thick); c = mix(c, light, k * 0.75 * smoothstep(0.015, 0.2, d.y)); glow *= 1.0 - k; }\n"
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
static const char *VS_SHADOW_PART = GLSL_TOP
    "layout(location=0) in vec3 at; layout(location=3) in vec4 r0; layout(location=4) in vec4 r1; layout(location=5) in vec4 r2; uniform mat4 view; void main() { vec4 q = vec4(at, 1.0); gl_Position = view * vec4(dot(r0, q), dot(r1, q), dot(r2, q), 1.0); }\n";
static const char *FS_NOTHING = GLSL_TOP "out vec4 result; void main() { result = vec4(1.0); }\n";

static const char *VS_SCREEN = GLSL_TOP "layout(location=0) in vec3 at; out vec2 uv; void main() { uv = at.xy * 0.5 + 0.5; gl_Position = vec4(at.xy, 0.0, 1.0); }\n";
static const char *FS_BRIGHT = GLSL_TOP
    "in vec2 uv; out vec4 result; uniform sampler2D texture0; uniform vec4 ua; void main() { vec3 s = vec3(0.0); for (int i = 0; i < 4; i++) { vec4 c = texture(texture0, uv + (vec2(i & 1, i >> 1) - 0.5) * ua.xy); float l = max(c.r, max(c.g, c.b)); s += c.rgb * (min(c.a, 0.8) + max(l - 0.90, 0.0) * 1.2); } s *= 0.25; result = vec4(s / (1.0 + 0.35 * max(s.r, max(s.g, s.b))), 1.0); }\n";
static const char *FS_BLUR = GLSL_TOP
    "in vec2 uv; out vec4 result; uniform sampler2D texture0; uniform vec4 ua; void main() { vec3 s = texture(texture0, uv).rgb * 0.227; s += (texture(texture0, uv + ua.xy * 1.385).rgb + texture(texture0, uv - ua.xy * 1.385).rgb) * 0.316; s += (texture(texture0, uv + ua.xy * 3.23).rgb + texture(texture0, uv - ua.xy * 3.23).rgb) * 0.0703; result = vec4(s, 1.0); }\n";
/* ua: texel, bloom, saturation. ub: hurt, hush, dark edges, grain */
static const char *FS_FINAL = GLSL_TOP
    "in vec2 uv; out vec4 result; uniform sampler2D texture0; uniform sampler2D texture1; uniform vec4 ua; uniform vec4 ub; uniform vec4 uc; uniform float time;\n"
    "float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }\n"
    "vec3 smoothed(vec2 u) { vec2 t = ua.xy; vec3 m = texture(texture0, u).rgb; float a = luma(texture(texture0, u + vec2(-t.x, -t.y)).rgb), b = luma(texture(texture0, u + vec2(t.x, -t.y)).rgb), c = luma(texture(texture0, u + vec2(-t.x, t.y)).rgb), d = luma(texture(texture0, u + t).rgb), e = luma(m);\n"
    "  float lo = min(e, min(min(a, b), min(c, d))), hi = max(e, max(max(a, b), max(c, d))); if (hi - lo < max(0.04, hi * 0.11)) return m; vec2 dir = vec2(-((a + b) - (c + d)), (a + c) - (b + d)); float r = max((a + b + c + d) * 0.03, 0.008), k = 1.0 / (min(abs(dir.x), abs(dir.y)) + r); dir = clamp(dir * k, -8.0, 8.0) * t;\n"
    "  vec3 p = 0.5 * (texture(texture0, u + dir * (1.0 / 3.0 - 0.5)).rgb + texture(texture0, u + dir * (2.0 / 3.0 - 0.5)).rgb), q = p * 0.5 + 0.25 * (texture(texture0, u - dir * 0.5).rgb + texture(texture0, u + dir * 0.5).rgb); float l = luma(q); return l < lo || l > hi ? p : q; }\n"
    "void main() { vec3 c = smoothed(uv); vec3 halo = min(texture(texture1, uv).rgb * ua.z, vec3(0.9)); c = c + halo * (1.0 - clamp(c, 0.0, 1.0) * 0.85); float l = luma(c); c = mix(vec3(l), c, ua.w * (1.0 - ub.y * 0.25)); vec2 q = uv - 0.5; float edge = dot(q, q); c *= 1.0 - edge * ub.z; c = mix(c, vec3(0.7, 0.06, 0.04), clamp(edge * 2.2 - 0.25, 0.0, 1.0) * ub.x); c = mix(c, uc.rgb, uc.w); c += (fract(sin(dot(uv + time * 0.001, vec2(12.9898, 78.233))) * 43758.5453) - 0.5) * 0.012; result = vec4(c, 1.0); }\n";

static void shade_make(Shade *s, const char *vs, const char *fs, const char *name)
{
    U32 i, v = rlLoadShader(vs, RL_VERTEX_SHADER), f = rlLoadShader(fs, RL_FRAGMENT_SHADER);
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
typedef struct { U32 vao, vbo, first[96], count[96]; } Shapes;

typedef struct {
    Shade shades[SH_COUNT];
    U32 shadow_fbo, shadow_texture, shadow_size;
    RenderTexture2D scene, bloom[4]; U32 scene_w, scene_h;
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

static void shade_use(Gfx *g, U32 which)
{
    const Shade *s = &g->shades[which]; const View *v = &g->v; int slot = 7, count = (int)v->lamp_count;
    const int *at = s->at;
    rlEnableShader(s->id);
    if (at[UN_VIEW] >= 0) rlSetUniformMatrix(at[UN_VIEW], which >= SH_SHADOW_TERRAIN && which <= SH_SHADOW_PART ? v->shadow_matrix : v->view);
    if (at[UN_TIME] >= 0) rlSetUniform(at[UN_TIME], &v->time, RL_SHADER_UNIFORM_FLOAT, 1);
    if (at[UN_FOG] >= 0) rlSetUniform(at[UN_FOG], v->fog, RL_SHADER_UNIFORM_VEC4, 1);
    if (at[UN_EYE] >= 0) rlSetUniform(at[UN_EYE], &v->eye, RL_SHADER_UNIFORM_VEC3, 1);
    if (at[UN_SUN] < 0) return;
    rlSetUniform(at[UN_SUN], v->sun, RL_SHADER_UNIFORM_VEC3, 1); rlSetUniform(at[UN_SUN_COLOR], v->sun_color, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(at[UN_SKY_COLOR], v->sky_color, RL_SHADER_UNIFORM_VEC3, 1); rlSetUniform(at[UN_EARTH_COLOR], v->earth_color, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(at[UN_FOG_COLOR], v->fog_color, RL_SHADER_UNIFORM_VEC3, 1); rlSetUniform(at[UN_ZENITH], v->zenith, RL_SHADER_UNIFORM_VEC3, 1);
    if (at[UN_SHADOW_MAP] >= 0)
    {
        rlSetUniformMatrix(at[UN_SHADOW_MATRIX], v->shadow_matrix);
        rlActiveTextureSlot(slot); rlEnableTexture(g->shadow_texture); rlSetUniform(at[UN_SHADOW_MAP], &slot, RL_SHADER_UNIFORM_INT, 1); rlActiveTextureSlot(0);
    }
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
    for (i = 0; i < 2u; i++) { rlSetVertexAttribute(6 + i, 4, RL_UNSIGNED_BYTE, 1, sizeof(Part), (int)(offset + 48u + i * 4u)); rlEnableVertexAttribute(6 + i); rlSetVertexAttributeDivisor(6 + i, 1); }
}

static void gfx_shades(Gfx *g)      /* also after the code was swapped, so that a changed shader shows */
{
    U32 i; for (i = 0; i < SH_COUNT; i++) if (g->shades[i].id) { rlUnloadShaderProgram(g->shades[i].id); g->shades[i].id = 0; }
    shade_make(&g->shades[SH_TERRAIN], VS_TERRAIN, FS_TERRAIN, "terrain"); shade_make(&g->shades[SH_PROP], VS_PROP, FS_PROP, "prop"); shade_make(&g->shades[SH_PART], VS_PART, FS_PART, "part");
    shade_make(&g->shades[SH_GRASS], VS_GRASS, FS_GRASS, "grass"); shade_make(&g->shades[SH_WATER], VS_WATER, FS_WATER, "water"); shade_make(&g->shades[SH_SKY], VS_SKY, FS_SKY, "sky");
    shade_make(&g->shades[SH_SPRITE], VS_SPRITE, FS_SPRITE, "sprite"); shade_make(&g->shades[SH_DECAL], VS_DECAL, FS_DECAL, "decal");
    shade_make(&g->shades[SH_SHADOW_TERRAIN], VS_SHADOW_TERRAIN, FS_NOTHING, "terrain shadow"); shade_make(&g->shades[SH_SHADOW_PROP], VS_SHADOW_PROP, FS_NOTHING, "prop shadow"); shade_make(&g->shades[SH_SHADOW_PART], VS_SHADOW_PART, FS_NOTHING, "part shadow");
    shade_make(&g->shades[SH_BRIGHT], VS_SCREEN, FS_BRIGHT, "bright"); shade_make(&g->shades[SH_BLUR], VS_SCREEN, FS_BLUR, "blur"); shade_make(&g->shades[SH_FINAL], VS_SCREEN, FS_FINAL, "final");
}
static void gfx_init(Gfx *g)
{
    static const Vert corners[6] = { { -1, -1, 0, { 0 }, { 0 } }, { 1, -1, 0, { 0 }, { 0 } }, { 1, 1, 0, { 0 }, { 0 } }, { -1, -1, 0, { 0 }, { 0 } }, { 1, 1, 0, { 0 }, { 0 } }, { -1, 1, 0, { 0 }, { 0 } } };
    gfx_shades(g);
    g->screen = buffer_make(corners, 6);
}
static void gfx_shadow_size(Gfx *g, U32 size)
{
    if (g->shadow_size == size) return;
    if (g->shadow_fbo) { rlUnloadFramebuffer(g->shadow_fbo); rlUnloadTexture(g->shadow_texture); }
    g->shadow_size = size;
    g->shadow_fbo = rlLoadFramebuffer(); g->shadow_texture = rlLoadTextureDepth((int)size, (int)size, 0);
    rlEnableFramebuffer(g->shadow_fbo);
    rlFramebufferAttach(g->shadow_fbo, g->shadow_texture, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    if (!rlFramebufferComplete(g->shadow_fbo)) TraceLog(LOG_WARNING, "no shadow map");
    rlDisableFramebuffer();
}
static void gfx_targets(Gfx *g, U32 w, U32 h)
{
    U32 i;
    if (g->scene_w == w && g->scene_h == h) return;
    if (g->scene_w) { UnloadRenderTexture(g->scene); for (i = 0; i < 4u; i++) UnloadRenderTexture(g->bloom[i]); }
    g->scene_w = w; g->scene_h = h;
    g->scene = LoadRenderTexture((int)w, (int)h); SetTextureFilter(g->scene.texture, TEXTURE_FILTER_BILINEAR); SetTextureWrap(g->scene.texture, TEXTURE_WRAP_CLAMP);
    for (i = 0; i < 4u; i++) { U32 d = i < 2u ? 4u : 16u; g->bloom[i] = LoadRenderTexture((int)maxu(1, w / d), (int)maxu(1, h / d)); SetTextureFilter(g->bloom[i].texture, TEXTURE_FILTER_BILINEAR); SetTextureWrap(g->bloom[i].texture, TEXTURE_WRAP_CLAMP); }
}
static void screen_draw(Gfx *g) { rlEnableVertexArray(g->screen.vao); rlDrawVertexArray(0, 6); rlDisableVertexArray(); }

/* One full-screen step from a texture into a target. */
static void screen_pass(Gfx *g, U32 which, RenderTexture2D target, U32 source, F32 x, F32 y)
{
    int slot = 0;
    BeginTextureMode(target);
    rlDisableDepthTest(); rlDisableColorBlend(); rlDisableDepthMask();
    shade_use(g, which); shade_vec4(g, which, UN_A, x, y, 0, 0);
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
