/* hall.h - the world plus the people connected to it, without any sockets.
   Each guest has a private marshal_stream session, because each sees a different frame.
   Whoever owns a Hall moves packets: server.c over UDP and WebSocket, the client's solo
   mode with a function call. */
#ifndef LR_HALL_H
#define LR_HALL_H
#include "sim.h"
#include "store.h"
#include "marshal_stream.h"

#define HALL_HISTORY 16u
#define HALL_SAVE_SECONDS 45.0

typedef struct {
    void *memory;                   /* of its session; NULL: free */
    MsSession *session;
    U32 player;                     /* index + 1 in the world, or 0 */
    U32 input_seen, say_seen, denied;
    double opened;
} Guest;

typedef struct {
    World *world;
    Player *players; U32 player_limit;
    Guest *guests; U32 guest_limit, guest_count;
    Hero *heroes; U32 hero_count, hero_limit;       /* everybody who ever played */
    int unread;                     /* there was no save, or it could not be read; a save without characters is a good one */
    U32 *hero_index; U32 hero_index_size;           /* open addressing by token; value is index + 1 */
    U32 *player_hero;                               /* for each player, index into heroes */
    WorldSave save;
    U64 random;
    MsSessionConfig config; U64 session_size;
    double save_due;
    int own;                                        /* one person's world: names may be used again */
    U32 changed;                                    /* something is worth saving */
} Hall;

int  hall_init(Hall *h, U32 players, U32 heroes, U64 random, const char *save_path);
S32  hall_open(Hall *h, double now);                /* a new connection; -1: full */
void hall_close(Hall *h, U32 guest);
void hall_receive(Hall *h, U32 guest, const U8 *bytes, U32 length, double now);
U32  hall_pop(Hall *h, U32 guest, U8 *bytes, U32 capacity);     /* next packet for this guest, or 0 */
void hall_tick(Hall *h, double now);                /* one thirtieth of a second */
int  hall_is_over(Hall *h, U32 guest, double now);  /* gone silent, or never said who it is */
void hall_collect(Hall *h);                         /* brings heroes and save up to date for store_write */
#endif
