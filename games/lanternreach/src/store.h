/* store.h - characters, records and rules on disk, as Marshal files.
   store.c is its own translation unit because marshal.h brings its own type names. */
#ifndef LR_STORE_H
#define LR_STORE_H
#include "sim.h"

typedef struct { WireRecord records[RECORDS_MAX]; U8 flames[ZONE_COUNT], reserved[3]; WireRecord daily_records[RECORDS_MAX]; U32 daily_day; WireRecord hold_records[RECORDS_MAX]; Lodge lodges[LODGE_MAX]; MarketLot market[MARKET_MAX]; } WorldSave;

/* Writes everything, atomically: a crash leaves the old file or the new one. The previous file stays as path.prev. */
int store_write(const char *path, const Hero *heroes, U32 count, const WorldSave *world);

/* Reads up to limit heroes. Returns how many, or -1 when the file and its .prev are missing or damaged.
   Fields are matched by name, so older files load and fields added since keep their defaults. */
S32 store_read(const char *path, Hero *heroes, U32 limit, WorldSave *world);

/* The rules a running world may change. Creates the file when it is missing. */
int store_rules(const char *path, Rules *rules);

/* What a client keeps on its own disk: its characters' keys and a few preferences. */
#define CHARACTER_MAX 6u
typedef struct { U8 token[16]; char name[NAME_MAX_LR]; U8 class_id, level, look[4], reserved[2]; } Character;
typedef struct { Character characters[CHARACTER_MAX]; F32 sound, music, turn, scale; U32 flags; char server[64]; } Settings;
#define SET_STEADY 4u              /* Settings.flags: the view stays still when blows land; the two bits below it say how fine the pictures are */
int store_settings_read(const char *path, Settings *s);
int store_settings_write(const char *path, const Settings *s);
#endif
