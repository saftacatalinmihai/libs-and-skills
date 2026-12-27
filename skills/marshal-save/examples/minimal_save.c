/* minimal_save.c - marshal_save.h in one file: save, add a field to the struct, load, survive damage.
   Build it as SKILL.md says, then run it with a folder it may write in. */
#define MARSHAL_SAVE_IMPLEMENTATION
#include "marshal_save.h"

#define HERO_MAX 8u
#define COUNT(a) ((uint32)(sizeof (a) / sizeof (a)[0]))

/* what the first version of the game saved */
typedef struct HeroOld { char name[16]; uint16 gold; float x; } HeroOld;
static const MsMarshalField HERO_OLD[] = {
    MS_SAVE_FIELD(HeroOld, name, MARSHAL_TYPE_UINT8, 16),
    MS_SAVE_FIELD(HeroOld, gold, MARSHAL_TYPE_UINT16, 1),
    MS_SAVE_FIELD(HeroOld, x, MARSHAL_TYPE_REAL32, 1),
};

/* today's version: other order, more gold, health is new */
typedef struct Hero { uint32 gold; float health; char name[16]; float x; } Hero;
static const MsMarshalField HERO[] = {
    MS_SAVE_FIELD(Hero, gold, MARSHAL_TYPE_UINT32, 1),
    MS_SAVE_FIELD(Hero, health, MARSHAL_TYPE_REAL32, 1),
    MS_SAVE_FIELD(Hero, name, MARSHAL_TYPE_UINT8, 16),
    MS_SAVE_FIELD(Hero, x, MARSHAL_TYPE_REAL32, 1),
};

static MsSaveResult heroes_load(const char *path, Hero heroes[HERO_MAX], uint32 *count)
{
    MsSaveTable t;
    MsSaveResult result;
    uint32 i;
    memset(heroes, 0, sizeof *heroes * HERO_MAX);
    for (i = 0u; i < HERO_MAX; i++) heroes[i].health = 100.0f;      /* stays when the file has no health */
    ms_save_table_init(&t, "heroes", HERO, COUNT(HERO), heroes, sizeof *heroes, HERO_MAX);
    result = ms_save_read(path, &t, 1u);
    *count = t.row_count;
    for (i = 0u; i < *count; i++) heroes[i].name[15] = 0;
    return result;
}

static int heroes_save(const char *path, Hero *heroes, uint32 count)
{
    MsSaveTable t;
    ms_save_table_init(&t, "heroes", HERO, COUNT(HERO), heroes, sizeof *heroes, count);
    return ms_save_write(path, "MinimalGame", &t, 1u);
}

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "minimal_save: line %d: %s\n", __LINE__, #x); return 1; } } while (0)

int main(int argc, char **argv)
{
    HeroOld old[2] = { { "Ana", 40u, 1.5f }, { "Bo", 65000u, -2.0f } };
    Hero heroes[HERO_MAX];
    MsSaveTable t;
    char path[1024], prev[1032];
    uint32 count;
    FILE *file;
    snprintf(path, sizeof path, "%s/minimal_save.marshal", argc > 1 ? argv[1] : ".");
    snprintf(prev, sizeof prev, "%s.prev", path);
    remove(path);
    remove(prev);

    CHECK(heroes_load(path, heroes, &count) == MS_SAVE_NONE && count == 0u);

    /* the old game saves, the new one loads */
    ms_save_table_init(&t, "heroes", HERO_OLD, COUNT(HERO_OLD), old, sizeof *old, 2u);
    CHECK(ms_save_write(path, "MinimalGame", &t, 1u));
    CHECK(heroes_load(path, heroes, &count) == MS_SAVE_LATEST && count == 2u);
    CHECK(strcmp(heroes[1].name, "Bo") == 0 && heroes[1].gold == 65000u && heroes[1].x == -2.0f && heroes[1].health == 100.0f);

    /* save again, then ruin the newest file: the one before it is used */
    heroes[1].gold += 1000u;
    CHECK(heroes_save(path, heroes, count));
    CHECK(heroes_load(path, heroes, &count) == MS_SAVE_LATEST && heroes[1].gold == 66000u);
    file = fopen(path, "r+b");
    CHECK(file != NULL && fseek(file, 40, SEEK_SET) == 0 && fputs("damage", file) >= 0 && fclose(file) == 0);
    CHECK(heroes_load(path, heroes, &count) == MS_SAVE_RECOVERED && count == 2u && heroes[1].gold == 65000u);

    /* both ruined: stop, do not start afresh */
    file = fopen(prev, "wb");
    CHECK(file != NULL && fputs("damage", file) >= 0 && fclose(file) == 0);
    CHECK(heroes_load(path, heroes, &count) == MS_SAVE_UNREADABLE);

    remove(path);
    remove(prev);
    printf("minimal_save: all fine\n");
    return 0;
}
