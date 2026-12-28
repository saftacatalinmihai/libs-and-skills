/* host.c - keeps the window, the sound and the whole state of the game while its code is swapped.
   build/lanternreach-hot loads build/liblanternreach.so, watches it, and loads it again when it
   changes. F6 runs `make hot`. Everything the game remembers sits in one block that this program
   owns, so walking on after a change to the drawing, the controls or the numbers takes a second.
   When the block itself changes shape the game is closed, saved and opened again. */
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "raylib.h"

typedef struct {
    void *library; char copy[700]; struct timespec changed; size_t size;
    size_t (*app_size)(void); void (*app_open)(void *); void (*app_frame)(void *, unsigned, const char *); void (*app_close)(void *);
} Code;

static struct timespec file_changed(const char *path)
{
    struct stat s; struct timespec none = { 0, 0 };
    return stat(path, &s) ? none : s.st_mtim;
}
static int file_copy(const char *from, const char *to)
{
    char bytes[65536]; size_t n; int good = 1; FILE *a = fopen(from, "rb"), *b = a ? fopen(to, "wb") : NULL;
    if (!a || !b) { if (a) fclose(a); return 0; }
    while ((n = fread(bytes, 1, sizeof bytes, a)) > 0) if (fwrite(bytes, 1, n, b) != n) good = 0;
    fclose(a); if (fclose(b)) good = 0;
    return good;
}
/* A copy under a new name, because the loader keeps the old file open and gives it back for the old name. */
static int code_load(Code *c, const char *path, unsigned turn)
{
    Code next; memset(&next, 0, sizeof next);
    snprintf(next.copy, sizeof next.copy, "%s.%d-%u", path, (int)getpid(), turn);
    next.changed = file_changed(path);
    if (!file_copy(path, next.copy)) return 0;
    next.library = dlopen(next.copy, RTLD_NOW | RTLD_LOCAL);
    if (!next.library) { fprintf(stderr, "%s\n", dlerror()); unlink(next.copy); return 0; }
    *(void **)&next.app_size = dlsym(next.library, "app_size"); *(void **)&next.app_open = dlsym(next.library, "app_open");
    *(void **)&next.app_frame = dlsym(next.library, "app_frame"); *(void **)&next.app_close = dlsym(next.library, "app_close");
    if (!next.app_size || !next.app_open || !next.app_frame || !next.app_close) { dlclose(next.library); unlink(next.copy); return 0; }
    next.size = next.app_size(); *c = next;
    return 1;
}
/* The old code is unmapped only after the new one is in place. */
static void code_drop(Code *c) { if (c->library) dlclose(c->library); if (c->copy[0]) unlink(c->copy); memset(c, 0, sizeof *c); }

int main(void)
{
    static char path[600], words[128]; Code code, next; void *state; unsigned turn = 0, reloads = 0; double look = 0, told = 0;
    memset(&code, 0, sizeof code);
    SetTraceLogLevel(LOG_WARNING); SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT); InitWindow(1280, 720, "Lanternreach (hot)"); SetExitKey(KEY_NULL); SetTargetFPS(120);
    snprintf(path, sizeof path, "%sliblanternreach.so", GetApplicationDirectory());
    if (!code_load(&code, path, turn++)) { fprintf(stderr, "cannot load %s: run make hot\n", path); CloseWindow(); return 1; }
    state = calloc(1, code.size); if (!state) return 1;
    code.app_open(state);
    while (!WindowShouldClose())
    {
        if (IsKeyPressed(KEY_F6))
        {
            char command[700]; snprintf(command, sizeof command, "make -C \"%s..\" hot", GetApplicationDirectory());
            if (system(command)) { snprintf(words, sizeof words, "That did not compile. The terminal says why."); told = GetTime(); }
            look = 0;
        }
        if (GetTime() - look > 0.2)
        {
            struct timespec t = file_changed(path); look = GetTime();
            if (t.tv_sec && (t.tv_sec != code.changed.tv_sec || t.tv_nsec != code.changed.tv_nsec) && code_load(&next, path, turn++))
            {
                if (next.size == code.size) { Code old = code; code = next; code_drop(&old); reloads++; snprintf(words, sizeof words, "New code, turn %u", reloads); }
                else
                {   /* everything is where it was not: save, and start again from the save */
                    void *fresh = calloc(1, next.size); code.app_close(state); if (!fresh) return 1;
                    { Code old = code; code = next; code_drop(&old); } free(state); state = fresh; reloads = 0; code.app_open(state); snprintf(words, sizeof words, "New code and a new shape: started again");
                }
                told = GetTime();
            }
        }
        code.app_frame(state, reloads, GetTime() - told < 3 ? words : "");
    }
    code.app_close(state); code_drop(&code); free(state); CloseWindow();
    return 0;
}
