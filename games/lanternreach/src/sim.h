/* sim.h - the authoritative world. No sockets, no files, no clock of its own:
   the caller feeds inputs, calls world_tick thirty times a second and asks for frames.
   The native server, the browser's solo mode and the tests all run this same code. */
#ifndef LR_SIM_H
#define LR_SIM_H
#include "wire.h"

#define ENTITY_BITS  13u
#define ENTITY_MAX   (1u << ENTITY_BITS)
#define PLAYER_MAX   1024u
#define SPACE_MAX    129u               /* 0 is the island */
#define HASH_CELLS   16384u
#define HASH_CELL    16.0f
#define PENDING_MAX  4096u
#define SPAWN_MAX    2200u
#define AURA_SLOTS   8u
#define THREAT_SLOTS 6u

typedef struct { U8 kind, stacks, reserved[2]; F32 time, power, beat; U32 source; } Aura;
typedef struct { U32 who; F32 amount; } Threat;

enum { MIND_IDLE, MIND_CHASE, MIND_RETURN, MIND_ACT, MIND_FLEE };

typedef struct {
    U32 id;                             /* 0: free. slot | generation << ENTITY_BITS */
    U8  kind, type, level, alive;
    U16 space, spawn;                   /* spawn: index + 1 into spawns, or 0 */
    F32 x, y, z, face;
    F32 health, health_max, shield, might, ward, crit, haste, leech;
    F32 size, damage_scale;
    U32 target, owner, tapped;          /* owner: of loot, patches, companions; tapped: first to strike */
    U8  action, action_count, state, flags, side;   /* side: 1 or 2 in a long watch */
    F32 action_time;
    Aura auras[AURA_SLOTS];
    /* minds */
    Threat threat[THREAT_SLOTS];
    U8  mind, move_index, moves_done, echo;
    F32 home_x, home_z, wait, swing, move_wait, act_time, act_total, fight_time, think;
    F32 aim_x, aim_z, vx, vz;
    U8  act_move, act_stage, omen_split, path_ok;
    F32 path_x, path_z;
    /* warnings and patches */
    F32 radius, width, time, total, power, beat;
    U32 source;
    /* things on the ground */
    Item item; U32 gold;
    U32 player;                         /* index + 1 when a person plays this */
    U32 minion;                         /* index + 1 into companions */
    F32 combat;                         /* seconds until it counts as peace again */
} Entity;

/* What is remembered of a character between visits. */
typedef struct {
    char name[NAME_MAX_LR];
    U8  token[16];
    U32 version;
    U8  class_id, level, title, home, look[4], talents[TALENT_ROWS], rides, reserved[3];
    U32 xp, gold;
    Item bag[BAG_MAX], worn[SLOT_COUNT];
    WireQuest quests[QUEST_SLOTS];
    U32 quests_done[2], deeds;
    Bounty bounties[BOUNTY_SLOTS];
    U16 best_depth[DESCENT_COUNT];
    U32 kills, beacons, bounties_done, lands, terrors, seconds, deaths;
    F32 x, z;
    U32 lodge, lodge_rank;              /* id of the lodge, 0 none; 1 member, 2 keeper of the key */
    U32 daily_day, dailies;             /* the last day whose dark was finished, and how many */
    U16 fish_best[FISH_COUNT];          /* the heaviest of each kind, in 10 g */
    U32 watches, watches_won, watch_streak;
    U32 lamplings, lampling;            /* which have come along, and which one does now, + 1 */
    U8  lampling_tries[20];             /* tries without luck, for each kind */
    U32 afterglow; U8 glow[8];          /* steps taken after the last level, and where they went, by statistic */
    U32 seen, rested;                   /* the minute of the last visit since 1970, and experience from foes that will count twice */
    char friends[FRIEND_MAX][NAME_MAX_LR];      /* sim_friend.h; no gaps */
    U32 best_hold;                      /* waves stood at the last lamp */
} Hero;
CHECK_SIZE(lamplings_fit, LAMPLING_COUNT <= 20);

#define LODGE_MAX 128u
typedef struct { U32 id; char name[NAME_MAX_LR]; U32 light, members, reserved; } Lodge;     /* id 0: free */
#define MARKET_MAX 96u
typedef struct { Item item; U32 price, serial, until; char who[NAME_MAX_LR]; U8 state, game, reserved[2]; } MarketLot;     /* sim_market.h; game: offered by the game itself */

typedef struct {
    U32 entity;                         /* 0: nobody */
    U32 connection;                     /* the caller's number for this visit */
    Hero hero;
    U8  loaded, dirty, in_world, was_dead;
    Motion motion;
    MoveInput moves[32];
    U32 move_seen, move_done, action_done, say_done, move_credit;
    F32 speed, resource;
    U32 charges, target;
    F32 cooldown[ABILITY_SLOTS], wait_all, cast_time, cast_total, fish_time, fish_x, fish_z, tonic_wait, stubborn_wait, orbit_wait, say_wait;
    U32 fish_state;
    U32 seek, seek_depth, seek_near; F32 seek_time;     /* sim_seek.h; seek: descent + 1 */
    F32 watch_wait; U32 fight_kills, fight_deaths;     /* sim_watch.h; watch_wait 0: not waiting */
    U32 cast_ability, cast_target; F32 cast_x, cast_z;
    U32 fifth, seen_zone;
    U32 helper;                         /* played by the game itself, travellers.h */
    F32 stat[STAT_COUNT], visit; U32 slept;     /* seconds since arriving, and what the time away was worth, in hundredths of a level */
    U32 kindle_bits;
    U8  sparks[SPARK_COUNT], spark_offer[SPARK_CHOICES], spark_waiting; U32 sparks_taken, spark_kills; F32 sun_wait;     /* sim_spark.h */
    U32 party;                          /* index + 1 */
    U32 invite_from; U8 invite_kind; F32 invite_time;
    U32 duel;                           /* the other player's entity */
    U32 trade, trade_gold, trade_version; U8 trade_slot[TRADE_SLOTS], trade_agreed; Item trade_item[TRADE_SLOTS];     /* sim_lodge.h */
    U16 friend_at[FRIEND_MAX];          /* where each friend was last found, index + 1 */
    U32 market_view, market_page;       /* what of the board they look at; 0: nothing */
    U8  untouched, tide_part;
    F32 dead_time;
    U32 return_space; F32 return_x, return_z;
    WireEvent events[EVENT_RING]; U32 event_count;
    WireSaid said[SAID_RING]; U32 said_count;
    U32 slots[BODY_MAX];                /* entity shown in each wire slot */
    WireFrame frame;
    F32 idle;
} Player;

typedef struct { U32 members[PARTY_MAX]; U32 leader, strangers; } Party;   /* entity ids; strangers: put together by sim_seek.h */
typedef struct { U32 entity, owner; F32 wait_all, goal_wait, dodge; U8 class_id, goal; F32 cooldown[ABILITY_SLOTS]; } Companion;
#define COMPANION_MAX 512u

typedef struct { U8 on, winner, level; U8 owner[WATCH_LAMPS], fought[WATCH_LAMPS]; F32 hold[WATCH_LAMPS], score[2], begin, end; } Watch;     /* hold: 1 is side 1, -1 is side 2 */

typedef struct {
    U8  used, descent, depth, done, omens[3], size;
    U32 party, seed;
    Dig dig;
    F32 seconds, par, empty;
    U32 foes, leaders, end_boss;
    U8  hit_mask, sealed, daily, offered; U32 foes_first;
    U32 wave, rising; F32 hold_wait, hold_time; U8 hold, hold_level, fought;     /* sim_hold.h; end_boss is the lamp there */
    Watch watch;
} Place;                                /* one running descent */

typedef struct { F32 x, z; U8 kind, type, zone, level; F32 wait; U32 entity; } Spawn;
typedef struct { F32 time; U32 source, target; U8 ability, flags; U16 charges; F32 power, x, z; } Pending;
typedef struct { F32 hush_every, hush_length, day_length, xp_rate, loot_rate, foe_health, foe_damage, depth_health, depth_damage; U32 companions; F32 watch_wait, seek_wait; } Rules;

typedef struct World {
    Island island;
    Entity entities[ENTITY_MAX];
    U16 free_slots[ENTITY_MAX]; U32 free_count;
    /* how each one looks to everybody, made once a tick and copied into the frames; frame_at: where a frame just found it */
    WireBody shown_body[ENTITY_MAX]; WireTraits shown_traits[ENTITY_MAX]; U32 shown_tick[ENTITY_MAX]; U16 frame_at[ENTITY_MAX];
    U16 live[ENTITY_MAX]; U32 live_count;       /* packed, rebuilt each tick */
    S32 hash_head[HASH_CELLS]; S32 hash_next[ENTITY_MAX]; S16 hash_x[ENTITY_MAX], hash_z[ENTITY_MAX];
    U32 awake[64u * 64u];                       /* tick at which a player was last near this 24 m cell */
    Player *players;                            /* player_limit of them, from the caller */
    U32 player_limit, online;
    Party parties[PLAYER_MAX];
    Companion companions[COMPANION_MAX];
    Place places[SPACE_MAX];
    Spawn spawns[SPAWN_MAX]; U32 spawn_count;
    Pending pending[PENDING_MAX]; U32 pending_count;
    WireRecord records[RECORDS_MAX];
    Lodge lodges[LODGE_MAX]; U16 lodge_of[PLAYER_MAX];      /* for each player: entry + 1 */
    MarketLot market[MARKET_MAX]; U32 market_serial;
    U32 helpers;                        /* how many of those online the game plays */
    U32 minute;                         /* since 1970, from whoever runs the world; 0: unknown */
    U32 today, daily_seed, daily_day; WireRecord daily_records[RECORDS_MAX]; U16 daily_minutes;
    WireRecord hold_records[RECORDS_MAX];
    Rules rules;
    U32 watch_waiting;
    U32 tick, rng, generation;
    F32 day, tide_time, rain, rain_time; U8 tide, raining;
    U8  flames[ZONE_COUNT];
    U32 beacons[ZONE_COUNT]; F32 beacon_wave[ZONE_COUNT];
    U32 terrors[ZONE_COUNT]; F32 terror_wait[ZONE_COUNT];
    U32 dropped_entities;
    Prop scratch[PROP_MAX];
} World;

void   world_init(World *w, Player *players, U32 player_limit, U32 seed);
U32    world_join(World *w, U32 player, U32 connection, const Hero *hero);  /* entity id, or 0 */
void   world_leave(World *w, U32 player);
void   world_today(World *w, U32 day);        /* days since some midnight; a new one brings a new dark of the day */
void   world_input(World *w, U32 player, const WireInput *input);
void   world_tick(World *w);
void   world_frame(World *w, U32 player, WireFrame *out);
void   hero_init(Hero *h, const char *name, U32 class_id, const U8 look[4]);
int    hero_check(Hero *h);             /* repairs what it can; 0 if it is not a hero at all */
void   market_restore(World *w, const MarketLot *saved);
void   rules_init(Rules *r);

#endif
