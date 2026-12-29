/* presence.h: what the server and the browsers tell each other about people.
 *
 * Pointers, selections and drags are latest-state-wins data for a crowd. Sending everyone's
 * state to everyone grows with the square of the crowd, so (as in Delve):
 *   - both ends keep the same list of people, and a message carries only what changed in it;
 *   - a message is encoded once, and the same bytes go to everybody who has that view open;
 *   - the server says how often it sends. The more people move, the calmer it gets.
 * WebSockets deliver everything in order, so there is nothing to acknowledge. Whoever joins,
 * changes view or falls behind gets a KEY: the same message, starting from an empty list.
 *
 * The coder is Layer 0 of marshal_stream.h. It is symmetric: the functions below both write
 * and read, so the two ends can't disagree about the format. */
#ifndef PRESENCE_H
#define PRESENCE_H

#define PRESENCE_PEOPLE_MAX    8192u     /* in one model; slot 0 is nobody */
#define PRESENCE_SELECTION     8u
#define PRESENCE_UNITS         2         /* steps per world unit */
#define PRESENCE_WORLD_MAX     (10000000 * PRESENCE_UNITS)
#define PRESENCE_INTERVAL_MIN  50u       /* milliseconds between two messages */
#define PRESENCE_UPDATE_MAX    128u      /* bytes: the largest message of one person */
#define PRESENCE_PERSON_MAX    96u       /* bytes: the most one person takes in a message to all */

/* Message kinds: the first byte. PRESENCE_KEY and PRESENCE_STEP carry the interval in units of 10 ms as the second byte. */
#define PRESENCE_KEY           1u        /* everybody who is there */
#define PRESENCE_STEP          2u        /* what changed since the last message */
#define PRESENCE_UPDATE        3u        /* from a browser: my own state */

enum { PP_X, PP_Y, PP_DRAG_X, PP_DRAG_Y, PP_DRAG_W, PP_DRAG_H, PP_CAMERA_X, PP_CAMERA_Y, PP_CAMERA_W, PP_COUNT };

/* What one person is doing right now. Ids are 32-bit hashes of record ids. */
typedef struct Person {
    MsU32 view;                          /* 0 = none open */
    MsU32 flags;                         /* FLAG in presence.js */
    MsU32 selection_count;
    MsU32 selection[PRESENCE_SELECTION];
    MsS32 place[PP_COUNT];               /* in steps of 1 / PRESENCE_UNITS */
} Person;

typedef struct PresenceModels {
    MsRangeNumber gap, distance[3], flags;
    MsRangeModel  gone[1], again[1], part[5], sign[3], count[16];
} PresenceModels;

static void person_init(Person *person)
{
    MsU32 i;
    person->view = 0u;
    person->flags = 0u;
    person->selection_count = 0u;
    for (i = 0u; i < PRESENCE_SELECTION; i++) person->selection[i] = 0u;
    for (i = 0u; i < PP_COUNT; i++) person->place[i] = 0;
}

static void presence_models_init(PresenceModels *models)
{
    ms_range_models_reset((MsRangeModel *)(void *)models, (MsU32)(sizeof *models / sizeof(MsRangeModel)));
}

static int places_equal(const Person *a, const Person *b, MsU32 from, MsU32 to)
{
    for (; from < to; from++) if (a->place[from] != b->place[from]) return 0;
    return 1;
}

static int selection_equal(const Person *a, const Person *b)
{
    return a->selection_count == b->selection_count &&
           memcmp(a->selection, b->selection, (size_t)a->selection_count * sizeof a->selection[0]) == 0;
}

static int person_equal(const Person *a, const Person *b)
{
    return a->view == b->view && a->flags == b->flags && selection_equal(a, b) && places_equal(a, b, 0u, PP_COUNT);
}

/* Codes the way from *known to *next. When reading, `next` is not used. *known ends up as the new state. */
static void person_code(MsRangeCoder *coder, PresenceModels *models, Person *known, const Person *next)
{
    static const MsU32 PART_FROM[3] = { PP_X, PP_DRAG_X, PP_CAMERA_X }, PART_TO[3] = { PP_DRAG_X, PP_CAMERA_X, PP_COUNT };
    Person now;
    MsU32 part, i;
    now = coder->decoding ? *known : *next;
    for (part = 0u; part < 3u; part++) {
        MsU32 changed = coder->decoding ? 0u : (MsU32)!places_equal(known, &now, PART_FROM[part], PART_TO[part]);
        if (ms_range_bit(coder, &models->part[part], changed) == 0u) continue;
        for (i = PART_FROM[part]; i < PART_TO[part]; i++) {
            MsS32 step = ms_range_s32(coder, &models->distance[part], &models->sign[part], now.place[i] - known->place[i]);
            MsS32 low = -PRESENCE_WORLD_MAX - known->place[i], high = PRESENCE_WORLD_MAX - known->place[i];
            now.place[i] = known->place[i] + (step < low ? low : step > high ? high : step);
        }
    }
    if (ms_range_bit(coder, &models->part[3], coder->decoding ? 0u : (MsU32)!selection_equal(known, &now)) != 0u) {
        now.selection_count = ms_range_symbol(coder, models->count, now.selection_count, 4u);
        if (now.selection_count > PRESENCE_SELECTION) now.selection_count = 0u;
        for (i = 0u; i < now.selection_count; i++) now.selection[i] = ms_range_raw(coder, now.selection[i], 32u);
    }
    if (ms_range_bit(coder, &models->part[4], coder->decoding ? 0u : (MsU32)(known->view != now.view || known->flags != now.flags)) != 0u) {
        now.flags = ms_range_u32(coder, &models->flags, now.flags);
        now.view = ms_range_raw(coder, now.view, 32u);
    }
    *known = now;
}

#endif
