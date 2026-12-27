/* fx.h - sparks, flames, bolts, warnings on the ground and numbers in the air. */

static F32 fx_rand(Fx *f, F32 lo, F32 hi) { return rng_range(&f->rng, lo, hi); }
static Particle *fx_particle(Fx *f, F32 x, F32 y, F32 z, Tint c, U32 kind, F32 size, F32 life)
{
    Particle *p = &f->p[f->next++ % PARTICLE_MAX]; memset(p, 0, sizeof *p);
    p->x = x; p->y = y; p->z = z; p->life = life; p->size = size; p->kind = (U8)kind; p->glow = 200; p->color[0] = c.r; p->color[1] = c.g; p->color[2] = c.b; p->color[3] = 255; p->spin = fx_rand(f, 0, TAU_F);
    return p;
}
static void fx_burst(Fx *f, F32 x, F32 y, F32 z, U32 count, F32 speed, Tint c, U32 kind, F32 size, F32 life, F32 gravity)
{
    U32 i;
    for (i = 0; i < count; i++)
    {
        F32 a = fx_rand(f, 0, TAU_F), u = fx_rand(f, -0.35f, 1.0f), s = speed * fx_rand(f, 0.35f, 1.0f), r = sqrtf(maxf(0, 1 - u * u)); Particle *p = fx_particle(f, x, y, z, c, kind, size * fx_rand(f, 0.6f, 1.25f), life * fx_rand(f, 0.6f, 1.2f));
        p->vx = sinf(a) * r * s; p->vz = cosf(a) * r * s; p->vy = u * s; p->gravity = gravity; p->drag = 2.4f; p->stretch = kind == SPRITE_SPARK ? 0.05f : 0;
    }
}
static Mark *fx_mark(Fx *f, F32 x, F32 y, F32 z, F32 r0, F32 r1, F32 life, Tint c, U32 kind)
{
    Mark *m = &f->marks[f->mark_next++ % COUNT_OF(f->marks)]; m->x = x; m->y = y; m->z = z; m->r0 = r0; m->r1 = r1; m->age = 0; m->life = life; m->color[0] = c.r; m->color[1] = c.g; m->color[2] = c.b; m->color[3] = 255; m->kind = kind; m->face = 0; m->half = PI_F; return m;
}
static void fx_beam(Fx *f, Vector3 p, Vector3 q, F32 width, F32 life, Tint c)
{
    Beam *b = &f->beams[f->beam_next++ % COUNT_OF(f->beams)]; b->ax = p.x; b->ay = p.y; b->az = p.z; b->bx = q.x; b->by = q.y; b->bz = q.z; b->age = 0; b->life = life; b->width = width; b->color[0] = c.r; b->color[1] = c.g; b->color[2] = c.b; b->color[3] = 255;
}
static void fx_text(Fx *f, U32 of, F32 x, F32 y, F32 z, const char *text, Tint c, F32 size)
{
    Floater *t = &f->floaters[f->floater_next++ % COUNT_OF(f->floaters)]; t->x = x + fx_rand(f, -0.35f, 0.35f); t->y = y; t->z = z; t->age = 0; t->life = 1.15f + 0.25f * (size - 1); t->size = size; t->vx = fx_rand(f, -0.7f, 0.7f); t->of = of; t->color[0] = c.r; t->color[1] = c.g; t->color[2] = c.b; t->color[3] = 255; text_copy(t->text, sizeof t->text, text);
}
static void fx_sprite(Fx *f, F32 x, F32 y, F32 z, F32 size, Tint c, F32 alpha, U32 kind, F32 glow, F32 seed)
{
    Sprite *s; if (f->sprite_count == SPRITE_MAX) return;
    s = &f->sprites[f->sprite_count++]; s->x = x; s->y = y; s->z = z; s->size = size; s->sx = s->sy = s->sz = 0; s->spin = kind == SPRITE_FLAME || kind == SPRITE_BEAM ? 0 : seed * TAU_F;
    s->color[0] = c.r; s->color[1] = c.g; s->color[2] = c.b; s->color[3] = (U8)(clampf(alpha, 0, 1) * 255); s->kind[0] = (U8)kind; s->kind[1] = (U8)(seed * 255); s->kind[2] = (U8)(clampf(glow, 0, 1) * 255); s->kind[3] = 0;
}
static void fx_streak(Fx *f, Vector3 p, Vector3 q, F32 width, Tint c, F32 alpha, U32 kind, F32 glow)
{
    Sprite *s; if (f->sprite_count == SPRITE_MAX) return;
    fx_sprite(f, (p.x + q.x) / 2, (p.y + q.y) / 2, (p.z + q.z) / 2, width, c, alpha, kind, glow, 0); s = &f->sprites[f->sprite_count - 1u]; s->sx = (q.x - p.x) / 2; s->sy = (q.y - p.y) / 2; s->sz = (q.z - p.z) / 2;
}
static void fx_fire(Fx *f, F32 x, F32 y, F32 z, F32 size, F32 seed, F32 time, Tint c)
{
    U32 i; for (i = 0; i < 3u; i++) { F32 a = seed + 2.1f * (F32)i, w = 0.16f * size; fx_sprite(f, x + sinf(a + time) * w, y + size * (0.72f - 0.1f * (F32)i), z + cosf(a + time) * w, size * (0.85f - 0.13f * (F32)i), c, 0.85f, SPRITE_FLAME, 0.9f, hash01(hash2((U32)(seed * 97), i))); }
    fx_sprite(f, x, y + size * 0.7f, z, size * 2.6f, c, 0.22f, SPRITE_DOT, 0.3f, 0);
}

/* ---- ground paint: follows the land ---- */
static void decal_vert(App *a, F32 x, F32 z, F32 lift, F32 i0, F32 i1, F32 i2, F32 i3, const U8 c[4])
{
    Fx *f = &a->fx; DecalVert *v; if (f->decal_count == DECAL_VERTS) return;
    v = &f->decals[f->decal_count++]; v->x = x; v->z = z; v->y = maxf(app_ground(a, x, z), a->space ? 0 : WATER_Y) + lift; v->inside[0] = i0; v->inside[1] = i1; v->inside[2] = i2; v->inside[3] = i3; memcpy(v->color, c, 4);
}
/* a ring from r0 to r1 between two angles; what the shader gets for y runs 0..1 from r0 to r1 */
static void decal_ring(App *a, F32 x, F32 z, F32 r0, F32 r1, F32 face, F32 half, F32 full, F32 kind, const U8 c[4], int edge)
{
    U32 around = (U32)clampf(half * 9.0f + r1 * 0.6f, 10, 52), out = (U32)clampf((r1 - r0) * 0.8f, 2, 9), i, k;
    for (k = 0; k < out; k++) for (i = 0; i < around; i++)
    {
        F32 t0 = (F32)k / (F32)out, t1 = (F32)(k + 1u) / (F32)out, u0 = -1 + 2 * (F32)i / (F32)around, u1 = -1 + 2 * (F32)(i + 1u) / (F32)around, a0 = face + half * u0, a1 = face + half * u1, q0 = mixf(r0, r1, t0), q1 = mixf(r0, r1, t1), e0 = edge ? u0 : 0, e1 = edge ? u1 : 0;
        if (!edge && kind > 0.2f) { e0 = (u0 + 1) * 0.5f * floorf(half * r1 / 3.0f + 1) / 6.0f * 6.0f; e1 = (u1 + 1) * 0.5f * floorf(half * r1 / 3.0f + 1) / 6.0f * 6.0f; }
        decal_vert(a, x + sinf(a0) * q0, z + cosf(a0) * q0, 0.05f, e0, t0, full, kind, c); decal_vert(a, x + sinf(a0) * q1, z + cosf(a0) * q1, 0.05f, e0, t1, full, kind, c); decal_vert(a, x + sinf(a1) * q1, z + cosf(a1) * q1, 0.05f, e1, t1, full, kind, c);
        decal_vert(a, x + sinf(a0) * q0, z + cosf(a0) * q0, 0.05f, e0, t0, full, kind, c); decal_vert(a, x + sinf(a1) * q1, z + cosf(a1) * q1, 0.05f, e1, t1, full, kind, c); decal_vert(a, x + sinf(a1) * q0, z + cosf(a1) * q0, 0.05f, e1, t0, full, kind, c);
    }
}
static void decal_strip(App *a, F32 x, F32 z, F32 length, F32 half, F32 face, F32 full, const U8 c[4])
{
    U32 out = (U32)clampf(length * 0.7f, 3, 24), k, i; F32 dx = sinf(face), dz = cosf(face);
    for (k = 0; k < out; k++) for (i = 0; i < 4u; i++)
    {
        F32 t0 = (F32)k / (F32)out, t1 = (F32)(k + 1u) / (F32)out, u0 = -1 + 0.5f * (F32)i, u1 = u0 + 0.5f;
        #define ON(t, u) decal_vert(a, x + dx * length * (t) + dz * half * (u), z + dz * length * (t) - dx * half * (u), 0.05f, u, t, full, 0, c)
        ON(t0, u0); ON(t1, u0); ON(t1, u1); ON(t0, u0); ON(t1, u1); ON(t0, u1);
        #undef ON
    }
}
static void decal_warning(App *a, const Actor *w)
{
    F32 r = (F32)w->t.health / 100, k = (F32)w->t.health_max / 100, full = w->progress, pulse = 0.85f + 0.15f * sinf(a->time * 9); U8 c[4] = { 255, 74, 40, 255 };
    if (!(w->t.flags & TF_HOSTILE) && w->t.level == 1) { c[0] = 90; c[1] = 190; c[2] = 255; }
    c[3] = (U8)(255 * clampf(w->age * 8, 0, 1) * pulse);
    switch (w->t.type)
    {
    case SHAPE_DISC: decal_ring(a, w->x, w->z, 0, r, 0, PI_F, full, 0, c, 0); break;
    case SHAPE_DONUT: decal_ring(a, w->x, w->z, k, r, 0, PI_F, full, 0, c, 0); break;
    case SHAPE_WEDGE: decal_ring(a, w->x, w->z, 0, r, w->face, k, full, 0, c, 1); break;
    default: decal_strip(a, w->x, w->z, r, k, w->face, full, c); break;
    }
}

/* ---- what the server says happened ---- */
static Tint ability_tint(U32 ability)
{
    if (ability < ABILITY_COUNT) { static const U8 own[ABILITY_COUNT][3] = { { 200, 220, 250 }, { 220, 232, 255 }, { 150, 200, 255 }, { 255, 224, 150 }, { 255, 120, 90 }, { 220, 190, 150 }, { 255, 236, 180 }, { 255, 220, 140 }, { 255, 170, 150 }, { 255, 80, 70 }, { 230, 40, 60 }, { 180, 170, 200 }, { 250, 150, 110 }, { 200, 130, 240 }, { 170, 160, 190 }, { 255, 70, 90 }, { 255, 190, 90 }, { 255, 140, 50 }, { 255, 150, 60 }, { 255, 210, 140 }, { 255, 100, 40 }, { 140, 220, 255 }, { 255, 170, 80 }, { 255, 210, 90 }, { 170, 250, 220 }, { 170, 255, 190 }, { 130, 240, 190 }, { 180, 150, 255 }, { 255, 236, 160 }, { 170, 130, 240 }, { 255, 224, 110 }, { 255, 240, 190 } }; return tint_of(own[ability]); }
    if (ability >= 200u && ability < 200u + MOB_COUNT) return tint_mix(tint_of(MOBS[ability - 200u].accent), tint(255, 140, 80), 0.3f);
    if (ability == 230 || ability == 233 || ability == 234) return tint(255, 214, 130); if (ability == 231) return tint(255, 220, 130); if (ability == 232) return tint(255, 240, 200);
    return tint(255, 200, 150);
}
static Vector3 actor_chest(const Actor *q) { F32 h = q->t.kind == KIND_MOB ? 0.55f * (q->top - q->y) : 1.15f; return v3(q->x, q->y + clampf(h, 0.4f, 5.0f), q->z); }

static void fx_slash(Fx *f, const Actor *from, Tint c, F32 reach, F32 side)
{
    U32 i; F32 y = from->y + 1.15f * maxf(1, from->t.kind == KIND_MOB ? (from->top - from->y) / 2.0f : 1);
    for (i = 0; i < 14u; i++)
    {
        F32 t = (F32)i / 13.0f, a = from->face + side * (1.1f - 2.2f * t), r = reach * (0.72f + 0.28f * sinf(t * PI_F)); Particle *p = fx_particle(f, from->x + sinf(a) * r, y + side * (0.35f - 0.7f * t), from->z + cosf(a) * r, c, SPRITE_SPARK, 0.24f + 0.22f * sinf(t * PI_F), 0.13f + 0.10f * t);
        p->vx = -side * cosf(a) * 7.0f; p->vz = side * sinf(a) * 7.0f; p->vy = -side * 1.5f; p->stretch = 0.09f; p->glow = 180;
    }
}
static void fx_heal(Fx *f, const Actor *q, Tint c, U32 count)
{
    U32 i; for (i = 0; i < count; i++) { F32 a = fx_rand(f, 0, TAU_F), r = fx_rand(f, 0.2f, 0.75f); Particle *p = fx_particle(f, q->x + sinf(a) * r, q->y + fx_rand(f, 0, 1.3f), q->z + cosf(a) * r, c, i % 3u ? SPRITE_DOT : SPRITE_STAR, i % 3u ? 0.09f : 0.22f, fx_rand(f, 0.6f, 1.2f)); p->vy = fx_rand(f, 0.8f, 2.0f); p->drag = 0.6f; }
}

static void fx_cast(App *a, U32 index, U32 source, U32 target, F32 gx, F32 gz)
{
    Fx *f = &a->fx; Actor *s = actor_find(a, source), *t = actor_find(a, target); const AbilityInfo *q; Tint c = ability_tint(index); F32 y;
    if (!s || index >= ABILITY_COUNT) return;
    q = &ABILITIES[index]; y = s->y; (void)gx; (void)gz;
    if (q->flags & AF_MELEE && q->shape == SHAPE_FOE) { F32 side = (s->action_seen & 1u) ? 1.0f : -1.0f; fx_slash(f, s, c, 1.7f, side); if (index == 8) fx_slash(f, s, c, 1.5f, -side); if (q->flags & AF_SPEND && t) { Vector3 v = actor_chest(t); fx_burst(f, v.x, v.y, v.z, 26, 9, c, SPRITE_SPARK, 0.3f, 0.45f, -4); fx_mark(f, t->x, t->y, t->z, 0.3f, 2.4f, 0.4f, c, 1); } }
    else if (q->shape == SHAPE_CONE)
    {
        U32 i; Mark *m = fx_mark(f, s->x, s->y, s->z, 0.5f, q->range, 0.32f, c, 1); m->face = s->face; m->half = q->radius;
        if (q->flags & AF_MELEE || index == 12) { fx_slash(f, s, c, q->range * 0.55f, 1); fx_slash(f, s, c, q->range * 0.36f, 1); }
        for (i = 0; i < 26u; i++) { F32 w = s->face + fx_rand(f, -q->radius, q->radius), sp = q->range * fx_rand(f, 1.2f, 2.6f); Particle *p = fx_particle(f, s->x + sinf(w), y + fx_rand(f, 0.4f, 1.6f), s->z + cosf(w), c, index == 12 ? SPRITE_SMOKE : index == 27 ? SPRITE_RING : SPRITE_SPARK, index == 12 ? 0.8f : index == 27 ? 0.4f : 0.22f, 0.45f); p->vx = sinf(w) * sp; p->vz = cosf(w) * sp; p->drag = 2.5f; p->grow = index == 27 ? 2.0f : 0.6f; p->stretch = index == 12 || index == 27 ? 0 : 0.05f; }
    }
    else if (q->shape == SHAPE_AROUND)
    {
        fx_mark(f, s->x, y, s->z, 0.4f, q->radius, 0.5f, c, 1); fx_mark(f, s->x, y, s->z, 0.1f, q->radius * 0.7f, 0.65f, c, 1);
        if (index == 5) { fx_burst(f, s->x, y + 0.3f, s->z, 40, 10, tint(150, 120, 96), SPRITE_SMOKE, 0.9f, 0.9f, -7); fx_burst(f, s->x, y + 0.3f, s->z, 26, 12, c, SPRITE_SPARK, 0.24f, 0.7f, -16); a->shake = maxf(a->shake, 0.35f); }
        else if (index == 21) { U32 i; for (i = 0; i < 46u; i++) { F32 w = TAU_F * (F32)i / 46; Particle *p = fx_particle(f, s->x + sinf(w), y + 0.3f, s->z + cosf(w), c, i & 1u ? SPRITE_STAR : SPRITE_SMOKE, i & 1u ? 0.4f : 0.9f, 0.8f); p->vx = sinf(w) * 15; p->vz = cosf(w) * 15; p->vy = fx_rand(f, 0, 2); p->drag = 2.2f; } }
        else fx_burst(f, s->x, y + 1.0f, s->z, 34, q->radius * 1.6f, c, index == 28 ? SPRITE_STAR : SPRITE_SPARK, 0.3f, 0.7f, 0);
        if (index == 28) { U32 i; for (i = 0; i < 3u; i++) { Particle *p = fx_particle(f, s->x, y + 1.6f, s->z, c, SPRITE_RING, 0.6f, 0.55f + 0.15f * (F32)i); p->grow = 0.9f + 0.4f * (F32)i;      /* no wider than its height above the floor, which would cut it off */ p->spin = 0; } }
    }
    else if (q->shape == SHAPE_LEAP) { U32 i; Actor *me = s; for (i = 0; i < 20u; i++) { Particle *p = fx_particle(f, me->x + fx_rand(f, -0.4f, 0.4f), y + fx_rand(f, 0.2f, 1.6f), me->z + fx_rand(f, -0.4f, 0.4f), c, index == 11 ? SPRITE_SMOKE : SPRITE_SPARK, index == 11 ? 0.8f : 0.3f, 0.6f); p->grow = 0.8f; } if (t) { Vector3 v = actor_chest(t); fx_beam(f, v3(s->x, s->y + 1, s->z), v, index == 11 ? 0.5f : 0.35f, 0.25f, c); fx_mark(f, t->x, t->y, t->z, 0.4f, 3.2f, 0.4f, c, 1); if (index == 3) a->shake = maxf(a->shake, 0.25f); } }
    else if (q->shape == SHAPE_FRIEND) { Actor *to = t ? t : s; if (to != s) fx_beam(f, v3(s->x, s->y + 1.5f, s->z), actor_chest(to), 0.14f, 0.35f, c); fx_heal(f, to, c, 18); fx_mark(f, to->x, to->y, to->z, 0.3f, 1.4f, 0.6f, c, 1); }
    else if (q->shape == SHAPE_PARTY || q->shape == SHAPE_SELF)
    {
        U32 i; Particle *p; fx_mark(f, s->x, y, s->z, 0.3f, q->shape == SHAPE_PARTY ? 9.0f : 2.4f, 0.6f, c, 1);
        for (i = 0; i < 28u; i++) { F32 w = TAU_F * (F32)i / 28; p = fx_particle(f, s->x + sinf(w) * 0.9f, y + 0.1f, s->z + cosf(w) * 0.9f, c, index == 14 ? SPRITE_SMOKE : SPRITE_SPARK, index == 14 ? 0.8f : 0.2f, 0.7f); p->vy = fx_rand(f, 2, 5); p->vx = cosf(w) * 2.5f; p->vz = -sinf(w) * 2.5f; p->drag = 1.5f; p->stretch = 0.05f; }
        p = fx_particle(f, s->x, y + 1.1f, s->z, c, SPRITE_RING, 0.7f, 0.4f); p->grow = 1; p->spin = 0;
    }
    if (q->shape == SHAPE_BOLT || (q->shape == SHAPE_FOE && !(q->flags & AF_MELEE))) fx_burst(f, s->x + sinf(s->face) * 0.7f, y + 1.35f, s->z + cosf(s->face) * 0.7f, 8, 3, c, SPRITE_SPARK, 0.2f, 0.25f, 0);
    if (q->shape == SHAPE_FOE && !(q->flags & AF_MELEE) && t) fx_beam(f, v3(s->x, s->y + 1.3f, s->z), actor_chest(t), 0.2f, 0.3f, c);
}
static void fx_bolt(App *a, U32 ability, U32 echo, U32 source, U32 target, F32 seconds)
{
    Bolt *b = &a->fx.bolts[a->fx.bolt_next++ % COUNT_OF(a->fx.bolts)]; Actor *s = actor_find(a, source); if (!s) return;
    b->source = source; b->target = target; b->ability = ability; b->age = 0; b->life = maxf(0.08f, seconds); { Vector3 v = actor_chest(s); b->x = v.x + sinf(s->face) * 0.6f; b->y = v.y + 0.2f; b->z = v.z + cosf(s->face) * 0.6f; } b->side = echo ? 1.5f : 0; b->live = 1;
    if (ability == 254 || ability >= 200) { Tint c = s->t.kind == KIND_MOB ? tint_of(MOBS[s->t.type].accent) : tint(255, 210, 140); (void)c; }
}
static Tint bolt_tint(App *a, const Bolt *b) { Actor *s; if (b->ability != 254) return ability_tint(b->ability); s = actor_find(a, b->source); return s && s->t.kind == KIND_MOB ? tint_of(MOBS[s->t.type].accent) : tint(255, 180, 120); }
static void fx_blast(App *a, U32 ability, F32 x, F32 z, F32 radius)
{
    Fx *f = &a->fx; Tint c = ability_tint(ability); F32 y = maxf(app_ground(a, x, z), 0), n = clampf(radius, 1.5f, 12); U32 i; Particle *p; F32 d = distance(x, z, a->px, a->pz);
    fx_mark(f, x, y, z, 0.3f, radius, 0.45f, c, 1); fx_mark(f, x, y, z, 0, radius * 0.95f, 0.9f, c, 2);
    fx_burst(f, x, y + 0.4f, z, (U32)(12 + 5 * n), n * 2.2f, c, SPRITE_SPARK, 0.3f, 0.6f, -10);
    for (i = 0; i < (U32)(6 + 2 * n); i++) { F32 w = fx_rand(f, 0, TAU_F), r = radius * sqrtf(fx_rand(f, 0, 1)); p = fx_particle(f, x + sinf(w) * r, y + 0.4f, z + cosf(w) * r, ability < ABILITY_COUNT ? c : tint_mix(c, tint(120, 100, 96), 0.4f), SPRITE_SMOKE, 1.0f + 0.1f * n, 0.9f); p->vy = fx_rand(f, 0.6f, 2.6f); p->grow = 1.0f; p->drag = 1; p->glow = 40; }
    if (ability == 18) for (i = 0; i < 16u; i++) { F32 w = fx_rand(f, 0, TAU_F), r = radius * sqrtf(fx_rand(f, 0, 1)); p = fx_particle(f, x + sinf(w) * r, y + 0.7f, z + cosf(w) * r, c, SPRITE_FLAME, fx_rand(f, 0.6f, 1.1f), fx_rand(f, 0.5f, 1.2f)); p->spin = 0; }
    if (ability == 23) { fx_beam(f, v3(x, y + 60, z), v3(x, y, z), 4.5f, 0.7f, c); fx_beam(f, v3(x, y + 60, z), v3(x, y, z), 1.6f, 0.9f, tint(255, 246, 214)); fx_burst(f, x, y + 1, z, 70, 22, c, SPRITE_SPARK, 0.5f, 1.0f, -8); for (i = 0; i < 26u; i++) { F32 w = fx_rand(f, 0, TAU_F), r = radius * fx_rand(f, 0, 0.9f); p = fx_particle(f, x + sinf(w) * r, y + 1.2f, z + cosf(w) * r, c, SPRITE_FLAME, fx_rand(f, 1.2f, 2.4f), fx_rand(f, 0.6f, 1.4f)); p->spin = 0; } if (d < 40) a->shake = maxf(a->shake, 0.8f); }
    if (ability == 233) for (i = 0; i < 40u; i++) { F32 w = fx_rand(f, 0, TAU_F), r = radius * sqrtf(fx_rand(f, 0, 1)); p = fx_particle(f, x + sinf(w) * r, y + 0.3f, z + cosf(w) * r, c, SPRITE_STAR, 0.25f, 1.6f); p->vy = fx_rand(f, 0.8f, 2.4f); }
    if (ability == 234) { fx_burst(f, x, y + 0.3f, z, 46, 8, tint(120, 92, 70), SPRITE_SMOKE, 0.5f, 1.1f, -14); fx_burst(f, x, y + 0.6f, z, 30, 6, c, SPRITE_STAR, 0.3f, 1.2f, -6); }
    if (ability == 232) fx_beam(f, v3(x, y + 30, z), v3(x, y, z), 1.6f, 0.9f, c);
    if (ability >= 200u && ability < 230u && d < radius + 14) a->shake = maxf(a->shake, 0.12f + 0.03f * n);
}

/* ---- each picture ---- */
static void fx_step(App *a, F32 dt)
{
    Fx *f = &a->fx; U32 i, k; Particle *p;
    f->sprite_count = f->decal_count = 0;
    for (i = 0; i < PARTICLE_MAX; i++)
    {
        F32 t, fade, slow; p = &f->p[i]; if (p->life <= 0) continue;
        p->age += dt; if (p->age >= p->life) { p->life = 0; continue; }
        slow = maxf(0, 1 - p->drag * dt); p->vx *= slow; p->vz *= slow; p->vy = p->vy * slow + p->gravity * dt; p->x += p->vx * dt; p->y += p->vy * dt; p->z += p->vz * dt; p->size += p->grow * dt;
        t = p->age / p->life; fade = p->kind == SPRITE_SMOKE ? 0.55f * smooth01(t * 6) * (1 - t) : minf(1, t * 14) * (1 - t * t);
        if (p->stretch > 0) { Vector3 q = v3(p->x, p->y, p->z), r = v3(p->x + p->vx * p->stretch, p->y + p->vy * p->stretch, p->z + p->vz * p->stretch); fx_streak(f, q, r, p->size * (1 - 0.5f * t), tint_of(p->color), fade, p->kind, p->glow / 255.0f); }
        else fx_sprite(f, p->x, p->y, p->z, p->size, tint_of(p->color), fade, p->kind, p->glow / 255.0f, p->kind == SPRITE_FLAME ? (F32)(i & 255u) / 255.0f : p->spin / TAU_F);
    }
    for (i = 0; i < COUNT_OF(f->beams); i++) { Beam *b = &f->beams[i]; F32 t; if (b->life <= 0) continue; b->age += dt; if (b->age > b->life) { b->life = 0; continue; } t = 1 - b->age / b->life; fx_streak(f, v3(b->ax, b->ay, b->az), v3(b->bx, b->by, b->bz), b->width * (0.4f + 0.6f * t), tint_of(b->color), t, b->width > 1 ? SPRITE_BEAM : SPRITE_SPARK, 0.8f); if (b->width <= 1) fx_streak(f, v3(b->ax, b->ay, b->az), v3(b->bx, b->by, b->bz), b->width * 0.5f * t, tint(255, 255, 240), t, SPRITE_SPARK, 0.8f); }
    for (i = 0; i < COUNT_OF(f->bolts); i++)
    {
        Bolt *b = &f->bolts[i]; Actor *t; Vector3 to; F32 k2, left; Tint c; F32 ox, oy, oz; if (!b->live) continue;
        t = actor_find(a, b->target); if (!t) { b->live = 0; continue; }
        to = actor_chest(t); b->age += dt; left = b->life - b->age; ox = b->x; oy = b->y; oz = b->z; c = bolt_tint(a, b);
        if (left <= 0) { U32 big = b->ability == 17 ? 30 : 14; b->live = 0; fx_burst(f, to.x, to.y, to.z, big, 7, c, SPRITE_SPARK, 0.26f, 0.4f, -3); p = fx_particle(f, to.x, to.y, to.z, c, SPRITE_RING, 0.3f, 0.3f); p->grow = b->ability == 17 ? 7 : 4; p = fx_particle(f, to.x, to.y, to.z, c, SPRITE_DOT, b->ability == 17 ? 2.2f : 1.3f, 0.22f); (void)p; continue; }
        k2 = clampf(dt / maxf(left + dt, 0.001f), 0, 1); b->x += (to.x - b->x) * k2 + b->side * sinf(b->age * 9) * dt * 3; b->y += (to.y - b->y) * k2 + 1.2f * dt * (left / b->life); b->z += (to.z - b->z) * k2;
        { F32 size = b->ability == 17 ? 0.75f : b->ability == 24 ? 0.5f : 0.45f; fx_sprite(f, b->x, b->y, b->z, size, c, 1, b->ability == 24 ? SPRITE_RING : SPRITE_SPARK, 1, 0); fx_sprite(f, b->x, b->y, b->z, size * 2.4f, c, 0.4f, SPRITE_DOT, 0.6f, 0); fx_streak(f, v3(b->x, b->y, b->z), v3(b->x - (b->x - ox) * 5, b->y - (b->y - oy) * 5, b->z - (b->z - oz) * 5), size * 0.55f, c, 0.7f, SPRITE_SPARK, 0.8f);
          for (k = 0; k < 2u; k++) if (rng01(&f->rng) < dt * 45) { p = fx_particle(f, b->x, b->y, b->z, c, SPRITE_SPARK, 0.14f, 0.35f); p->vx = fx_rand(f, -1, 1); p->vy = fx_rand(f, -1, 1); p->vz = fx_rand(f, -1, 1); } }
        scene_lamp(&a->scene, b->x, b->y, b->z, 7, c.r / 255.0f * 1.6f, c.g / 255.0f * 1.6f, c.b / 255.0f * 1.6f);
    }
    for (i = 0; i < COUNT_OF(f->marks); i++) { Mark *m = &f->marks[i]; F32 t, r; U8 c[4]; if (m->life <= 0) continue; m->age += dt; if (m->age >= m->life) { m->life = 0; continue; } t = m->age / m->life; r = mixf(m->r0, m->r1, 1 - (1 - t) * (1 - t)); memcpy(c, m->color, 4); c[3] = (U8)(255 * (1 - t) * (m->kind == 2 ? 0.6f : 0.9f)); if (m->kind == 2) decal_ring(a, m->x, m->z, 0, m->r1, 0, PI_F, 0.5f, 1, c, 0); else decal_ring(a, m->x, m->z, r * 0.72f, r, m->face, m->half, 0, 0.5f, c, 0); }
    for (i = 0; i < COUNT_OF(f->floaters); i++) { Floater *t = &f->floaters[i]; if (t->life <= 0) continue; t->age += dt; if (t->age > t->life) t->life = 0; }
}

/* fires, halos and what drifts in the air */
static void fx_places(App *a, F32 dt)
{
    Fx *f = &a->fx; const Island *is = a->island; const View *v = &a->gfx.v; F32 night = 0.35f + 0.65f * v->night; U32 i, n; Tint warm = tint(255, 176, 84);
    if (a->space)
    {
        const ThemeLook *t = &THEMES[a->scene.dig_theme]; Tint c = tint_of(t->lamp);
        for (i = 0; i < a->scene.dig_lamp_count; i++) { const Lamp *l = &a->scene.dig_lamps[i]; if (dist2(l->x, l->z, a->px, a->pz) > 45 * 45) continue; if (a->scene.dig_theme == 1) fx_sprite(f, l->x, l->y, l->z, 0.9f, c, 0.9f, SPRITE_STAR, 1, 0.1f); else fx_fire(f, l->x, l->y - 0.2f, l->z, 0.42f, (F32)i, a->time, c); fx_sprite(f, l->x, l->y, l->z, 3.2f, c, 0.22f, SPRITE_DOT, 0.3f, 0); }
    }
    else
    {
        S32 cx = (S32)(a->px / PROP_CELL), cz = (S32)(a->pz / PROP_CELL), x, z, r = 7;
        /* in the fog a beacon that still burns throws a column of light, which is how one finds it */
        if (a->mode == MODE_PLAY && a->frame.tide != TIDE_CALM) for (i = 0; i < ZONE_COUNT; i++) { const PlaceInfo *p = &PLACES[BEACON_PLACE[i]]; F32 by; if ((a->frame.tide == TIDE_HIGH && !a->frame.beacon_life[i]) || dist2(p->x, p->z, a->px, a->pz) > 700 * 700) continue; by = is->place_y[BEACON_PLACE[i]] + 6; fx_streak(f, v3(p->x, by, p->z), v3(p->x, by + 90, p->z), 3.5f, warm, 0.5f + 0.1f * sinf(a->time * 3), SPRITE_BEAM, 0.6f); }
        for (z = cz - r; z <= cz + r; z++) for (x = cx - r; x <= cx + r; x++)
        {
            U32 cell; if (x < 0 || z < 0 || x >= (S32)PROP_CELLS || z >= (S32)PROP_CELLS) continue; cell = (U32)z * PROP_CELLS + (U32)x;
            for (i = is->cell_first[cell]; i < is->cell_first[cell + 1u]; i++)
            {
                const Prop *p = &is->props[i]; F32 k = p->scale;
                switch (p->kind)
                {
                case PROP_CAMPFIRE: fx_fire(f, p->x, p->y + 0.25f, p->z, 0.85f, p->yaw, a->time, tint(255, 140, 50)); if (rng01(&f->rng) < dt * 5) { Particle *q = fx_particle(f, p->x, p->y + 1, p->z, tint(255, 170, 80), SPRITE_SPARK, 0.07f, 1.6f); q->vx = fx_rand(f, -0.5f, 0.5f); q->vz = fx_rand(f, -0.5f, 0.5f); q->vy = 1.8f; } break;
                case PROP_FORGE: fx_fire(f, p->x, p->y + 1.05f * k, p->z, 0.5f * k, p->yaw, a->time, tint(255, 130, 50)); break;
                case PROP_VENT: if (rng01(&f->rng) < dt * 3) { Particle *q = fx_particle(f, p->x, p->y + 1.2f * k, p->z, tint(255, 120, 50), SPRITE_SPARK, 0.09f, 2.4f); q->vx = fx_rand(f, -0.6f, 0.6f); q->vz = fx_rand(f, -0.6f, 0.6f); q->vy = 2.4f; } if (rng01(&f->rng) < dt * 1.2f) { Particle *q = fx_particle(f, p->x, p->y + 1.4f * k, p->z, tint(120, 90, 84), SPRITE_SMOKE, 0.8f, 4); q->vy = 1.5f; q->grow = 0.7f; q->glow = 0; } break;
                case PROP_LAMPPOST: fx_sprite(f, p->x + sinf(p->yaw + 1.5708f) * 0.55f * k, p->y + 3.05f * k, p->z + cosf(p->yaw + 1.5708f) * 0.55f * k, 1.5f, warm, 0.35f * night, SPRITE_DOT, 0.3f, 0); break;
                case PROP_GREATLAMP: fx_sprite(f, p->x, p->y + 9.2f * k, p->z, 7.0f * k, warm, 0.4f * night, SPRITE_DOT, 0.3f, 0); break;
                case PROP_BEACON: if (a->zone_flames[p->zone] > 0.05f) { F32 q = a->zone_flames[p->zone]; for (n = 0; n < 5u; n++) { F32 w = 1.256f * (F32)n; fx_fire(f, p->x + sinf(w) * 0.8f, p->y + 5.6f, p->z + cosf(w) * 0.8f, (1.3f + 0.3f * (F32)(n & 1u)) * (0.4f + 0.6f * q), (F32)n + p->yaw, a->time, tint(255, 160, 64)); } fx_streak(f, v3(p->x, p->y + 6, p->z), v3(p->x, p->y + 6 + 46 * q, p->z), 1.5f, tint(255, 206, 130), 0.28f * night * q, SPRITE_BEAM, 0.4f); } break;
                default: break;
                }
            }
        }
    }
    /* the air: motes by day, fireflies by night, ash over Cinderback, flakes in the Hush */
    f->emit += dt * (a->scene.hush > 0.3f ? 60 : !a->space && a->scene.rain > 0.3f && a->scene.mood[ZONE_CINDER] < 0.5f ? 0 : 24);
    while (f->emit > 1)
    {
        F32 w = fx_rand(f, 0, TAU_F), r = fx_rand(f, 2, 24), x = a->px + sinf(w) * r, z = a->pz + cosf(w) * r, y = app_ground(a, x, z); Particle *q; U32 zone = 0; f->emit -= 1;
        for (i = 1; i < ZONE_COUNT; i++) if (a->scene.mood[i] > a->scene.mood[zone]) zone = i;
        if (a->space) { q = fx_particle(f, x, y + fx_rand(f, 0.3f, 4), z, tint_of(THEMES[a->scene.dig_theme].lamp), SPRITE_SPARK, 0.045f, 4); q->vx = fx_rand(f, -0.2f, 0.2f); q->vy = fx_rand(f, -0.1f, 0.3f); q->vz = fx_rand(f, -0.2f, 0.2f); }
        else if (a->scene.hush > 0.3f) { q = fx_particle(f, x, y + fx_rand(f, 0.5f, 7), z, tint(226, 232, 244), i & 1u ? SPRITE_DOT : SPRITE_SMOKE, i & 1u ? 0.07f : 2.0f, 5); q->vx = fx_rand(f, 0.6f, 2.0f); q->vz = fx_rand(f, 0.2f, 1.0f); q->vy = -0.3f; q->glow = 30; }
        else if (zone == ZONE_CINDER) { q = fx_particle(f, x, y + fx_rand(f, 0.5f, 7), z, rng01(&f->rng) < 0.35f ? tint(255, 130, 50) : tint(120, 106, 104), SPRITE_DOT, 0.055f, 5); q->vx = fx_rand(f, 0.2f, 1.2f); q->vy = fx_rand(f, -0.7f, 0.5f); q->vz = fx_rand(f, -0.4f, 0.4f); }
        else if (v->night > 0.4f && y > 0.5f && zone != ZONE_SALT) { q = fx_particle(f, x, y + fx_rand(f, 0.3f, 2.2f), z, zone == ZONE_THISTLE ? tint(170, 240, 255) : tint(214, 255, 120), SPRITE_SPARK, 0.08f, 4); q->vx = fx_rand(f, -0.5f, 0.5f); q->vy = fx_rand(f, -0.1f, 0.4f); q->vz = fx_rand(f, -0.5f, 0.5f); }
        else if (y > 0.5f) { q = fx_particle(f, x, y + fx_rand(f, 0.4f, 4), z, zone == ZONE_THISTLE ? tint(240, 190, 255) : zone == ZONE_SALT ? tint(220, 250, 255) : tint(255, 244, 206), SPRITE_DOT, 0.04f, 6); q->vx = fx_rand(f, 0.1f, 0.7f); q->vy = fx_rand(f, -0.15f, 0.2f); q->vz = fx_rand(f, -0.3f, 0.3f); q->glow = 90; }
    }
}

/* Drops live in a box that wraps around the eye, so that walking never leaves them behind. */
static void fx_rain(App *a, F32 dt)
{
    Fx *f = &a->fx; Scene *s = &a->scene; F32 r = a->space ? 0 : s->rain * (1 - s->hush), wide = 22, high = 13; U32 i, n = (U32)(r * ((a->settings.flags & 3u) == 0 ? 300 : 700));
    for (i = 0; i < n; i++)
    {
        F32 h0 = hash01(hash2(i, 51u)), h1 = hash01(hash2(i, 52u)), h2 = hash01(hash2(i, 53u)), t = h2 - a->time * (0.95f + 0.25f * h0), y, x, z; Vector3 p;
        y = a->eye.y - 5 + (t - floorf(t)) * high; x = h0 * wide - a->eye.x + y * 0.10f; z = h1 * wide - a->eye.z;
        x = a->eye.x + (x / wide - floorf(x / wide) - 0.5f) * wide; z = a->eye.z + (z / wide - floorf(z / wide) - 0.5f) * wide; p = v3(x, y, z);
        fx_streak(f, p, v3(x - 0.055f, y + 0.55f, z), 0.013f, tint(186, 204, 226), 0.75f, SPRITE_DOT, 0.0f);
    }
    f->splash += dt * 90 * r;
    while (f->splash > 1)
    {
        F32 w = fx_rand(f, 0, TAU_F), d = fx_rand(f, 1, 11), x = a->px + sinf(w) * d, z = a->pz + cosf(w) * d; Particle *q; f->splash -= 1;
        q = fx_particle(f, x, maxf(app_ground(a, x, z), WATER_Y) + 0.03f, z, tint(190, 208, 228), SPRITE_DOT, 0.035f, 0.22f); q->vy = 1.1f; q->gravity = 9; q->glow = 0;
    }
}

static void fx_buffers(App *a)
{
    Fx *f = &a->fx;
    f->sprite_vao = rlLoadVertexArray();
    f->decal_vao = rlLoadVertexArray(); rlEnableVertexArray(f->decal_vao); f->decal_vbo = rlLoadVertexBuffer(NULL, sizeof f->decals, 1);
    rlSetVertexAttribute(0, 3, RL_FLOAT, 0, 32, 0); rlEnableVertexAttribute(0); rlSetVertexAttribute(1, 4, RL_FLOAT, 0, 32, 12); rlEnableVertexAttribute(1); rlSetVertexAttribute(2, 4, RL_UNSIGNED_BYTE, 1, 32, 28); rlEnableVertexAttribute(2);
    rlDisableVertexArray();
    if (!f->rng) f->rng = 99;
}
static void fx_draw(App *a)
{
    Fx *f = &a->fx; Gfx *g = &a->gfx; const View *v = &g->v;
    rlEnableDepthTest(); rlDisableDepthMask(); rlDisableBackfaceCulling(); rlEnableColorBlend();
    rlSetBlendFactors(RL_ONE, RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD); rlSetBlendMode(RL_BLEND_CUSTOM);
    /* what is painted on the ground covers it, so that many warnings do not add up to white; the alpha kept for glow stays as it was */
    rlDrawRenderBatchActive(); rlSetBlendFactorsSeparate(RL_ONE, RL_ONE_MINUS_SRC_ALPHA, RL_ZERO, RL_ONE, RL_FUNC_ADD, RL_FUNC_ADD); rlSetBlendMode(RL_BLEND_CUSTOM_SEPARATE);
    if (f->decal_count) { shade_use(g, SH_DECAL); rlEnableVertexArray(f->decal_vao); rlUpdateVertexBuffer(f->decal_vbo, f->decals, (int)(f->decal_count * sizeof(DecalVert)), 0); rlDrawVertexArray(0, (int)f->decal_count); rlDisableVertexArray(); g->draws++; }
    rlSetBlendFactors(RL_ONE, RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD); rlSetBlendMode(RL_BLEND_CUSTOM);
    if (f->sprite_count)
    {
        /* smoke first, which covers; then everything that shines, which adds */
        static Sprite sorted[SPRITE_MAX]; U32 i, pass, smoke = 0, at;
        for (i = 0; i < f->sprite_count; i++) if (f->sprites[i].kind[0] == SPRITE_SMOKE) sorted[smoke++] = f->sprites[i];
        at = smoke; for (i = 0; i < f->sprite_count; i++) if (f->sprites[i].kind[0] != SPRITE_SMOKE) sorted[at++] = f->sprites[i];
        for (pass = 0; pass < 2u; pass++)
        {
            U32 n = pass ? f->sprite_count - smoke : smoke; if (!n) continue;
            if (!pass) { rlSetBlendFactorsSeparate(RL_ONE, RL_ONE_MINUS_SRC_ALPHA, RL_ZERO, RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD, RL_FUNC_ADD); rlSetBlendMode(RL_BLEND_CUSTOM_SEPARATE); }
            else { rlSetBlendFactors(RL_ONE, RL_ONE_MINUS_SRC_ALPHA, RL_FUNC_ADD); rlSetBlendMode(RL_BLEND_CUSTOM); }
            /* after the blend mode: changing that flushes raylib's batch and puts the shader and the array away */
            shade_use(g, SH_SPRITE); shade_vec4(g, SH_SPRITE, UN_A, v->right.x, v->right.y, v->right.z, 0); shade_vec4(g, SH_SPRITE, UN_B, v->up.x, v->up.y, v->up.z, 0);
            rlEnableVertexArray(f->sprite_vao); rlEnableVertexBuffer(g->screen.vbo); rlSetVertexAttribute(0, 3, RL_FLOAT, 0, sizeof(Vert), 0); rlEnableVertexAttribute(0);
            instances_put(g, sorted + (pass ? smoke : 0u), n * (U32)sizeof(Sprite));
            for (i = 0; i < 2u; i++) { rlSetVertexAttribute(3 + i, 4, RL_FLOAT, 0, sizeof(Sprite), (int)i * 16); rlEnableVertexAttribute(3 + i); rlSetVertexAttributeDivisor(3 + i, 1); rlSetVertexAttribute(5 + i, 4, RL_UNSIGNED_BYTE, 1, sizeof(Sprite), 32 + (int)i * 4); rlEnableVertexAttribute(5 + i); rlSetVertexAttributeDivisor(5 + i, 1); }
            rlDrawVertexArrayInstanced(0, 6, (int)n); g->draws++;
        }
        rlDisableVertexArray();
    }
    rlDisableShader(); rlSetBlendMode(RL_BLEND_ALPHA); rlEnableDepthMask();
}
