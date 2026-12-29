/* Saves survive new versions of a struct, damage, a full disk and being killed while writing. */
#define MARSHAL_SAVE_IMPLEMENTATION
#include "marshal_save.h"
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>

#define CHECK(c) do { if (!(c)) { printf("save_test.c:%d failed: %s\n", __LINE__, #c); exit(1); } } while (0)
#define COUNT(a) ((uint32)(sizeof (a) / sizeof (a)[0]))

static char path[256], prev[300], tmp[300];

/* padding in C, none in Marshal; one array longer than a Marshal member */
typedef struct { uint8 level; double x; uint16 bag[300]; char name[13]; int64 debt; uint8 awake; float speed; } HeroOne;
static const MsMarshalField ONE[] = {
    MS_SAVE_FIELD(HeroOne, level, MARSHAL_TYPE_UINT8, 1), MS_SAVE_FIELD(HeroOne, x, MARSHAL_TYPE_REAL64, 1),
    MS_SAVE_FIELD(HeroOne, bag, MARSHAL_TYPE_UINT16, 300), MS_SAVE_FIELD(HeroOne, name, MARSHAL_TYPE_UINT8, 13),
    MS_SAVE_FIELD(HeroOne, debt, MARSHAL_TYPE_INT64, 1), MS_SAVE_FIELD(HeroOne, awake, MARSHAL_TYPE_BOOLEAN, 1),
    MS_SAVE_FIELD(HeroOne, speed, MARSHAL_TYPE_REAL32, 1)
};
/* the next version: other order, wider and narrower types, a longer and a shorter array, x gone, luck new */
typedef struct { uint32 luck; uint32 bag[400]; char name[8]; uint32 level; int16 debt; double speed; } HeroTwo;
static const MsMarshalField TWO[] = {
    MS_SAVE_FIELD(HeroTwo, luck, MARSHAL_TYPE_UINT32, 1), MS_SAVE_FIELD(HeroTwo, bag, MARSHAL_TYPE_UINT32, 400),
    MS_SAVE_FIELD(HeroTwo, name, MARSHAL_TYPE_UINT8, 8), MS_SAVE_FIELD(HeroTwo, level, MARSHAL_TYPE_UINT32, 1),
    MS_SAVE_FIELD(HeroTwo, debt, MARSHAL_TYPE_INT16, 1), MS_SAVE_FIELD(HeroTwo, speed, MARSHAL_TYPE_REAL64, 1)
};
typedef struct { uint32 serial, twin[63]; } Mark;
static const MsMarshalField MARK[] = { MS_SAVE_FIELD(Mark, serial, MARSHAL_TYPE_UINT32, 1), MS_SAVE_FIELD(Mark, twin, MARSHAL_TYPE_UINT32, 63) };

static void clean(void) { unlink(path); unlink(prev); unlink(tmp); }
static void hero_make(HeroOne *h, uint32 seed)
{
    uint32 i;
    memset(h, 0, sizeof *h);
    h->level = (uint8)(seed * 7u); h->x = seed * 0.1; h->debt = -(int64)seed * 1000; h->awake = seed & 1u; h->speed = (float)seed * 0.5f;
    for (i = 0; i < 300u; i++) h->bag[i] = (uint16)(seed + i);
    snprintf(h->name, sizeof h->name, "Hero%u", (unsigned)seed);
}
static int marks_write(uint32 serial, uint32 rows)
{
    Mark *m = (Mark *)malloc(sizeof *m * rows); MsSaveTable t; uint32 i, k; int ok;
    for (i = 0; i < rows; i++) { m[i].serial = serial; for (k = 0; k < 63u; k++) m[i].twin[k] = serial + i; }
    ms_save_table_init(&t, "marks", MARK, 2, m, sizeof *m, rows);
    ok = ms_save_write(path, "Test", &t, 1);
    free(m);
    return ok;
}
/* The serial of the save that is there; every row must agree about it. */
static MsSaveResult marks_read(uint32 *serial)
{
    static Mark m[4000]; MsSaveTable t; uint32 i; MsSaveResult r;
    ms_save_table_init(&t, "marks", MARK, 2, m, sizeof *m, COUNT(m));
    r = ms_save_read(path, &t, 1);
    if (r < MS_SAVE_LATEST) { CHECK(t.row_count == 0u); return r; }
    CHECK(t.row_count > 0u && t.row_count == t.stored_count);
    for (i = 0; i < t.row_count; i++) CHECK(m[i].serial == m[0].serial && m[i].twin[62] == m[0].serial + i);
    *serial = m[0].serial;
    return r;
}
static void file_copy_damaged(const char *from, const char *to, long keep, long flip)
{
    static uint8 b[1 << 20]; FILE *f = fopen(from, "rb"); size_t n;
    CHECK(f != NULL); n = fread(b, 1, sizeof b, f); fclose(f);
    if (keep >= 0) n = (size_t)keep;
    if (flip >= 0) b[flip] ^= 0x10u;
    f = fopen(to, "wb"); CHECK(f != NULL && fwrite(b, 1, n, f) == n); fclose(f);
}

static void versions(void)
{
    static HeroOne out[700], in[700]; static HeroTwo two[700]; MsSaveTable t; uint32 i, k, n;
    for (i = 0; i < 700u; i++) hero_make(&out[i], i);
    for (n = 1; n <= 700u; n = n * 3u + 1u)
    {
        ms_save_table_init(&t, "heroes", ONE, COUNT(ONE), out, sizeof *out, n);
        CHECK(ms_save_write(path, "Test", &t, 1));
        memset(in, 0, sizeof in);
        ms_save_table_init(&t, "heroes", ONE, COUNT(ONE), in, sizeof *in, 700);
        CHECK(ms_save_read(path, &t, 1) == MS_SAVE_LATEST && t.row_count == n && t.stored_count == n);
        for (i = 0; i < n; i++)
            CHECK(in[i].level == out[i].level && in[i].x == out[i].x && !memcmp(in[i].bag, out[i].bag, sizeof in[i].bag) && !strcmp(in[i].name, out[i].name) && in[i].debt == out[i].debt && in[i].awake == out[i].awake && in[i].speed == out[i].speed);
    }
    n = t.row_count;
    for (i = 0; i < 700u; i++) { memset(&two[i], 0, sizeof two[i]); two[i].luck = 55; for (k = 0; k < 400u; k++) two[i].bag[k] = 9; }
    ms_save_table_init(&t, "heroes", TWO, COUNT(TWO), two, sizeof *two, 700);
    CHECK(ms_save_read(path, &t, 1) == MS_SAVE_LATEST && t.row_count == n);
    for (i = 0; i < n; i++)
    {
        CHECK(two[i].luck == 55u && two[i].level == out[i].level && two[i].speed == (double)out[i].speed && !memcmp(two[i].name, out[i].name, 8));
        CHECK(two[i].debt == (i > 32u ? -32768 : -(int)i * 1000));          /* stops at the smallest it can hold */
        for (k = 0; k < 400u; k++) CHECK(two[i].bag[k] == (k < 300u ? out[i].bag[k] : 9u));
    }
    /* and back: the older program reads the newer file */
    ms_save_table_init(&t, "heroes", TWO, COUNT(TWO), two, sizeof *two, n);
    CHECK(ms_save_write(path, "Test", &t, 1));
    ms_save_table_init(&t, "heroes", ONE, COUNT(ONE), in, sizeof *in, 700);
    in[1].x = 77;
    CHECK(ms_save_read(path, &t, 1) == MS_SAVE_LATEST && in[1].x == 77 && in[1].bag[299] == out[1].bag[299] && in[1].level == 7u);
    /* less room than rows: it says so */
    ms_save_table_init(&t, "heroes", ONE, COUNT(ONE), in, sizeof *in, 3);
    CHECK(ms_save_read(path, &t, 1) == MS_SAVE_LATEST && t.row_count == 3u && t.stored_count == n);
    ms_save_table_init(&t, "heroes", ONE, COUNT(ONE), NULL, sizeof *in, 0);
    CHECK(ms_save_read(path, &t, 1) == MS_SAVE_LATEST && t.row_count == 0u && t.stored_count == n);
    clean();
}

static void numbers(void)
{   /* every type into every other one, against what C says when the value fits */
    static const MarshalTypeID types[] = { MARSHAL_TYPE_INT8, MARSHAL_TYPE_INT16, MARSHAL_TYPE_INT32, MARSHAL_TYPE_INT64, MARSHAL_TYPE_UINT8, MARSHAL_TYPE_UINT16, MARSHAL_TYPE_UINT32, MARSHAL_TYPE_UINT64, MARSHAL_TYPE_REAL32, MARSHAL_TYPE_REAL64 };
    uint8 a[8], b[8], c[8]; uint32 i, k; double nan_value = 0.0; float f; int8 s8; uint64 u64; int64 s64;
    for (i = 0; i < COUNT(types); i++) for (k = 0; k < COUNT(types); k++)
    {
        double v = 100.0, w = 0.0;
        ms_internal_save_number_convert(a, types[i], (const uint8 *)&v, MARSHAL_TYPE_REAL64);
        ms_internal_save_number_convert(b, types[k], a, types[i]);
        ms_internal_save_number_convert(c, MARSHAL_TYPE_REAL64, b, types[k]);
        memcpy(&w, c, 8); CHECK(w == 100.0);
        v = -100.0;
        ms_internal_save_number_convert(a, types[i], (const uint8 *)&v, MARSHAL_TYPE_REAL64);
        ms_internal_save_number_convert(b, types[k], a, types[i]);
        ms_internal_save_number_convert(c, MARSHAL_TYPE_REAL64, b, types[k]);
        memcpy(&w, c, 8); CHECK(w == ((i >= 4u && i < 8u) || (k >= 4u && k < 8u) ? 0.0 : -100.0));
    }
    u64 = ~(uint64)0; ms_internal_save_number_convert((uint8 *)&s64, MARSHAL_TYPE_INT64, (uint8 *)&u64, MARSHAL_TYPE_UINT64); CHECK(s64 == (int64)(~(uint64)0 >> 1));
    s64 = -s64 - 1; ms_internal_save_number_convert((uint8 *)&s8, MARSHAL_TYPE_INT8, (uint8 *)&s64, MARSHAL_TYPE_INT64); CHECK(s8 == -128);
    nan_value = nan_value / nan_value; ms_internal_save_number_convert((uint8 *)&s64, MARSHAL_TYPE_INT64, (uint8 *)&nan_value, MARSHAL_TYPE_REAL64); CHECK(s64 == 0);
    f = 1e30f; ms_internal_save_number_convert((uint8 *)&s8, MARSHAL_TYPE_INT8, (uint8 *)&f, MARSHAL_TYPE_REAL32); CHECK(s8 == 127);
}

static void tables(void)
{
    HeroOne hero, hero_in; Mark mark[2], mark_in[2]; MsSaveTable t[3]; uint32 i;
    hero_make(&hero, 5); memset(mark, 0, sizeof mark); mark[1].serial = 8;
    ms_save_table_init(&t[0], "heroes", ONE, COUNT(ONE), &hero, sizeof hero, 1);
    ms_save_table_init(&t[1], "marks", MARK, 2, mark, sizeof *mark, 2);
    ms_save_table_init(&t[2], "nobody", MARK, 2, NULL, sizeof *mark, 0);
    CHECK(ms_save_write(path, "Test", t, 3));
    t[0].rows = &hero_in; t[1].rows = mark_in; t[2].rows = mark_in; t[2].row_count = 2;
    CHECK(ms_save_read(path, t, 3) == MS_SAVE_LATEST && hero_in.level == hero.level && mark_in[1].serial == 8u && t[2].row_count == 0u);
    t[2].name = "unheard_of"; t[2].row_count = 2;
    CHECK(ms_save_read(path, t, 3) == MS_SAVE_LATEST && t[2].row_count == 0u);
    /* tables that make no sense are refused and nothing is written */
    clean();
    t[2].name = "marks"; CHECK(!ms_save_write(path, "Test", t, 3)); t[2].name = "nobody";
    { MsMarshalField bad[2]; bad[0] = MARK[0]; bad[1] = MARK[0]; t[1].fields = bad; CHECK(!ms_save_write(path, "Test", t, 3)); bad[1] = MARK[1]; bad[1].vector_count = 64; CHECK(!ms_save_write(path, "Test", t, 3)); }
    CHECK(ms_save_read(path, t, 1) == MS_SAVE_NONE && t[0].row_count == 0u);
    CHECK(marks_read(&i) == MS_SAVE_NONE);
}

static void damage(void)
{
    struct stat s; uint32 serial = 0; long i, step;
    clean();
    CHECK(marks_write(1, 3)); CHECK(access(prev, F_OK) != 0);
    CHECK(marks_write(2, 3)); CHECK(marks_read(&serial) == MS_SAVE_LATEST && serial == 2u);
    CHECK(!stat(path, &s) && (s.st_mode & 0777) == 0600);
    CHECK(rename(path, tmp) == 0);
    CHECK(marks_read(&serial) == MS_SAVE_RECOVERED && serial == 1u);
    step = s.st_size / 97 + 1;
    for (i = 0; i < s.st_size; i += step)
    {
        file_copy_damaged(tmp, path, i, -1); CHECK(marks_read(&serial) == MS_SAVE_RECOVERED && serial == 1u);
        file_copy_damaged(tmp, path, -1, i); CHECK(marks_read(&serial) == MS_SAVE_RECOVERED && serial == 1u);
    }
    /* the newest damaged, the older one just unlinked, the new one complete: the .tmp is used */
    unlink(prev); CHECK(marks_read(&serial) == MS_SAVE_RECOVERED && serial == 2u);
    unlink(tmp); CHECK(marks_read(&serial) == MS_SAVE_UNREADABLE);
    clean();
    /* unreadable primary save (e.g. EACCES) must return MS_SAVE_UNREADABLE, not roll back to .prev */
    if (geteuid() != 0)
    {
        CHECK(marks_write(1, 3) && marks_write(2, 3));
        CHECK(chmod(path, 0) == 0);
        CHECK(marks_read(&serial) == MS_SAVE_UNREADABLE);
        CHECK(chmod(path, 0600) == 0);
        CHECK(marks_read(&serial) == MS_SAVE_LATEST && serial == 2u);
        clean();
    }
    /* a first save that was cut short is no save */
    CHECK(marks_write(3, 3)); file_copy_damaged(path, tmp, 100, -1); unlink(path); CHECK(marks_read(&serial) == MS_SAVE_NONE);
    clean();
}

static void fail_write(void)
{
    pid_t child; int status;
    fflush(stdout);
    child = fork(); CHECK(child >= 0);
    if (child == 0)
    {
        struct rlimit r; signal(SIGXFSZ, SIG_IGN); r.rlim_cur = r.rlim_max = 100000; setrlimit(RLIMIT_FSIZE, &r);
        _exit(!marks_write(3, 1000) && errno == EFBIG ? 0 : 1);
    }
    CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

static void full_disk(void)
{   /* writes stop half way: the old save must stay, and .tmp must go */
    uint32 serial = 0;
    CHECK(marks_write(1, 1000)); CHECK(marks_write(2, 1000));
    fail_write();
    CHECK(access(tmp, F_OK) != 0 && marks_read(&serial) == MS_SAVE_LATEST && serial == 2u);
    clean();
}

static void save_after_recovery(void)
{
    uint32 serial = 0;
    CHECK(marks_write(1, 3) && marks_write(2, 3));
    CHECK(truncate(path, 10) == 0);
    CHECK(marks_read(&serial) == MS_SAVE_RECOVERED && serial == 1u);
    CHECK(marks_write(3, 3));
    CHECK(marks_read(&serial) == MS_SAVE_LATEST && serial == 3u);
    CHECK(truncate(path, 10) == 0);
    CHECK(marks_read(&serial) == MS_SAVE_RECOVERED && serial == 1u);
    CHECK(unlink(path) == 0 && marks_write(4, 3));
    CHECK(unlink(path) == 0 && marks_read(&serial) == MS_SAVE_RECOVERED && serial == 1u);
    clean();

    /* A first save made it to disk, but the process died before the rename. */
    CHECK(marks_write(5, 3) && rename(path, tmp) == 0);
    CHECK(marks_read(&serial) == MS_SAVE_RECOVERED && serial == 5u);
    fail_write();
    CHECK(marks_read(&serial) == MS_SAVE_RECOVERED && serial == 5u);
    CHECK(marks_write(6, 3) && unlink(path) == 0);
    CHECK(marks_read(&serial) == MS_SAVE_RECOVERED && serial == 5u);
    clean();
}

static void killed(void)
{   /* a child saves without pause until it is killed; whatever is left must be a whole save, and never an older one than reported */
    uint32 round, serial = 0, last = 0, recovered = 0;
    CHECK(marks_write(1, 400));
    for (round = 0; round < 150u; round++)
    {
        int pipes[2], status; pid_t child; uint32 reported = 0, got; struct timespec wait; MsSaveResult r;
        CHECK(pipe(pipes) == 0); fflush(stdout);
        child = fork(); CHECK(child >= 0);
        if (child == 0)
        {
            uint32 next;
            for (next = last + 1u;; next++) if (!marks_write(next, 1u + next % 700u) || write(pipes[1], &next, 4) != 4) _exit(1);
        }
        close(pipes[1]);
        wait.tv_sec = 0; wait.tv_nsec = 1000000L + (long)(round * 7919u % 90u) * 100000L; nanosleep(&wait, NULL);
        kill(child, SIGKILL); CHECK(waitpid(child, &status, 0) == child && WIFSIGNALED(status));
        while (read(pipes[0], &got, 4) == 4) reported = got;
        close(pipes[0]);
        r = marks_read(&serial); CHECK(r >= MS_SAVE_LATEST); recovered += r == MS_SAVE_RECOVERED;
        CHECK(serial >= reported && serial >= last);
        last = serial;
    }
    printf("save: killed %u times over %u saves, %u from the file before\n", (unsigned)round, (unsigned)last, (unsigned)recovered);
    clean();
}

int main(int argc, char **argv)
{
    snprintf(path, sizeof path, "%s/save_test.marshal", argc > 1 ? argv[1] : "build");
    snprintf(prev, sizeof prev, "%s.prev", path); snprintf(tmp, sizeof tmp, "%s.tmp", path);
    clean();
    numbers(); versions(); tables(); damage(); full_disk(); save_after_recovery(); killed();
    {   /* larger than anything Marshal allocates ahead */
        uint32 rows = 200000u, i; Mark *m = (Mark *)calloc(rows, sizeof *m); MsSaveTable t;
        for (i = 0; i < rows; i++) m[i].serial = i;
        ms_save_table_init(&t, "marks", MARK, 2, m, sizeof *m, rows); CHECK(ms_save_write(path, "Test", &t, 1));
        memset(m, 0, rows * sizeof *m); CHECK(ms_save_read(path, &t, 1) == MS_SAVE_LATEST && t.row_count == rows);
        for (i = 0; i < rows; i++) CHECK(m[i].serial == i);
        free(m); clean();
    }
    printf("save: all fine\n");
    return 0;
}
