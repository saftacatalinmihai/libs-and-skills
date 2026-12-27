/* wire.h - everything that crosses the network, as flat structs without pointers.
   marshal_stream sends the difference between two WireFrames in 16-byte blocks, so
   fields that change together sit together. Bump LR_SCHEMA on any change here. */
#ifndef LR_WIRE_H
#define LR_WIRE_H
#include "place.h"

#define LR_SCHEMA     0x4c520014u
#define LR_PORT       7777u
#define PUBLISH_EVERY 2u            /* ticks: 15 updates a second */
#define NAME_MAX_LR   16u
#define SAY_MAX_LR    60u

/* ---- client to server ---- */
enum {
    ACT_NONE, ACT_CAST, ACT_USE, ACT_WEAR, ACT_UNWEAR, ACT_SELL, ACT_BUY, ACT_BREAK, ACT_STRENGTHEN, ACT_TALENT, ACT_QUEST_TAKE,
    ACT_QUEST_DONE, ACT_QUEST_DROP, ACT_INTERACT, ACT_INVITE, ACT_ACCEPT, ACT_DECLINE, ACT_LEAVE, ACT_DESCEND, ACT_EXIT, ACT_RIDE,
    ACT_HIRE, ACT_EMOTE, ACT_RELEASE, ACT_TITLE, ACT_SELL_JUNK, ACT_BOUNTY, ACT_SWAP, ACT_DUEL, ACT_REFORGE, ACT_TRAVEL,
    ACT_TRADE, ACT_OFFER, ACT_OFFER_GOLD, ACT_AGREE, ACT_TRADE_END, ACT_LODGE_INVITE, ACT_LODGE_LEAVE, ACT_DAILY, ACT_FISH, ACT_WATCH, ACT_LAMPLING, ACT_SEEK, ACT_COOK, ACT_GLOW, ACT_SPARK, ACT_LOOK, ACT_MARKET_LOOK, ACT_MARKET_OFFER, ACT_MARKET_BUY, ACT_MARKET_BACK, ACT_FRIEND, ACT_HOLD, ACT_COUNT
};
typedef struct { U32 sequence; U16 type, a; U32 b; } WireAction;    /* repeated until acknowledged */
enum { SAY_NONE, SAY_JOIN, SAY_NEAR, SAY_ALL, SAY_PARTY, SAY_LODGE, SAY_FOUND, SAY_WHISPER };       /* SAY_FOUND: the name of a new lodge; SAY_WHISPER: a name, then the words */
enum { INVITE_PARTY, INVITE_DUEL, INVITE_TRADE, INVITE_LODGE };
#define INPUT_MOVES 8u
/* What say holds with SAY_JOIN. The token is the key to one character: whoever has it is them. */
typedef struct { U8 token[16]; char name[NAME_MAX_LR]; U8 class_id, look[4]; } JoinText;
enum { DENIED_NONE, DENIED_WAIT, DENIED_NAME, DENIED_TAKEN, DENIED_FULL };
typedef struct {
    U32 move_sequence;              /* of moves[INPUT_MOVES-1]; the others precede it */
    U32 target;                     /* entity id */
    MoveInput moves[INPUT_MOVES];   /* eight ticks of history: seven lost packets lose nothing */
    WireAction actions[2];
    U32 say_sequence;
    U8  say_kind;
    char say[59];
} WireInput;
CHECK_SIZE(wire_input_fits, sizeof(WireInput) == 128);

/* ---- server to client ---- */
enum { KIND_NONE, KIND_PLAYER, KIND_MOB, KIND_PERSON, KIND_WARNING, KIND_PATCH, KIND_LOOT, KIND_NODE, KIND_CHEST, KIND_BEACON, KIND_STAIR };
enum { NODE_BLOOM, NODE_ORE };
enum { CHEST_ISLAND, CHEST_SIDE, CHEST_LAST, CHEST_BURIED, CHEST_LAMP, CHEST_WELL, CHEST_BELL };      /* types of KIND_CHEST; the last three are the curios of side rooms */
#define WELL_PRICE 15u         /* gold for each level of the place */
enum {
    ACTION_IDLE, ACTION_SWING, ACTION_THRUST, ACTION_CAST, ACTION_RAISE, ACTION_LEAP, ACTION_SLAM, ACTION_HURT, ACTION_DIE,
    ACTION_WAVE, ACTION_BOW, ACTION_DANCE, ACTION_CHEER, ACTION_SIT, ACTION_LAUGH, ACTION_FISH, ACTION_COUNT
};
enum { ES_DEAD = 1, ES_FIGHT = 2, ES_RIDE = 4, ES_ROLL = 8, ES_SWIM = 16, ES_AIR = 32, ES_CAST = 64, ES_GLEAM = 128 };
typedef struct {                    /* changes all the time */
    U32 id;
    U16 x, z;                       /* 1/40 m */
    S16 y;                          /* 1/40 m */
    U8  face, action, action_count, state, life, progress;  /* life 0..255; progress of a cast or a warning */
} WireBody;
CHECK_SIZE(wire_body_is_a_block, sizeof(WireBody) == 16);
enum { SHAPE_DISC, SHAPE_WEDGE, SHAPE_STRIP, SHAPE_DONUT };
typedef struct {                    /* changes rarely */
    U8  kind, type, level, flags;   /* type: class, creature, person, node or warning shape */
    U32 target;
    U32 health, health_max;         /* warnings: radius and width in centimetres */
    U8  auras[6], size, title;      /* size in tenths */
    U8  look[4], weapon_glow, coat_glow, side, lampling;   /* glow: rarity of what is worn; side in a long watch; who trots along, + 1 */
    char name[NAME_MAX_LR], lodge[NAME_MAX_LR];
} WireTraits;
CHECK_SIZE(wire_traits_is_four_blocks, sizeof(WireTraits) == 64);
enum { TF_ELITE = 1, TF_BOSS = 2, TF_WORLD = 4, TF_COMPANION = 8, TF_GLEAM = 16, TF_HOSTILE = 32, TF_MINE = 64, TF_USED = 128 };      /* TF_USED on a player: the game itself plays them */

enum {
    EV_NONE, EV_HIT, EV_HEAL, EV_MISS, EV_BOLT, EV_CAST, EV_KILL, EV_XP, EV_GOLD, EV_ITEM, EV_LEVEL, EV_QUEST, EV_QUEST_READY,
    EV_QUEST_DONE, EV_DEED, EV_NOTICE, EV_BLAST, EV_AURA, EV_BOUNTY, EV_RESULT, EV_TAKE, EV_DROP
};
enum { HIT_CRIT = 1, HIT_ABSORB = 2, HIT_TICK = 4, HIT_HEAVY = 8 };
/* EV_NOTICE values: things the player should read once */
enum {
    NOTE_NONE, NOTE_NO_TARGET, NOTE_TOO_FAR, NOTE_NOT_READY, NOTE_NO_RESOURCE, NOTE_NO_CHARGE, NOTE_BAG_FULL, NOTE_NO_GOLD, NOTE_LEVEL,
    NOTE_TIDE_SOON, NOTE_TIDE_NOW, NOTE_TIDE_HELD, NOTE_TIDE_LOST, NOTE_TIDE_OVER, NOTE_TERROR, NOTE_PARTY_FULL, NOTE_INVITED, NOTE_JOINED,
    NOTE_LEFT, NOTE_IN_FIGHT, NOTE_DESCENT_DONE, NOTE_DESCENT_LATE, NOTE_LEADER_ONLY, NOTE_LEARNED, NOTE_LAMP, NOTE_ZONE, NOTE_NO_GLIM,
    NOTE_SEALED, NOTE_NO_SIGHT, NOTE_DUEL, NOTE_DUEL_WON, NOTE_STRONGER, NOTE_FACING, NOTE_NO_STAG, NOTE_NEW_DEPTH,
    NOTE_LODGE, NOTE_LODGE_LEVEL, NOTE_LODGE_NAME, NOTE_TRADE, NOTE_DAILY, NOTE_FISH, NOTE_WATCH, NOTE_WATCH_LAMP, NOTE_LAMPLING, NOTE_SEEK, NOTE_SUPPER, NOTE_GLOW, NOTE_REST, NOTE_LETTER, NOTE_MARKET, NOTE_FRIEND, NOTE_COUNT
};
typedef struct { U8 kind, a; U16 flags; U32 source, target; S32 value; } WireEvent;
CHECK_SIZE(wire_event_is_a_block, sizeof(WireEvent) == 16);

enum { QS_ACTIVE = 1, QS_READY = 2 };
typedef struct { U8 id, count, state, reserved; } WireQuest;      /* id + 1; 0 empty */
typedef struct { U8 kind, target, count, need; } Bounty;         /* need 0: none */
typedef struct { U8 kind, seconds; U16 reserved; } WireAura;
typedef struct { U32 id; U8 life, resource, level, class_id; U16 x, z; U8 flags, space_same, reserved[2]; char name[NAME_MAX_LR]; } WireMate;
typedef struct { U8 kind; char who[NAME_MAX_LR + 3u]; char text[SAY_MAX_LR]; } WireSaid;   /* 80 bytes */
typedef struct { char name[NAME_MAX_LR]; U8 class_id, descent; U16 depth, seconds, reserved; } WireRecord;
typedef struct { U16 x, z; U8 alive, zone; U16 reserved; } WireTerror;

#define BODY_MAX     96u
#define BAG_MAX      36u
#define QUEST_SLOTS  10u
#define EVENT_RING   40u
#define SAID_RING    6u
#define PARTY_MAX    4u
#define RECORDS_MAX  8u
#define BOUNTY_SLOTS 3u

typedef struct { U16 score[2], won, stood, streak; S8 hold[WATCH_LAMPS]; U8 owner[WATCH_LAMPS], fought[WATCH_LAMPS]; U8 side, winner, begin, rise, kills, deaths, waiting, wait_seconds; U8 reserved; } WireWatch;    /* side 0: not in one; begin, rise: seconds until it starts, until one gets up */

#define TRADE_SLOTS  6u
#define LODGE_SHOWN  8u
#define LODGE_LEVELS 10u
#define LODGE_LIGHT  25u            /* level n+1 needs this times n squared */
#define LODGE_PRICE  250u
typedef struct { char who[NAME_MAX_LR]; U32 gold_mine, gold_theirs, version; Item theirs[TRADE_SLOTS]; U8 mine[TRADE_SLOTS], agreed_mine, agreed_theirs; } WireTrade;      /* mine: bag slot + 1 */
typedef struct { U32 id; char name[NAME_MAX_LR]; U8 level, class_id, rank, zone; } WireMember;
#define FRIEND_MAX   12u
typedef struct { char name[NAME_MAX_LR]; U32 light; U8 level, rank; U16 members, online, reserved; WireMember present[LODGE_SHOWN]; } WireLodge;

#define MARKET_SHOWN 8u
#define MARKET_PRICE_MAX 999999u
enum { MARKET_ALL = 1, MARKET_GEAR, MARKET_GOODS, MARKET_OWN, MARKET_VIEWS = MARKET_OWN };
typedef struct { Item item; U32 price, serial; char who[NAME_MAX_LR]; U8 mine, reserved[3]; } WireLot;
typedef struct { U16 count; U8 view, page, mine, reserved[3]; WireLot lots[MARKET_SHOWN]; } WireMarket;     /* view 0: nobody looks at the board */

enum { TIDE_CALM, TIDE_WARNING, TIDE_HIGH };
typedef struct {
    /* block 0-5: every update */
    U32 tick, self, move_ack, action_ack;
    Motion motion;
    F32 speed;
    U16 resource, charges;          /* resource in tenths */
    U16 wait_all, cast_left, cast_total; U8 cast_ability, self_state;
    U16 cooldown[ABILITY_SLOTS];    /* tenths of a second */
    U32 say_ack, event_count, said_count, target_of_target;
    /* own condition */
    U32 health, health_max, shield, gold;
    U32 xp, xp_next;
    U8  level, class_id, title, talents[TALENT_ROWS], rides, deaths_door;
    U8  look[4], home;
    U16 tonic_wait; U16 kills_shown;
    U16 stats[STAT_COUNT];          /* might, max health, crit %, haste %, ward %, leech %; percents in tenths */
    U16 denied;                     /* why there is no self yet: DENIED_* */
    U32 score;
    WireAura auras[8];
    /* possessions and progress */
    Item bag[BAG_MAX];
    Item worn[SLOT_COUNT];
    WireQuest quests[QUEST_SLOTS];
    U32 quests_done[2];
    U32 deeds, deeds_new;
    Bounty bounties[BOUNTY_SLOTS];
    U16 best_depth[DESCENT_COUNT];
    /* where */
    U32 space, dig_seed;
    U8  descent, depth, omens[3], foes_left, leaders_left, dig_done;    /* at the last lamp: depth DIG_HOLD, omens[0] the gates in use, omens[1] the omen of the wave, omens[2] whether a Bulwark shields it, leaders_left the wave */
    U16 descent_seconds, descent_par;
    U8  sparks[SPARK_COUNT], spark_offer[SPARK_CHOICES], spark_waiting;     /* how many of each; what lies ready, + 1 */
    WireWatch watch;                /* the long watch */
    /* company */
    WireMate mates[PARTY_MAX - 1u];
    char invite[NAME_MAX_LR];
    U32 invite_from; U8 invite_kind, is_leader, fish_state, seek, seek_depth, seek_near, seek_seconds, reserved0;
    WireTrade trade;
    WireLodge lodge;
    WireMarket market;
    WireMember friends[FRIEND_MAX]; /* id 0: asleep; rank 1: in a company */
    /* the dark of the day: the same for everybody */
    U8  daily_descent, daily_depth, daily_omens[2]; U16 daily_minutes, daily_done;     /* minutes until the next; how often this hero finished one, top bit: today */
    WireRecord daily_records[RECORDS_MAX];
    U16 fish_best[FISH_COUNT];      /* the heaviest of each kind, in 10 g */
    U32 lamplings, lampling; U8 lampling_tries[20];
    U32 afterglow; U8 glow[8];      /* steps taken after the last level, and where they went, by statistic */
    U32 rested;                     /* experience from foes that will still count twice */
    /* the island */
    U16 day;                        /* 0..65535 is one day */
    U8  tide, tide_flags;
    U16 tide_seconds, online;
    U8  flames[ZONE_COUNT], hold_best, reserved1[2];
    U16 beacon_life[ZONE_COUNT], reserved2;
    WireTerror terrors[ZONE_COUNT];
    WireRecord records[RECORDS_MAX], hold_records[RECORDS_MAX];
    WireSaid said[SAID_RING];
    WireEvent events[EVENT_RING];
    /* who is near; a slot keeps its owner while they stay near */
    U8  align_pad[5];
    U8  rain;                       /* 0..255: how hard it rains; the salt stays dry */
    WireBody bodies[BODY_MAX];
    WireTraits traits[BODY_MAX];
} WireFrame;
CHECK_SIZE(wire_frame_fits, sizeof(WireFrame) <= 16384);
CHECK_SIZE(wire_bodies_on_a_block, offsetof(WireFrame, bodies) % 16 == 0);

static inline U16 wire_place(F32 v) { return (U16)clampf(v * 40.0f + 0.5f, 0.0f, 65535.0f); }
static inline F32 place_unwire(U16 v) { return (F32)v * 0.025f; }

/* Ground positions inside an action: two of the same numbers. */
static inline U32 wire_point(F32 x, F32 z) { return (U32)wire_place(x) | (U32)wire_place(z) << 16; }

#endif
