/* base.h - types and small math shared by the server and every client.
   Movement and terrain code may only use + - * /, sqrtf, floorf, ceilf and fabsf,
   so x86-64 and WebAssembly agree to the last bit. Build with -ffp-contract=off. */
#ifndef LR_BASE_H
#define LR_BASE_H

#include <stddef.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

typedef uint8_t  U8;
typedef int8_t   S8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef uint64_t U64;
typedef int16_t  S16;
typedef int32_t  S32;
typedef float    F32;

#define COUNT_OF(a) ((U32)(sizeof(a) / sizeof((a)[0])))
#define CHECK_SIZE(name, test) typedef char name[(test) ? 1 : -1]

static inline F32 clampf(F32 v, F32 lo, F32 hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline F32 minf(F32 a, F32 b) { return a < b ? a : b; }
static inline F32 maxf(F32 a, F32 b) { return a > b ? a : b; }
static inline U32 minu(U32 a, U32 b) { return a < b ? a : b; }
static inline U32 maxu(U32 a, U32 b) { return a > b ? a : b; }
static inline F32 mixf(F32 a, F32 b, F32 t) { return a + (b - a) * t; }
static inline F32 smooth01(F32 t) { t = clampf(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
static inline F32 stepf(F32 lo, F32 hi, F32 v) { return smooth01((v - lo) / (hi - lo)); }
static inline F32 dist2(F32 ax, F32 az, F32 bx, F32 bz) { F32 dx = ax - bx, dz = az - bz; return dx * dx + dz * dz; }
static inline F32 distance(F32 ax, F32 az, F32 bx, F32 bz) { return sqrtf(dist2(ax, az, bx, bz)); }

static inline U32 hash_u32(U32 x)
{
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    return x ^ (x >> 16);
}
static inline U32 hash2(U32 a, U32 b) { return hash_u32(a * 0x9e3779b1u ^ hash_u32(b + 0x632be5abu)); }
static inline U32 hash3(U32 a, U32 b, U32 c) { return hash2(hash2(a, b), c); }
static inline F32 hash01(U32 h) { return (F32)(h >> 8) * (1.0f / 16777216.0f); }

/* One stream of random numbers. The caller owns the state. */
static inline U32 rng_u32(U32 *state) { *state += 0x9e3779b9u; return hash_u32(*state); }
static inline F32 rng01(U32 *state) { return hash01(rng_u32(state)); }
static inline F32 rng_range(U32 *state, F32 lo, F32 hi) { return lo + (hi - lo) * rng01(state); }
static inline U32 rng_below(U32 *state, U32 n) { return n ? rng_u32(state) % n : 0u; }

/* Angles: 0 looks along +z, growing toward +x. 65536 steps to a turn on the wire. */
#define PI_F 3.14159265f
#define TAU_F 6.28318531f
static inline F32 angle_wrap(F32 a) { while (a > PI_F) a -= TAU_F; while (a < -PI_F) a += TAU_F; return a; }
static inline U16 angle_pack(F32 a) { F32 t = a / TAU_F; t -= floorf(t); return (U16)((U32)(t * 65536.0f) & 65535u); }
static inline F32 angle_unpack(U16 a) { return (F32)a * (TAU_F / 65536.0f); }

/* Sine from a parabola and one correction: the same bits everywhere, unlike libm. */
static inline F32 turn_sin(F32 a)
{
    F32 t = a / TAU_F, x;
    t -= floorf(t);
    x = t < 0.5f ? 16.0f * t * (0.5f - t) : -16.0f * (t - 0.5f) * (1.0f - t);
    return x * (0.775f + 0.225f * fabsf(x));
}
static inline F32 turn_cos(F32 a) { return turn_sin(a + PI_F * 0.5f); }

static inline void text_copy(char *dst, U32 capacity, const char *src)
{
    U32 i;
    for (i = 0; i + 1u < capacity && src[i]; i++) dst[i] = src[i];
    for (; i < capacity; i++) dst[i] = 0;
}

#endif
