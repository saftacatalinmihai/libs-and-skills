/* lamplings.h - small creatures that trot along, and the page that lists them. Part of client.c.
   The server only says who has which; each picture walks them by itself, so they cost the
   network one byte. */

/* ---- in the world ---- */
static void lamplings_world(App *a, F32 dt)
{
    Stage *s = &a->stage;
    Fx *f = &a->fx;
    Space sp = play_space(a);
    U32 i;
    for (i = 0; i < ACTOR_MAX; i++)
    {
        Actor *q = &a->actors[i];
        const LamplingInfo *l;
        Moves v;
        F32 d, want, far, floor, sn, cs, hop = 0, bright = 0.4f + 0.8f * a->gfx.v.night, side = q->id % 2u ? 1.0f : -1.0f;
        int mine = q->id == a->frame.self, busy;
        Tint glow;
        if (!q->id || q->t.kind != KIND_PLAYER || !q->t.lampling || q->t.lampling > LAMPLING_COUNT || q->t.side) { q->pal.kind = 0; continue; }
        far = distance(q->x, q->z, a->px, a->pz);
        if (far > 45) { q->pal.kind = 0; continue; }
        l = &LAMPLINGS[q->t.lampling - 1u];
        sn = sinf(q->face); cs = cosf(q->face);
        if (q->pal.kind != q->t.lampling || distance(q->pal.x, q->pal.z, q->x, q->z) > 16)
        {   /* it arrives with a small puff */
            if (q->pal.kind != q->t.lampling) q->pal.glad = 1.6f;
            q->pal.kind = q->t.lampling; q->pal.x = q->x - sn * 1.5f + cs * side; q->pal.z = q->z - cs * 1.5f - sn * side;
            space_push_out(&sp, &q->pal.x, &q->pal.z, 0.3f);
            q->pal.y = maxf(space_height(&sp, q->pal.x, q->pal.z), sp.dig ? 0 : WATER_Y); q->pal.face = q->face; q->pal.speed = q->pal.idle = 0;
            { U32 k; for (k = 0; k < 8u; k++) { Particle *p = fx_particle(f, q->pal.x, q->pal.y + 0.3f, q->pal.z, tint_of(l->accent), SPRITE_DOT, 0.14f, 0.7f); p->vx = fx_rand(f, -1, 1); p->vz = fx_rand(f, -1, 1); p->vy = fx_rand(f, 0.5f, 2); } }
        }
        /* a place at the heel; behind the back in a fight; about the feet when there is time */
        busy = q->speed > 1 || q->state & (ES_FIGHT | ES_RIDE | ES_DEAD | ES_SWIM);
        q->pal.idle = busy ? 0 : q->pal.idle + dt;
        if (busy || q->pal.idle < 2.5f)
        {
            F32 back = q->state & ES_FIGHT ? 2.6f : q->state & ES_RIDE ? 2.2f : 0.7f, out = q->state & ES_RIDE ? 1.7f : 1.35f;
            q->pal.goal_x = q->x - sn * back + cs * side * out; q->pal.goal_z = q->z - cs * back - sn * side * out;
        }
        else if (rng01(&f->rng) < dt * 0.35f)
        {
            F32 t = fx_rand(f, -PI_F, PI_F), r = fx_rand(f, 1.0f, 2.8f);
            q->pal.goal_x = q->x + sinf(t) * r; q->pal.goal_z = q->z + cosf(t) * r;
        }
        d = distance(q->pal.x, q->pal.z, q->pal.goal_x, q->pal.goal_z);
        want = d < 0.25f ? 0 : busy ? minf(d * 6, maxf(q->speed * 1.6f, 6)) : minf(d * 1.5f, 1.6f);
        q->pal.speed = mixf(q->pal.speed, want, 1 - exp2f(-dt / 0.09f));
        if (q->pal.speed > 0.15f && d > 0.05f)
        {
            F32 yaw = atan2f(q->pal.goal_x - q->pal.x, q->pal.goal_z - q->pal.z), step = minf(q->pal.speed * dt, d);
            q->pal.face = angle_wrap(q->pal.face + angle_wrap(yaw - q->pal.face) * (1 - exp2f(-dt / 0.06f)));
            q->pal.x += sinf(yaw) * step; q->pal.z += cosf(yaw) * step;
            space_push_out(&sp, &q->pal.x, &q->pal.z, 0.25f);
        }
        else q->pal.face = angle_wrap(q->pal.face + angle_wrap(atan2f(q->x - q->pal.x, q->z - q->pal.z) - q->pal.face) * (1 - exp2f(-dt / 0.35f)));      /* and looks up at whom it follows */
        floor = maxf(space_height(&sp, q->pal.x, q->pal.z), sp.dig ? 0 : WATER_Y - 0.1f);
        q->pal.y = mixf(q->pal.y, floor, 1 - exp2f(-dt / 0.05f)); q->pal.phase += q->pal.speed * dt * 1.35f / maxf(0.35f, l->size * 1.2f);
        if (q->action == ACTION_DANCE || q->action == ACTION_CHEER || q->action == ACTION_LAUGH) q->pal.glad = maxf(q->pal.glad, 0.5f);
        if (!busy && rng01(&f->rng) < dt * 0.05f) q->pal.glad = 0.7f;
        q->pal.glad = maxf(0, q->pal.glad - dt);
        if (q->pal.glad > 0) { hop = fabsf(sinf(a->time * 9)) * 0.28f; if (q->action == ACTION_DANCE) q->pal.face = angle_wrap(q->pal.face + dt * 7); }
        memset(&v, 0, sizeof v);
        v.speed = q->pal.speed / maxf(0.4f, l->size * 1.5f); v.phase = q->pal.phase; v.time = a->time + (F32)(q->id % 50u); v.seed = (F32)(q->id % 13u); v.air = hop > 0.1f; v.action_time = 9;
        s->hurt = s->rim = s->shine = 0; s->aside = 0;
        {
            Vector3 top = lampling_put(s, m34_turn_y(m34_move(m34_one(), q->pal.x, q->pal.y + hop, q->pal.z), q->pal.face), q->t.lampling - 1u, &v);
            F32 k = a->time * 1.7f + v.seed, lx = top.x + sinf(k) * 0.12f, ly = top.y + 0.1f + 0.04f * sinf(k * 1.9f), lz = top.z + cosf(k) * 0.12f;
            glow = tint_mix(tint_of(l->accent), tint(255, 214, 130), 0.5f);
            put(s, P_BALL, m34_move(m34_one(), lx, ly, lz), 0.045f, 0.045f, 0.045f, glow, 1);
            fx_sprite(f, lx, ly, lz, 0.34f, glow, 0.35f + 0.25f * a->gfx.v.night, SPRITE_DOT, 1, 0);
            if (far < 24) scene_lamp(&a->scene, lx, ly + 0.5f, lz, mine ? 11 : 6, (F32)glow.r / 230 * bright, (F32)glow.g / 255 * bright, (F32)glow.b / 290 * bright);
        }
        s->shine = s->rim = 0;
    }
}

/* ---- on the glass ---- */
static void lampling_board(App *a, F32 x, F32 y, F32 w)
{
    Ui *u = &a->ui;
    const WireFrame *f = &a->frame;
    U32 i, have = 0;
    for (i = 0; i < LAMPLING_COUNT; i++) have += f->lamplings >> i & 1u;
    text_shadow(u, FONT_TEXT, x, y - 4, FAINT, a->touch ? "Small creatures with a light of their own. Tap one and it comes along." : "Small creatures with a light of their own. Click one and it comes along.");
    text_right(u, FONT_BOLD, x + w, y - 4, EMBER, TextFormat("%u of %u", have, LAMPLING_COUNT));
    for (i = 0; i < LAMPLING_COUNT; i++)
    {
        const LamplingInfo *l = &LAMPLINGS[i];
        F32 bw = (w - 20) / 3, bh = 47, px = x + (F32)(i % 3u) * (bw + 10), py = y + 24 + (F32)(i / 3u) * (bh + 4);
        int got = (int)(f->lamplings >> i & 1u), with = f->lampling == i + 1u, over = inside(u, px, py, bw, bh);
        box_round(u, px, py, bw, bh, 7, with ? rgba(112, 72, 50, 1) : got ? rgba(over ? 66 : 48, over ? 54 : 40, 62, 0.95f) : rgba(20, 16, 28, 0.6f));
        box_round(u, px + 5, py + 2, 43, 43, 6, got ? rgba(34, 30, 46, 1) : rgba(16, 14, 22, 1));
        lampling_picture(u, i, px + 5, py + 2, 43, got ? 1 : 0.07f);
        text_shadow(u, FONT_BOLD, px + 58, py + 1, got ? rgb3(l->accent, 1) : FAINT, got ? l->name : "Not met yet");
        text_wrap(u, FONT_SMALL, px + 58, py + 17, bw - 64, rgba(196, 188, 180, got ? 0.8f : 1), l->where);
        if (!got && f->lampling_tries[i]) text_right(u, FONT_SMALL, px + bw - 8, py + 4, FAINT, TextFormat("%u tries", f->lampling_tries[i]));
        if (with) text_right(u, FONT_SMALL, px + bw - 8, py + 4, PAPER, "comes along");
        if (over && got && u->pressed) { play_order(a, ACT_LAMPLING, with ? 0 : i + 1u, 0); sound_play(&a->sound, S_CLICK, 0.4f, 0); }
    }
}
