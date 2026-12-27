/* shaders.h - all of Tollmere's GLSL. One source for desktop (GL 3.3) and browsers (WebGL 2). */
#ifndef TOLLMERE_SHADERS_H
#define TOLLMERE_SHADERS_H

#if defined(PLATFORM_WEB)
#define GLSL "#version 300 es\nprecision highp float;\nprecision highp int;\n"
#else
#define GLSL "#version 330\n"
#endif

/* Vertex: color.a is baked occlusion; texcoord is (sway, material).
   Materials: 0 plain, 1 metal, 2 glowing, 3 glass, 4 cloth in the keeper's colour. */
static const char world_vs[] = GLSL
"in vec3 vertexPosition; in vec2 vertexTexCoord; in vec3 vertexNormal; in vec4 vertexColor;\n"
"uniform mat4 matModel; uniform mat4 viewProjection; uniform float mirror; uniform float time;\n"
"out vec3 at; out vec3 normal; out vec4 color; out vec2 kind;\n"
"void main() {\n"
"  vec4 w = matModel * vec4(vertexPosition, 1.0);\n"
"  float s = vertexTexCoord.x;\n"
"  w.x += s * (sin(time*1.3 + w.x*0.7 + w.z*0.9)*0.055 + sin(time*2.9 + w.z*2.3)*0.02);\n"
"  w.z += s * cos(time*1.1 + w.x*0.8)*0.04;\n"
"  at = w.xyz; normal = mat3(matModel) * vertexNormal; color = vertexColor; kind = vertexTexCoord;\n"
"  if (mirror > 0.5) w.y = -0.64 - w.y;\n"                        /* about the water, at -0.32 */
"  gl_Position = viewProjection * w;\n"
"}\n";

static const char depth_fs[] = GLSL
"in vec3 at; in vec3 normal; in vec4 color; in vec2 kind; out vec4 result;\n"
"void main() { vec3 p = fract(gl_FragCoord.z * vec3(1.0, 255.0, 65025.0)); p.xy -= p.yz / 255.0; result = vec4(p, 1.0); }\n";

/* Shared by land and water: mist, waking colour, tone. */
#define GLSL_AIR \
"uniform vec3 eye; uniform vec3 sunward; uniform vec4 sun; uniform vec3 sky; uniform vec3 bounce; uniform vec4 mist; uniform float time;\n" \
"uniform vec4 wake[16]; uniform vec4 ring[8]; uniform float colourful;\n" \
"float awake(vec3 p) {\n" \
"  float a = colourful; float wob = sin(p.x*1.7 + time*0.4)*0.25 + sin(p.z*2.1 - time*0.3)*0.25;\n" \
"  for (int i = 0; i < 16; i++) a = max(a, 1.0 - smoothstep(wake[i].z - 2.2, wake[i].z, distance(p.xz, wake[i].xy) + wob) );\n" \
"  return clamp(a, 0.0, 1.0);\n" \
"}\n" \
"vec3 hush(vec3 c, float a) {\n" \
"  float l = dot(c, vec3(0.30, 0.55, 0.15));\n" \
"  vec3 still = l * mix(vec3(0.62, 0.80, 1.30), vec3(0.92, 0.98, 1.10), clamp(l, 0.0, 1.0));\n" \
"  return mix(mix(still, c, 0.30) * 0.86, c, a);\n" \
"}\n" \
"vec3 air(vec3 c, vec3 p) {\n" \
"  float d = distance(p, eye); float low = exp(-max(p.y + 0.32, 0.0) * 1.6);\n" \
"  float m = 1.0 - exp(-max(d - mist.w, 0.0) * mist.x * (0.55 + 0.9*low));\n" \
"  float s = pow(max(dot(normalize(p - eye), -sunward) * -1.0, 0.0), 3.0);\n" \
"  vec3 fog = mix(vec3(0.50, 0.58, 0.72), vec3(1.0, 0.72, 0.55), 0.35 + 0.5*s);\n" \
"  return mix(c, fog, clamp(m, 0.0, 1.0));\n" \
"}\n" \
"vec3 tone(vec3 c) { c *= mist.y; c = (c*(2.51*c + 0.03)) / (c*(2.43*c + 0.59) + 0.14); return pow(clamp(c, 0.0, 1.0), vec3(1.0/2.2)); }\n" \
"float rings(vec2 p, out vec2 push) {\n" \
"  float s = 0.0; push = vec2(0.0);\n" \
"  for (int i = 0; i < 8; i++) { vec2 v = p - ring[i].xy; float d = length(v); float r = ring[i].z * 3.4;\n" \
"    float w = exp(-pow((d - r) * 2.6, 2.0)) * ring[i].w * exp(-ring[i].z * 1.1); s += w; push += normalize(v + 0.0001) * w * sin((d - r) * 9.0); }\n" \
"  return s;\n" \
"}\n"

static const char world_fs[] = GLSL
"in vec3 at; in vec3 normal; in vec4 color; in vec2 kind; out vec4 result;\n"
"uniform sampler2D texture0; uniform sampler2D texture1;\n"        /* noise, shadow */
"uniform mat4 shadowMatrix; uniform float mirror; uniform vec4 tint; uniform vec4 lamp[12]; uniform vec3 lampColor[12]; uniform float echo;\n"
GLSL_AIR
"float shade(vec3 p, vec3 n) {\n"
"  vec4 s = shadowMatrix * vec4(p + n*0.035, 1.0); vec3 c = s.xyz*0.5 + 0.5;\n"
"  if (c.x < 0.01 || c.x > 0.99 || c.y < 0.01 || c.y > 0.99 || c.z > 1.0) return 1.0;\n"
"  float lit = 0.0; float a = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) * 6.283;\n"
"  mat2 r = mat2(cos(a), sin(a), -sin(a), cos(a));\n"
"  for (int i = 0; i < 9; i++) {\n"
"    float k = sqrt((float(i) + 0.5) / 9.0); float g = float(i) * 2.39996;\n"
"    vec3 d = texture(texture1, c.xy + r * vec2(cos(g), sin(g)) * k * 0.0016).rgb;\n"
"    lit += step(c.z - 0.0013, dot(d, vec3(1.0, 1.0/255.0, 1.0/65025.0)));\n"
"  }\n"
"  return lit / 9.0;\n"
"}\n"
"void main() {\n"
"  if (mirror > 0.5 && at.y < -0.34) discard;\n"
"  int m = int(kind.y + 0.5);\n"
"  if (echo > 0.5) { ivec2 q = ivec2(gl_FragCoord.xy) & 3; int b = (q.x ^ q.y)*2 + (q.y & 1); if (b > 4) discard; }\n"
"  vec3 n = normalize(normal), v = normalize(eye - at);\n"
"  vec3 base = color.rgb; if (m == 4) base *= tint.rgb;\n"
"  base = base * base;\n"
"  float grain = texture(texture0, at.xz*0.13 + at.y*0.21).r, fine = texture(texture0, at.xz*0.71 + at.yy*0.5).g;\n"
"  if (m == 0) base *= 0.72 + 0.38*grain + 0.24*fine;\n"
"  float ao = color.a * color.a;\n"
"  float sunlit = mirror > 0.5 ? 1.0 : shade(at, n);\n"
"  float facing = dot(n, sunward);\n"
"  float direct = (kind.x > 0.01 ? clamp(facing*0.5 + 0.5, 0.0, 1.0)*0.9 : clamp(facing*1.05, 0.0, 1.0)) * sunlit;\n"
"  vec3 ambient = mix(bounce, sky, n.y*0.5 + 0.5) * (0.35 + 0.65*ao);\n"
"  vec3 light = sun.rgb * sun.w * direct * (0.45 + 0.55*ao) + ambient;\n"
"  vec3 near = vec3(0.0);\n"
"  for (int i = 0; i < 12; i++) { vec3 l = lamp[i].xyz - at; float d2 = dot(l, l); near += lampColor[i] * lamp[i].w * (0.35 + 0.65*max(dot(n, l) / sqrt(d2 + 0.01), 0.0)) / (0.25 + d2*1.7); }\n"
"  light += near;\n"
"  vec3 c = base * light;\n"
"  if (kind.x > 0.01) c += base * sun.rgb * sun.w * 0.5 * pow(max(dot(-v, sunward), 0.0), 2.0) * sunlit;\n"
"  float edge = pow(1.0 - max(dot(n, v), 0.0), 3.0);\n"
"  c += sky * edge * 0.22 * ao;\n"
"  vec3 r = reflect(-v, n); vec3 h = normalize(sunward + v);\n"
"  vec3 around = mix(vec3(0.10, 0.06, 0.09), mix(vec3(1.9, 1.15, 0.72), vec3(0.30, 0.42, 0.66), smoothstep(0.02, 0.55, r.y)), smoothstep(-0.18, 0.06, r.y));\n"
"  float keep = 0.0, glow = 0.0;\n"
"  if (m == 1) { float sp = pow(max(dot(n, h), 0.0), 60.0) * sunlit; c = base * (around * 1.25 + light * 0.45) * (0.4 + 0.6*ao) + vec3(1.0, 0.8, 0.55) * sp * 2.2; keep = 0.85; glow = sp * 0.6; }\n"
"  if (m == 3) { float sp = pow(max(dot(n, h), 0.0), 90.0); float f = 0.2 + 0.8*pow(1.0 - max(dot(n, v), 0.0), 2.0); c = base * (0.55 + 0.6*light) + around * f * vec3(0.55, 0.95, 1.0) * 0.8 + vec3(1.0) * sp * 2.5; keep = 0.85; glow = 0.12 + sp * 0.6 + 0.12*f; }\n"
"  if (m == 2) { c = base * tint.w * 2.4; keep = 1.0; glow = clamp(tint.w, 0.0, 1.0) * 0.9; }\n"
"  if (m == 4) keep = 0.8;\n"
"  vec2 push; float s = rings(at.xz, push); c += vec3(1.0, 0.72, 0.42) * s * 0.34 * (0.4 + base) ;\n"
"  if (echo > 0.5) { c = mix(c * vec3(0.3, 0.8, 0.95), vec3(0.25, 0.85, 1.0), 0.30 + 0.5*edge); keep = 1.0; glow = 0.28; }\n"
"  float under = clamp((-0.30 - at.y) * 1.7, 0.0, 1.0);\n"
"  if (under > 0.0) { float sparkle = pow(texture(texture0, at.xz*0.32 + time*0.02).r * texture(texture0, at.xz*0.27 - time*0.017).g * 3.6, 3.0); c += vec3(0.5, 0.8, 0.7) * sparkle * 0.10 * sunlit * (1.0 - under); c = mix(c * vec3(0.55, 0.9, 0.88), vec3(0.010, 0.062, 0.085), pow(under, 0.55)); }\n"
"  c = hush(c, max(awake(at), keep) + s*0.5);\n"
"  c = air(c, at);\n"
"  result = vec4(tone(c), glow);\n"
"}\n";

/* The mere: a mirror near its edge-on view, a window seen from above. */
static const char water_vs[] = GLSL
"in vec3 vertexPosition; uniform mat4 matModel; uniform mat4 viewProjection; out vec3 at; out vec4 screen;\n"
"void main() { vec4 w = matModel * vec4(vertexPosition, 1.0); at = w.xyz; screen = viewProjection * w; gl_Position = screen; }\n";
static const char water_fs[] = GLSL
"in vec3 at; in vec4 screen; out vec4 result;\n"
"uniform sampler2D texture0; uniform sampler2D texture1; uniform sampler2D texture2;\n"    /* noise, reflection, depth of the bed */
"uniform vec4 bed;\n"                                                                        /* origin and one over size */
GLSL_AIR
"void main() {\n"
"  vec2 p = at.xz; vec2 push; float s = rings(p, push);\n"
"  vec2 a = texture(texture0, p*0.055 + time*vec2(0.006, 0.004)).rg - 0.5, b = texture(texture0, p*0.17 - time*vec2(0.007, 0.011)).ba - 0.5, f = texture(texture0, p*0.43 + time*vec2(-0.013, 0.012)).rg - 0.5;\n"
"  vec2 tilt = a*0.26 + b*0.20 + f*0.11 + push*0.35;\n"
"  vec3 n = normalize(vec3(tilt.x, 1.0, tilt.y)), v = normalize(eye - at);\n"
"  vec2 uv = screen.xy / screen.w * 0.5 + 0.5;\n"
"  vec4 seen = texture(texture1, clamp(uv + tilt * vec2(0.10, 0.075), 0.002, 0.998)); vec3 mirrored = pow(seen.rgb, vec3(2.2));\n"
"  float facing = max(dot(n, v), 0.0); float fresnel = 0.05 + 0.95*pow(1.0 - facing, 3.4);\n"
"  vec2 q = (p - bed.xy) * bed.zw; float land = (q.x < 0.0 || q.y < 0.0 || q.x > 1.0 || q.y > 1.0) ? 0.0 : texture(texture2, q + tilt*0.004).r;\n"  /* 1 at the shore */
"  float shallow = smoothstep(0.15, 0.95, land);\n"
"  vec3 deep = mix(vec3(0.012, 0.075, 0.105), vec3(0.05, 0.27, 0.27), shallow);\n"
"  vec3 c = mix(deep, mirrored * vec3(0.92, 0.98, 1.0), clamp(fresnel*1.25 + 0.16, 0.0, 0.92));\n"
"  float line = 0.5 + 0.5*sin(land*26.0 - time*1.25 + a.x*9.0); float foam = smoothstep(0.62, 0.98, land) * smoothstep(0.55, 0.95, line) * (0.45 + b.y) ;\n"
"  c += vec3(0.85, 0.93, 0.95) * clamp(foam, 0.0, 1.0) * 0.42;\n"
"  vec3 h = normalize(sunward + v); vec2 g = texture(texture0, p*1.35 + time*vec2(0.031, -0.024)).rg - 0.5 + texture(texture0, p*0.83 - time*vec2(0.022, 0.027)).ba - 0.5; float glint = pow(max(dot(normalize(vec3(tilt.x + g.x*1.05, 1.0, tilt.y + g.y*1.05)), h), 0.0), 1500.0);\n"
"  c += vec3(1.0, 0.80, 0.58) * glint * smoothstep(0.05, 0.40, b.x + a.y + 0.12) * 0.9 + vec3(1.0, 0.75, 0.45) * s * 0.42;\n"
"  c = hush(c, awake(at) + s*0.6); c = air(c, at);\n"
"  float window = mix(1.0, 0.50, shallow);\n"
"  result = vec4(tone(c), clamp(max(window, fresnel) + foam + glint + s*0.4, 0.0, 1.0));\n"
"}\n";

static const char screen_vs[] = GLSL
"in vec3 vertexPosition; in vec2 vertexTexCoord; in vec4 vertexColor; uniform mat4 mvp; out vec2 uv; out vec4 color;\n"
"void main() { uv = vertexTexCoord; color = vertexColor; gl_Position = mvp * vec4(vertexPosition, 1.0); }\n";

static const char bright_fs[] = GLSL
"in vec2 uv; in vec4 color; out vec4 result; uniform sampler2D texture0; uniform vec2 texel;\n"
"vec3 take(vec2 p) { vec4 c = texture(texture0, p); float l = max(c.r, max(c.g, c.b)); return c.rgb * (c.a * 1.25 + smoothstep(0.86, 1.0, l) * 0.30); }\n"
"void main() { vec3 c = take(uv + texel*vec2(-1.0,-1.0)) + take(uv + texel*vec2(1.0,-1.0)) + take(uv + texel*vec2(-1.0,1.0)) + take(uv + texel*vec2(1.0,1.0)); result = vec4(c * 0.25, 1.0); }\n";

static const char blur_fs[] = GLSL
"in vec2 uv; in vec4 color; out vec4 result; uniform sampler2D texture0; uniform vec2 texel;\n"
"void main() { vec3 c = texture(texture0, uv).rgb * 0.19638; c += (texture(texture0, uv + texel*1.4118).rgb + texture(texture0, uv - texel*1.4118).rgb) * 0.29675;\n"
"  c += (texture(texture0, uv + texel*3.2941).rgb + texture(texture0, uv - texel*3.2941).rgb) * 0.09442; c += (texture(texture0, uv + texel*5.1765).rgb + texture(texture0, uv - texel*5.1765).rgb) * 0.01064; result = vec4(c, 1.0); }\n";

static const char final_fs[] = GLSL
"in vec2 uv; in vec4 color; out vec4 result; uniform sampler2D texture0; uniform sampler2D soft; uniform sampler2D bloom; uniform sampler2D wide; uniform vec2 texel; uniform vec4 look; uniform float veil; uniform float time;\n"   /* look: bloom, tilt shift, saturation, vignette */
"float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }\n"
"vec3 smoothed(vec2 p) {\n"                                                                 /* FXAA, the short version */
"  vec3 m = texture(texture0, p).rgb; float lm = luma(m);\n"
"  float a = luma(texture(texture0, p + texel*vec2(-1.0,-1.0)).rgb), b = luma(texture(texture0, p + texel*vec2(1.0,-1.0)).rgb), c = luma(texture(texture0, p + texel*vec2(-1.0,1.0)).rgb), d = luma(texture(texture0, p + texel*vec2(1.0,1.0)).rgb);\n"
"  float lo = min(lm, min(min(a, b), min(c, d))), hi = max(lm, max(max(a, b), max(c, d)));\n"
"  if (hi - lo < 0.045) return m;\n"
"  vec2 g = vec2(-((a + b) - (c + d)), (a + c) - (b + d)); float k = max((a + b + c + d) * 0.03125, 0.0078);\n"
"  g = clamp(g / (min(abs(g.x), abs(g.y)) + k), -8.0, 8.0) * texel;\n"
"  vec3 u = 0.5*(texture(texture0, p + g*(1.0/3.0 - 0.5)).rgb + texture(texture0, p + g*(2.0/3.0 - 0.5)).rgb);\n"
"  vec3 w = u*0.5 + 0.25*(texture(texture0, p - g*0.5).rgb + texture(texture0, p + g*0.5).rgb); float lw = luma(w);\n"
"  return lw < lo || lw > hi ? u : w;\n"
"}\n"
"void main() {\n"
"  vec3 c = smoothed(uv);\n"
"  float off = abs(uv.y - 0.47); float blurred = smoothstep(0.24, 0.56, off) * look.y;\n"
"  c = mix(c, texture(soft, uv).rgb, blurred);\n"
"  vec3 b = texture(bloom, uv).rgb * 0.75 + texture(wide, uv).rgb * 0.95; c = 1.0 - (1.0 - c) * (1.0 - clamp(b * look.x, 0.0, 1.0));\n"
"  float l = luma(c); c = mix(vec3(l), c, look.z);\n"
"  c = mix(c, c*c*(3.0 - 2.0*c), 0.28);\n"
"  c += (vec3(0.022, 0.006, 0.045) * (1.0 - l) + vec3(0.030, 0.014, -0.016) * l);\n"        /* plum in the shadows, peach in the light */
"  vec2 q = uv - 0.5; c *= 1.0 - look.w * smoothstep(0.18, 0.95, dot(q, q) * 2.1);\n"
"  c += (fract(sin(dot(gl_FragCoord.xy + time, vec2(12.9898, 78.233))) * 43758.5453) - 0.5) * 0.014;\n"
"  if (veil > 0.001) { float d = length(q * vec2(1.0, 0.8)); float cover = smoothstep(0.0, 0.45, veil * 1.5 - (0.75 - d) * 0.8 + 0.08*sin(uv.x*9.0 + time) * sin(uv.y*7.0 - time)); c = mix(c, vec3(0.80, 0.78, 0.84), cover * smoothstep(0.0, 0.25, veil)); }\n"
"  result = vec4(c, 1.0);\n"
"}\n";
#endif
