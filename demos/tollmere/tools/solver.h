/* solver.h - breadth-first search over a whole isle: the shortest solution or a proof that there is none. */
#ifndef TOLLMERE_SOLVER_H
#define TOLLMERE_SOLVER_H
#include <stdlib.h>

typedef struct SolverNode { PuzzleState s; U32 parent; U8 move, echo; } SolverNode;
typedef struct Solver { SolverNode *nodes; U32 *table; U32 capacity, slots, count, full; } Solver;
typedef struct Solution { U32 count; U8 moves[PUZZLE_MOVES], echo[PUZZLE_MOVES]; } Solution;

static void solver_init(Solver *v, U32 capacity)
{
    v->capacity = capacity; v->count = 0u; v->full = 0u;
    for (v->slots = 1024u; v->slots < capacity * 2u; v->slots *= 2u) {}
    v->nodes = (SolverNode *)malloc(sizeof *v->nodes * capacity);
    v->table = (U32 *)malloc(sizeof *v->table * v->slots);
    if (v->nodes == NULL || v->table == NULL) abort();
}

/* Bells of one kind, and pads, are interchangeable: sort them, to count such states once. */
static void solver_sort(const Puzzle *p, PuzzleState *s)
{
    U32 i, j; U8 t;
    for (i = 0u; i < p->bells; i++) for (j = i + 1u; j < p->bells; j++)
        if ((p->glass >> i & 1u) == (p->glass >> j & 1u) && s->bell[j] < s->bell[i]) { t = s->bell[i]; s->bell[i] = s->bell[j]; s->bell[j] = t; }
    for (i = 0u; i < p->pads; i++) for (j = i + 1u; j < p->pads; j++)
        if (s->pad[j] < s->pad[i]) { t = s->pad[i]; s->pad[i] = s->pad[j]; s->pad[j] = t; }
}

static int solver_add(Solver *v, const PuzzleState *s, U32 parent, U32 move, U32 echo)
{
    const U8 *bytes = (const U8 *)s; U32 h = 2166136261u, i;
    for (i = 0u; i < sizeof *s; i++) h = (h ^ bytes[i]) * 16777619u;
    for (h ^= h >> 15;; h++)
    {
        U32 at = v->table[h & (v->slots - 1u)];
        if (at == 0u) break;
        if (!memcmp(&v->nodes[at - 1u].s, s, sizeof *s)) return 0;
    }
    if (v->count >= v->capacity) { v->full = 1u; return 0; }
    v->nodes[v->count].s = *s; v->nodes[v->count].parent = parent;
    v->nodes[v->count].move = (U8)move; v->nodes[v->count].echo = (U8)echo;
    v->table[h & (v->slots - 1u)] = ++v->count;
    return 1;
}

static int solver_run(Solver *v, const Puzzle *p, const PuzzleState *start, Solution *out)
{
    U32 head, m, e; PuzzleState s = *start;
    v->count = 0u; v->full = 0u; out->count = 0u;
    memset(v->table, 0, sizeof *v->table * v->slots);
    solver_sort(p, &s);
    solver_add(v, &s, CELL_NONE, MOVE_WAIT, MOVE_WAIT);
    for (head = 0u; head < v->count; head++)
        for (m = 0u; m < (p->keepers == 2u ? 5u : 4u); m++)
            for (e = p->keepers == 2u ? 0u : 4u; e < 5u; e++)
            {
                s = v->nodes[head].s;
                if (!puzzle_turn(p, &s, 0u, m, e, NULL)) continue;
                solver_sort(p, &s);
                if (!solver_add(v, &s, head, m, e)) { if (v->full) return 0; continue; }
                if (puzzle_solved(p, &s))
                {
                    U32 at = v->count - 1u, n = 0u, i; 
                    for (i = at; i != 0u; i = v->nodes[i].parent) n++;
                    if (n > PUZZLE_MOVES) return 0;
                    out->count = n;
                    for (i = at; i != 0u; i = v->nodes[i].parent) { n--; out->moves[n] = v->nodes[i].move; out->echo[n] = v->nodes[i].echo; }
                    return 1;
                }
            }
    return 0;
}
#endif
