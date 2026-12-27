/* Proves that every isle can be solved, that the guides' echoes work from both sides, and that the mere is connected. */
#include <stdio.h>
#include <assert.h>
#include "../src/rules.h"
#include "../src/levels.h"
#include "../src/world_map.h"
#include "../tools/solver.h"

static U32 moves_read(const char *text, U8 *out)
{
    U32 n = 0u;
    for (; *text; text++) out[n++] = (U8)(strchr("nesw.", *text) - "nesw.");
    return n;
}

int main(void)
{
    static Solver solver;       /* static, so that the leak checker can reach it */
    Solution answer; U32 i, k;
    static U8 seen[WORLD_WIDTH * WORLD_HEIGHT]; static U32 queue[WORLD_WIDTH * WORLD_HEIGHT]; U32 head = 0u, tail = 0u;
    solver_init(&solver, 400000u);
    for (i = 0u; i < LEVEL_COUNT; i++)
    {
        Puzzle p; PuzzleState s;
        assert(puzzle_load(&p, &s, levels[i].map) && !puzzle_solved(&p, &s));
        assert((p.keepers == 2u) == (i >= LEVEL_FIRST_DUET));
        if (!solver_run(&solver, &p, &s, &answer)) { printf("%s: NO SOLUTION\n", levels[i].name); return 1; }
        assert(puzzle_replay(&p, &s, 0u, answer.moves, answer.count, answer.echo, answer.count) == answer.count);
        printf("%2u %-18s %2u moves, %6u states  ", i + 1u, levels[i].name, answer.count, solver.count);
        for (k = 0u; k < answer.count; k++) putchar("nesw."[answer.moves[k]]);
        if (p.keepers == 2u)
        {
            U8 a[64], b[64]; U32 na = moves_read(levels[i].guide[0], a), nb = moves_read(levels[i].guide[1], b), alone;
            printf(" / ");
            for (k = 0u; k < answer.count; k++) putchar("nesw."[answer.echo[k]]);
            assert(puzzle_replay(&p, &s, 0u, a, na, b, nb));
            assert(puzzle_replay(&p, &s, 1u, b, nb, a, na));
            /* neither keeper can do it with the other one asleep */
            for (alone = 0u; alone < 2u; alone++)
            {
                Puzzle q = p; PuzzleState t = s; Solution x;
                /* a sleeping keeper still stands in the way: give the solver a stone where it sleeps */
                if (alone) t.keeper[0] = s.keeper[1];
                t.keeper[1] = CELL_NONE; q.keepers = 1u;
                q.terrain[s.keeper[alone ^ 1u]] = TERRAIN_STONE;
                printf(", alone %u: %s", alone + 1u, solver_run(&solver, &q, &t, &x) ? "possible" : "impossible");
            }
        }
        printf("\n");
    }
    for (i = 0u; i < sizeof seen; i++) if (world_map[i] == '*') { queue[tail++] = i; seen[i] = 1u; break; }
    while (head < tail)
    {
        U32 c = queue[head++], x = c % WORLD_WIDTH, y = c / WORLD_WIDTH, n[4], d;
        n[0] = y ? c - WORLD_WIDTH : c; n[1] = x + 1u < WORLD_WIDTH ? c + 1u : c;
        n[2] = y + 1u < WORLD_HEIGHT ? c + WORLD_WIDTH : c; n[3] = x ? c - 1u : c;
        for (d = 0u; d < 4u; d++) if (!seen[n[d]] && !strchr("~#r!", world_map[n[d]])) { seen[n[d]] = 1u; queue[tail++] = n[d]; }
    }
    for (i = 0u, k = 0u; i < sizeof seen; i++) if (world_map[i] >= 'A' && world_map[i] <= 'L') { if (!seen[i]) printf("shrine %c cannot be reached\n", world_map[i]); assert(seen[i]); k++; }
    assert(k == LEVEL_COUNT);
    printf("the mere is connected: %u cells to walk on\n", tail);
    return 0;
}
