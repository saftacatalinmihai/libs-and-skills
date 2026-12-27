/*
 * crowd.c - many keepers over real WebSockets, for a disposable server on this machine.
 *
 *   build/crowd PORT KEEPERS SECONDS
 *
 * Every keeper has an address of its own (127.x.y.z). Two in three walk about, two
 * steps a second, and now and then ring; the others stand still, as if busy with an
 * isle. Every message is decoded. Prints traffic, and how long a keeper's own step
 * takes to come back.
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <sys/epoll.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <time.h>
#include <unistd.h>
#define MARSHAL_STREAM_IMPLEMENTATION
#include "marshal_stream.h"
#include "../src/wire.h"
#include "../src/levels.h"
#include "../src/world_map.h"

typedef struct Fan { int fd; U32 open, slot, used, cell, waiting; double stepped, due; U8 in[8192]; } Fan;
static double now_get(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec; }
static U32 random_state = 7u;
static U32 roll(U32 n) { random_state = random_state * 1664525u + 1013904223u; return (random_state >> 10) % n; }
static float *late; static U32 late_count; static U64 bytes_in, frames, steps, refused; static U32 opened, lost;
static int by_size(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return (x > y) - (x < y); }

static void say(Fan *f, const U8 *data, U32 size)
{
    U8 out[64]; U32 i; out[0] = 0x82u; out[1] = (U8)(0x80u | size); out[2] = 1u; out[3] = 2u; out[4] = 3u; out[5] = 4u;
    for (i = 0u; i < size; i++) out[6u + i] = data[i] ^ out[2u + (i & 3u)];
    if (send(f->fd, out, 6u + size, MSG_NOSIGNAL) != (ssize_t)(6u + size)) lost++;
}
static void hear(Fan *f, const U8 *data, U32 size, double now)
{
    static TideEvent e[TIDE_EVENTS]; Bytes b = bytes_make((U8 *)(uintptr_t)data, size); U32 kind = get_n(&b, 1u), i, n;
    if (kind == HEAR_WELCOME) { get_n(&b, 4u); get_n(&b, 2u); f->slot = get_n(&b, 1u); get_n(&b, 4u); f->cell = get_n(&b, 2u); f->open = 2u; f->due = now + roll(1000u) * 0.001; }
    if (kind == HEAR_PLACE) { f->cell = get_n(&b, 2u); f->waiting = 0u; refused++; }
    if (kind == HEAR_TICK)
    {
        n = tick_read(data, size, e);
        for (i = 0u; i < n; i++) if (e[i].slot == f->slot && e[i].kind == TIDE_STEP && f->waiting) { f->waiting = 0u; if (late_count < 4000000u) late[late_count++] = (float)(now - f->stepped); }
    }
}
int main(int argc, char **argv)
{
    U32 port, count, i, joined = 0u; double seconds, begun, now, measured = 0.0, end; int ep; Fan *fans; struct rlimit limit; static struct epoll_event events[2048]; U64 bytes_before = 0u, frames_before = 0u, steps_before = 0u; U32 per = 0u;
    if (argc < 4) return 1;
    port = (U32)atoi(argv[1]); count = (U32)atoi(argv[2]); seconds = atof(argv[3]);
    getrlimit(RLIMIT_NOFILE, &limit); limit.rlim_cur = limit.rlim_max; setrlimit(RLIMIT_NOFILE, &limit);
    fans = (Fan *)calloc(count, sizeof *fans); late = (float *)malloc(4000000u * sizeof *late); ep = epoll_create1(0);
    if (fans == NULL || late == NULL) return 1;
    begun = now_get(); end = 1e300;
    for (;;)
    {
        int n, k; now = now_get();
        if (now > end) break;
        for (per = 0u; joined < count && per < 40u; per++, joined++)       /* about 4,000 a second */
        {
            Fan *f = &fans[joined]; struct sockaddr_in a; char head[512]; int size, one = 1; struct epoll_event e;
            f->fd = socket(AF_INET, SOCK_STREAM, 0); memset(&a, 0, sizeof a); a.sin_family = AF_INET;
            a.sin_addr.s_addr = htonl(0x7f010000u + joined + 2u); if (bind(f->fd, (struct sockaddr *)&a, sizeof a)) { perror("bind"); return 1; }
            a.sin_addr.s_addr = htonl(0x7f000001u); a.sin_port = htons((U16)port);
            if (connect(f->fd, (struct sockaddr *)&a, sizeof a)) { perror("connect"); return 1; }
            setsockopt(f->fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
            size = snprintf(head, sizeof head, "GET /play/tollmere/tide HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Protocol: tollmere-%08x\r\n\r\n", WIRE_SCHEMA);
            if (send(f->fd, head, (size_t)size, 0) != size) return 1;
            e.events = EPOLLIN; e.data.u32 = joined; epoll_ctl(ep, EPOLL_CTL_ADD, f->fd, &e);
        }
        if (joined == count && end > 1e299 && opened == count) { if (measured == 0.0) measured = now + 2.0; if (now >= measured) { end = now + seconds; bytes_before = bytes_in; frames_before = frames; steps_before = steps; late_count = 0u; measured = now; printf("%u joined in %.1f s\n", count, now - begun - 2.0); } }
        if (now - begun > 60.0 + seconds) { printf("only %u of %u joined\n", opened, count); return 1; }
        n = epoll_wait(ep, events, 2048, 10); now = now_get();
        for (k = 0; k < n; k++)
        {
            Fan *f = &fans[events[k].data.u32]; ssize_t got; U32 at = 0u;
            if (f->fd < 0) continue;
            got = recv(f->fd, f->in + f->used, sizeof f->in - f->used, MSG_DONTWAIT);
            if (got <= 0) { if (got == 0 || errno != EAGAIN) { if (f->open == 0u) { f->in[f->used < 60u ? f->used : 60u] = 0; fprintf(stderr, "refused: %s\n", f->in); } close(f->fd); f->fd = -1; lost++; } continue; }
            f->used += (U32)got; if (f->open) bytes_in += (U64)got;
            if (!f->open)
            {
                U8 *e = (U8 *)memmem(f->in, f->used, "\r\n\r\n", 4u);
                if (e == NULL) continue;
                if (memcmp(f->in, "HTTP/1.1 101", 12u)) { fprintf(stderr, "refused\n"); return 1; }
                at = (U32)(e + 4 - f->in); f->open = 1u; opened++;
            }
            while (f->used - at >= 2u)
            {
                U32 size = f->in[at + 1u], h = 2u;
                if (size == 126u) { if (f->used - at < 4u) break; size = (U32)f->in[at + 2u] << 8 | f->in[at + 3u]; h = 4u; }
                if (f->used - at < h + size) break;
                frames++; if ((f->in[at] & 15u) == 2u) hear(f, f->in + at + h, size, now);
                at += h + size;
            }
            f->used -= at; memmove(f->in, f->in + at, f->used);
        }
        for (i = 0u; i < joined; i++)
        {
            Fan *f = &fans[i]; U8 out[2];
            if (f->fd < 0 || f->open != 2u || now < f->due) continue;
            if (i % 3u == 0u) { f->due = now + 15.0; out[0] = SAY_LEAVE; say(f, out, 1u); continue; }
            f->due = now + 0.35 + roll(300u) * 0.001;
            if (roll(40u) == 0u) { out[0] = SAY_RING; say(f, out, 1u); continue; }
            { U32 way = roll(4u), x = f->cell % WORLD_WIDTH, y = f->cell / WORLD_WIDTH, next; char c;
              next = way == 0u ? (y ? f->cell - WORLD_WIDTH : f->cell) : way == 1u ? (x + 1u < WORLD_WIDTH ? f->cell + 1u : f->cell) : way == 2u ? (y + 1u < WORLD_HEIGHT ? f->cell + WORLD_WIDTH : f->cell) : (x ? f->cell - 1u : f->cell);
              c = world_map[next];
              if (f->waiting || next == f->cell || strchr("~#r!123", c)) continue;
              f->cell = next; f->stepped = now; f->waiting = 1u; steps++; out[0] = SAY_STEPS; out[1] = (U8)way; say(f, out, 2u); }
        }
    }
    qsort(late, late_count, sizeof *late, by_size); seconds = now - measured;
    printf("%u keepers, %.0f s: %.0f steps/s, down %.0f bytes/s each (%.1f Mbit/s in all), %.1f messages/s each, %llu refused steps, %u lost\n", count, seconds, (double)(steps - steps_before) / seconds, (double)(bytes_in - bytes_before) / seconds / count, (double)(bytes_in - bytes_before) * 8e-6 / seconds, (double)(frames - frames_before) / seconds / count, (unsigned long long)refused, lost);
    if (late_count) printf("own step back after: median %.0f ms, 95%% %.0f ms, 99%% %.0f ms, worst %.0f ms\n", 1e3 * late[late_count / 2u], 1e3 * late[late_count * 95u / 100u], 1e3 * late[late_count * 99u / 100u], 1e3 * late[late_count - 1u]);
    return 0;
}
