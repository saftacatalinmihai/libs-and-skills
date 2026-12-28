/* app.h - everything the client remembers between two frames, in one struct.
   Nothing in it points into code, so the library can be swapped while the game runs. */

#define SAMPLES     12u
#define ACTOR_MAX   192u
#define PARTICLE_MAX 5000u
#define SPRITE_MAX  7000u
#define DECAL_VERTS 60000u
#define STEPS_KEPT  64u

typedef struct { U32 tick; F32 x, y, z, face; U8 state, life, progress, action, action_count; } Sample;
typedef struct {
    U32 id; WireTraits t; Sample s[SAMPLES]; U32 newest, count;
    F32 x, y, z, face, life, progress; U32 state;           /* as shown in this picture */
    F32 speed, phase, action_time, air, dead, roll, hurt, cast, top, vertical, age, gone, turn; U32 action, action_seen;
    F32 say_time; char say[SAY_MAX_LR]; int fresh;
    struct { F32 x, y, z, face, speed, phase, idle, goal_x, goal_z, glad; U32 kind; } pal;      /* the lampling that trots along; only pictures know where it is */
} Actor;

/* ---- effects ---- */
enum { SPRITE_DOT, SPRITE_SPARK, SPRITE_RING, SPRITE_FLAME, SPRITE_BEAM, SPRITE_STAR, SPRITE_SMOKE };
static const U8 BEACON_PLACE[ZONE_COUNT] = { AT_BEACON_MOOR, AT_BEACON_THISTLE, AT_BEACON_SALT, AT_BEACON_BELFRY, AT_BEACON_CINDER };
typedef struct { F32 x, y, z, size, sx, sy, sz, spin; U8 color[4], kind[4]; } Sprite;
CHECK_SIZE(sprite_is_forty_bytes, sizeof(Sprite) == 40);
typedef struct { F32 x, y, z; F32 inside[4]; U8 color[4]; } DecalVert;
CHECK_SIZE(decal_vert_is_32_bytes, sizeof(DecalVert) == 32);
typedef struct { F32 x, y, z, vx, vy, vz, age, life, size, grow, gravity, drag, spin, stretch; U8 color[4], kind, glow; } Particle;
typedef struct { F32 x, z, y, r0, r1, age, life; U8 color[4]; U32 kind; F32 face, half; } Mark;    /* painted on the ground: kind of FS_DECAL * 2 */
typedef struct { U32 source, target, ability; F32 age, life, x, y, z, side; int live; } Bolt;
typedef struct { F32 x, y, z, age, life, size, vx; U32 of; U8 color[4]; char text[24]; } Floater;
typedef struct { F32 ax, ay, az, bx, by, bz, age, life, width; U8 color[4]; } Beam;

typedef struct {
    Particle p[PARTICLE_MAX]; U32 next;
    Mark marks[64]; U32 mark_next; Bolt bolts[48]; U32 bolt_next; Floater floaters[64]; U32 floater_next; Beam beams[48]; U32 beam_next;
    Sprite sprites[SPRITE_MAX]; U32 sprite_count;
    DecalVert decals[DECAL_VERTS]; U32 decal_count;
    U32 sprite_vao, decal_vao, decal_vbo;
    U32 rng; F32 emit, splash;
} Fx;

/* ---- sound: voices made of a few numbers ---- */
enum { WAVE_SINE, WAVE_TRIANGLE, WAVE_SAW, WAVE_NOISE, WAVE_BELL, WAVE_PLUCK };
typedef struct { F32 phase, phase2, f0, f1, age, attack, life, volume, pan, low, cut, noise; U32 wave; int live, music; F32 delay; } Voice;
#define VOICES 72u
typedef struct {
    AudioStream stream; int ready; Voice voices[VOICES];
    F32 sound_volume, music_volume, reverb[2][24000]; U32 reverb_at;
    double beat; U32 step, zone, bar, rng; F32 fight, hush, inside, night, mood, rain, rain_low[4]; int menu;
    F32 last[64];                   /* when a kind of sound was last played */
} Audio;

/* ---- drawing on glass ---- */
enum { FONT_SMALL, FONT_TEXT, FONT_BOLD, FONT_LARGE, FONT_TITLE, FONT_HUGE, FONT_COUNT };
typedef struct {
    Font font[FONT_COUNT]; F32 font_size[FONT_COUNT]; F32 scale, built_scale; F32 w, h;     /* w and h in points */
    Texture2D icons, map; RenderTexture2D items; int round;      /* round: slots are discs, for thumbs */
   
    F32 mx, my; int pressed, down, released, right_pressed; int taken, taken_last;                       /* the pointer; taken: some panel used it */
    U32 hot; F32 tip_time; char tip_title[64], tip[512]; U8 tip_color[3]; F32 tip_x, tip_y; int tip_on;
    F32 cover[4];                   /* the last board drawn: x, y, w, h */
    F32 glow[256];                  /* one per widget, for soft highlights */
} Ui;

enum { NET_NONE, NET_SOLO, NET_UDP, NET_WEB };
enum { MODE_TITLE, MODE_CREATE, MODE_JOIN, MODE_PLAY };
enum { TRIP_NONE, TRIP_QUEST, TRIP_PERSON, TRIP_POINT, TRIP_THING };      /* trip.h */
enum { PANEL_NONE, PANEL_HERO, PANEL_TALENTS, PANEL_QUESTS, PANEL_MAP, PANEL_DEEDS, PANEL_MENU, PANEL_PERSON, PANEL_HELP, PANEL_TRADE, PANEL_PEOPLE, PANEL_COUNT };
enum { TAB_TALK, TAB_SHOP, TAB_SMITH, TAB_DESCEND, TAB_BOUNTY, TAB_LOOK, TAB_MARKET };

typedef struct { F32 x, y; int id, live, role; F32 start_x, start_y, age; } Finger;          /* role: 1 stick, 2 look, 3 button */

#include "tune.h"

typedef struct {
    Gfx gfx; Scene scene; Stage stage; Fx fx; Audio sound; Ui ui; Settings settings; View_Tune tune;
    Island *island; Hall *hall; U32 guest; int hall_ready; struct Wanderer *wanderers;
    /* connection */
    Link link; int link_ready; U32 net; int socket; double net_time, step_time, silence; char net_text[96]; int awake;     /* how many play on the server this page came from, -1: it came from no server */
     U32 bytes_in, bytes_out; F32 lag;
    /* who we are */
    U32 mode, slot, create_class; U8 create_look[4], look_try[4]; int look_open; F32 look_far; char create_name[16]; F32 create_turn; int naming;
    /* the picture of the world */
    WireFrame frame; int has_frame; U32 frame_tick; double play_tick;
    Actor actors[ACTOR_MAX]; U32 event_seen, said_seen;
    Motion motion, before; F32 offset[3]; U32 sequence; MoveInput steps[STEPS_KEPT]; U32 step_sequence[STEPS_KEPT]; F32 speed;
    F32 px, py, pz, face, walk_yaw; U32 space; int moving; F32 turned;      /* turned: time left of facing the target */
    F32 cam_yaw, cam_pitch, cam_dist, cam_now, cam_lift, shake, cam_y; Vector3 eye;
    U32 quarry[QUEST_COUNT + BOUNTY_SLOTS]; U32 trip, trip_what; F32 trip_x, trip_z, trip_best, trip_wait, way_off, way_time, own_action, wait_shown, looked, dragged, demo_x, demo_z; U32 struck; int auto_attack, approach, hide, drag, demo; Vector3 look_at;
    U32 target; int jump_held, roll_wish, auto_run; F32 cooldown_shown[ABILITY_SLOTS], act_wait, queued_time; U32 queued;
    U32 near_id, near_kind;         /* what E would touch */
    F32 wear_wait;
    U32 hold_wave, hold_low, records_of;     /* the last lamp: the wave and the lack of light last spoken of; which table of the best is open */
    F32 watch_hold[WATCH_LAMPS];    /* how far the lamps have turned, as shown */
    Item letter; U32 letter_slot; F32 letter_x, letter_z, circle_x, circle_z;      /* letters.h; slot + 1 in the bag, 0: none */
    U32 market_view, market_page, market_pick, market_price; F32 market_ask;        /* pick: bag slot + 1 */
    int shore; U32 fish_seen; F32 fish_dip;      /* water to fish in, right ahead; what the line did last */
    F32 day, time, dt, hurt, fade, level_flash, zone_time; U32 zone_shown; F32 zone_flames[ZONE_COUNT];
    char big[80], small[120]; F32 big_time; U8 big_color[3];
    struct { char text[90]; F32 age; U8 color[3]; } notes[6]; U32 note_next;
    struct { char who[24], text[80]; U8 color[3]; F32 age; } chat[60]; U32 chat_count; int chatting; char chat_text[60]; U32 chat_kind; F32 chat_wake;
    U32 words; char whisper_to[NAME_MAX_LR], whisper_from[NAME_MAX_LR]; WireMember friends[FRIEND_MAX];     /* words.h; as they were in the last frame */
    int trading, trade_end_sent; U32 send_away;      /* trade seen; its end was asked for; who gets sent from the lodge, 1: oneself */
    struct { Item item; F32 age; } loot[5]; U32 loot_next;
    struct { F32 age; U32 descent, depth, seconds, par; int swift, on; } result;
    /* panels */
    U32 panel, person, person_type, tab, quest_open, deed_page, descend_kind, descend_depth, hero_slot; F32 panel_time, scroll; int bag_pick; U32 bind_wait; int leave_ask, show_glow; int pad, pad_use, pad_shown, pad_left, pad_right; U32 pad_mode, pad_panel; F32 pad_x, pad_y, pad_mx, pad_my;     /* pad.h; pad: the last hand was on it */
    U32 spark_seen; int spark_open; F32 spark_wait;     /* the cards of sim_spark.h */
    F32 life_ghost, foe_ghost; U32 foe_ghost_id; F32 reveal; U8 seen[DIG_N][DIG_N]; U32 seen_seed; U32 track_quest;
    Finger fingers[8]; int touch, touches, touch_id[8], pointer_id; Vector2 touch_at[8];     /* app_touches; pointer_id: the finger that presses buttons, + 1 */ F32 stick_x, stick_y; U32 touch_jump;
    int tips_done; U32 hint; F32 hint_time; U32 hint_seen;
    Tune tuner; int tuning; U32 reloads; double save_due;
    Bot bot; int bot_plays; F32 title_time; int edit_server; char status[64];
    U32 frame_count; F32 frame_ms, ease, ease_wait, ease_from, ease_ms, ease_rest, ease_calm, ease_floor;       /* how much smaller the 3D is drawn, and the trial that runs: see app_ease */
    int quit, save_settings, unchosen;       /* unchosen: nobody picked how fine the pictures are, so the game may */
    /* pictures on demand, for tests */
    int shot; char shot_name[128];
} App;

static Actor *actor_find(App *a, U32 id) { U32 i; if (id) for (i = 0; i < ACTOR_MAX; i++) if (a->actors[i].id == id) return &a->actors[i]; return NULL; }
static F32 app_ground(const App *a, F32 x, F32 z) { return a->space ? 0.0f : island_height(a->island, x, z); }
static const WireTraits *frame_traits(const App *a, U32 id) { U32 i; if (id && a->has_frame) for (i = 0; i < BODY_MAX; i++) if (a->frame.bodies[i].id == id) return &a->frame.traits[i]; return NULL; }
static const WireBody *frame_body(const App *a, U32 id) { U32 i; if (id && a->has_frame) for (i = 0; i < BODY_MAX; i++) if (a->frame.bodies[i].id == id) return &a->frame.bodies[i]; return NULL; }
