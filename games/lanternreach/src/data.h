/* data.h - what exists in Lanternreach: the tables both sides read.
   Everything here is constant. Ids are indices, and they go into saves and onto the
   wire, so append to a table instead of reordering it. */
#ifndef LR_DATA_H
#define LR_DATA_H
#include "base.h"

#define LEVEL_MAX 20u

/* ---- zones ---- */
enum { ZONE_MOOR, ZONE_THISTLE, ZONE_SALT, ZONE_BELFRY, ZONE_CINDER, ZONE_COUNT };
typedef struct { const char *name; const char *motto; F32 x, z; U32 level_lo, level_hi; } ZoneInfo;
static const ZoneInfo ZONES[ZONE_COUNT] = {
    { "Hearthmoor",           "Heather, smoke and the last town with its lamps lit", 400, 1130,  1,  5 },
    { "Thistledeep",          "Thistles tall as masts, glowing for nobody",          400,  560,  5,  9 },
    { "Saltglass Flats",      "The sea left. Its bones turned to glass",             880,  330,  9, 13 },
    { "The Drowned Belfries", "Bells still ring down there, a little late",         1200,  760, 12, 16 },
    { "Cinderback",           "The mountain that swallowed a dawn",                 1060, 1200, 16, 20 },
};

/* ---- places ---- */
enum { PLACE_TOWN, PLACE_CAMP, PLACE_BEACON, PLACE_DESCENT, PLACE_LAIR, PLACE_TOWER };
typedef struct { const char *name; U8 kind, zone; F32 x, z, radius; } PlaceInfo;
enum {
    AT_TALLOWMERE, AT_BEACON_MOOR, AT_SNUFFER_CAMP, AT_CHOIR, AT_BRIARHOLD, AT_BEACON_THISTLE, AT_MOTHWOOD,
    AT_GLASSWICK, AT_BEACON_SALT, AT_WRECKS, AT_VAULT, AT_LASTBELL, AT_BEACON_BELFRY, AT_CHAPEL,
    AT_SLAGWATCH, AT_BEACON_CINDER, AT_FORGE, AT_FIRST_LANTERN, AT_OLDSTONES, AT_KNELL, PLACE_COUNT
};
static const PlaceInfo PLACES[PLACE_COUNT] = {
    { "Tallowmere",          PLACE_TOWN,    ZONE_MOOR,     360, 1150, 46 },
    { "Moor Beacon",         PLACE_BEACON,  ZONE_MOOR,     500, 1010, 20 },
    { "Snuffer Hollow",      PLACE_LAIR,    ZONE_MOOR,     560, 1190, 28 },
    { "The Sunken Choir",    PLACE_DESCENT, ZONE_MOOR,     300,  930, 18 },
    { "Briarhold",           PLACE_CAMP,    ZONE_THISTLE,  430,  700, 26 },
    { "Thistle Beacon",      PLACE_BEACON,  ZONE_THISTLE,  300,  520, 20 },
    { "Mothwood",            PLACE_LAIR,    ZONE_THISTLE,  500,  450, 30 },
    { "Glasswick",           PLACE_CAMP,    ZONE_SALT,     740,  380, 26 },
    { "Salt Beacon",         PLACE_BEACON,  ZONE_SALT,     930,  230, 20 },
    { "The Stranded Fleet",  PLACE_LAIR,    ZONE_SALT,    1010,  380, 32 },
    { "Glasswright's Vault", PLACE_DESCENT, ZONE_SALT,     800,  240, 18 },
    { "Lastbell",            PLACE_CAMP,    ZONE_BELFRY,  1140,  600, 26 },
    { "Belfry Beacon",       PLACE_BEACON,  ZONE_BELFRY,  1290,  700, 20 },
    { "The Leaning Chapel",  PLACE_LAIR,    ZONE_BELFRY,  1230,  860, 28 },
    { "Slagwatch",           PLACE_CAMP,    ZONE_CINDER,  1130, 1050, 26 },
    { "Cinder Beacon",       PLACE_BEACON,  ZONE_CINDER,   960, 1250, 20 },
    { "The Cold Forge",      PLACE_LAIR,    ZONE_CINDER,  1160, 1230, 28 },
    { "The First Lantern",   PLACE_TOWER,   ZONE_CINDER,   770,  790, 34 },
    { "The Oldstones",       PLACE_LAIR,    ZONE_MOOR,     230, 1060, 22 },
    { "Knellgate",           PLACE_DESCENT, ZONE_BELFRY,  1320,  880, 18 },
};
static const U16 ROADS[][2] = {
    { AT_TALLOWMERE, AT_BEACON_MOOR }, { AT_TALLOWMERE, AT_SNUFFER_CAMP }, { AT_TALLOWMERE, AT_OLDSTONES },
    { AT_BEACON_MOOR, AT_CHOIR }, { AT_CHOIR, AT_BRIARHOLD }, { AT_BRIARHOLD, AT_BEACON_THISTLE },
    { AT_BRIARHOLD, AT_MOTHWOOD }, { AT_MOTHWOOD, AT_GLASSWICK }, { AT_GLASSWICK, AT_VAULT },
    { AT_VAULT, AT_BEACON_SALT }, { AT_BEACON_SALT, AT_WRECKS }, { AT_WRECKS, AT_LASTBELL },
    { AT_LASTBELL, AT_BEACON_BELFRY }, { AT_BEACON_BELFRY, AT_CHAPEL }, { AT_CHAPEL, AT_KNELL },
    { AT_CHAPEL, AT_SLAGWATCH }, { AT_SLAGWATCH, AT_FORGE }, { AT_FORGE, AT_BEACON_CINDER },
    { AT_BEACON_MOOR, AT_FIRST_LANTERN }, { AT_FIRST_LANTERN, AT_LASTBELL }, { AT_BEACON_CINDER, AT_SNUFFER_CAMP },
};

/* ---- classes and abilities ---- */
enum { CLASS_BULWARK, CLASS_ASHBLADE, CLASS_EMBERWRIGHT, CLASS_CHIMEWRIGHT, CLASS_COUNT };
enum { ROLE_GUARD, ROLE_HARM, ROLE_MEND };
typedef struct {
    const char *name, *resource, *charge, *pitch;
    U8 role, color[3];
    F32 health, health_level, ward, regen;      /* regen: resource per second */
} ClassInfo;
static const ClassInfo CLASSES[CLASS_COUNT] = {
    { "Bulwark", "Resolve", "Oaths", "Carries the door as well as the shield. Holds the enemy's eye.",
      ROLE_GUARD, { 120, 164, 205 }, 140, 27, 0.22f, 2.0f },
    { "Ashblade", "Edge", "Cuts", "Two knives, no shadow. Opens wounds, then closes the matter.",
      ROLE_HARM, { 214, 92, 92 }, 120, 24, 0.17f, 15.0f },
    { "Emberwright", "Kindle", "Embers", "Borrows from the sun that was. Pays it back at speed.",
      ROLE_HARM, { 255, 158, 66 }, 90, 17, 0.04f, 7.0f },
    { "Chimewright", "Breath", "Chimes", "Mends with bells. A wrong note breaks bones instead.",
      ROLE_MEND, { 132, 220, 190 }, 98, 18, 0.06f, 7.0f },
};

enum { SHAPE_SELF, SHAPE_FOE, SHAPE_FRIEND, SHAPE_CONE, SHAPE_AROUND, SHAPE_GROUND, SHAPE_BOLT, SHAPE_LEAP, SHAPE_PARTY };
enum {
    AF_TAUNT = 1, AF_INTERRUPT = 2, AF_BUILD = 4, AF_SPEND = 8, AF_BEHIND = 16, AF_MELEE = 32,
    AF_NO_GCD = 64, AF_FORWARD = 128, AF_CHAIN = 256
};
/* Auras: what sticks to somebody for a while. */
enum {
    AURA_NONE, AURA_STUN, AURA_SLOW, AURA_ROOT, AURA_BLEED, AURA_BURN, AURA_MEND, AURA_SHIELD, AURA_BRACE,
    AURA_HASTE, AURA_VEIL, AURA_FRENZY, AURA_SILENCE, AURA_CRIT_NEXT, AURA_WELL_FED, AURA_LAMPLIT, AURA_HUSHED,
    AURA_WEAK, AURA_RAGE, AURA_MARK, AURA_COUNT
};
typedef struct { const char *name; const char *text; U8 good, color[3]; } AuraInfo;
static const AuraInfo AURAS[AURA_COUNT] = {
    { "", "", 0, { 0, 0, 0 } },
    { "Stunned",    "Cannot act",                         0, { 240, 220, 120 } },
    { "Slowed",     "Moves at half speed",                0, { 120, 170, 230 } },
    { "Rooted",     "Cannot move",                        0, { 150, 200, 240 } },
    { "Open Wick",  "Loses health",                       0, { 220, 60, 70 } },
    { "Burning",    "Loses health",                       0, { 255, 130, 40 } },
    { "Resonance",  "Regains health",                     1, { 130, 230, 170 } },
    { "Shielded",   "Absorbs damage",                     1, { 170, 210, 250 } },
    { "Last Light", "Takes half damage, regains health",  1, { 255, 225, 150 } },
    { "Tempo",      "Everything is 25% faster",           1, { 240, 200, 90 } },
    { "Ash Veil",   "Foes miss, feet fly",                1, { 170, 160, 190 } },
    { "Thousand Cuts", "Every blow hits all around",      1, { 230, 80, 80 } },
    { "Silenced",   "Cannot use abilities",               0, { 170, 120, 200 } },
    { "Poised",     "The next blow is critical",          1, { 250, 240, 200 } },
    { "Well Fed",   "Deals and mends 8% more",            1, { 220, 170, 110 } },
    { "Lamplit",    "25% more experience",                1, { 255, 210, 110 } },
    { "The Hush",   "The fog takes your breath",          0, { 190, 200, 220 } },
    { "Weakened",   "Deals 20% less damage",              0, { 150, 130, 150 } },
    { "Enraged",    "Deals half as much again",           1, { 255, 70, 50 } },
    { "Marked",     "Takes 15% more damage",              0, { 230, 110, 200 } },
};

typedef struct {
    const char *name, *text;
    U8 class_id, level, shape, aura;
    U32 flags;
    F32 cost, gain;             /* resource */
    F32 cooldown, cast, range, radius;
    F32 power, heal;            /* times Might; a spender multiplies by charges */
    F32 aura_time, aura_power;  /* aura_power: per second for bleeds and mends, total for shields */
    F32 threat;
} AbilityInfo;
#define ABILITY_SLOTS 8u
#define ABILITY_COUNT (CLASS_COUNT * ABILITY_SLOTS)
static const AbilityInfo ABILITIES[ABILITY_COUNT] = {
    /* Bulwark */
    { "Doorknock", "Strike with the shield. Gains Resolve and an Oath.",
      0, 1, SHAPE_FOE, 0, AF_BUILD | AF_MELEE, 0, 14, 0, 0, 4.0f, 0, 1.00f, 0, 0, 0, 3 },
    { "Cleaving Arc", "A wide swing at everything ahead. Gains an Oath.",
      0, 1, SHAPE_CONE, 0, AF_BUILD | AF_MELEE, 22, 0, 3, 0, 6.0f, 1.1f, 0.95f, 0, 0, 0, 4 },
    { "Bar the Gate", "Spends every Oath on a shield that absorbs damage.",
      0, 2, SHAPE_SELF, AURA_SHIELD, AF_SPEND | AF_NO_GCD, 0, 0, 8, 0, 0, 0, 0, 0, 10, 1.25f, 0 },
    { "Lantern Charge", "Rush a foe and stun it.",
      0, 4, SHAPE_LEAP, AURA_STUN, 0, 0, 18, 12, 0, 24, 0, 0.8f, 0, 1.6f, 0, 3 },
    { "Answer Me", "Every foe nearby must face you.",
      0, 6, SHAPE_AROUND, 0, AF_TAUNT | AF_NO_GCD, 0, 0, 10, 0, 0, 13, 0.1f, 0, 0, 0, 8 },
    { "Millstone", "Break the ground. Slows all it hits.",
      0, 8, SHAPE_AROUND, AURA_SLOW, 0, 30, 0, 8, 0, 0, 8, 1.6f, 0, 4, 0, 3 },
    { "Verdict", "Spends every Oath in one blow. Interrupts.",
      0, 11, SHAPE_FOE, 0, AF_SPEND | AF_MELEE | AF_INTERRUPT, 20, 0, 6, 0, 4.5f, 0, 0.95f, 0, 0, 0, 3 },
    { "Last Light", "Take half damage and regain health for 8 seconds.",
      0, 15, SHAPE_SELF, AURA_BRACE, AF_NO_GCD, 0, 0, 60, 0, 0, 0, 0, 0, 8, 0.8f, 0 },
    /* Ashblade */
    { "Quickcut", "Two fast cuts. Gains a Cut.",
      1, 1, SHAPE_FOE, 0, AF_BUILD | AF_MELEE, 22, 0, 0, 0, 4.0f, 0, 1.20f, 0, 0, 0, 1 },
    { "Snuff", "Spends every Cut in one thrust. Each one mends you a little.",
      1, 1, SHAPE_FOE, 0, AF_SPEND | AF_MELEE, 18, 0, 0, 0, 4.0f, 0, 0.90f, 0, 0, 0, 1 },
    { "Open Wick", "A wound that keeps bleeding. Gains a Cut.",
      1, 2, SHAPE_FOE, AURA_BLEED, AF_BUILD | AF_MELEE, 28, 0, 6, 0, 4.0f, 0, 0.5f, 0, 12, 0.24f, 1 },
    { "Smoke Step", "Appear behind a foe. The next blow is critical.",
      1, 4, SHAPE_LEAP, AURA_CRIT_NEXT, AF_BEHIND | AF_NO_GCD, 0, 20, 10, 0, 22, 0, 0.0f, 0, 6, 0, 1 },
    { "Fan of Ash", "Cut everything ahead. Gains a Cut.",
      1, 6, SHAPE_CONE, 0, AF_BUILD | AF_MELEE, 32, 0, 0, 0, 6.0f, 1.2f, 0.95f, 0, 0, 0, 1 },
    { "Throathush", "Interrupt a foe and silence it.",
      1, 8, SHAPE_FOE, AURA_SILENCE, AF_INTERRUPT | AF_MELEE | AF_NO_GCD, 0, 0, 12, 0, 5.0f, 0, 0.4f, 0, 3, 0, 1 },
    { "Ash Veil", "Foes miss you and you run faster for 4 seconds.",
      1, 11, SHAPE_SELF, AURA_VEIL, AF_NO_GCD, 0, 0, 30, 0, 0, 0, 0, 0, 4, 0, 0 },
    { "Thousand Cuts", "For 8 seconds every blow hits all around you.",
      1, 15, SHAPE_SELF, AURA_FRENZY, AF_NO_GCD, 0, 40, 60, 0, 0, 0, 0, 0, 8, 0, 0 },
    /* Emberwright */
    { "Spark", "Throw a spark. Gains an Ember.",
      2, 1, SHAPE_BOLT, 0, AF_BUILD, 8, 0, 0, 1.0f, 30, 0, 1.45f, 0, 0, 0, 1 },
    { "Flare", "Spends every Ember in one bright bolt.",
      2, 1, SHAPE_BOLT, 0, AF_SPEND, 15, 0, 0, 0, 30, 0, 0.95f, 0, 0, 0, 1 },
    { "Candlefall", "Burning wax rains on the place you point at.",
      2, 2, SHAPE_GROUND, AURA_BURN, 0, 24, 0, 7, 1.2f, 30, 6, 1.5f, 0, 5, 0.15f, 1 },
    { "Flicker", "Vanish and reappear further ahead.",
      2, 4, SHAPE_SELF, 0, AF_FORWARD | AF_NO_GCD, 0, 0, 12, 0, 15, 0, 0, 0, 0, 0, 0 },
    { "Brand", "Set a foe alight. Gains an Ember.",
      2, 6, SHAPE_FOE, AURA_BURN, AF_BUILD, 14, 0, 4, 0, 30, 0, 0.3f, 0, 12, 0.28f, 1 },
    { "Cold Snap", "Take the warmth from around you. Roots all it hits.",
      2, 8, SHAPE_AROUND, AURA_ROOT, 0, 18, 0, 16, 0, 0, 9, 0.8f, 0, 3, 0, 1 },
    { "Wickshield", "A shell of flame that absorbs damage.",
      2, 11, SHAPE_SELF, AURA_SHIELD, AF_NO_GCD, 0, 0, 22, 0, 0, 0, 0, 0, 10, 4.5f, 0 },
    { "Sunfall", "Call down a piece of the lost sun.",
      2, 15, SHAPE_GROUND, AURA_BURN, 0, 40, 0, 45, 2.0f, 32, 10, 6.0f, 0, 6, 0.3f, 1 },
    /* Chimewright */
    { "Chime", "A note thrown like a stone. Gains a Chime.",
      3, 1, SHAPE_BOLT, 0, AF_BUILD, 6, 0, 0, 0.8f, 30, 0, 1.20f, 0, 0, 0, 1 },
    { "Mending Note", "Heal a friend, or yourself.",
      3, 1, SHAPE_FRIEND, 0, 0, 18, 0, 0, 1.1f, 32, 0, 0, 2.9f, 0, 0, 0.5f },
    { "Resonance", "A friend regains health over time. Gains a Chime.",
      3, 2, SHAPE_FRIEND, AURA_MEND, AF_BUILD, 13, 0, 3, 0, 32, 0, 0, 0.5f, 10, 0.32f, 0.5f },
    { "Dissonance", "A shriek ahead of you that hurts and slows.",
      3, 4, SHAPE_CONE, AURA_SLOW, 0, 18, 0, 8, 0, 12, 1.0f, 1.6f, 0, 4, 0, 1 },
    { "Grand Peal", "Spends every Chime. Heals friends and hurts foes around you.",
      3, 6, SHAPE_AROUND, 0, AF_SPEND, 14, 0, 2, 0, 0, 13, 0.42f, 0.75f, 0, 0, 0.5f },
    { "Rest", "Silence a foe from afar and stop what it was doing.",
      3, 8, SHAPE_FOE, AURA_SILENCE, AF_INTERRUPT | AF_NO_GCD, 0, 0, 14, 0, 28, 0, 0.5f, 0, 3, 0, 1 },
    { "Tempo", "The whole party is 25% faster for 10 seconds.",
      3, 11, SHAPE_PARTY, AURA_HASTE, AF_NO_GCD, 0, 0, 45, 0, 40, 0, 0, 0, 10, 0, 0 },
    { "Carillon", "The whole party is healed and shielded.",
      3, 15, SHAPE_PARTY, AURA_SHIELD, 0, 30, 0, 60, 0, 40, 0, 0, 3.5f, 10, 3.0f, 0.5f },
};

/* ---- talents: at levels 5, 10, 15 and 20, one of three ---- */
enum { TALENT_POWER, TALENT_COOLDOWN, TALENT_CRIT, TALENT_HEALTH, TALENT_HASTE, TALENT_LEECH, TALENT_SPLASH,
       TALENT_REFUND, TALENT_KILL_RESET, TALENT_AURA_TIME, TALENT_ROLL_FIRE, TALENT_WARD, TALENT_ECHO,
       TALENT_LUCKY, TALENT_THORNS, TALENT_DIRE };
typedef struct { const char *name, *text; U8 kind, ability; F32 value; } TalentInfo;
#define TALENT_ROWS 4u
#define TALENT_CHOICES 3u
static const U8 TALENT_LEVEL[TALENT_ROWS] = { 5, 10, 15, 20 };
static const TalentInfo TALENTS[CLASS_COUNT][TALENT_ROWS][TALENT_CHOICES] = {
    { { { "Heavy Door", "Doorknock hits 40% harder", TALENT_POWER, 0, 0.4f },
        { "Broad Hinges", "Doorknock also strikes the foes beside your target", TALENT_SPLASH, 0, 0.6f },
        { "Knock Twice", "One Doorknock in three gives a second Oath", TALENT_LUCKY, 0, 0.34f } },
      { { "Oak Heart", "20% more health", TALENT_HEALTH, 0, 0.2f },
        { "Red Oath", "8% of damage you deal returns as health", TALENT_LEECH, 0, 0.08f },
        { "Briar Coat", "Foes that strike you are hurt in turn", TALENT_THORNS, 0, 0.5f } },
      { { "Second Charge", "Lantern Charge recharges in half the time", TALENT_COOLDOWN, 3, 0.5f },
        { "Loose Millstone", "Millstone hits 60% harder", TALENT_POWER, 5, 0.6f },
        { "Town Crier", "Answer Me recharges in half the time", TALENT_COOLDOWN, 4, 0.5f } },
      { { "The Long Night", "Last Light lasts twice as long", TALENT_AURA_TIME, 7, 2.0f },
        { "Final Word", "Verdict gives back 2 Oaths", TALENT_REFUND, 6, 2 },
        { "Back to the Wall", "You hit 35% harder below half health", TALENT_DIRE, 0, 0.35f } } },
    { { { "Whetted", "Quickcut hits 30% harder", TALENT_POWER, 0, 0.3f },
        { "Loose Wrists", "10% faster attacks and cooldowns", TALENT_HASTE, 0, 0.1f },
        { "Third Finger", "One Quickcut in three gives a second Cut", TALENT_LUCKY, 0, 0.34f } },
      { { "Deep Wick", "Open Wick lasts twice as long", TALENT_AURA_TIME, 2, 2.0f },
        { "Red Ledger", "10% of damage you deal returns as health", TALENT_LEECH, 0, 0.1f },
        { "Wide Sleeve", "Fan of Ash hits 40% harder", TALENT_POWER, 4, 0.4f } },
      { { "Next, Please", "A kill makes Smoke Step ready again", TALENT_KILL_RESET, 3, 0 },
        { "Cinder Trail", "Your roll leaves fire behind", TALENT_ROLL_FIRE, 0, 0.6f },
        { "Thick Smoke", "Ash Veil recharges in half the time", TALENT_COOLDOWN, 6, 0.5f } },
      { { "Clean Finish", "Snuff gives back 2 Cuts", TALENT_REFUND, 1, 2 },
        { "Cold Precision", "15% more critical hits", TALENT_CRIT, 0, 0.15f },
        { "Nothing to Lose", "You hit 35% harder below half health", TALENT_DIRE, 0, 0.35f } } },
    { { { "Hot Hands", "Spark hits 30% harder", TALENT_POWER, 0, 0.3f },
        { "Forked Spark", "Spark leaps to foes beside its target", TALENT_SPLASH, 0, 0.6f },
        { "Dry Air", "One Spark in three gives a second Ember", TALENT_LUCKY, 0, 0.34f } },
      { { "Slow Burn", "Brand lasts twice as long", TALENT_AURA_TIME, 4, 2.0f },
        { "Hot Wax", "Candlefall hits 40% harder", TALENT_POWER, 2, 0.4f },
        { "Warm Blood", "7% of damage you deal returns as health", TALENT_LEECH, 0, 0.07f } },
      { { "Restless Flame", "Flicker recharges in half the time", TALENT_COOLDOWN, 3, 0.5f },
        { "Banked Coals", "25% more health", TALENT_HEALTH, 0, 0.25f },
        { "Long Winter", "Cold Snap holds foes twice as long", TALENT_AURA_TIME, 5, 2.0f } },
      { { "Twin Flare", "Flare is cast twice, the second at half strength", TALENT_ECHO, 1, 0.5f },
        { "Noon", "Sunfall recharges in half the time", TALENT_COOLDOWN, 7, 0.5f },
        { "White Heat", "15% more critical hits", TALENT_CRIT, 0, 0.15f } } },
    { { { "Clear Tone", "Mending Note heals 30% more", TALENT_POWER, 1, 0.3f },
        { "Struck Bell", "Chime hits 40% harder", TALENT_POWER, 0, 0.4f },
        { "Doubled Stroke", "One Chime in three gives a second one", TALENT_LUCKY, 0, 0.34f } },
      { { "Overtones", "Resonance lasts twice as long", TALENT_AURA_TIME, 2, 2.0f },
        { "Lined Coat", "8% less damage taken", TALENT_WARD, 0, 0.08f },
        { "Deep Breath", "20% more health", TALENT_HEALTH, 0, 0.2f } },
      { { "Allegro", "Tempo recharges in half the time", TALENT_COOLDOWN, 6, 0.5f },
        { "Sharp Ear", "Dissonance hits 80% harder", TALENT_POWER, 3, 0.8f },
        { "Steady Hand", "10% faster attacks and cooldowns", TALENT_HASTE, 0, 0.1f } },
      { { "Unbroken Peal", "Grand Peal gives back 2 Chimes", TALENT_REFUND, 4, 2 },
        { "Perfect Fifth", "15% more critical hits", TALENT_CRIT, 0, 0.15f },
        { "Solo Part", "10% of damage you deal returns as health", TALENT_LEECH, 0, 0.1f } } },
};

/* ---- creatures ---- */
enum { RIG_BIPED, RIG_QUAD, RIG_FLOATER, RIG_CRAWLER, RIG_GIANT, RIG_MOTH, RIG_COUNT };
enum { MF_HOSTILE = 1, MF_ELITE = 2, MF_BOSS = 4, MF_RANGED = 8, MF_PACK = 16, MF_TIMID = 32, MF_WORLD = 64, MF_HUSH = 128 };
/* What a creature may do besides biting. Each warns on the ground first. */
enum { MOVE_NONE, MOVE_SLAM, MOVE_CONE, MOVE_LINE, MOVE_RAIN, MOVE_RING, MOVE_SUMMON, MOVE_LEAP, MOVE_VOLLEY, MOVE_MEND, MOVE_CROSS, MOVE_GAZE };
typedef struct {
    const char *name;
    U8 rig, zone, level, look, color[3], accent[3];
    U32 flags;
    F32 size, health, damage, speed, range;     /* health and damage relative to a normal creature */
    U8 moves[4];
    U8 summon;
} MobInfo;
enum {
    MOB_BOAR, MOB_SNUFFER, MOB_SNUFFER_MAGE, MOB_WISP, MOB_HARE, MOB_MOTH, MOB_BRIARBACK, MOB_SPORELING, MOB_STALKER,
    MOB_CRAB, MOB_SALTWALKER, MOB_GULLWRAITH, MOB_RINGER, MOB_EEL, MOB_CHOIRLESS, MOB_HOUND, MOB_SOOTGIANT, MOB_EMBERLING,
    MOB_HUSHLING, MOB_HUSHMAW,
    MOB_OLD_BRISTLE, MOB_QUEEN_MOTH, MOB_CAPTAIN, MOB_SEXTON, MOB_KILN,
    MOB_CANTOR, MOB_TWINVOICE, MOB_APPRENTICE, MOB_GLASSWRIGHT, MOB_WARDEN_BELL, MOB_KNELL, MOB_DARK_KEEPER,
    MOB_COUNT
};
static const MobInfo MOBS[MOB_COUNT] = {
    { "Thornback Boar",   RIG_QUAD,    0,  1, 0, { 112, 78, 62 },  { 214, 196, 150 }, MF_TIMID, 0.9f, 1.0f, 0.9f, 4.2f, 2.6f, { 0 }, 0 },
    { "Snuffer",          RIG_BIPED,   0,  3, 1, { 62, 58, 78 },   { 176, 148, 90 },  MF_HOSTILE | MF_PACK, 1.0f, 1.0f, 1.0f, 4.6f, 2.8f, { MOVE_CONE }, 0 },
    { "Snuffer Whisperer",RIG_BIPED,   0,  4, 2, { 74, 60, 98 },   { 150, 220, 200 }, MF_HOSTILE | MF_RANGED | MF_PACK, 1.0f, 0.8f, 1.0f, 4.2f, 18, { MOVE_RAIN, MOVE_MEND }, 0 },
    { "Moor Wisp",        RIG_FLOATER, 0,  2, 0, { 120, 200, 210 },{ 235, 250, 230 }, MF_HOSTILE, 0.7f, 0.8f, 0.9f, 4.0f, 12, { 0 }, 0 },
    { "Heather Hare",     RIG_QUAD,    0,  1, 1, { 176, 150, 128 },{ 240, 232, 214 }, MF_TIMID, 0.45f, 0.4f, 0.4f, 6.2f, 2.0f, { 0 }, 0 },
    { "Lampmoth",         RIG_MOTH,    1,  6, 0, { 178, 150, 200 },{ 250, 224, 130 }, MF_HOSTILE, 0.9f, 0.9f, 1.0f, 5.2f, 2.8f, { MOVE_RING }, 0 },
    { "Briarback",        RIG_GIANT,   1,  8, 0, { 78, 98, 70 },   { 196, 96, 168 },  MF_HOSTILE, 1.0f, 1.7f, 1.3f, 3.6f, 3.6f, { MOVE_SLAM }, 0 },
    { "Sporeling",        RIG_BIPED,   1,  5, 3, { 206, 178, 154 },{ 110, 220, 200 }, MF_HOSTILE | MF_PACK, 0.6f, 0.6f, 0.7f, 5.0f, 2.2f, { MOVE_RING }, 0 },
    { "Thistle Stalker",  RIG_QUAD,    1,  7, 2, { 70, 62, 110 },  { 170, 240, 190 }, MF_HOSTILE, 1.0f, 1.0f, 1.2f, 6.2f, 2.8f, { MOVE_LEAP }, 0 },
    { "Glasscrab",        RIG_CRAWLER, 2, 10, 0, { 120, 178, 190 },{ 236, 250, 255 }, 0, 1.0f, 1.3f, 1.0f, 3.8f, 2.8f, { MOVE_CONE }, 0 },
    { "Saltwalker",       RIG_BIPED,   2, 11, 4, { 214, 208, 198 },{ 96, 150, 170 },  MF_HOSTILE | MF_PACK, 1.05f, 1.0f, 1.1f, 4.6f, 3.0f, { MOVE_LINE }, 0 },
    { "Gull Wraith",      RIG_MOTH,    2, 12, 1, { 200, 214, 224 },{ 120, 210, 240 }, MF_HOSTILE | MF_RANGED, 0.9f, 0.8f, 1.1f, 5.6f, 16, { MOVE_VOLLEY }, 0 },
    { "Drowned Ringer",   RIG_BIPED,   3, 13, 5, { 78, 112, 112 }, { 214, 178, 96 },  MF_HOSTILE, 1.1f, 1.2f, 1.2f, 4.2f, 3.0f, { MOVE_RING, MOVE_CONE }, 0 },
    { "Bell Eel",         RIG_CRAWLER, 3, 12, 1, { 60, 92, 120 },  { 240, 220, 120 }, MF_HOSTILE, 0.9f, 0.9f, 1.1f, 5.6f, 2.8f, { MOVE_LINE }, 0 },
    { "The Choirless",    RIG_FLOATER, 3, 15, 1, { 150, 140, 190 },{ 250, 240, 250 }, MF_HOSTILE | MF_RANGED, 1.1f, 1.0f, 1.2f, 4.2f, 18, { MOVE_GAZE, MOVE_RAIN }, 0 },
    { "Slag Hound",       RIG_QUAD,    4, 17, 3, { 58, 48, 50 },   { 255, 120, 40 },  MF_HOSTILE | MF_PACK, 1.1f, 0.9f, 1.1f, 6.6f, 2.8f, { MOVE_LEAP }, 0 },
    { "Soot Giant",       RIG_GIANT,   4, 18, 1, { 66, 58, 60 },   { 255, 140, 60 },  MF_HOSTILE, 1.3f, 2.0f, 1.5f, 3.8f, 4.4f, { MOVE_SLAM, MOVE_LINE }, 0 },
    { "Emberling",        RIG_FLOATER, 4, 16, 2, { 250, 130, 50 }, { 255, 230, 150 }, MF_HOSTILE | MF_RANGED, 0.8f, 0.7f, 1.1f, 5.0f, 16, { MOVE_VOLLEY }, 0 },
    { "Hushling",         RIG_FLOATER, 0,  1, 3, { 196, 206, 222 },{ 255, 255, 255 }, MF_HOSTILE | MF_HUSH, 0.9f, 0.7f, 0.9f, 5.2f, 2.6f, { 0 }, 0 },
    { "Hushmaw",          RIG_GIANT,   0,  1, 2, { 176, 186, 208 },{ 255, 255, 255 }, MF_HOSTILE | MF_HUSH | MF_ELITE, 1.6f, 4.0f, 1.5f, 4.0f, 4.6f, { MOVE_SLAM, MOVE_RING, MOVE_CONE }, 0 },
    /* roaming terrors: one to a zone, for as many players as will come */
    { "Old Bristle",      RIG_QUAD,    0,  5, 4, { 92, 70, 66 },   { 240, 220, 180 }, MF_HOSTILE | MF_ELITE | MF_WORLD, 2.4f, 9.0f, 1.7f, 5.4f, 4.6f, { MOVE_LINE, MOVE_SLAM, MOVE_LEAP }, 0 },
    { "Mother of Lamps",  RIG_MOTH,    1,  9, 2, { 214, 170, 220 },{ 255, 236, 150 }, MF_HOSTILE | MF_ELITE | MF_WORLD, 2.8f, 11.0f, 1.8f, 5.2f, 5.0f, { MOVE_VOLLEY, MOVE_RING, MOVE_SUMMON }, MOB_MOTH },
    { "Captain Nobody",   RIG_BIPED,   2, 13, 6, { 60, 72, 88 },   { 230, 240, 250 }, MF_HOSTILE | MF_ELITE | MF_WORLD, 2.1f, 13.0f, 1.9f, 5.0f, 4.6f, { MOVE_CROSS, MOVE_CONE, MOVE_SUMMON }, MOB_SALTWALKER },
    { "The Late Sexton",  RIG_BIPED,   3, 16, 7, { 50, 80, 84 },   { 236, 196, 100 }, MF_HOSTILE | MF_ELITE | MF_WORLD, 2.3f, 14.0f, 2.0f, 4.8f, 4.8f, { MOVE_RING, MOVE_GAZE, MOVE_CROSS }, 0 },
    { "Kilnheart",        RIG_GIANT,   4, 20, 3, { 74, 56, 54 },   { 255, 170, 70 },  MF_HOSTILE | MF_ELITE | MF_WORLD, 2.4f, 16.0f, 2.1f, 4.6f, 5.6f, { MOVE_SLAM, MOVE_RAIN, MOVE_CROSS }, 0 },
    /* those who wait below */
    { "The Hollow Cantor",RIG_BIPED,   0,  5, 8, { 104, 80, 120 }, { 170, 240, 220 }, MF_HOSTILE | MF_ELITE | MF_BOSS, 1.8f, 7.0f, 1.5f, 4.4f, 4.0f, { MOVE_RING, MOVE_SUMMON, MOVE_CONE }, MOB_SNUFFER },
    { "Twinvoice",        RIG_FLOATER, 0,  5, 4, { 130, 150, 220 },{ 250, 200, 250 }, MF_HOSTILE | MF_ELITE | MF_BOSS | MF_RANGED, 2.0f, 8.0f, 1.5f, 4.6f, 16, { MOVE_CROSS, MOVE_RAIN, MOVE_GAZE }, 0 },
    { "The Apprentice",   RIG_BIPED,   2, 12, 9, { 220, 200, 170 },{ 110, 220, 240 }, MF_HOSTILE | MF_ELITE | MF_BOSS | MF_RANGED, 1.7f, 7.5f, 1.6f, 4.8f, 18, { MOVE_VOLLEY, MOVE_LINE, MOVE_RAIN }, 0 },
    { "The Glasswright",  RIG_GIANT,   2, 12, 4, { 150, 210, 220 },{ 255, 255, 255 }, MF_HOSTILE | MF_ELITE | MF_BOSS, 2.1f, 9.0f, 1.7f, 4.2f, 5.2f, { MOVE_CROSS, MOVE_SLAM, MOVE_SUMMON }, MOB_CRAB },
    { "Bellwarden",       RIG_GIANT,   3, 18, 5, { 96, 110, 104 }, { 240, 200, 100 }, MF_HOSTILE | MF_ELITE | MF_BOSS, 2.0f, 8.0f, 1.7f, 4.2f, 5.2f, { MOVE_RING, MOVE_SLAM, MOVE_LINE }, 0 },
    { "Mother Knell",     RIG_FLOATER, 3, 18, 5, { 170, 160, 210 },{ 255, 226, 150 }, MF_HOSTILE | MF_ELITE | MF_BOSS | MF_RANGED, 2.4f, 10.0f, 1.8f, 4.8f, 18, { MOVE_GAZE, MOVE_CROSS, MOVE_SUMMON, MOVE_RING }, MOB_CHOIRLESS },
    { "The Dark Keeper",  RIG_BIPED,   4, 20, 10,{ 30, 28, 44 },   { 255, 196, 90 },  MF_HOSTILE | MF_ELITE | MF_BOSS, 2.7f, 14.0f, 2.0f, 5.2f, 5.0f, { MOVE_CROSS, MOVE_RAIN, MOVE_RING, MOVE_SUMMON }, MOB_HUSHLING },
};

/* ---- descents: dungeons that are dug anew every time ---- */
enum { DESCENT_CHOIR, DESCENT_VAULT, DESCENT_KNELL, DESCENT_LANTERN, DESCENT_COUNT };
typedef struct { const char *name; U8 place, level, theme, mobs[4], boss_first, boss_last; } DescentInfo;
static const DescentInfo DESCENTS[DESCENT_COUNT] = {
    { "The Sunken Choir",    AT_CHOIR,          5, 0, { MOB_SNUFFER, MOB_SNUFFER_MAGE, MOB_WISP, MOB_SNUFFER }, MOB_CANTOR, MOB_TWINVOICE },
    { "Glasswright's Vault", AT_VAULT,         12, 1, { MOB_CRAB, MOB_SALTWALKER, MOB_GULLWRAITH, MOB_SALTWALKER }, MOB_APPRENTICE, MOB_GLASSWRIGHT },
    { "Knellgate",           AT_KNELL,         16, 2, { MOB_RINGER, MOB_EEL, MOB_CHOIRLESS, MOB_RINGER }, MOB_WARDEN_BELL, MOB_KNELL },
    { "The First Lantern",   AT_FIRST_LANTERN, 20, 3, { MOB_HOUND, MOB_SOOTGIANT, MOB_EMBERLING, MOB_STALKER }, MOB_KNELL, MOB_DARK_KEEPER },
};
/* Omens bend a descent. From depth 2 on there is one, from 5 two, from 9 three. */
enum { OMEN_SWIFT, OMEN_THORNS, OMEN_SPLIT, OMEN_FOG, OMEN_ECHO, OMEN_IRON, OMEN_FERVOR, OMEN_TITHE, OMEN_COUNT };
typedef struct { const char *name, *text; } OmenInfo;
static const OmenInfo OMENS[OMEN_COUNT] = {
    { "Omen of Haste",   "Foes move and strike faster" },
    { "Omen of Briars",  "Foes give back a tenth of what hurts them" },
    { "Omen of Many",    "The fallen sometimes rise as two" },
    { "Omen of Fog",     "Light reaches half as far, foes notice you later" },
    { "Omen of Echoes",  "Every warning on the ground comes twice" },
    { "Omen of Iron",    "Leaders have half as much health again" },
    { "Omen of Fervor",  "The dying fight hardest: below a third they rage" },
    { "Omen of Tithe",   "Health does not return by itself, but chests hold more" },
};

/* Sparks: on the way down one picks one of three, now and then. They go out when one leaves. */
enum {
    SPARK_TINDER, SPARK_WOOL, SPARK_HANDS, SPARK_EYE, SPARK_WALL, SPARK_THIRST, SPARK_BELLOWS, SPARK_ROLLING,
    SPARK_GOODBYE, SPARK_BREATH, SPARK_COLD, SPARK_ENDS, SPARK_STRIDE, SPARK_SUN, SPARK_FIRST, SPARK_LAST, SPARK_COUNT
};
#define SPARK_CHOICES 3u
typedef struct { const char *name, *text; U8 most; } SparkInfo;
static const SparkInfo SPARKS[SPARK_COUNT] = {
    { "Dry Tinder",     "You hurt foes 12% more", 3 },
    { "Thick Wool",     "15% more health", 3 },
    { "Quick Hands",    "12% more haste", 3 },
    { "Keen Eye",       "8% more critical strikes", 3 },
    { "Leaning Wall",   "Blows hurt you 8% less", 3 },
    { "Deep Thirst",    "4% of the harm you do comes back as health", 3 },
    { "Bellows",        "2% more harm for each foe you fell, up to fifteen", 3 },
    { "Rolling Fire",   "Your roll leaves fire behind", 2 },
    { "Loud Goodbye",   "Foes you fell burst and hurt those around them", 3 },
    { "Second Breath",  "Once, what should fell you does not", 2 },
    { "Cold Hands",     "Some strikes slow. The slowed are hurt 15% more", 2 },
    { "Both Ends",      "You hurt foes 25% more and are hurt 12% more", 2 },
    { "Long Stride",    "You run 10% faster", 2 },
    { "Little Sun",     "A light of your own keeps burning what you fight", 3 },
    { "First Word",     "40% more harm to foes that are hardly hurt", 2 },
    { "Last Word",      "40% more harm to foes below a third", 2 },
};

#define DAILY_LEVEL 4u
#define HOLD_LEVEL  3u      /* the last lamp */
#define SEEK_HOLD   (DESCENT_COUNT + 1u)    /* what one asks strangers for: a descent + 1, or this */
#define DAILY_DEPTH 4u

/* ---- things ---- */
enum { SLOT_WEAPON, SLOT_HOOD, SLOT_COAT, SLOT_GLOVES, SLOT_BOOTS, SLOT_CHARM, SLOT_COUNT, SLOT_CONSUMABLE = 7, SLOT_MATERIAL = 8 };
enum { RARE_PLAIN, RARE_FINE, RARE_BRIGHT, RARE_RADIANT, RARE_KINDLED, RARE_COUNT };
static const char *const RARITY_NAMES[RARE_COUNT] = { "Plain", "Fine", "Bright", "Radiant", "Kindled" };
static const U8 RARITY_COLORS[RARE_COUNT][3] = { { 198, 192, 180 }, { 126, 204, 120 }, { 104, 170, 240 }, { 196, 130, 240 }, { 255, 170, 60 } };
static const char *const SLOT_NAMES[SLOT_COUNT] = { "Weapon", "Hood", "Coat", "Gloves", "Boots", "Charm" };

enum { STAT_MIGHT, STAT_VIGOR, STAT_CRIT, STAT_HASTE, STAT_WARD, STAT_LEECH, STAT_COUNT };
static const char *const STAT_NAMES[STAT_COUNT] = { "Might", "Vigor", "Critical", "Haste", "Ward", "Leech" };

/* Kindled items carry one of these. */
enum {
    KINDLE_NONE, KINDLE_FIFTH, KINDLE_HARVEST, KINDLE_TRAIL, KINDLE_LASTSHIELD, KINDLE_ARC, KINDLE_CHASE, KINDLE_GREED,
    KINDLE_REFUND, KINDLE_ORBIT, KINDLE_NIGHT, KINDLE_METRONOME, KINDLE_THORNS, KINDLE_COUNT
};
typedef struct { const char *name, *text; } KindleInfo;
static const KindleInfo KINDLES[KINDLE_COUNT] = {
    { "", "" },
    { "Fifth Bell",     "Every fifth blow bursts around its target" },
    { "Harvest Home",   "A kill returns 8% of your health" },
    { "Hot Footing",    "Your roll leaves fire behind" },
    { "Stubborn Wick",  "Below 30% health, gain a large shield (every 30 seconds)" },
    { "Forked Temper",  "Critical hits leap to a second foe" },
    { "Chase",          "A kill makes you faster for 5 seconds" },
    { "Magpie's Eye",   "Twice as much gold, and more of everything" },
    { "Second Verse",   "Finishers give back a charge" },
    { "Loyal Lantern",  "A small lantern circles you and strikes on its own" },
    { "Night Shift",    "15% more damage while the sky is dark" },
    { "Metronome",      "Critical hits shorten your cooldowns by a second" },
    { "Hedgehog",       "Whoever strikes you is hurt in turn" },
};

/* Names for equipment: noun by slot (weapons by class), prefix by strongest stat. */
static const char *const WEAPON_NOUNS[CLASS_COUNT][4] = {
    { "Gatehammer", "Door-Maul", "Oathblade", "Watchman's Axe" }, { "Tallow Knives", "Wickcutters", "Ash Fangs", "Night Shears" },
    { "Candlestaff", "Sunrod", "Lampwright's Crook", "Ember Sceptre" }, { "Handbell", "Tuning Rod", "Carillon Mace", "Choir Staff" },
};
static const char *const ARMOR_NOUNS[5][4] = {
    { "Hood", "Lamp-Hat", "Cowl", "Visor" }, { "Coat", "Mantle", "Longcoat", "Hauberk" }, { "Gloves", "Grips", "Mittens", "Gauntlets" },
    { "Boots", "Treads", "Striders", "Waders" }, { "Charm", "Glass Eye", "Wick-Knot", "Small Bell" },
};
static const char *const STAT_PREFIX[STAT_COUNT][3] = {
    { "Heavy", "Brazen", "Sunstruck" }, { "Hale", "Hearthwarm", "Deep-Rooted" }, { "Keen", "Glinting", "Merciless" },
    { "Quick", "Restless", "Unresting" }, { "Sturdy", "Shuttered", "Unmoved" }, { "Thirsty", "Moth-Kissed", "Hungering" },
};

/* Eight bytes describe any item; the rest follows from them. */
typedef struct { U16 kind; U8 rarity, level; U16 seed; U8 count, plus; } Item;
CHECK_SIZE(item_is_eight_bytes, sizeof(Item) == 8);
/* kind: 0 nothing; 1..6 equipment by slot; 16.. consumables; 32.. materials */
enum {
    ITEM_NONE = 0, ITEM_GEAR = 1, ITEM_TONIC = 16, ITEM_STEW, ITEM_FLARE, ITEM_RECALL, ITEM_LETTER,
    ITEM_BLOOM = 32, ITEM_ORE, ITEM_GLIM, ITEM_TRINKET, ITEM_SUPPER,
    ITEM_FISH = 48                      /* and nine more, in the order of FISH */
};
typedef struct { U16 kind; const char *name, *text; U32 price; U8 color[3]; } GoodsInfo;
#define LOOK_PRICE 20u            /* times the level, for another look at the stable */
#define SUPPER_FISH 3u
#define SUPPER_BLOOM 2u
#define SUPPER_REACH 14.0f
static const GoodsInfo GOODS[] = {
    { ITEM_TONIC,  "Rosehip Tonic",  "Restores 40% of your health. 20 second cooldown.", 12, { 230, 90, 110 } },
    { ITEM_STEW,   "Moor Stew",      "Deal and mend 8% more for 15 minutes.",            30, { 200, 150, 90 } },
    { ITEM_FLARE,  "Signal Flare",   "Burns the fog: hurts and slows foes around you.",  24, { 255, 200, 90 } },
    { ITEM_RECALL, "Homeward Candle","Returns you to the last lamp you touched.",        10, { 250, 230, 170 } },
    { ITEM_BLOOM,  "Emberbloom",     "A warm flower. Cooks and smiths want it.",          4, { 240, 110, 130 } },
    { ITEM_ORE,    "Glass Ore",      "Sand that remembers lightning. Smiths want it.",    5, { 130, 200, 220 } },
    { ITEM_GLIM,   "Glim",           "What is left of a broken wonder. Strengthens gear.",8, { 200, 160, 250 } },
    { ITEM_TRINKET,"Curio",          "Worthless, except to those who buy such things.",   9, { 180, 170, 150 } },
    { ITEM_FISH,      "Lamp Perch",       "Swims toward windows. Eat it to deal and mend 8% more for 5 minutes.",        9, { 240, 180, 90 } },
    { ITEM_FISH + 1u, "Moonwick Trout",   "Comes at night to see who else is up. Eat it to deal and mend 8% more for 15 minutes.", 45, { 190, 210, 250 } },
    { ITEM_FISH + 2u, "Thistlefin",       "Mind the fin. Eat it to deal and mend 8% more for 5 minutes.",                14, { 200, 130, 220 } },
    { ITEM_FISH + 3u, "Glimmer Eel",      "A lamp that says no. It comes at dusk. Eat it to deal and mend 8% more for 15 minutes.", 60, { 120, 240, 220 } },
    { ITEM_FISH + 4u, "Glass Herring",    "You can read through it. Eat it to deal and mend 8% more for 5 minutes.",     19, { 180, 230, 240 } },
    { ITEM_FISH + 5u, "Singing Ray",      "Rides in with the Hush, humming. Eat it to deal and mend 8% more for 15 minutes.", 90, { 160, 180, 220 } },
    { ITEM_FISH + 6u, "Bell Carp",        "Swallowed something. It tolls. Eat it to deal and mend 8% more for 5 minutes.", 25, { 210, 170, 90 } },
    { ITEM_FISH + 7u, "Drowned Sexton",   "Keeps office hours at night. Eat it to deal and mend 8% more for 15 minutes.", 95, { 130, 150, 130 } },
    { ITEM_FISH + 8u, "Kiln Bass",        "Comes out of the water done. Eat it to deal and mend 8% more for 5 minutes.",  32, { 250, 130, 70 } },
    { ITEM_FISH + 9u, "Dawnswallow",      "It ate a sunrise once and goes back every morning. Eat it to deal and mend 8% more for 15 minutes.", 130, { 255, 210, 130 } },
    { ITEM_SUPPER, "Shared Supper",  "Feeds everybody within 14 paces: 8% more dealt and mended for half an hour, 25% more experience for ten minutes.", 60, { 250, 190, 110 } },
    { ITEM_LETTER, "Keeper's Letter", "Somebody buried something and wrote down where. The wax seal softens when you are near.", 25, { 240, 220, 170 } },
};

/* ---- people ---- */
enum { NF_QUEST = 1, NF_SHOP = 2, NF_SMITH = 4, NF_DESCENT = 8, NF_BOUNTY = 16, NF_LODGE = 32, NF_STABLE = 64 };
typedef struct { const char *name, *title, *hello; U8 place, look, color[3], accent[3]; S16 dx, dz; U32 flags; } PersonInfo;
enum {
    WHO_MARET, WHO_ODO, WHO_PELL, WHO_HANNO, WHO_SISTER, WHO_IVY, WHO_BRAM, WHO_LUZ, WHO_NIB, WHO_EDDA, WHO_TOLL,
    WHO_GRETE, WHO_KEEPER1, WHO_KEEPER2, WHO_KEEPER3, WHO_KEEPER4, WHO_SMITH2, WHO_SMITH3, WHO_SMITH4, WHO_SMITH5, WHO_WICK, PERSON_COUNT
};
static const PersonInfo PEOPLE[PERSON_COUNT] = {
    { "Maret Voss",    "Lampmaster",        "Mind the step. Mind the dark. Mostly mind the dark.",             AT_TALLOWMERE, 0, { 120, 60, 60 },  { 240, 190, 100 },   0, 13, NF_QUEST },
    { "Odo Pinch",     "Grocer",            "Everything's fresh. Fresh-ish. It has been a long night.",        AT_TALLOWMERE, 1, { 90, 110, 70 },  { 230, 220, 190 },  15,  6, NF_SHOP | NF_QUEST },
    { "Pell",          "Lampsmith",         "Bring me glim and I will bring out the best in it.",              AT_TALLOWMERE, 2, { 80, 70, 66 },   { 230, 130, 60 },  -16,  5, NF_SMITH | NF_QUEST },
    { "Hanno Reed",    "Bounty Clerk",      "Three names on the board. There are always three names.",         AT_TALLOWMERE, 3, { 70, 80, 110 },  { 220, 200, 150 },  10,-13, NF_BOUNTY },
    { "Sister Quill",  "Keeper of Descents","The stairs move when nobody looks. So look.",                     AT_CHOIR,      4, { 110, 100, 130 },{ 180, 240, 220 },   7,  9, NF_DESCENT | NF_QUEST },
    { "Ivy Tam",       "Stablehand",        "He bites. No, the other one. No, they both do.",                  AT_TALLOWMERE, 5, { 130, 100, 60 }, { 200, 220, 150 }, -11,-15, NF_STABLE | NF_QUEST },
    { "Bram Thackeray","Briar Warden",      "The thistles were knee-high when I was a boy. I was tall.",       AT_BRIARHOLD,  6, { 60, 90, 60 },   { 210, 130, 190 },   0,  9, NF_QUEST },
    { "Luz Orrery",    "Salt Surveyor",     "Forty paces of glass, then the sea. Yesterday it was fifty.",     AT_GLASSWICK,  7, { 190, 180, 160 },{ 90, 170, 200 },    0,  9, NF_QUEST },
    { "Nib",           "Wreck Diver",       "I only take what is floating. Or sinking. Or nailed down.",       AT_GLASSWICK,  8, { 60, 100, 120 }, { 230, 120, 80 },    9, -4, NF_QUEST | NF_SHOP },
    { "Edda Knock",    "Last Bellfounder",  "Hear that? No? Then it has already started.",                     AT_LASTBELL,   9, { 100, 90, 110 }, { 230, 190, 90 },    0,  9, NF_QUEST },
    { "Old Toll",      "Ferryman",          "I carry folk over the water. One way is cheaper.",                AT_LASTBELL,  10, { 60, 80, 84 },   { 200, 200, 180 },  -9, -4, NF_QUEST | NF_SHOP },
    { "Grete Ironlung","Slagwatch Captain", "Breathe through your mouth. Do not think about why.",             AT_SLAGWATCH, 11, { 120, 70, 50 },  { 255, 160, 80 },    0,  9, NF_QUEST | NF_SHOP },
    { "Moss",          "Provisioner",       "Tonics, stew, candles. All the food groups.",                     AT_BRIARHOLD, 12, { 80, 100, 80 },  { 220, 200, 160 },   9, -4, NF_SHOP },
    { "Vesper Hale",   "Keeper of Descents","He is still making things down there. That is the trouble.",      AT_VAULT,      4, { 120, 150, 160 },{ 230, 250, 255 },   7,  9, NF_DESCENT | NF_QUEST },
    { "Brother Null",  "Keeper of Descents","Knock twice. If it knocks back, run.",                            AT_KNELL,      4, { 80, 90, 100 },  { 240, 210, 130 },   7,  9, NF_DESCENT | NF_QUEST },
    { "Isolde Wren",   "Lantern Warden",    "It went out in one night. It can be lit in one.",                 AT_FIRST_LANTERN, 0, { 150, 120, 70 },{ 255, 220, 140 }, 9, 22, NF_DESCENT | NF_QUEST },
    { "Tansy",         "Lampsmith",         "Mind your sleeves near the thistle-fire.",                        AT_BRIARHOLD,  2, { 90, 80, 70 },   { 170, 230, 160 },  -9, -4, NF_SMITH },
    { "Corrin",        "Lampsmith",         "Glass wants to be glass. I only introduce it to steel.",          AT_GLASSWICK,  2, { 100, 100, 110 },{ 150, 220, 240 },  -9, -4, NF_SMITH },
    { "Dunmore",       "Lampsmith",         "If it rings, it is done. If it rings twice, duck.",               AT_LASTBELL,   2, { 80, 80, 90 },   { 230, 190, 90 },    9, -4, NF_SMITH },
    { "Ash Maddern",   "Lampsmith",         "Best forge on the island. The mountain helps.",                   AT_SLAGWATCH,  2, { 90, 60, 50 },   { 255, 140, 50 },   -9, -4, NF_SMITH },
    { "Wick",          "A Small Boy",       "I am not lost. You are lost.",                                    AT_OLDSTONES, 13, { 150, 120, 80 }, { 250, 230, 150 },   2, 12, NF_QUEST },
};

/* ---- quests ---- */
enum { GOAL_KILL, GOAL_COLLECT, GOAL_VISIT, GOAL_GATHER, GOAL_DESCEND, GOAL_BEACON, GOAL_TALK, GOAL_HOLD };     /* GOAL_HOLD: the target is how many waves at the last lamp */
typedef struct {
    const char *name, *offer, *task, *thanks;
    U8 giver, taker, level, goal, target, count;
    S16 after;                  /* quest that must be done first, or -1 */
    U16 xp_percent;             /* of a level */
    U16 gold; U8 reward_slot, reward_rarity;   /* reward_slot 255: none */
} QuestInfo;
/* ---- fish: two for each land, a common one and one that keeps hours ---- */
#define FISH_COUNT 10u
enum { FISH_ALWAYS, FISH_AT_NIGHT, FISH_AT_DUSK, FISH_AT_DAWN, FISH_IN_FOG };
typedef struct { U32 when, weight; const char *hours; } FishInfo;      /* weight: usual, in 10 g */
static const FishInfo FISH[FISH_COUNT] = {
    { FISH_ALWAYS,   60, "Any hour" }, { FISH_AT_NIGHT, 260, "At night" },
    { FISH_ALWAYS,  110, "Any hour" }, { FISH_AT_DUSK,  420, "At dusk" },
    { FISH_ALWAYS,   90, "Any hour" }, { FISH_IN_FOG,  1200, "While the fog is in" },
    { FISH_ALWAYS,  300, "Any hour" }, { FISH_AT_NIGHT, 900, "At night" },
    { FISH_ALWAYS,  240, "Any hour" }, { FISH_AT_DAWN, 1300, "At dawn" },
};
enum { FISH_NONE, FISH_WAITING, FISH_BITING };

/* ---- the long watch: two sides, three lamps ---- */
#define WATCH_LAMPS     3u
#define WATCH_SIDE      4u              /* people on a side */
#define WATCH_ROOM      2u              /* rooms 0 and 1 are the camps, then the lamps */
#define WATCH_REACH     7.5f            /* metres around a lamp that count */
#define WATCH_GOAL      350.0f
#define WATCH_LEVEL     3u
#define WATCH_COUNTDOWN 8.0f
static const char *const WATCH_LAMP_NAMES[WATCH_LAMPS] = { "West Lamp", "Heart Lamp", "East Lamp" };
static const char *const WATCH_SIDES[3] = { "", "Ember", "Glass" };

#define QUEST_COUNT 37u
#define NO_ITEM 255
static const QuestInfo QUESTS[QUEST_COUNT] = {
    { "Lamps Before Supper", "New face, dry boots. Good. The boars have been eating the tallow out of our road lamps. Thin them, and the road stays lit.",
      "Drive off Thornback Boars around Tallowmere", "Six fewer snouts, one lit road. You may do.",
      WHO_MARET, WHO_MARET, 1, GOAL_KILL, MOB_BOAR, 5, -1, 60, 10, SLOT_WEAPON, RARE_FINE },
    { "Something Warm", "The stew needs emberbloom. The emberbloom needs somebody with knees. Mine are retired.",
      "Pick Emberbloom on the moor", "Lovely. Have a bowl for the road, and one for whoever you meet on it.",
      WHO_ODO, WHO_ODO, 1, GOAL_GATHER, ITEM_BLOOM, 4, 0, 45, 12, SLOT_GLOVES, RARE_FINE },
    { "Lights That Are Not Ours", "Folk follow the wisps thinking they are lamps. Then folk stop coming home. Put some out for me.",
      "Snuff out Moor Wisps", "Odd, is it not, being the one who puts lights out? Do not get used to it.",
      WHO_MARET, WHO_MARET, 2, GOAL_KILL, MOB_WISP, 6, 0, 60, 14, SLOT_HOOD, RARE_FINE },
    { "The Boy at the Stones", "Little Wick has wandered to the Oldstones again. Would you see that he is all in one piece?",
      "Find Wick at the Oldstones, west of town", "Did Ivy send you? Tell her I was brave. Tell her loudly.",
      WHO_IVY, WHO_WICK, 2, GOAL_TALK, WHO_WICK, 1, 0, 40, 8, NO_ITEM, 0 },
    { "The Men With Brass Caps", "They came at night with long poles and put out the lamps, one after another. They have a camp in the hollow. I counted. I can count to nine.",
      "Defeat Snuffers in Snuffer Hollow", "Nine! That is all of them I can count.",
      WHO_WICK, WHO_MARET, 3, GOAL_KILL, MOB_SNUFFER, 8, 3, 70, 18, SLOT_COAT, RARE_FINE },
    { "What the Whisperers Know", "Their whisperers keep little books. I would like to read one before they read us.",
      "Take whisper-books from Snuffer Whisperers", "This is a list of every lamp on the island. Most are crossed out.",
      WHO_MARET, WHO_MARET, 4, GOAL_COLLECT, MOB_SNUFFER_MAGE, 4, 4, 70, 22, SLOT_CHARM, RARE_BRIGHT },
    { "Keep It Burning", "When the Hush comes in from the sea, the Moor Beacon is all that stands between it and my kitchen. Stand there with us once. You will understand.",
      "Defend any beacon during a Hushtide", "Now you have seen it. Most who do either leave or stay forever.",
      WHO_MARET, WHO_MARET, 4, GOAL_BEACON, 0, 1, 2, 80, 30, SLOT_BOOTS, RARE_BRIGHT },
    { "Voices Under the Hill", "The list was written by the Cantor, and the Cantor sings in the Choir below. Take friends. I can lend you some.",
      "Reach the end of the Sunken Choir", "It is quiet. I had forgotten how loud quiet is.",
      WHO_SISTER, WHO_SISTER, 5, GOAL_DESCEND, DESCENT_CHOIR, 1, 5, 120, 40, SLOT_WEAPON, RARE_RADIANT },
    { "North, Then", "Bram holds Briarhold with six men and a dog. The dog writes better letters. Go and see how bad it is.",
      "Speak with Bram Thackeray at Briarhold", "Six men? It is four now. The dog is fine.",
      WHO_MARET, WHO_BRAM, 5, GOAL_TALK, WHO_BRAM, 1, 5, 40, 15, NO_ITEM, 0 },
    { "Small, Many, Damp", "Sporelings. One is charming. Forty are a landslide with faces.",
      "Clear Sporelings from Thistledeep", "Charming, now that there are fewer.",
      WHO_BRAM, WHO_BRAM, 5, GOAL_KILL, MOB_SPORELING, 10, 8, 60, 24, SLOT_BOOTS, RARE_FINE },
    { "Wings Against the Glass", "Lampmoths carry off lit lanterns and will not say why. Bring me the dust off their wings and I will ask it nicely.",
      "Collect wing dust from Lampmoths", "It glows. It is trying to be a lamp. Poor stupid beautiful things.",
      WHO_BRAM, WHO_BRAM, 6, GOAL_COLLECT, MOB_MOTH, 6, 9, 60, 28, SLOT_HOOD, RARE_BRIGHT },
    { "A Ride of Your Own", "One of the lantern stags has lost her rider and her patience. If you can walk to Briarhold you can walk back, and I will introduce you.",
      "Return to Ivy Tam in Tallowmere", "She has not bitten you. That is practically a wedding.",
      WHO_BRAM, WHO_IVY, 6, GOAL_TALK, WHO_IVY, 1, 10, 50, 0, NO_ITEM, 0 },
    { "What Hunts the Hunters", "Something with too many teeth has learned our patrol times. Change its habits.",
      "Hunt Thistle Stalkers", "The dog slept through the night. First time since autumn.",
      WHO_BRAM, WHO_BRAM, 7, GOAL_KILL, MOB_STALKER, 7, 10, 65, 32, SLOT_GLOVES, RARE_BRIGHT },
    { "Roots With Fists", "The Briarbacks were hedges once. Good hedges. Somebody has made them angry, and I think it is the dark.",
      "Fell Briarbacks", "I planted some of those. Thank you. Do not tell me which.",
      WHO_BRAM, WHO_BRAM, 8, GOAL_KILL, MOB_BRIARBACK, 6, 12, 70, 36, SLOT_COAT, RARE_BRIGHT },
    { "Where the Sea Was", "Luz has stopped answering my flares. She is at Glasswick, beyond Mothwood. Bring a hat. The light down there comes from below.",
      "Speak with Luz Orrery at Glasswick", "Flares? I thought those were stars. I had been so pleased.",
      WHO_BRAM, WHO_LUZ, 9, GOAL_TALK, WHO_LUZ, 1, 13, 45, 20, NO_ITEM, 0 },
    { "Measured in Shells", "The crabs are eating my survey pegs. They have excellent taste and it has to stop.",
      "Crack open Glasscrabs", "Fifty paces again. Or the pegs moved. Let us say fifty.",
      WHO_LUZ, WHO_LUZ, 9, GOAL_KILL, MOB_CRAB, 8, 14, 60, 40, SLOT_CHARM, RARE_BRIGHT },
    { "Glass Remembers", "Where lightning struck the salt it left ore. It hums. I want to know what tune.",
      "Mine Glass Ore on the Flats", "It is a lullaby. I will not be sleeping.",
      WHO_LUZ, WHO_LUZ, 10, GOAL_GATHER, ITEM_ORE, 6, 14, 55, 40, SLOT_WEAPON, RARE_BRIGHT },
    { "A Crew Without a Tide", "The fleet's crews never left. They walk to where the water should be, and then they walk back. End it kindly.",
      "Lay Saltwalkers to rest", "Kindly enough. Did any of them have pockets?",
      WHO_NIB, WHO_NIB, 11, GOAL_KILL, MOB_SALTWALKER, 9, 15, 65, 44, SLOT_BOOTS, RARE_BRIGHT },
    { "Feathers of the Late Gulls", "They were gulls. They are not over it. The feathers cut glass, so naturally I want a great many.",
      "Collect wraith feathers", "Look at that edge. I could shave a wreck.",
      WHO_NIB, WHO_NIB, 12, GOAL_COLLECT, MOB_GULLWRAITH, 6, 17, 65, 48, SLOT_GLOVES, RARE_BRIGHT },
    { "The Man Who Makes Windows", "The Glasswright was hired to glaze the First Lantern. Then it went dark, and nobody told him to stop.",
      "Reach the end of the Glasswright's Vault", "He made a pane for every lamp that died. There were so many panes.",
      WHO_KEEPER1, WHO_KEEPER1, 12, GOAL_DESCEND, DESCENT_VAULT, 1, 16, 120, 70, SLOT_COAT, RARE_RADIANT },
    { "Follow the Ringing", "East of the wrecks there are towers in the water. Something there keeps the hours, and it is running slow.",
      "Speak with Edda Knock at Lastbell", "A visitor! What time is it where you come from?",
      WHO_LUZ, WHO_EDDA, 12, GOAL_TALK, WHO_EDDA, 1, 16, 45, 30, NO_ITEM, 0 },
    { "Out of Tune", "The eels have swallowed my clappers. You can hear them when they turn over in their sleep.",
      "Collect bell clappers from Bell Eels", "This one is a B flat. This one is an eel's tooth.",
      WHO_EDDA, WHO_EDDA, 12, GOAL_COLLECT, MOB_EEL, 6, 20, 60, 52, SLOT_HOOD, RARE_BRIGHT },
    { "Hands Off the Ropes", "The ringers drowned at their posts and never stopped pulling. Every stroke draws the Hush a yard closer.",
      "Stop the Drowned Ringers", "Listen. A gap between strokes. That is the best thing I ever heard.",
      WHO_EDDA, WHO_EDDA, 13, GOAL_KILL, MOB_RINGER, 9, 21, 65, 56, SLOT_CHARM, RARE_RADIANT },
    { "Fare for the Ferryman", "I used to row them across, the Choirless. They forgot how to be dead. You would be doing them a favour, and me.",
      "Release the Choirless", "Ten coins on the bottom of the boat. Every one paid. Every one.",
      WHO_TOLL, WHO_TOLL, 15, GOAL_KILL, MOB_CHOIRLESS, 8, 22, 65, 60, SLOT_BOOTS, RARE_RADIANT },
    { "Ask Not", "Mother Knell rings for each light that goes out. She has begun ringing in advance.",
      "Reach the end of Knellgate", "She was counting us. Now we may lose count.",
      WHO_KEEPER2, WHO_KEEPER2, 16, GOAL_DESCEND, DESCENT_KNELL, 1, 22, 120, 90, SLOT_HOOD, RARE_RADIANT },
    { "Smoke Without Fire", "Captain Ironlung sent word from Slagwatch. The word was a drawing of the mountain with a face on it. Go.",
      "Speak with Grete Ironlung at Slagwatch", "It is a good drawing. The nose is right.",
      WHO_EDDA, WHO_GRETE, 15, GOAL_TALK, WHO_GRETE, 1, 22, 45, 40, NO_ITEM, 0 },
    { "Bad Dogs", "The hounds were ours. Then they lay down in the slag to keep warm, and got up different.",
      "Put down Slag Hounds", "I named that one. Give me a moment. Right. Moment over.",
      WHO_GRETE, WHO_GRETE, 16, GOAL_KILL, MOB_HOUND, 10, 25, 60, 66, SLOT_GLOVES, RARE_RADIANT },
    { "A Pinch of Morning", "Emberlings carry crumbs of the dawn the mountain ate. Bring me crumbs. I would like to bake with them.",
      "Collect dawn crumbs from Emberlings", "Warm. Real warm. I had forgotten there were two kinds.",
      WHO_GRETE, WHO_GRETE, 17, GOAL_COLLECT, MOB_EMBERLING, 8, 26, 60, 70, SLOT_CHARM, RARE_RADIANT },
    { "Chimney Sweeping", "Soot Giants. Every fire on this rock feeds them. So does shouting. Try not to shout.",
      "Topple Soot Giants", "I heard shouting. I assume that was them.",
      WHO_GRETE, WHO_GRETE, 18, GOAL_KILL, MOB_SOOTGIANT, 7, 27, 65, 76, SLOT_COAT, RARE_RADIANT },
    { "The Forge That Forgot", "At the Cold Forge they made the Lantern's first wick. If any of the mould is left, Isolde will want to know.",
      "Search the Cold Forge", "The mould is whole. Then it can be done again. Go to the First Lantern. Go now.",
      WHO_GRETE, WHO_KEEPER3, 18, GOAL_VISIT, AT_FORGE, 1, 28, 60, 60, NO_ITEM, 0 },
    { "Light It", "There was a Keeper. He carried the flame so long that he came to think it was his. He is upstairs, sitting in the dark, holding it shut. Open his hand.",
      "Defeat the Dark Keeper in the First Lantern", "Look up. No, do not say anything. Just look up for a bit.",
      WHO_KEEPER3, WHO_KEEPER3, 20, GOAL_DESCEND, DESCENT_LANTERN, 1, 29, 100, 200, SLOT_WEAPON, RARE_KINDLED },
    { "Deeper Than Stairs", "It stays lit only while somebody goes down and feeds it. The stairs go on, you know. They always go on.",
      "Finish any descent at depth 5 or deeper", "You came back up. Not everybody bothers. Again tomorrow?",
      WHO_KEEPER3, WHO_KEEPER3, 20, GOAL_DESCEND, 100 + 5, 1, 30, 50, 150, SLOT_CHARM, RARE_KINDLED },
    { "The Tenth Stair", "Below the tenth stair nobody has ever carried a lamp. I have one here, as it happens.",
      "Finish any descent at depth 10 or deeper", "Then the bottom is further down than ten. Good. I would hate to be finished.",
      WHO_KEEPER3, WHO_KEEPER3, 20, GOAL_DESCEND, 100 + 10, 1, 31, 50, 300, SLOT_COAT, RARE_KINDLED },
    { "For the Cat", "She likes the shiny bits off hares' collars. Hares do not have collars. She is very particular, so bring hares.",
      "Catch Heather Hares", "She is asleep. She says thank you. She says it is not enough.",
      WHO_ODO, WHO_ODO, 1, GOAL_KILL, MOB_HARE, 3, 1, 25, 10, NO_ITEM, 0 },
    { "Supper Swims", "The sea is full of supper and nobody has the patience for it. You look patient. Stand at the water, look at it, and cast. When it bites, pull.",
      "Catch any three fish", "This one looked at me. Never mind. In it goes.",
      WHO_ODO, WHO_ODO, 2, GOAL_GATHER, ITEM_FISH, 3, 1, 45, 25, NO_ITEM, 0 },
    { "One Light More", "Before you go down to the singing, stand in the hall beside it. One lamp, four doors, and all of them open. You will learn who comes first.",
      "Keep the last lamp for three waves", "Three is where most people find out that they have a favourite door.",
      WHO_SISTER, WHO_SISTER, 4, GOAL_HOLD, 3, 1, 4, 70, 30, SLOT_GLOVES, RARE_BRIGHT },
    { "Longer Than Last Time", "Every keeper has a number, and nobody says it first. Mine is six. There, now you have to beat it.",
      "Keep the last lamp for seven waves", "Seven. I will tell people it was the draught.",
      WHO_KEEPER1, WHO_KEEPER1, 12, GOAL_HOLD, 7, 1, 35, 90, 70, SLOT_HOOD, RARE_RADIANT },
};
#define QUEST_STAG 11u      /* finishing it teaches riding */

/* ---- deeds: small permanent honours, some with a title ---- */
enum {
    DEED_FIRST_LIGHT, DEED_LEVEL5, DEED_LEVEL10, DEED_LEVEL20, DEED_KILLS100, DEED_KILLS1000, DEED_WALKER, DEED_BEACONS5, DEED_BEACONS25,
    DEED_TERROR, DEED_ALL_TERRORS, DEED_CHOIR, DEED_VAULT, DEED_KNELL, DEED_LANTERN, DEED_DEPTH5, DEED_DEPTH10, DEED_DEPTH20, DEED_KINDLED,
    DEED_PLUS10, DEED_FRIENDS, DEED_UNTOUCHED, DEED_RICH, DEED_BOUNTIES10,
    DEED_LODGE, DEED_DAILY, DEED_DAILY7, DEED_FISH, DEED_FISH_BIG, DEED_FISH_ALL, DEED_WATCH, DEED_WATCH10, DEED_COUNT   /* 32: the bits are full */
};
typedef struct { const char *name, *text, *title; } DeedInfo;
static const DeedInfo DEEDS[DEED_COUNT] = {
    { "First Light",       "Finish your first quest", "" },
    { "Trimmed Wick",      "Reach level 5", "" },
    { "Steady Flame",      "Reach level 10", "the Steady" },
    { "Lanternborn",       "Reach level 20", "Lanternborn" },
    { "Hundredfold",       "Defeat 100 foes", "" },
    { "Thousandfold",      "Defeat 1,000 foes", "the Relentless" },
    { "Long Way Round",    "Set foot in all five lands", "the Wanderer" },
    { "Beaconkeeper",      "Hold a beacon 5 times", "Beaconkeeper" },
    { "The Wall of Lamps", "Hold a beacon 25 times", "Tidebreaker" },
    { "Something Large",   "Help defeat a roaming terror", "" },
    { "All Things Large",  "Defeat all five roaming terrors", "Giantsbane" },
    { "Choirmaster",       "Finish the Sunken Choir", "" },
    { "Pane and Gain",     "Finish the Glasswright's Vault", "" },
    { "For Whom",          "Finish Knellgate", "" },
    { "It Is Lit",         "Finish the First Lantern", "Lightbringer" },
    { "Going Down",        "Finish a descent at depth 5", "the Deep" },
    { "Still Going Down",  "Finish a descent at depth 10", "the Deeper" },
    { "There Is No Bottom","Finish a descent at depth 20", "the Bottomless" },
    { "Kindled",           "Find a Kindled item", "" },
    { "Beyond Repair",     "Strengthen an item to +10", "Masterwright" },
    { "Good Company",      "Finish a descent with another player", "" },
    { "Not a Scratch",     "Defeat a descent's last foe without being hit by it", "the Untouched" },
    { "Heavy Pockets",     "Hold 2,000 gold", "Moneybags" },
    { "Regular at the Board", "Finish 10 bounties", "the Dependable" },
    { "A Roof and a Lamp", "Belong to a lodge", "" },
    { "The Same Dark",     "Finish the dark of the day", "" },
    { "Every Night Again", "Finish the dark of the day 7 times", "Darkwalker" },
    { "Gone Quiet",        "Catch a fish", "" },
    { "Longer Than the Rod", "Catch a fish of 20 kilograms", "" },
    { "The Full Creel",    "Catch all ten kinds of fish", "the Patient" },
    { "Held the Night",    "Win a long watch", "" },
    { "Eyes Open",         "Win ten long watches", "the Unblinking" },
};

/* ---- lamplings: small creatures with a light that follow whom they like ---- */
enum {
    LAMPLING_HOGLET, LAMPLING_LEVERET, LAMPLING_SPRIG, LAMPLING_MOTH, LAMPLING_CRAB, LAMPLING_GULL, LAMPLING_PUP, LAMPLING_SPARK,
    LAMPLING_EEL, LAMPLING_CAT, LAMPLING_FOG, LAMPLING_BRISTLE, LAMPLING_CANTOR, LAMPLING_GLASS, LAMPLING_BELL, LAMPLING_KEEPER,
    LAMPLING_MOSS, LAMPLING_MOTHER, LAMPLING_DIBBLE, LAMPLING_COUNT
};
enum { LAMP_GIVEN, LAMP_KILL };     /* the rest is called where it happens */
typedef struct { const char *name, *where; U8 mob, from, what, odds, color[3], accent[3]; F32 size; } LamplingInfo;     /* mob: whose shape it has */
static const LamplingInfo LAMPLINGS[LAMPLING_COUNT] = {
    { "Bramble",      "Turns up when you reach level 3",                 MOB_BOAR,       LAMP_GIVEN, 0, 1,              { 150, 104, 78 },  { 236, 214, 168 }, 0.44f },
    { "Thimble",      "Follows somebody home from the heather hares",    MOB_HARE,       LAMP_KILL,  MOB_HARE, 25,      { 226, 206, 186 }, { 255, 250, 240 }, 0.46f },
    { "Buttoncap",    "One of the sporelings of Mothwood",               MOB_SPORELING,  LAMP_KILL,  MOB_SPORELING, 40, { 236, 208, 184 }, { 240, 120, 110 }, 0.40f },
    { "Fluster",      "A lampmoth that lost its lamp",                   MOB_MOTH,       LAMP_KILL,  MOB_MOTH, 40,      { 236, 206, 236 }, { 255, 226, 120 }, 0.36f },
    { "Nip",          "Hides among the glasscrabs",                      MOB_CRAB,       LAMP_KILL,  MOB_CRAB, 40,      { 240, 140, 120 }, { 255, 226, 214 }, 0.42f },
    { "Squall",       "A gull wraith too small to scare anyone",         MOB_GULLWRAITH, LAMP_KILL,  MOB_GULLWRAITH, 40, { 236, 240, 244 }, { 110, 200, 240 }, 0.36f },
    { "Clinker",      "The runt of the slag hounds",                     MOB_HOUND,      LAMP_KILL,  MOB_HOUND, 40,     { 78, 62, 62 },    { 255, 150, 50 },  0.42f },
    { "Spill",        "A spark the emberlings leave behind",             MOB_EMBERLING,  LAMP_KILL,  MOB_EMBERLING, 40, { 255, 170, 70 },  { 255, 240, 180 }, 0.40f },
    { "Ribbon",       "On a fishing line, once in a while",              MOB_EEL,        LAMP_GIVEN, 0, 30,             { 80, 140, 170 },  { 250, 230, 130 }, 0.42f },
    { "Lodger",       "Sits by the board when a bounty is done",         MOB_STALKER,    LAMP_GIVEN, 0, 12,             { 44, 40, 54 },    { 255, 214, 110 }, 0.40f },
    { "Little Hush",  "Stays behind when a beacon held against the fog", MOB_HUSHLING,   LAMP_GIVEN, 0, 6,              { 216, 226, 244 }, { 255, 255, 255 }, 0.42f },
    { "Least Bristle","Walks behind the roaming terrors",                MOB_OLD_BRISTLE,    LAMP_GIVEN, 0, 6,              { 112, 82, 76 },   { 250, 232, 196 }, 0.46f },
    { "Small Cantor", "Sings at the end of the Sunken Choir",            MOB_CANTOR,     LAMP_GIVEN, 0, 8,              { 134, 100, 156 }, { 170, 240, 220 }, 0.40f },
    { "Chip",         "At the end of the Glasswright's Vault",           MOB_GLASSWRIGHT,LAMP_GIVEN, 0, 8,              { 170, 226, 236 }, { 255, 255, 255 }, 0.30f },
    { "Ding",         "At the end of Knellgate",                         MOB_KNELL,      LAMP_GIVEN, 0, 8,              { 190, 180, 226 }, { 255, 230, 160 }, 0.36f },
    { "Dimmet",       "At the end of the First Lantern",                 MOB_DARK_KEEPER,LAMP_GIVEN, 0, 8,              { 52, 48, 76 },    { 255, 206, 110 }, 0.40f },
    { "Mossback",     "Comes along after a long watch is won",           MOB_BRIARBACK,  LAMP_GIVEN, 0, 6,              { 104, 134, 88 },  { 240, 140, 190 }, 0.30f },
    { "Lamplet",      "Waits at the end of the dark of the day",         MOB_QUEEN_MOTH,     LAMP_GIVEN, 0, 4,              { 250, 206, 220 }, { 255, 240, 170 }, 0.34f },
    { "Dibble",       "Climbs out of a hole a keeper's letter led to",   MOB_HARE,       LAMP_GIVEN, 0, 10,             { 74, 66, 82 },    { 255, 180, 190 }, 0.42f },
};

static inline const GoodsInfo *goods_find(U32 kind)
{
    U32 i;
    for (i = 0; i < COUNT_OF(GOODS); i++) if (GOODS[i].kind == kind) return &GOODS[i];
    return NULL;
}
static inline int item_is_gear(Item it) { return it.kind >= ITEM_GEAR && it.kind < ITEM_GEAR + SLOT_COUNT; }

/* Statistics of a piece of equipment. Weapons lean to Might, armour to Vigor. */
static inline void item_stats(Item it, F32 out[STAT_COUNT])
{
    static const F32 worth[RARE_COUNT] = { 1.0f, 1.25f, 1.55f, 1.95f, 2.3f };
    U32 i, slot, extras, state = hash2(it.seed, it.kind);
    F32 budget;
    for (i = 0; i < STAT_COUNT; i++) out[i] = 0.0f;
    if (!item_is_gear(it)) return;
    slot = it.kind - ITEM_GEAR;
    budget = (3.0f + (F32)it.level * 1.15f) * worth[it.rarity % RARE_COUNT] * (1.0f + 0.06f * (F32)it.plus);
    if (slot == SLOT_WEAPON) { out[STAT_MIGHT] += budget; out[STAT_VIGOR] += budget * 0.3f; }
    else if (slot == SLOT_CHARM) { out[STAT_MIGHT] += budget * 0.4f; out[STAT_VIGOR] += budget * 0.4f; }
    else { out[STAT_VIGOR] += budget * 0.55f; out[STAT_MIGHT] += budget * 0.3f; }
    extras = it.rarity == RARE_PLAIN ? 0u : minu(it.rarity, 3u);
    for (i = 0; i < extras; i++) out[rng_below(&state, STAT_COUNT)] += budget * rng_range(&state, 0.22f, 0.4f);
}
static inline U32 item_kindle(Item it)
{
    return item_is_gear(it) && it.rarity == RARE_KINDLED ? 1u + hash2(it.seed, 77u) % (KINDLE_COUNT - 1u) : KINDLE_NONE;
}
static inline U32 item_score(Item it)
{
    F32 s[STAT_COUNT];
    item_stats(it, s);
    return (U32)(s[0] * 1.2f + s[1] + s[2] + s[3] + s[4] + s[5] + (item_kindle(it) ? 6.0f : 0.0f));
}
static inline U32 item_price(Item it)
{
    const GoodsInfo *g = goods_find(it.kind);
    if (g) return maxu(1u, g->price / 3u);
    return 1u + item_score(it) / 3u * (1u + it.rarity);
}
static inline void item_name(Item it, U32 class_id, char *out, U32 capacity)
{
    const GoodsInfo *g = goods_find(it.kind);
    F32 s[STAT_COUNT];
    U32 best = STAT_VIGOR, i, slot, h = hash2(it.seed, 5u);
    F32 top = 0;
    if (g) { snprintf(out, capacity, "%s", g->name); return; }
    if (!item_is_gear(it)) { snprintf(out, capacity, "Nothing"); return; }
    slot = it.kind - ITEM_GEAR;
    item_stats(it, s);
    for (i = 0; i < STAT_COUNT; i++) if (s[i] * (i < 2 ? 0.45f : 1.0f) > top) { top = s[i] * (i < 2 ? 0.45f : 1.0f); best = i; }
    {
        const char *noun = slot == SLOT_WEAPON ? WEAPON_NOUNS[class_id % CLASS_COUNT][h % 4u] : ARMOR_NOUNS[slot - 1u][h % 4u];
        const char *prefix = STAT_PREFIX[best][minu(it.level / 7u, 2u)];
        if (it.rarity == RARE_KINDLED) snprintf(out, capacity, "%s of the %s", noun, KINDLES[item_kindle(it)].name);
        else if (it.rarity == RARE_PLAIN) snprintf(out, capacity, "Plain %s", noun);
        else snprintf(out, capacity, "%s %s", prefix, noun);
    }
}

/* Experience to go from `level` to the next. About eight fights at first, forty at the end. */
static inline U32 level_xp(U32 level) { return 80u + level * 62u + level * level * 14u; }
/* After the last level the light goes on growing: each step is one point in one statistic, and each costs a little more. */
#define GLOW_CAP 40u
#define REST_MINUTES 720u               /* this long away is worth a level of double experience from foes, */
#define REST_MOST 150u                  /* and no more than this many hundredths of one can wait */
static const F32 GLOW_WORTH[STAT_COUNT] = { 0.005f, 0.01f, 0.002f, 0.002f, 0.002f, 0.001f };      /* a part of might and health; whole hundredths of the others */
static inline U32 glow_xp(U32 steps) { return level_xp(LEVEL_MAX) / 20u * (20u + (steps < 80u ? steps : 80u)); }
static inline U32 xp_wanted(U32 level, U32 afterglow) { return level < LEVEL_MAX ? level_xp(level) : glow_xp(afterglow); }
static inline U32 mob_xp(U32 level) { return 10u + level * 7u; }

#endif
