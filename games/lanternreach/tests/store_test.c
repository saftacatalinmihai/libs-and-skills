/* Characters survive the disk, damage falls back to the previous file, and the rules file round-trips. */
#include "../src/sim.c"
#include "store.h"
#include <unistd.h>
#define EXPECT(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); return 1; } } while (0)
static Hero out[5000], in[5000];
int main(void)
{
    const char *path = "build/store_test.marshal", *rules_path = "build/rules_test.marshal", *settings_path = "build/settings_test.marshal";
    static World w; WorldSave a, b; Rules r, q; Settings s, t; U32 i, state = 7; U8 look[4] = { 1, 2, 3, 4 }; FILE *f;
    unlink(path); unlink("build/store_test.marshal.prev"); unlink(rules_path);
    memset(&a, 0, sizeof a); memset(&b, 0, sizeof b); a.flames[2] = 3; strcpy(a.records[1].name, "Somebody"); a.records[1].depth = 12;
    a.market[95].item = item_make(&w, SLOT_HOOD, 7, 2); a.market[95].price = 120; a.market[95].serial = 4; a.market[95].state = LOT_SOLD; strcpy(a.market[95].who, "Wick"); a.lodges[5].id = 9; strcpy(a.lodges[5].name, "The Low Door"); a.lodges[5].light = 77; a.lodges[5].members = 3; a.daily_day = 20001; a.daily_records[0].seconds = 88;
    w.rng = 5;
    EXPECT(store_read(path, in, 5000, &b) == -1);
    for (i = 0; i < 5000; i++)
    {
        char name[16]; U32 k;
        snprintf(name, sizeof name, "He%c%c%c%c", 'a' + (int)(i % 26u), 'a' + (int)(i / 26u % 26u), 'a' + (int)(i / 676u % 26u), 'q');
        hero_init(&out[i], name, i % CLASS_COUNT, look);
        for (k = 0; k < 16u; k++) out[i].token[k] = (U8)rng_u32(&state);
        out[i].gold = i * 3u; out[i].level = (U8)(1u + i % 20u); out[i].best_depth[3] = (U16)(i % 50u); out[i].kills = i; out[i].lamplings = i; out[i].best_hold = i % 40u; snprintf(out[i].friends[i % FRIEND_MAX], NAME_MAX_LR, "Friend%u", i); out[i].lampling = i % 19u; out[i].lampling_tries[i % 20u] = 7;
        for (k = 0; k < BAG_MAX; k += 3u) out[i].bag[k] = item_make(&w, k % SLOT_COUNT, 1u + i % 20u, k % 5u);
    }
    for (i = 0; i <= 5000; i = i ? i * 7u : 1u)
    {
        U32 n = minu(i, 5000);
        EXPECT(store_write(path, out, n, &a)); { S32 got = store_read(path, in, 5000, &b); if (got != (S32)n) { printf("n %u got %d\n", n, got); return 1; } }
        { U32 k; for (k = 0; k < n * sizeof *in; k++) if (((U8 *)in)[k] != ((U8 *)out)[k]) { printf("hero %u differs at byte %u of %u\n", k / (U32)sizeof *in, k % (U32)sizeof *in, (U32)sizeof *in); return 1; } } EXPECT(!memcmp(&a, &b, sizeof a));
    }
    EXPECT(!memcmp(&a, &b, sizeof a)); EXPECT(store_write(path, out, 5000, &a)); EXPECT(store_read(path, in, 5000, &b) == 5000 && !memcmp(in, out, sizeof in));
    EXPECT(store_write(path, out, 0, &a)); EXPECT(store_read(path, in, 5000, &b) == 0);
    EXPECT(store_write(path, out, 9, &a)); EXPECT(store_write(path, out, 10, &a));
    f = fopen(path, "r+b"); fseek(f, 900, SEEK_SET); fputc(0x5a, f); fputc(0xa5, f); fclose(f);
    EXPECT(store_read(path, in, 5000, &b) == 9);        /* the damaged one is not believed */
    rules_init(&r); q = r; r.xp_rate = 2.5f;
    EXPECT(store_rules(rules_path, &r)); EXPECT(store_rules(rules_path, &q)); EXPECT(q.xp_rate == 2.5f && q.day_length == r.day_length);
    memset(&s, 0, sizeof s); memset(&t, 0, sizeof t); strcpy(s.characters[2].name, "Wick"); s.music = 0.4f; strcpy(s.server, "example.org");
    EXPECT(store_settings_write(settings_path, &s)); EXPECT(store_settings_read(settings_path, &t)); EXPECT(!memcmp(&s, &t, sizeof s));
    printf("store: all fine\n");
    return 0;
}
