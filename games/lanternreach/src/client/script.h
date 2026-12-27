/* script.h - the client driven by words on its command line, for tests and pictures:
     lanternreach new 2 Rowan  play 300  bot 1 play 900  panel 4 shot /tmp/map.png
   Time is counted, not measured, so a slow machine sees the same game. */
static void script_time(App *a, U32 ticks) { U32 i; for (i = 0; i < ticks; i++) { tune_read(&a->tuner, &a->tune); app_time(a, TICK_DT); if (a->mode == MODE_PLAY && a->has_frame) { a->scene.light_count = a->scene.near_count = 0; a->gfx.v.time = a->time; fx_step(a, TICK_DT); play_stage(a, TICK_DT); fx_places(a, TICK_DT); } } }
#if defined(LR_CHEATS)
int solo_cheat(Hall *h, U32 guest, const char *what, F32 a, F32 b);
/* cheat WORD a b */
static int script_cheat(App *a, int count, char **w, int *i)
{
    if (!strcmp(w[*i], "meet")) { U32 k, who = 0; F32 best = 1e9f; for (k = 0; k < ACTOR_MAX; k++) if (a->actors[k].id && a->actors[k].t.kind == KIND_PLAYER && a->actors[k].id != a->frame.self && dist2(a->actors[k].x, a->actors[k].z, a->px, a->pz) < best) { who = k; best = dist2(a->actors[k].x, a->actors[k].z, a->px, a->pz); } if (best < 1e8f) solo_cheat(a->hall, a->guest, "goto", a->actors[who].x + 2, a->actors[who].z + 2); *i += 1; return 1; }
    if (strcmp(w[*i], "cheat") || *i + 3 >= count) return 0;
    if (!solo_cheat(a->hall, a->guest, w[*i + 1], (F32)atof(w[*i + 2]), (F32)atof(w[*i + 3]))) printf("no cheat %s\n", w[*i + 1]);
    *i += 4; return 1;
}
#endif
static int script_run(App *a, int count, char **w)
{
    int i = 1; F32 v;
    #define WORD(name, n) (!strcmp(w[i], name) && i + (n) < count)
    if (WORD("size", 2)) { SetWindowSize(atoi(w[i + 1]), atoi(w[i + 2])); PollInputEvents(); i += 3; } app_begin(a);
    while (i < count)
    {
        if (WORD("new", 2)) { Character *c = &a->settings.characters[0]; memset(c, 0, sizeof *c); c->class_id = (U8)atoi(w[i + 1]); text_copy(c->name, NAME_MAX_LR, w[i + 2]); c->token[0] = (U8)(1 + c->class_id); c->token[5] = 9; memcpy(c->token + 8, w[i + 2], minu(8, (U32)strlen(w[i + 2]))); c->look[0] = 1; c->look[1] = 9; c->look[2] = 2; c->level = 1; title_enter(a, 0, 0); i += 3; }
        else if (WORD("join", 1)) { text_copy(a->settings.server, 64, w[i + 1]); title_enter(a, 0, 1); i += 2; }
        else if (WORD("play", 1)) { script_time(a, (U32)atoi(w[i + 1])); i += 2; }
        else if (WORD("wait", 1)) { double t = GetTime() + atof(w[i + 1]); while (GetTime() < t) { double before = GetTime(); while (GetTime() - before < TICK_DT) { struct timespec s = { 0, 2000000 }; nanosleep(&s, NULL); } script_time(a, 1); } i += 2; }
        else if (WORD("bot", 1)) { a->bot_plays = atoi(w[i + 1]); bot_init(&a->bot, 7); i += 2; }
        else if (WORD("panel", 1)) { a->panel = (U32)atoi(w[i + 1]); a->panel_time = 0; i += 2; }
        else if (WORD("tab", 1)) { a->tab = (U32)atoi(w[i + 1]); a->panel_time = 1; i += 2; }
        else if (WORD("talk", 1)) { Actor *q = NULL; U32 k; for (k = 0; k < ACTOR_MAX; k++) if (a->actors[k].id && a->actors[k].t.kind == KIND_PERSON && a->actors[k].t.type == (U32)atoi(w[i + 1])) q = &a->actors[k]; if (q) person_open(a, q); else printf("nobody here is %s\n", w[i + 1]); i += 2; }
        else if (WORD("quest", 1)) { a->quest_open = (U32)atoi(w[i + 1]); i += 2; }
        else if (WORD("mode", 1)) { a->mode = (U32)atoi(w[i + 1]); i += 2; }
        else if (WORD("class", 1)) { a->create_class = (U32)atoi(w[i + 1]); i += 2; }
        else if (WORD("touch", 1)) { a->touch = atoi(w[i + 1]); i += 2; }
        else if (WORD("hide", 1)) { a->hide = atoi(w[i + 1]); i += 2; }
        else if (WORD("look", 3)) { a->cam_yaw = (F32)atof(w[i + 1]); a->cam_pitch = (F32)atof(w[i + 2]); a->cam_dist = (F32)atof(w[i + 3]); i += 4; }
        else if (WORD("walk", 3)) { a->demo = 1; a->demo_x = (F32)atof(w[i + 1]); a->demo_z = (F32)atof(w[i + 2]); script_time(a, (U32)atoi(w[i + 3])); a->demo = 0; i += 4; }
        else if (WORD("cast", 1)) { play_cast(a, (U32)atoi(w[i + 1]), 1); i += 2; }
        else if (WORD("order", 3)) { play_order(a, (U32)atoi(w[i + 1]), (U32)atoi(w[i + 2]), (U32)atoi(w[i + 3])); i += 4; }
        else if (WORD("say", 2)) { link_say(&a->link, (U32)atoi(w[i + 1]), w[i + 2]); i += 3; }
        else if (WORD("where", 0)) { Actor *q = actor_find(a, a->target); printf("at %.1f %.1f, foe %s %.1f away, health %u\n", (double)a->px, (double)a->pz, q ? actor_name(q) : "none", q ? (double)distance(a->px, a->pz, q->x, q->z) : 0.0, q ? q->t.health : 0u); i += 1; }
        else if (WORD("trip", 0)) { trip_next(a); i += 1; }
        else if (WORD("trip_to", 2)) { trip_begin(a, TRIP_POINT, 0, (F32)atof(w[i + 1]), (F32)atof(w[i + 2])); i += 3; }
        else if (WORD("foe", 0)) { U32 k; a->target = 0; for (k = 0; k < 4u && !a->target; k++) { target_next(a, 1); if (!a->target) a->face = angle_wrap(a->face + PI_F / 2); } i += 1; }
        else if (WORD("click", 2)) { U32 k; for (k = 0; k < 2u; k++) { app_sizes(a); app_pointer(a); a->ui.mx = (F32)atof(w[i + 1]); a->ui.my = (F32)atof(w[i + 2]); a->ui.pressed = k == 1u; app_picture(a, TICK_DT * 0.5f); app_glass(a); EndDrawing(); } a->ui.pressed = 0; i += 3; }
        else if (WORD("quality", 1)) { a->settings.flags = (a->settings.flags & ~3u) | (U32)atoi(w[i + 1]); i += 2; }
        else if (WORD("time", 1))       /* how long a picture takes here, the video card waited for */
        {
            U32 k, n = (U32)atoi(w[i + 1]); double from = 0; U8 dot[4]; for (k = 0; k <= n; k++) { app_sizes(a); app_pointer(a); a->frame_count++; app_picture(a, TICK_DT * 0.5f); glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, dot); EndDrawing(); if (!k) from = GetTime(); }
            printf("quality %u: %.0f ms a picture, %u draws, %u triangles, %ux%u\n", a->settings.flags & 3u, (GetTime() - from) * 1000 / n, a->gfx.draws, a->gfx.triangles, a->gfx.scene_w, a->gfx.scene_h); i += 2;
        }
        else if (WORD("shot", 1)) { a->shot = 1; text_copy(a->shot_name, sizeof a->shot_name, w[i + 1]); tune_read(&a->tuner, &a->tune); app_sizes(a); app_pointer(a); a->ui.mx = a->ui.my = -100; a->frame_count++; app_picture(a, TICK_DT * 0.5f); app_glass(a); rlDrawRenderBatchActive(); { Image im; im.width = GetScreenWidth(); im.height = GetScreenHeight(); im.data = rlReadScreenPixels(im.width, im.height); im.mipmaps = 1; im.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8; ExportImage(im, a->shot_name); UnloadImage(im); } EndDrawing(); printf("%s: %u draws, %u triangles, %u parts, %u sprites, level %u, %u/%u health, %.0f %.0f %.0f space %u\n", a->shot_name, a->gfx.draws, a->gfx.triangles, a->stage.count, a->fx.sprite_count, a->frame.level, a->frame.health, a->frame.health_max, a->px, a->py, a->pz, a->space); a->shot = 0; i += 2; }
        else if (WORD("bite", 0)) { U32 k; for (k = 0; k < 900u && a->frame.fish_state != FISH_BITING; k++) script_time(a, 1); i += 1; }
        else if (WORD("friend", 0)) { U32 k, n = 0; for (k = 0; k < ACTOR_MAX && n < 2u; k++) if (a->actors[k].id && a->actors[k].t.kind == KIND_PLAYER && a->actors[k].id != a->frame.self) { play_order(a, ACT_FRIEND, 0, a->actors[k].id); n++; } i++; }
        else if (WORD("invite", 0)) { U32 k, who = 0; F32 best = 1e9f; for (k = 0; k < ACTOR_MAX; k++) if (a->actors[k].id && a->actors[k].t.kind == KIND_PLAYER && a->actors[k].id != a->frame.self) { F32 d = dist2(a->actors[k].x, a->actors[k].z, a->px, a->pz); if (d < best) { best = d; who = a->actors[k].id; } } if (who) play_order(a, ACT_INVITE, 0, who); else printf("nobody near\n"); i += 1; }
        else if (WORD("use", 0)) { if (a->near_id) play_touch_thing(a, a->near_id); i += 1; }
        else if (WORD("pick", 2)) { a->market_pick = (U32)atoi(w[i + 1]) + 1u; a->market_price = (U32)atoi(w[i + 2]); i += 3; }
        else if (WORD("tap", 2)) { U32 k; for (k = 0; k < ACTOR_MAX; k++) if (a->actors[k].id && a->actors[k].t.kind == (U32)atoi(w[i + 1]) && a->actors[k].t.type == (U32)atoi(w[i + 2])) { play_touch_thing(a, a->actors[k].id); break; } i += 3; }
        else if (WORD("letter", 1)) { if (a->letter_slot && atoi(w[i + 1])) play_dig(a); else trip_begin(a, TRIP_POINT, 0, a->letter_x, a->letter_z); i += 2; }
        else if (WORD("near", 1)) { U32 k, who = 0; F32 best = 1e9f; for (k = 0; k < ACTOR_MAX; k++) if (a->actors[k].id && a->actors[k].t.kind == KIND_PLAYER && a->actors[k].id != a->frame.self) { F32 d = dist2(a->actors[k].x, a->actors[k].z, a->px, a->pz); if (d < best) { best = d; who = a->actors[k].id; } } if (who) { a->target = who; play_order(a, (U32)atoi(w[i + 1]), 0, who); } else printf("nobody near\n"); i += 2; }
        else if (WORD("day", 1)) { a->day = (F32)atof(w[i + 1]); i += 2; }
#if defined(LR_CHEATS)
        else if (WORD("parade", 3)) { parade = (U32)atoi(w[i + 1]); parade_action = (U32)atoi(w[i + 2]); parade_speed = (F32)atof(w[i + 3]); i += 4; }
        else if (script_cheat(a, count, w, &i)) { }
#endif
        else { printf("what is \"%s\"?\n", w[i]); return 1; }
    }
    #undef WORD
    (void)v; app_end(a); return 0;
}
