/* store.c - see store.h. Every file ends with a checksum of the bytes before it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <fcntl.h>
#include <unistd.h>
#include "store.h"
#include "marshal.h"

typedef struct { const char *name; MarshalTypeID type; U32 vector; size_t offset, size; } Field;
#define F_U8(S, m, n)  { #m, MARSHAL_TYPE_UINT8,  n, offsetof(S, m), n }
#define F_U16(S, m, n) { #m, MARSHAL_TYPE_UINT16, n, offsetof(S, m), 2u * (n) }
#define F_U32(S, m, n) { #m, MARSHAL_TYPE_UINT32, n, offsetof(S, m), 4u * (n) }
#define F_F32(S, m, n) { #m, MARSHAL_TYPE_REAL32, n, offsetof(S, m), 4u * (n) }

/* In the order of the struct, without gaps: Marshal packs members one after another.
   A member holds at most 256 bytes, so the bag is two. */
CHECK_SIZE(bag_is_two_members, sizeof(Item) * BAG_MAX == 288);
#define FIELDS_MAX 64u
static const Field HERO_FIELDS[] = {
    F_U8(Hero, name, 16), F_U8(Hero, token, 16), F_U32(Hero, version, 1),
    F_U8(Hero, class_id, 1), F_U8(Hero, level, 1), F_U8(Hero, title, 1), F_U8(Hero, home, 1), F_U8(Hero, look, 4), F_U8(Hero, talents, TALENT_ROWS),
    F_U8(Hero, rides, 1), F_U8(Hero, reserved, 3), F_U32(Hero, xp, 1), F_U32(Hero, gold, 1),
    { "bag", MARSHAL_TYPE_UINT8, 144, offsetof(Hero, bag), 144 }, { "bag_lower", MARSHAL_TYPE_UINT8, 144, offsetof(Hero, bag) + 144, 144 }, F_U8(Hero, worn, sizeof(Item) * SLOT_COUNT), F_U8(Hero, quests, sizeof(WireQuest) * QUEST_SLOTS),
    F_U32(Hero, quests_done, 2), F_U32(Hero, deeds, 1), F_U8(Hero, bounties, sizeof(Bounty) * BOUNTY_SLOTS), F_U16(Hero, best_depth, DESCENT_COUNT),
    F_U32(Hero, kills, 1), F_U32(Hero, beacons, 1), F_U32(Hero, bounties_done, 1), F_U32(Hero, lands, 1), F_U32(Hero, terrors, 1), F_U32(Hero, seconds, 1),
    F_U32(Hero, deaths, 1), F_F32(Hero, x, 1), F_F32(Hero, z, 1),
    F_U32(Hero, lodge, 1), F_U32(Hero, lodge_rank, 1), F_U32(Hero, daily_day, 1), F_U32(Hero, dailies, 1), F_U16(Hero, fish_best, FISH_COUNT), F_U32(Hero, watches, 1), F_U32(Hero, watches_won, 1), F_U32(Hero, watch_streak, 1),
    F_U32(Hero, lamplings, 1), F_U32(Hero, lampling, 1), F_U8(Hero, lampling_tries, 20), F_U32(Hero, afterglow, 1), F_U8(Hero, glow, 8), F_U32(Hero, seen, 1), F_U32(Hero, rested, 1), F_U8(Hero, friends, FRIEND_MAX * NAME_MAX_LR), F_U32(Hero, best_hold, 1),
};
static const Field WORLD_FIELDS[] = { F_U8(WorldSave, records, sizeof(WireRecord) * RECORDS_MAX), F_U8(WorldSave, flames, ZONE_COUNT), F_U8(WorldSave, reserved, 3), F_U8(WorldSave, daily_records, sizeof(WireRecord) * RECORDS_MAX), F_U32(WorldSave, daily_day, 1), F_U8(WorldSave, hold_records, sizeof(WireRecord) * RECORDS_MAX) };
static const Field LODGE_FIELDS[] = { F_U32(Lodge, id, 1), F_U8(Lodge, name, NAME_MAX_LR), F_U32(Lodge, light, 1), F_U32(Lodge, members, 1), F_U32(Lodge, reserved, 1) };
static const Field LOT_FIELDS[] = { F_U8(MarketLot, item, sizeof(Item)), F_U32(MarketLot, price, 1), F_U32(MarketLot, serial, 1), F_U32(MarketLot, until, 1), F_U8(MarketLot, who, NAME_MAX_LR), F_U8(MarketLot, state, 1), F_U8(MarketLot, game, 1), F_U8(MarketLot, reserved, 2) };
CHECK_SIZE(lodges_and_lots_come_last, offsetof(WorldSave, lodges) + sizeof(Lodge) * LODGE_MAX + sizeof(MarketLot) * MARKET_MAX == sizeof(WorldSave));
static const Field SETTINGS_FIELDS[] = {
    F_U8(Settings, characters, sizeof(Character) * CHARACTER_MAX), F_F32(Settings, sound, 1), F_F32(Settings, music, 1), F_F32(Settings, turn, 1), F_F32(Settings, scale, 1),
    F_U32(Settings, flags, 1), F_U8(Settings, server, 64),
};

static uint64 checksum(const uint8 *bytes, size_t size)
{
    uint64 h = 1469598103934665603ull;
    size_t i;
    for (i = 0; i < size; i++) h = (h ^ bytes[i]) * 1099511628211ull;
    return h;
}

static void member_make(MarshalStructMember *m, MarshalTypeID type, U32 vector, const char *name)
{
    memset(m, 0, sizeof *m);
    m->type = type; m->has_range = FALSE; m->has_default = FALSE; m->unit = MARSHAL_MEMBER_UNIT_NONE; m->vector = vector; m->name = (char *)name; m->comment = NULL;
}
/* Not marshal_pointer_root_set_create: for numbers it would store the element type. */
static int pointer_set(MarshalHandleHeader *h, const char *name, MarshalTypeID type, MarshalAllocationID id)
{
    MarshalStructMember m;
    MarshalAccessReturnCode code;
    member_make(&m, type, 1, name);
    code = marshal_member_access_pointer(h, (char *)name, MARSHAL_ALLOCATION_ROOT_ID, 0, type, &id, TRUE, &m);
    return code == MARSHAL_ARC_SUCCESS || code == MARSHAL_ARC_SUCCESS_CREATED;
}
CHECK_SIZE(a_hero_has_room, COUNT_OF(HERO_FIELDS) <= FIELDS_MAX);
static MarshalTypeID struct_make(MarshalHandleHeader *h, const char *name, const Field *fields, U32 count)
{
    MarshalStructMember members[FIELDS_MAX];
    U32 i;
    for (i = 0; i < count; i++) member_make(&members[i], fields[i].type, fields[i].vector, fields[i].name);
    return marshal_struct_allocate(h, (char *)name, NULL, MARSHAL_STRUCT_UNIT_NONE, count, members);
}
static int array_add(MarshalHandleHeader *h, const char *name, MarshalTypeID type, const void *data, size_t stride, U32 count)
{
    MarshalAllocationID id = MARSHAL_ALLOCATION_NULL;
    uint8 *at = marshal_allocation_allocate(h, count, type, &id, NULL, 0, FALSE);
    if (!at) return 0;
    memcpy(at, data, stride * count);
    return pointer_set(h, name, type, id);
}

static int file_write(const char *path, const uint8 *bytes, size_t size)
{
    char tmp[512], prev[512];
    size_t done = 0;
    int fd, ok;
    if ((size_t)snprintf(tmp, sizeof tmp, "%s.tmp", path) >= sizeof tmp || (size_t)snprintf(prev, sizeof prev, "%s.prev", path) >= sizeof prev) return 0;
    fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);      /* keys to characters are in here */
    if (fd < 0) return 0;
    while (done < size) { ssize_t n = write(fd, bytes + done, size - done); if (n <= 0) break; done += (size_t)n; }
    ok = done == size && fsync(fd) == 0;
    ok = close(fd) == 0 && ok;
    if (!ok) { unlink(tmp); return 0; }
    unlink(prev);
    if (link(path, prev) != 0) { /* the first save has no previous one, and some file systems have no links */ }
    return rename(tmp, path) == 0;
}
static int handle_write(MarshalHandleHeader *h, const char *path)
{
    size_t size = marshal_handle_write_buffer_size(h);
    uint8 *bytes = malloc(size + 8);
    uint64 sum;
    int ok;
    if (!bytes) return 0;
    marshal_handle_write_buffer(h, bytes);
    sum = checksum(bytes, size);
    memcpy(bytes + size, &sum, 8);
    ok = file_write(path, bytes, size + 8);
    free(bytes);
    return ok;
}
static uint8 *file_read(const char *path, size_t *size_out)
{
    FILE *f = fopen(path, "rb");
    uint8 *bytes = NULL;
    uint64 sum;
    long size;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) > 8 && size < 1l << 30 && fseek(f, 0, SEEK_SET) == 0 && (bytes = malloc((size_t)size)) != NULL)
    {
        int ok = fread(bytes, 1, (size_t)size, f) == (size_t)size;
        memcpy(&sum, bytes + size - 8, 8);
        /* The checksum decides, not Marshal's own verification, which can both pass damage and refuse good files. */
        if (!ok || sum != checksum(bytes, (size_t)size - 8)) { free(bytes); bytes = NULL; }
        else *size_out = (size_t)size - 8;
    }
    fclose(f);
    return bytes;
}

/* Copies an array of stored structs into C structs, field by field, by name. */
static U32 array_read(MarshalHandleHeader *h, const char *name, const Field *fields, U32 field_count, void *out, size_t stride, U32 limit)
{
    MarshalAccessReturnCode code;
    MarshalAllocationID id = marshal_pointer_root_get(h, (char *)name, &code);
    MarshalTypeID type, member;
    uint32 dimensions[MARSHAL_LIMIT_ALLOCATION_DIMENSIONS_FOLD_MAX], unit, vector;
    uint folds;
    size_t size = 0, offset, stored = 0;
    char *comment;
    const uint8 *data;
    U32 i, k, count;
    if (code != MARSHAL_ARC_SUCCESS || id == MARSHAL_ALLOCATION_NULL) return 0;
    data = marshal_allocation_get(h, id, &size, &type, dimensions, &folds);
    if (!data || !MARSHAL_TYPE_IS_STRUCT(type)) return 0;
    /* the size this reports leaves out the member that was looked up */
    for (i = 0; i < field_count && !stored; i++) if (marshal_struct_member_lookup_by_name(h, type, (char *)fields[i].name, &member, &unit, &vector, &comment, NULL, NULL, &offset, &stored)) stored += fields[i].size / fields[i].vector * vector;
    if (!stored) return 0;
    count = minu((U32)(size / stored), limit);
    for (i = 0; i < field_count; i++)
    {
        size_t have;
        if (!marshal_struct_member_lookup_by_name(h, type, (char *)fields[i].name, &member, &unit, &vector, &comment, NULL, NULL, &offset, NULL) || member != fields[i].type) continue;
        have = fields[i].size / fields[i].vector * vector;
        if (have > fields[i].size) have = fields[i].size;
        for (k = 0; k < count; k++) memcpy((uint8 *)out + k * stride + fields[i].offset, data + k * stored + offset, have);
    }
    return count;
}

int store_write(const char *path, const Hero *heroes, U32 count, const WorldSave *world)
{
    /* Four times the data: Marshal hands a quarter of this to the allocations, and it must not grow while the root still does.
       Never between 64 and 88 KiB either: there marshal_handle_create_root promises more than it has asked malloc for. */
    MarshalHandleHeader *h = marshal_handle_create_root(4u * (sizeof(Hero) * (count + 1u) + sizeof *world + 32768u), "Lanternreach", MARSHAL_STRUCT_UNIT_NONE, "Characters of one world. Tokens are secrets.");
    MarshalTypeID hero_type, world_type, lodge_type, lot_type;
    int ok;
    if (!h) return 0;
    marshal_uint32_root_set_create(h, "save_version", 1);
    hero_type = struct_make(h, "Hero", HERO_FIELDS, COUNT_OF(HERO_FIELDS));
    world_type = struct_make(h, "World", WORLD_FIELDS, COUNT_OF(WORLD_FIELDS));
    lodge_type = struct_make(h, "Lodge", LODGE_FIELDS, COUNT_OF(LODGE_FIELDS));
    lot_type = struct_make(h, "MarketLot", LOT_FIELDS, COUNT_OF(LOT_FIELDS));
    /* the root's pointers exist before the arrays do: growing the root afterwards would move them */
    ok = pointer_set(h, "heroes", hero_type, MARSHAL_ALLOCATION_NULL) && pointer_set(h, "world", world_type, MARSHAL_ALLOCATION_NULL) && pointer_set(h, "lodges", lodge_type, MARSHAL_ALLOCATION_NULL) && pointer_set(h, "market", lot_type, MARSHAL_ALLOCATION_NULL);
    ok = ok && array_add(h, "world", world_type, world, offsetof(WorldSave, lodges), 1);
    ok = ok && array_add(h, "lodges", lodge_type, world->lodges, sizeof(Lodge), LODGE_MAX);
    ok = ok && array_add(h, "market", lot_type, world->market, sizeof(MarketLot), MARKET_MAX);
    if (count) ok = ok && array_add(h, "heroes", hero_type, heroes, sizeof *heroes, count);
    ok = ok && handle_write(h, path);
    marshal_handle_free(h);
    return ok;
}

S32 store_read(const char *path, Hero *heroes, U32 limit, WorldSave *world)
{
    char prev[512];
    U32 attempt;
    snprintf(prev, sizeof prev, "%s.prev", path);
    for (attempt = 0; attempt < 2u; attempt++)
    {
        MarshalHandleHeader view;
        size_t size;
        uint8 *bytes = file_read(attempt ? prev : path, &size);
        U32 count, i, kept = 0;
        if (!bytes) continue;
        marshal_handle_create_static(&view, bytes, size, MARSHAL_VL_NONE);
        memset(heroes, 0, sizeof *heroes * limit);
        count = array_read(&view, "heroes", HERO_FIELDS, COUNT_OF(HERO_FIELDS), heroes, sizeof *heroes, limit);
        array_read(&view, "world", WORLD_FIELDS, COUNT_OF(WORLD_FIELDS), world, sizeof *world, 1);
        array_read(&view, "lodges", LODGE_FIELDS, COUNT_OF(LODGE_FIELDS), world->lodges, sizeof(Lodge), LODGE_MAX);
        array_read(&view, "market", LOT_FIELDS, COUNT_OF(LOT_FIELDS), world->market, sizeof(MarketLot), MARKET_MAX);
        free(bytes);
        for (i = 0; i < count; i++) if (hero_check(&heroes[i])) { if (kept != i) heroes[kept] = heroes[i]; kept++; }
        return (S32)kept;
    }
    return -1;
}

/* ---- rules: one number for each root member, with ranges a tool can show ---- */
static const struct { const char *name, *text; size_t offset; F32 low, high; } RULES[] = {
    { "hush_every", "Seconds between two nights of the Hush", offsetof(Rules, hush_every), 60, 3600 },
    { "hush_length", "Seconds one Hush lasts", offsetof(Rules, hush_length), 30, 600 },
    { "day_length", "Seconds in a day", offsetof(Rules, day_length), 120, 7200 },
    { "xp_rate", "Times the usual experience", offsetof(Rules, xp_rate), 0.1f, 10 },
    { "loot_rate", "Times the usual loot", offsetof(Rules, loot_rate), 0.1f, 10 },
    { "foe_health", "Times the usual health of foes", offsetof(Rules, foe_health), 0.2f, 5 },
    { "foe_damage", "Times the usual damage of foes", offsetof(Rules, foe_damage), 0.1f, 5 },
    { "depth_health", "Each step deeper multiplies the health of foes in a descent by this", offsetof(Rules, depth_health), 1, 1.5f },
    { "depth_damage", "Each step deeper multiplies the damage of foes in a descent by this", offsetof(Rules, depth_damage), 1, 1.5f },
    { "watch_wait", "Seconds people wait for others before hired fighters fill a long watch", offsetof(Rules, watch_wait), 1, 300 },
    { "seek_wait", "Seconds people wait for others before hired hands fill a company of strangers", offsetof(Rules, seek_wait), 1, 300 },
};
int store_rules(const char *path, Rules *rules)
{
    FILE *probe = fopen(path, "rb");
    MarshalHandleHeader *h = NULL;
    MarshalAccessReturnCode code;
    U32 i;
    if (probe) { fclose(probe); h = marshal_handle_read_file((char *)path, 8192, MARSHAL_VL_VERIFY_SILENT); if (!h) return 0; }
    if (h)
    {
        for (i = 0; i < COUNT_OF(RULES); i++) { F32 *v = (F32 *)((U8 *)rules + RULES[i].offset); F32 got = marshal_real32_root_get(h, (char *)RULES[i].name, *v, &code); if (got >= RULES[i].low && got <= RULES[i].high) *v = got; }
        marshal_handle_free(h);
        return 1;
    }
    h = marshal_handle_create_root(8192, "Rules", MARSHAL_STRUCT_UNIT_NONE, "Rules of a running world. The server reads this file again when it changes.");
    if (!h) return 0;
    for (i = 0; i < COUNT_OF(RULES); i++)
    {
        F32 v = *(F32 *)((U8 *)rules + RULES[i].offset), range[2];
        range[0] = RULES[i].low; range[1] = RULES[i].high;
        marshal_real32_root_set_create_detailed(h, (char *)RULES[i].name, v, MARSHAL_MEMBER_UNIT_NONE, (char *)RULES[i].text, range, &v);
    }
    i = marshal_handle_write_to_file(h, (char *)path);
    marshal_handle_free(h);
    return (int)i;
}

int store_settings_write(const char *path, const Settings *s)
{
    MarshalHandleHeader *h = marshal_handle_create_root(4u * (sizeof *s + 4096u), "LanternreachClient", MARSHAL_STRUCT_UNIT_NONE, "This player's characters and preferences. Tokens are secrets.");
    MarshalTypeID type;
    int ok;
    if (!h) return 0;
    type = struct_make(h, "Settings", SETTINGS_FIELDS, COUNT_OF(SETTINGS_FIELDS));
    ok = pointer_set(h, "settings", type, MARSHAL_ALLOCATION_NULL) && array_add(h, "settings", type, s, sizeof *s, 1) && handle_write(h, path);
    marshal_handle_free(h);
    return ok;
}
int store_settings_read(const char *path, Settings *s)
{
    MarshalHandleHeader view;
    size_t size;
    uint8 *bytes = file_read(path, &size);
    U32 i, ok;
    if (!bytes) return 0;
    marshal_handle_create_static(&view, bytes, size, MARSHAL_VL_NONE);
    ok = array_read(&view, "settings", SETTINGS_FIELDS, COUNT_OF(SETTINGS_FIELDS), s, sizeof *s, 1);
    free(bytes);
    for (i = 0; i < CHARACTER_MAX; i++) s->characters[i].name[NAME_MAX_LR - 1u] = 0;
    s->server[sizeof s->server - 1u] = 0;
    return (int)ok;
}
