/*
 * rules.h - the puzzle rules of Tollmere, shared by browser, server and solver.
 *
 * Turn based and deterministic: integers only, no clock, no random numbers. A
 * solution is therefore a short string of moves, and the server trusts nobody:
 * it replays the string (puzzle_replay) and looks at the result.
 *
 * The rules, complete:
 *   - A keeper steps in four directions, or waits.
 *   - Stepping into a bell pushes it one cell, if the cell behind it is free.
 *   - If the cell behind is not free the bell RINGS instead, and nobody moves.
 *   - A ring travels straight on, over land and water, until stone stops it.
 *       reeds         every clump on the way flips: standing <-> lying down
 *       another bell  rings in its own voice, onwards in the same direction
 *       a lily pad    stops the ring and glides, with whatever stands on it, until
 *                     something is in its way. Bronze sends it away along the
 *                     ring. Glass calls it back, against the ring.
 *   - The isle wakes when every cradle holds a bell.
 *   - On a duet isle a second keeper, an echo, repeats the moves somebody recorded:
 *     one for each of yours.
 */
#ifndef TOLLMERE_RULES_H
#define TOLLMERE_RULES_H

#include <stdint.h>
#include <string.h>

typedef uint8_t  U8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef uint64_t U64;

#define PUZZLE_CELLS   192u
#define PUZZLE_THINGS  8u
#define PUZZLE_REEDS   32u
#define PUZZLE_EVENTS  48u
#define PUZZLE_MOVES   400u     /* longest accepted solution, for each keeper */
#define CELL_NONE      255u

typedef enum Terrain { TERRAIN_WATER, TERRAIN_GROUND, TERRAIN_STONE, TERRAIN_CRADLE, TERRAIN_REEDS } Terrain;
typedef enum Move { MOVE_NORTH, MOVE_EAST, MOVE_SOUTH, MOVE_WEST, MOVE_WAIT, MOVE_COUNT } Move;

/* What never changes while an isle is played. */
typedef struct Puzzle {
    U32 width, height, keepers, bells, pads, reeds, cradles;
    U32 glass;                          /* bit per bell */
    U8  terrain[PUZZLE_CELLS];
    U8  reed_index[PUZZLE_CELLS];       /* CELL_NONE where no reeds grow */
} Puzzle;

/* What does. Small and flat: undo and the solver keep whole copies. */
typedef struct PuzzleState {
    U32 reeds;                          /* bit per clump: standing */
    U8  keeper[2];
    U8  bell[PUZZLE_THINGS];
    U8  pad[PUZZLE_THINGS];
} PuzzleState;

typedef enum PuzzleEventKind { EVENT_PUSH, EVENT_RING, EVENT_GLIDE, EVENT_REEDS } PuzzleEventKind;
/* For drawing and sound only. */
typedef struct PuzzleEvent { U8 kind, index, from, to, direction, delay; } PuzzleEvent;
typedef struct PuzzleEvents { U32 count; PuzzleEvent at[PUZZLE_EVENTS]; } PuzzleEvents;

static void puzzle_event(PuzzleEvents *events, U32 kind, U32 index, U32 from, U32 to, U32 direction, U32 delay)
{
    PuzzleEvent *e;
    if (events == NULL || events->count >= PUZZLE_EVENTS) return;
    e = &events->at[events->count++];
    e->kind = (U8)kind; e->index = (U8)index; e->from = (U8)from;
    e->to = (U8)to; e->direction = (U8)direction; e->delay = (U8)delay;
}

/* The neighbour, or CELL_NONE over the edge. */
static U32 puzzle_step(const Puzzle *p, U32 cell, U32 direction)
{
    U32 x = cell % p->width, y = cell / p->width;
    switch (direction)
    {
    case MOVE_NORTH: return y > 0u ? cell - p->width : CELL_NONE;
    case MOVE_EAST:  return x + 1u < p->width ? cell + 1u : CELL_NONE;
    case MOVE_SOUTH: return y + 1u < p->height ? cell + p->width : CELL_NONE;
    case MOVE_WEST:  return x > 0u ? cell - 1u : CELL_NONE;
    default:         return cell;
    }
}

static U32 thing_find(const U8 *things, U32 count, U32 cell)
{
    U32 i;
    for (i = 0u; i < count; i++) if (things[i] == cell) return i;
    return CELL_NONE;
}

/* Is there a floor to stand on, whoever else may be there? */
static int puzzle_floor(const Puzzle *p, const PuzzleState *s, U32 cell)
{
    switch (p->terrain[cell])
    {
    case TERRAIN_GROUND: case TERRAIN_CRADLE: return 1;
    case TERRAIN_REEDS:  return !(s->reeds >> p->reed_index[cell] & 1u);
    case TERRAIN_WATER:  return thing_find(s->pad, p->pads, cell) != CELL_NONE;
    default:             return 0;
    }
}

static int puzzle_occupied(const Puzzle *p, const PuzzleState *s, U32 cell)
{
    return thing_find(s->bell, p->bells, cell) != CELL_NONE || thing_find(s->keeper, p->keepers, cell) != CELL_NONE;
}

static void puzzle_ring(const Puzzle *p, PuzzleState *s, U32 bell, U32 direction, PuzzleEvents *events)
{
    U32 cell = s->bell[bell], glass = p->glass >> bell & 1u, delay = 0u, from = cell;
    for (;;)
    {
        U32 next = puzzle_step(p, cell, direction), other, pad;
        if (next == CELL_NONE || p->terrain[next] == TERRAIN_STONE) break;
        cell = next;
        delay++;
        if (p->terrain[cell] == TERRAIN_REEDS && !puzzle_occupied(p, s, cell))
        {
            s->reeds ^= 1u << p->reed_index[cell];
            puzzle_event(events, EVENT_REEDS, p->reed_index[cell], cell, cell, direction, delay);
        }
        pad = p->terrain[cell] == TERRAIN_WATER ? thing_find(s->pad, p->pads, cell) : CELL_NONE;
        if (pad != CELL_NONE)
        {
            U32 way = glass ? (direction + 2u) & 3u : direction, end = cell, k;
            U32 rider_bell = thing_find(s->bell, p->bells, cell), rider_keeper = thing_find(s->keeper, p->keepers, cell);
            for (;;)
            {
                U32 beyond = puzzle_step(p, end, way);
                if (beyond == CELL_NONE || p->terrain[beyond] != TERRAIN_WATER) break;
                if (thing_find(s->pad, p->pads, beyond) != CELL_NONE) break;
                end = beyond;
            }
            s->pad[pad] = (U8)end;
            if (rider_bell != CELL_NONE) s->bell[rider_bell] = (U8)end;
            for (k = rider_keeper; k < p->keepers; k++) if (s->keeper[k] == cell) s->keeper[k] = (U8)end;
            puzzle_event(events, EVENT_GLIDE, pad, cell, end, way, delay);
            break;
        }
        other = thing_find(s->bell, p->bells, cell);
        if (other != CELL_NONE)
        {
            /* The ring goes one way and every bell on it is further on, so this ends. */
            puzzle_event(events, EVENT_RING, bell, from, cell, direction, delay);
            bell = other;
            from = cell;
            glass = p->glass >> bell & 1u;
        }
    }
    puzzle_event(events, EVENT_RING, bell, from, cell, direction, delay);
}

/* Returns 0 if nothing happened, so that walking into a tree is no move. */
static int puzzle_keeper_move(const Puzzle *p, PuzzleState *s, U32 keeper, U32 move, PuzzleEvents *events)
{
    U32 target, bell, behind;
    if (move == MOVE_WAIT) return 1;
    if (move > MOVE_WAIT) return 0;
    target = puzzle_step(p, s->keeper[keeper], move);
    if (target == CELL_NONE || !puzzle_floor(p, s, target)) return 0;
    if (thing_find(s->keeper, p->keepers, target) != CELL_NONE) return 0;
    bell = thing_find(s->bell, p->bells, target);
    if (bell != CELL_NONE)
    {
        behind = puzzle_step(p, target, move);
        if (behind == CELL_NONE || !puzzle_floor(p, s, behind) || puzzle_occupied(p, s, behind))
        {
            puzzle_ring(p, s, bell, move, events);
            return 1;
        }
        s->bell[bell] = (U8)behind;
        puzzle_event(events, EVENT_PUSH, bell, target, behind, move, 0u);
    }
    s->keeper[keeper] = (U8)target;
    return 1;
}

static int puzzle_solved(const Puzzle *p, const PuzzleState *s)
{
    U32 i, held = 0u;
    for (i = 0u; i < p->bells; i++) if (p->terrain[s->bell[i]] == TERRAIN_CRADLE) held++;
    return held == p->cradles;
}

/* One turn. Keeper 0 always moves before keeper 1, whoever of them is the echo: so two
   recorded halves fit together from either side. A player who walks into a tree does
   not make time pass; an echo that is blocked loses its move. */
static int puzzle_turn(const Puzzle *p, PuzzleState *s, U32 role, U32 move, U32 echo_move, PuzzleEvents *events)
{
    PuzzleState before = *s;
    U32 k, count = events != NULL ? events->count : 0u;
    for (k = 0u; k < p->keepers; k++)
        if (!puzzle_keeper_move(p, s, k, k == role ? move : echo_move, events) && k == role)
        {
            *s = before;
            if (events != NULL) events->count = count;
            return 0;
        }
    return 1;
}

/* The map letters:
     ~ water   . ground   # stone   _ cradle   r reeds   , reeds lying down
     b bronze bell   g glass bell   B G the same on a cradle
     o lily pad   @ keeper   & second keeper   O pad with the keeper on it */
static int puzzle_load(Puzzle *p, PuzzleState *s, const char *map)
{
    U32 cell = 0u, x = 0u, i;
    p->width = p->height = p->bells = p->pads = p->reeds = p->cradles = p->glass = 0u;
    p->keepers = 0u;
    s->reeds = 0u;
    s->keeper[0] = s->keeper[1] = CELL_NONE;
    for (i = 0u; i < PUZZLE_THINGS; i++) s->bell[i] = s->pad[i] = CELL_NONE;
    for (i = 0u; i < PUZZLE_CELLS; i++) { p->terrain[i] = TERRAIN_WATER; p->reed_index[i] = CELL_NONE; }
    for (; *map; map++)
    {
        U32 terrain = TERRAIN_GROUND;
        char c = *map;
        if (c == '\n')
        {
            if (p->width == 0u) p->width = x;
            if (x != p->width) return 0;
            p->height++;
            x = 0u;
            continue;
        }
        if (cell >= PUZZLE_CELLS) return 0;
        switch (c)
        {
        case '~': terrain = TERRAIN_WATER; break;
        case '.': break;
        case '#': terrain = TERRAIN_STONE; break;
        case '_': terrain = TERRAIN_CRADLE; break;
        case 'r': case ',':
            if (p->reeds >= PUZZLE_REEDS) return 0;
            terrain = TERRAIN_REEDS;
            if (c == 'r') s->reeds |= 1u << p->reeds;
            p->reed_index[cell] = (U8)p->reeds++;
            break;
        case 'B': case 'G': case 'b': case 'g':
            if (p->bells >= PUZZLE_THINGS) return 0;
            if (c == 'B' || c == 'G') terrain = TERRAIN_CRADLE;
            if (c == 'g' || c == 'G') p->glass |= 1u << p->bells;
            s->bell[p->bells++] = (U8)cell;
            break;
        case 'O': case 'o':
            if (p->pads >= PUZZLE_THINGS) return 0;
            terrain = TERRAIN_WATER;
            s->pad[p->pads++] = (U8)cell;
            if (c == 'O') s->keeper[0] = (U8)cell;
            break;
        case '@': s->keeper[0] = (U8)cell; break;
        case '&': s->keeper[1] = (U8)cell; break;
        default: return 0;
        }
        if (terrain == TERRAIN_CRADLE) p->cradles++;
        p->terrain[cell] = (U8)terrain;
        cell++;
        x++;
    }
    if (x != 0u) return 0;                              /* the last line needs its \n too */
    p->keepers = s->keeper[1] != CELL_NONE ? 2u : 1u;
    return s->keeper[0] != CELL_NONE && p->cradles > 0u && p->cradles <= p->bells;
}

/* Plays both strings from the start. Returns the turn after which the isle woke, or
   0. Untrusted input: every byte may be anything. */
static U32 puzzle_replay(const Puzzle *p, const PuzzleState *start, U32 role,
                         const U8 *moves, U32 count, const U8 *echo, U32 echo_count)
{
    PuzzleState s = *start;
    U32 i;
    if (role >= p->keepers || count > PUZZLE_MOVES || echo_count > PUZZLE_MOVES) return 0u;
    for (i = 0u; i < count; i++)
    {
        if (!puzzle_turn(p, &s, role, moves[i], i < echo_count ? echo[i] : MOVE_WAIT, NULL)) return 0u;
        if (puzzle_solved(p, &s)) return i + 1u;
    }
    return 0u;
}

#endif
