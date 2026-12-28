/* A crowd of bots over real UDP. build/crowd [count] [seconds] [port]
   Every bot runs the same link.h as the client. Prints what each received. */
#define _GNU_SOURCE
#define MARSHAL_STREAM_IMPLEMENTATION
#include <stdlib.h>
#include <stdio.h>
#include "link.h"
#include "bot.h"
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
static double now_seconds(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
int main(int argc, char **argv)
{
    U32 n = argc > 1 ? (U32)atoi(argv[1]) : 100, seconds = argc > 2 ? (U32)atoi(argv[2]) : 30, port = argc > 3 ? (U32)atoi(argv[3]) : LR_PORT, i, t, joined = 0, stalls = 0, levels = 0;
    Link *links = malloc(n * sizeof *links); Bot *bots = malloc(n * sizeof *bots); int *fd = malloc(n * sizeof *fd); double start = now_seconds(), next = start, gap = 0; double *heard = calloc(n, sizeof *heard); U64 bytes = 0;
    for (i = 0; i < n; i++)
    {
        struct sockaddr_in to; memset(&to, 0, sizeof to); to.sin_family = AF_INET; to.sin_port = htons((U16)port); to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        fd[i] = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
        if (fd[i] < 0 || connect(fd[i], (struct sockaddr *)&to, sizeof to)) { perror("socket"); return 1; }
        if (!link_init(&links[i], 7777u + i * 13u)) return 1;
        memcpy(links[i].me.token, &i, 4); links[i].me.token[8] = 0xb0; links[i].me.class_id = (U8)(i % 4u); links[i].me.look[0] = (U8)i;
        snprintf(links[i].me.name, 16, "Crowd%c%c%c", 'a' + (int)(i / 676u % 26u), 'a' + (int)(i / 26u % 26u), 'a' + (int)(i % 26u));
        bot_init(&bots[i], i);
    }
    for (t = 0; t < seconds * TICK_HZ; t++)
    {
        double now = now_seconds();
        for (i = 0; i < n; i++)
        {
            U8 b[MS_DATAGRAM]; ssize_t r; U32 k; MoveInput move = { 0, 0, 0 };
            if (i > t * 20u) break;                /* twenty arrivals a tick */
            while ((r = recv(fd[i], b, sizeof b, 0)) > 0) link_receive(&links[i], b, (U32)r, now);
            if (link_update(&links[i], now)) { if (heard[i] > 0) { if (now - heard[i] > gap) gap = now - heard[i]; if (now - heard[i] > 0.5) stalls++; } heard[i] = now; }
            if (links[i].self && links[i].frame && (t + i) % 2u == 0)
            {
                bot_think(&bots[i], links[i].frame);
                while (bots[i].queue_count) { WireAction *q = &bots[i].queue[bots[i].queue_first % 16u]; link_order(&links[i], q->type, q->a, q->b); bots[i].queue_first++; bots[i].queue_count--; }
            }
            if (links[i].self) move = bots[i].in.moves[INPUT_MOVES - 1u];
            link_step(&links[i], move, bots[i].in.target);
            while ((k = link_pop(&links[i], b, sizeof b)) != 0) (void)!send(fd[i], b, k, 0);
        }
        next += 1.0 / TICK_HZ;
        now = now_seconds();
        if (next > now) usleep((useconds_t)((next - now) * 1e6)); else if (now - next > 0.5) next = now;
    }
    for (i = 0; i < n; i++) { bytes += ms_session_stats_get(links[i].session).received_bytes; joined += links[i].self != 0; if (links[i].frame) levels += links[i].frame->level; }
    printf("%u of %u in the world after %.0f s, mean level %.1f, %.1f KB/s down each, longest silence %.0f ms, %u silences over half a second\n", joined, n, now_seconds() - start, (double)levels / n, (double)bytes / n / (now_seconds() - start) / 1024, gap * 1e3, stalls);
    return joined != n;
}
