/* pad.h - a gamepad. The left stick walks, the right one looks. In panels and before the game the left stick
   moves a pointer, so that everything a mouse can reach is reached. Whoever touches the mouse gets it back. */

static F32 pad_axis(int axis) { F32 v = GetGamepadAxisMovement(0, axis), s = fabsf(v); return s < 0.18f ? 0 : (v > 0 ? 1.0f : -1.0f) * minf(1, (s - 0.18f) / 0.78f); }
static int pad_new(int button) { return IsGamepadButtonPressed(0, button); }
static int pad_held(int button) { return IsGamepadButtonDown(0, button); }
/* Triggers are axes on the desktop and buttons in a browser. */
static int pad_trigger(int axis, int button) { return pad_held(button) || (GetGamepadAxisCount(0) > axis && GetGamepadAxisMovement(0, axis) > 0.4f); }

/* Runs after the mouse was read. */
static void pad_pointer(App *a, F32 dt)
{
    Ui *u = &a->ui; Vector2 d = GetMouseDelta(); int i, any = 0, here = a->mode != MODE_PLAY || a->panel != PANEL_NONE; F32 x, y;
    a->pad_use = 0; a->pad_x = a->pad_y = 0;
    if (!IsGamepadAvailable(0)) { a->pad = 0; return; }
    for (i = GAMEPAD_BUTTON_LEFT_FACE_UP; i <= GAMEPAD_BUTTON_RIGHT_THUMB; i++) any |= pad_held(i);
    x = pad_axis(GAMEPAD_AXIS_LEFT_X); y = pad_axis(GAMEPAD_AXIS_LEFT_Y);
    if (any || x != 0 || y != 0 || pad_axis(GAMEPAD_AXIS_RIGHT_X) != 0 || pad_axis(GAMEPAD_AXIS_RIGHT_Y) != 0) { if (!a->pad) { a->pad = 1; a->pad_mx = u->w / 2; a->pad_my = u->h * 0.6f; } }
    else if (fabsf(d.x) + fabsf(d.y) > 6 || u->pressed || a->touch) a->pad = 0;
    if (!a->pad) return;
    u->pressed = u->down = u->right_pressed = 0; u->mx = u->my = -1000;
    if (a->mode != a->pad_mode || a->panel != a->pad_panel) { a->pad_mode = a->mode; a->pad_panel = a->panel; a->pad_shown = a->panel != PANEL_PERSON; }
    if (!here) { a->pad_x = x; a->pad_y = -y; return; }
    if (x != 0 || y != 0) { a->pad_shown = 1; a->pad_mx = clampf(a->pad_mx + x * fabsf(x) * 640 * dt, 2, u->w - 2); a->pad_my = clampf(a->pad_my + y * fabsf(y) * 640 * dt, 2, u->h - 2); }
    if (a->mode != MODE_PLAY) a->pad_use = pad_new(GAMEPAD_BUTTON_MIDDLE_RIGHT);
    if (!a->pad_shown) { a->pad_use = pad_new(GAMEPAD_BUTTON_RIGHT_FACE_DOWN); return; }
    u->mx = a->pad_mx; u->my = a->pad_my; u->pressed = pad_new(GAMEPAD_BUTTON_RIGHT_FACE_DOWN); u->down = pad_held(GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
}
static void pad_draw(App *a)
{
    const Ui *u = &a->ui; F32 x = a->pad_mx, y = a->pad_my;
    if (!a->pad || !a->pad_shown || (a->mode == MODE_PLAY && !a->panel)) return;
    disc(u, x, y, 9, rgba(20, 14, 26, 0.55f)); ring(u, x, y, 5.5f, 8, 0, 360, EMBER); disc(u, x, y, 2.2f, WHITE);
}
static void pad_play(App *a, F32 dt)
{
    static const int FACE[4] = { GAMEPAD_BUTTON_RIGHT_FACE_LEFT, GAMEPAD_BUTTON_RIGHT_FACE_UP, GAMEPAD_BUTTON_RIGHT_TRIGGER_1, 0 };
    U32 i; int shift, right, left; F32 look = 2.7f * (0.4f + 1.2f * a->settings.turn), rx, ry;
    if (!a->pad || a->chatting) return;
    if (pad_new(GAMEPAD_BUTTON_MIDDLE_RIGHT)) { panel_toggle(a, a->panel ? a->panel : PANEL_MENU); return; }
    if (pad_new(GAMEPAD_BUTTON_MIDDLE_LEFT)) { panel_toggle(a, PANEL_MAP); return; }
    if (a->panel) { if (pad_new(GAMEPAD_BUTTON_RIGHT_FACE_RIGHT)) panel_toggle(a, a->panel); return; }
    rx = pad_axis(GAMEPAD_AXIS_RIGHT_X); ry = pad_axis(GAMEPAD_AXIS_RIGHT_Y);
    if (rx != 0 || ry != 0) { a->cam_yaw = angle_wrap(a->cam_yaw - rx * look * dt); a->cam_pitch = clampf(a->cam_pitch + ry * look * 0.6f * dt, -0.25f, 1.35f); a->looked = 1.2f; }
    shift = pad_held(GAMEPAD_BUTTON_LEFT_TRIGGER_1);
    right = pad_trigger(GAMEPAD_AXIS_RIGHT_TRIGGER, GAMEPAD_BUTTON_RIGHT_TRIGGER_2); left = pad_trigger(GAMEPAD_AXIS_LEFT_TRIGGER, GAMEPAD_BUTTON_LEFT_TRIGGER_2);
    for (i = 0; i < 4u; i++)
    {   /* pressed and held are told apart, as with the keys */
        int down = FACE[i] ? pad_held(FACE[i]) : right, fresh = FACE[i] ? pad_new(FACE[i]) : right && !a->pad_right;
        if (down) play_cast(a, i + (shift ? 4u : 0u), fresh);
    }
    if (left && !a->pad_left) target_next(a, 0);
    a->pad_right = right; a->pad_left = left;
    if (pad_new(GAMEPAD_BUTTON_RIGHT_FACE_DOWN))
    {
        if (shift) play_tonic(a);
        else if (a->near_id) play_touch_thing(a, a->near_id);
        else if (letter_here(a)) play_dig(a);
        else if (a->shore || a->frame.fish_state) play_fish(a);
        else a->jump_held = 1;
    }
    if (pad_new(GAMEPAD_BUTTON_RIGHT_FACE_RIGHT)) { if (shift) play_order(a, ACT_RIDE, 0, 0); else a->roll_wish = 4; }
    if (pad_new(GAMEPAD_BUTTON_LEFT_THUMB)) a->auto_run = !a->auto_run;
    if (pad_new(GAMEPAD_BUTTON_RIGHT_THUMB)) a->cam_dist = a->cam_dist > 9 ? 4.2f : a->cam_dist > 5.5f ? 12.0f : 7.0f;
    if (a->spark_open)
    {
        static const int PICK[SPARK_CHOICES] = { GAMEPAD_BUTTON_LEFT_FACE_LEFT, GAMEPAD_BUTTON_LEFT_FACE_UP, GAMEPAD_BUTTON_LEFT_FACE_RIGHT };
        for (i = 0; i < SPARK_CHOICES; i++) if (pad_new(PICK[i])) play_spark(a, i);
        return;
    }
    if (pad_new(GAMEPAD_BUTTON_LEFT_FACE_LEFT)) panel_toggle(a, PANEL_HERO);
    if (pad_new(GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) panel_toggle(a, PANEL_QUESTS);
    if (pad_new(GAMEPAD_BUTTON_LEFT_FACE_UP)) panel_toggle(a, PANEL_TALENTS);
    if (pad_new(GAMEPAD_BUTTON_LEFT_FACE_DOWN)) trip_next(a);
}
