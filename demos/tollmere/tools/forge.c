/*
 * forge.c - finds small isles worth playing, for a person to choose from.
 *
 *   forge KIND WIDTH HEIGHT SECONDS SEED [LONGEST]
 *
 * Hill climbing: change a cell, solve the isle completely (breadth first, so the
 * answer is the shortest), keep it if it became more interesting. Interesting
 * means: needs rings, pushes and several kinds of thing, not merely many steps.
 * KIND: bronze reeds glass mixed duet
 */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../src/rules.h"
#include "solver.h"

static U64 rng;
static U32 target = 24u;               /* a longer shortest solution costs points */
static U32 roll(U32 n) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (U32)(rng >> 33) % n; }

typedef struct Taste { const char *name; const char *letters; U32 bells, pads, reeds; int need_glass, duet; } Taste;
static const Taste tastes[] = {
    { "bronze", "~~~....##bo",     2, 2, 0, 0, 0 },
    { "reeds",  "~~~....##bor,r",  2, 1, 5, 0, 0 },
    { "glass",  "~~~....##bgo",    2, 2, 0, 1, 0 },
    { "mixed",  "~~~....##bgor,",  3, 2, 4, 1, 0 },
    { "duet",   "~~~....##bgor,",  2, 2, 3, 0, 1 },
};

static double score(const char *map, const Taste *t, Solver *solver, Solution *best)
{
    Puzzle p; PuzzleState s; U32 i, reeds_hit = 0u, glides = 0u, rings = 0u, pushes = 0u, turns = 0u, relay = 0u, rides = 0u;
    double value;
    if (!puzzle_load(&p, &s, map)) return -1.0;
    if (p.bells < 1u || p.bells > t->bells || p.pads > t->pads || p.reeds > t->reeds) return -1.0;
    if ((t->duet != 0) != (p.keepers == 2u)) return -1.0;
    if (t->need_glass && !p.glass) return -1.0;
    if (puzzle_solved(&p, &s)) return -1.0;
    if (!solver_run(solver, &p, &s, best)) return -0.5;
    for (i = 0u; i < best->count; i++)
    {
        PuzzleEvents e; U32 k, r = 0u; U8 kept[2];
        e.count = 0u;
        kept[0] = s.keeper[0]; kept[1] = s.keeper[1];
        if (i && best->moves[i] != best->moves[i-1u]) turns++;
        puzzle_turn(&p, &s, 0u, best->moves[i], best->echo[i], &e);
        for (k = 0u; k < e.count; k++)
        {
            if (e.at[k].kind == EVENT_PUSH) pushes++;
            if (e.at[k].kind == EVENT_REEDS) reeds_hit++;
            if (e.at[k].kind == EVENT_RING) r++;
            if (e.at[k].kind == EVENT_GLIDE && e.at[k].from != e.at[k].to)
            {
                glides++;
                if (kept[0] == e.at[k].from || kept[1] == e.at[k].from) rides++;
                if (thing_find(s.bell, p.bells, e.at[k].to) != CELL_NONE) rides++;
            }
        }
        rings += r != 0u;
        if (r > 1u) relay++;
    }
    value = 3.0*glides + 3.0*(rings < 9u ? rings : 9u) + 1.0*(pushes < 16u ? pushes : 16u) + 2.0*(reeds_hit < 8u ? reeds_hit : 8u)
          + 5.0*(relay < 3u ? relay : 3u) + 6.0*(rides < 3u ? rides : 3u) + 0.4*turns + 6.0*p.cradles;
    if (best->count > target) value -= 2.0*(best->count - target);
    return value - 0.35 * p.reeds - 0.5 * p.pads;   /* nothing without a purpose */
}

int main(int argc, char **argv)
{
    const Taste *t = &tastes[0];
    U32 i, w, h, seconds, tries = 0u, stale = 0u;
    char map[256], next[256], top[256];
    double now = -1.0, highest = -1.0;
    clock_t end;
    Solver solver; Solution answer;
    if (argc < 6) return 1;
    for (i = 0u; i < sizeof tastes / sizeof *tastes; i++) if (!strcmp(argv[1], tastes[i].name)) t = &tastes[i];
    w = (U32)atoi(argv[2]); h = (U32)atoi(argv[3]); seconds = (U32)atoi(argv[4]); if (argc > 6) target = (U32)atoi(argv[6]);
    rng = 88172645463325252ull ^ ((U64)atoi(argv[5]) * 0x9E3779B97F4A7C15ull);
    solver_init(&solver, t->duet ? 60000u : 120000u);
    end = clock() + (clock_t)seconds * CLOCKS_PER_SEC;
    top[0] = 0;
    while (clock() < end)
    {
        U32 cells = (w + 1u) * h, k, changes;
        double value;
        if (now < 0.0 || stale > 900u)
        {
            for (i = 0u; i < cells; i++) map[i] = i % (w+1u) == w ? '\n' : t->letters[roll((U32)strlen(t->letters))];
            map[cells] = 0;
            for (k = 0u; k < 2u + (U32)t->duet; k++) { do i = roll(cells); while (map[i] == '\n' || map[i] == '@' || map[i] == '_'); map[i] = k == 0u ? '@' : k == 1u ? '_' : '&'; }
            now = -1.0; stale = 0u;
            now = score(map, t, &solver, &answer);
            if (now < -0.6) { now = -1.0; continue; }
        }
        memcpy(next, map, sizeof next);
        changes = 1u + roll(3u);
        for (k = 0u; k < changes; k++)
        {
            U32 a = roll(cells), b = roll(cells); char c;
            if (next[a] == '\n' || next[b] == '\n') continue;
            if (roll(2u)) { c = next[a]; next[a] = next[b]; next[b] = c; }
            else if (next[a] != '@' && next[a] != '&') next[a] = roll(12u) ? t->letters[roll((U32)strlen(t->letters))] : '_';
        }
        value = score(next, t, &solver, &answer);
        tries++; stale++;
        if (value >= now)
        {
            if (value > now) stale = 0u;
            now = value; memcpy(map, next, sizeof map);
            if (value > highest) { highest = value; memcpy(top, map, sizeof top); }
        }
        if (stale > 900u && now > 12.0)
        {
            U32 n; score(map, t, &solver, &answer);
            printf("score %.1f, %u moves, %u states: ", now, answer.count, solver.count);
            for (n = 0u; n < answer.count; n++) putchar("nesw."[answer.moves[n]]);
            if (t->duet) { printf(" / "); for (n = 0u; n < answer.count; n++) putchar("nesw."[answer.echo[n]]); }
            printf("\n%s\n", map);
        }
    }
    fprintf(stderr, "%s: %u isles tried, best %.1f\n", t->name, tries, highest);
    return 0;
}
