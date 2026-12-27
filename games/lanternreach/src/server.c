/* server.c - a world on a port: UDP for native clients, WebSocket for browsers, and the web
   page itself over HTTP on the same number. One thread runs the world and the sockets; a
   second one only writes save files. Linux.

   lanternreach-server [--port 7777] [--players 1000] [--save world.marshal] [--rules rules.marshal]
                       [--web build/web] [--origin https://example.org] [--local]
                       [--travellers 8]     people the game itself plays while anybody is there; 0 for none, 32 at most

   Put a TLS proxy in front of the TCP port for browsers. UDP packets are not encrypted. */
#define _GNU_SOURCE
#define MARSHAL_STREAM_IMPLEMENTATION
#include "sim.c"
#include "hall.c"
#include "travellers.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <signal.h>
#include <sys/epoll.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <strings.h>

#define CONNS          2600u
#define REQUEST_MAX    4096u
#define BACKLOG_MAX    65536u           /* a browser this far behind misses updates instead */
#define OUT_MAX        (BACKLOG_MAX + 8192u)    /* and nothing ever waits in a longer line than this */
#define PONG_BACKLOG   4096u            /* who does not read gets no answers to pings */
#define READS_AT_ONCE  8u               /* then it is somebody else's turn; epoll says again that there is more */
#define PER_ADDRESS    12u              /* guests from one IPv4 address */

enum { CONN_FREE, CONN_REQUEST, CONN_REPLY, CONN_PLAYER };
typedef struct {
    int fd; U32 state, held, out_from, out_size, out_capacity, guest, address;
    double since;
    F32 tokens;
    const U8 *page; U32 page_size, page_from;
    U8 *out;
    U8 in[REQUEST_MAX];
} Conn;
typedef struct { struct sockaddr_in from; U32 used; F32 tokens; } Peer;      /* one for each guest slot that came over UDP */
typedef struct { char path[96], etag[24]; const char *type; U8 *bytes; U32 size; } Page;

static Hall hall;
static Conn *conns;
static Peer *peers;
static S32 *peer_index; static U32 peer_index_size;         /* address to guest + 1 */
static U32 *guest_conn;                                     /* conn + 1 for guests over WebSocket */
static Page pages[24]; static U32 page_count;
static char origin[128];
static int epoll_fd, udp_fd, tcp_fd;
static volatile sig_atomic_t quitting;
static U64 bytes_out, bytes_in, packets_in, skipped;

static struct { pthread_t thread; pthread_mutex_t lock; pthread_cond_t wake; Hero *heroes; U32 count, busy, stop; WorldSave save; char path[256]; int failed; } saver;

static double now_seconds(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
static void on_signal(int s) { (void)s; quitting = 1; }

/* ---- saving ---- */
static void *saver_run(void *unused)
{
    (void)unused;
    pthread_mutex_lock(&saver.lock);
    for (;;)
    {
        while (!saver.busy && !saver.stop) pthread_cond_wait(&saver.wake, &saver.lock);
        if (saver.busy)
        {
            int ok;
            pthread_mutex_unlock(&saver.lock);
            ok = store_write(saver.path, saver.heroes, saver.count, &saver.save);
            if (!ok) fprintf(stderr, "could not write %s: %s\n", saver.path, strerror(errno));
            pthread_mutex_lock(&saver.lock);
            saver.busy = 0; saver.failed = !ok;
        }
        else break;
    }
    pthread_mutex_unlock(&saver.lock);
    return NULL;
}
static void save_begin(void)
{
    if (!saver.path[0]) return;
    pthread_mutex_lock(&saver.lock);
    if (!saver.busy)
    {
        hall_collect(&hall);
        memcpy(saver.heroes, hall.heroes, sizeof(Hero) * hall.hero_count);
        saver.count = hall.hero_count; saver.save = hall.save; saver.busy = 1;
        pthread_cond_signal(&saver.wake);
    }
    pthread_mutex_unlock(&saver.lock);
}

/* ---- UDP ---- */
static U32 peer_slot(const struct sockaddr_in *a)
{
    U32 at = hash2(a->sin_addr.s_addr, a->sin_port), k;
    for (k = 0; k < peer_index_size; k++, at++)
    {
        S32 v = peer_index[at % peer_index_size];
        if (!v) break;
        if (v > 0 && peers[v - 1].from.sin_addr.s_addr == a->sin_addr.s_addr && peers[v - 1].from.sin_port == a->sin_port) break;
    }
    return at % peer_index_size;
}
static void peer_index_build(void)
{   /* after somebody left: rare enough to do it all again */
    U32 i;
    memset(peer_index, 0, sizeof *peer_index * peer_index_size);
    for (i = 0; i < hall.guest_limit; i++) if (peers[i].used) peer_index[peer_slot(&peers[i].from)] = (S32)i + 1;
}
static U32 guests_from(U32 address)
{
    U32 i, n = 0;
    for (i = 0; i < hall.guest_limit; i++) n += (peers[i].used && peers[i].from.sin_addr.s_addr == address) || (guest_conn[i] && conns[guest_conn[i] - 1u].address == address);
    return n;
}
static void udp_flush(U32 guest)
{
    U8 bytes[MS_DATAGRAM]; U32 n;
    while ((n = hall_pop(&hall, guest, bytes, sizeof bytes)) != 0) { sendto(udp_fd, bytes, n, 0, (struct sockaddr *)&peers[guest].from, sizeof peers[guest].from); bytes_out += n + 28u; }
}
static void udp_read(double now)
{
    U8 bytes[MS_DATAGRAM + 1u];
    U32 budget = 20000;
    while (budget--)
    {
        struct sockaddr_in from; socklen_t size = sizeof from;
        ssize_t n = recvfrom(udp_fd, bytes, sizeof bytes, 0, (struct sockaddr *)&from, &size);
        U32 slot; S32 guest;
        if (n < 0) { if (errno == EINTR) continue; break; }
        if (n < (ssize_t)MS_HEADER_BYTES || n > (ssize_t)MS_DATAGRAM) continue;
        bytes_in += (U64)n + 28u; packets_in++;
        slot = peer_slot(&from); guest = peer_index[slot] - 1;
        if (guest < 0)
        {   /* only a proper greeting opens a door, and only so many for each address */
            U32 magic, schema, kind;
            memcpy(&magic, bytes, 4); memcpy(&schema, bytes + 4, 4); memcpy(&kind, bytes + 8, 4);
            if (magic != MS_WIRE_MAGIC || schema != LR_SCHEMA || kind != MS_PKT_HELLO) continue;
            if (guests_from(from.sin_addr.s_addr) >= PER_ADDRESS && ntohl(from.sin_addr.s_addr) >> 24 != 127u) continue;
            guest = hall_open(&hall, now);
            if (guest < 0) continue;
            peers[guest].from = from; peers[guest].used = 1; peers[guest].tokens = 90;
            peer_index[slot] = guest + 1;
        }
        if (peers[guest].tokens < 1) continue;
        peers[guest].tokens -= 1;
        hall_receive(&hall, (U32)guest, bytes, (U32)n, now);
    }
}

/* ---- TCP ---- */
static void conn_drop(U32 index)
{
    Conn *c = &conns[index];
    if (c->state == CONN_FREE) return;
    if (c->state == CONN_PLAYER) { guest_conn[c->guest] = 0; hall_close(&hall, c->guest); }
    close(c->fd); free(c->out);
    c->out = NULL; c->state = CONN_FREE; c->fd = -1;
}
static int conn_flush(U32 index)
{
    Conn *c = &conns[index];
    struct epoll_event e;
    int waiting;
    while (c->out_size)
    {
        ssize_t n = send(c->fd, c->out + c->out_from, c->out_size, MSG_NOSIGNAL);
        if (n < 0) { if (errno == EINTR) continue; if (errno == EAGAIN) break; conn_drop(index); return 0; }
        c->out_from += (U32)n; c->out_size -= (U32)n;
    }
    if (!c->out_size) c->out_from = 0;
    while (!c->out_size && c->page && c->page_from < c->page_size)
    {
        ssize_t n = send(c->fd, c->page + c->page_from, c->page_size - c->page_from, MSG_NOSIGNAL);
        if (n < 0) { if (errno == EINTR) continue; if (errno == EAGAIN) break; conn_drop(index); return 0; }
        c->page_from += (U32)n;
    }
    waiting = c->out_size || (c->page && c->page_from < c->page_size);
    if (!waiting && c->state == CONN_REPLY) { shutdown(c->fd, SHUT_WR); conn_drop(index); return 0; }
    e.events = EPOLLIN | (waiting ? EPOLLOUT : 0); e.data.u32 = index + 2u;
    epoll_ctl(epoll_fd, EPOLL_CTL_MOD, c->fd, &e);
    return 1;
}
static int conn_put(U32 index, const void *bytes, U32 size)     /* all of it or nothing */
{
    Conn *c = &conns[index];
    if (size > OUT_MAX || c->out_size > OUT_MAX - size) return 0;
    if (c->out_from + c->out_size + size > c->out_capacity)
    {
        if (c->out_from) { memmove(c->out, c->out + c->out_from, c->out_size); c->out_from = 0; }
        if (c->out_size + size > c->out_capacity)
        {
            U32 want = maxu(8192u, (c->out_size + size) * 2u);
            U8 *grown = realloc(c->out, want);
            if (!grown) return 0;
            c->out = grown; c->out_capacity = want;
        }
    }
    memcpy(c->out + c->out_from + c->out_size, bytes, size); c->out_size += size;
    return 1;
}
static void ws_flush(U32 guest)
{   /* one binary message for each packet */
    U32 index = guest_conn[guest] - 1u, n;
    Conn *c = &conns[index];
    U8 bytes[MS_DATAGRAM + 4u];
    while ((n = hall_pop(&hall, guest, bytes + 4, MS_DATAGRAM)) != 0)
    {
        if (c->out_size > BACKLOG_MAX) { skipped++; continue; }
        if (n < 126u) { bytes[2] = 0x82; bytes[3] = (U8)n; conn_put(index, bytes + 2, n + 2u); }
        else { bytes[0] = 0x82; bytes[1] = 126; bytes[2] = (U8)(n >> 8); bytes[3] = (U8)n; conn_put(index, bytes, n + 4u); }
        bytes_out += n + 4u;
    }
    if (c->out_size) conn_flush(index);
}

static U32 people_online(void) { return hall.world->online - minu(hall.world->online, hall.world->helpers); }
static void reply(U32 index, const char *status, const char *more, const Page *page, int body)
{
    char head[600]; const char *text = page ? "" : status;
    int n = snprintf(head, sizeof head, "HTTP/1.1 %s\r\nContent-Length: %u\r\nContent-Type: %s\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\n%s\r\n%s",
                     status, page ? page->size : (U32)strlen(text), page ? page->type : "text/plain", more, body && !page ? text : "");
    conns[index].state = CONN_REPLY;
    conn_put(index, head, (U32)n);
    if (page && body) { conns[index].page = page->bytes; conns[index].page_size = page->size; conns[index].page_from = 0; }
    conn_flush(index);
}

static void sha1(const U8 *data, U32 size, U8 out[20])
{   /* only for the WebSocket handshake, where it is a magic word and not a secret */
    U32 h[5] = { 0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u }, block, i, blocks = (size + 9u + 63u) / 64u;
    U8 padded[192];
    memset(padded, 0, sizeof padded);
    memcpy(padded, data, size);
    padded[size] = 0x80;
    for (i = 0; i < 4u; i++) padded[blocks * 64u - 1u - i] = (U8)((size * 8u) >> (8u * i));
    for (block = 0; block < blocks; block++)
    {
        U32 w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (i = 0; i < 16u; i++) { const U8 *p = padded + block * 64u + i * 4u; w[i] = (U32)p[0] << 24 | (U32)p[1] << 16 | (U32)p[2] << 8 | p[3]; }
        for (; i < 80u; i++) { U32 x = w[i - 3u] ^ w[i - 8u] ^ w[i - 14u] ^ w[i - 16u]; w[i] = x << 1 | x >> 31; }
        for (i = 0; i < 80u; i++)
        {
            U32 f = i < 20u ? ((b & c) | (~b & d)) + 0x5A827999u : i < 40u ? (b ^ c ^ d) + 0x6ED9EBA1u : i < 60u ? ((b & c) | (b & d) | (c & d)) + 0x8F1BBCDCu : (b ^ c ^ d) + 0xCA62C1D6u;
            U32 t = (a << 5 | a >> 27) + f + e + w[i];
            e = d; d = c; c = b << 30 | b >> 2; b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    for (i = 0; i < 20u; i++) out[i] = (U8)(h[i / 4u] >> (24u - 8u * (i % 4u)));
}
static void base64(const U8 *in, U32 size, char *out)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    U32 i;
    for (i = 0; i < size; i += 3u)
    {
        U32 left = size - i, v = (U32)in[i] << 16 | (left > 1u ? (U32)in[i + 1u] << 8 : 0u) | (left > 2u ? in[i + 2u] : 0u);
        *out++ = digits[v >> 18]; *out++ = digits[v >> 12 & 63u]; *out++ = left > 1u ? digits[v >> 6 & 63u] : '='; *out++ = left > 2u ? digits[v & 63u] : '=';
    }
    *out = 0;
}

/* Copies the value of a header, without blanks around it. Empty when it is missing. */
static void header_get(const char *head, const char *name, char *out, U32 capacity)
{
    size_t length = strlen(name);
    const char *line = strstr(head, "\r\n");
    U32 n = 0;
    out[0] = 0;
    for (; line && line[2] && line[2] != '\r'; line = strstr(line + 2, "\r\n"))
        if (!strncasecmp(line + 2, name, length) && line[2 + length] == ':')
        {
            const char *v = line + 3 + length;
            while (*v == ' ') v++;
            while (*v && *v != '\r' && n + 1u < capacity) out[n++] = *v++;
            while (n && out[n - 1u] == ' ') n--;
            out[n] = 0;
            return;
        }
}

static void conn_request(U32 index, U32 size, double now)
{
    Conn *c = &conns[index];
    char head[REQUEST_MAX + 1u], path[96], value[200], host[160];
    const char *at = head;
    int is_head, is_get;
    U32 i;
    memcpy(head, c->in, size); head[size] = 0;
    is_get = !strncmp(head, "GET ", 4); is_head = !strncmp(head, "HEAD ", 5);
    if (!is_get && !is_head) { reply(index, "405 Method Not Allowed", "Allow: GET, HEAD\r\n", NULL, 1); return; }
    at += is_get ? 4 : 5;
    for (i = 0; at[i] && at[i] != ' ' && at[i] != '?' && i + 1u < sizeof path; i++) path[i] = at[i];
    path[i] = 0;
    header_get(head, "Upgrade", value, sizeof value);
    if (is_get && !strcasecmp(value, "websocket"))
    {
        char key[64], text[300], accept[40]; U8 joined[100], digest[20]; S32 guest; int one = 1; U32 used = size;
        header_get(head, "Origin", value, sizeof value); header_get(head, "Host", host, sizeof host);
        {   /* a page on another site must not play with somebody's browser */
            const char *bare = strstr(value, "://");
            int same = bare && !strcmp(bare + 3, host);
            if (!same && !(origin[0] && !strcmp(origin, value))) { reply(index, "403 Forbidden", "", NULL, 1); return; }
        }
        header_get(head, "Sec-WebSocket-Key", key, sizeof key);
        if (strlen(key) != 24u) { reply(index, "400 Bad Request", "", NULL, 1); return; }
        guest = hall_open(&hall, now);
        if (guest < 0) { reply(index, "503 Service Unavailable", "Retry-After: 5\r\n", NULL, 1); return; }
        memcpy(joined, key, 24); memcpy(joined + 24, "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", 36);
        sha1(joined, 60, digest); base64(digest, 20, accept);
        i = (U32)snprintf(text, sizeof text, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n", accept);
        setsockopt(c->fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
        c->state = CONN_PLAYER; c->guest = (U32)guest; c->tokens = 90; guest_conn[guest] = index + 1u;
        memmove(c->in, c->in + used, c->held - used); c->held -= used;
        conn_put(index, text, i); conn_flush(index);
        return;
    }
    if (!strcmp(path, "/health"))
    {
        static Page health; static char text[200];
        health.size = (U32)snprintf(text, sizeof text, "{\"online\":%u,\"guests\":%u,\"tick\":%u}\n", people_online(), hall.guest_count, hall.world->tick);
        health.bytes = (U8 *)text; health.type = "application/json";
        reply(index, "200 OK", "Cache-Control: no-store\r\n", &health, is_get);
        return;
    }
    if (!strcmp(path, "/")) strcpy(path, "/index.html");
    for (i = 0; i < page_count; i++) if (!strcmp(pages[i].path, path))
    {
        char more[200];
        header_get(head, "If-None-Match", value, sizeof value);
        snprintf(more, sizeof more, "ETag: %s\r\nCache-Control: no-cache\r\n", pages[i].etag);
        if (!strcmp(value, pages[i].etag)) reply(index, "304 Not Modified", more, NULL, 0); else reply(index, "200 OK", more, &pages[i], is_get);
        return;
    }
    reply(index, "404 Not Found", "", NULL, 1);
}

static int conn_frames(U32 index, double now)
{   /* returns 0 when the connection is gone */
    Conn *c = &conns[index];
    U32 at = 0;
    while (c->held - at >= 6u)
    {
        U8 *f = c->in + at, *mask, *data;
        U32 op = f[0] & 15u, length = f[1] & 127u, head = 2, i;
        if (!(f[1] & 128u) || !(f[0] & 128u) || length == 127u) { conn_drop(index); return 0; }
        if (length == 126u) { length = (U32)f[2] << 8 | f[3]; head = 4; }
        if (length > MS_DATAGRAM) { conn_drop(index); return 0; }
        if (c->held - at < head + 4u + length) break;
        mask = f + head; data = mask + 4;
        for (i = 0; i < length; i++) data[i] ^= mask[i & 3u];
        if (op == 8u) { conn_drop(index); return 0; }
        if (c->tokens < 1) { at += head + 4u + length; continue; }      /* too much talk of any kind is not heard */
        c->tokens -= 1;
        if (op == 9u && length < 126u && c->out_size < PONG_BACKLOG) { U8 pong[2u + 125u]; pong[0] = 0x8a; pong[1] = (U8)length; memcpy(pong + 2, data, length); conn_put(index, pong, 2u + length); }
        if (op == 2u) { packets_in++; bytes_in += length + 6u; hall_receive(&hall, c->guest, data, length, now); }
        at += head + 4u + length;
    }
    memmove(c->in, c->in + at, c->held - at); c->held -= at;
    return 1;
}
static void conn_read(U32 index, double now)
{
    Conn *c = &conns[index]; U32 round;
    for (round = 0; round < READS_AT_ONCE; round++)
    {
        ssize_t n;
        if (c->held == REQUEST_MAX) { conn_drop(index); return; }
        n = recv(c->fd, c->in + c->held, REQUEST_MAX - c->held, 0);
        if (n == 0) { conn_drop(index); return; }
        if (n < 0) { if (errno == EINTR) continue; if (errno != EAGAIN) conn_drop(index); return; }
        if (c->state == CONN_REPLY) continue;       /* whatever else it says */
        c->held += (U32)n;
        if (c->state == CONN_REQUEST)
        {
            U8 *end = memmem(c->in, c->held, "\r\n\r\n", 4);
            if (!end) continue;
            conn_request(index, (U32)(end - c->in) + 4u, now);
            if (c->state != CONN_PLAYER) return;
        }
        if (c->state == CONN_PLAYER && !conn_frames(index, now)) return;
    }
}
static void tcp_accept(double now)
{
    for (;;)
    {
        struct sockaddr_in from; socklen_t size = sizeof from; struct epoll_event e;
        int fd = accept4(tcp_fd, (struct sockaddr *)&from, &size, SOCK_NONBLOCK | SOCK_CLOEXEC);
        U32 i;
        if (fd < 0) return;
        for (i = 0; i < CONNS; i++) if (conns[i].state == CONN_FREE) break;
        if (i == CONNS) { close(fd); continue; }
        conns[i].fd = fd; conns[i].state = CONN_REQUEST; conns[i].held = conns[i].out_from = conns[i].out_size = conns[i].out_capacity = 0; conns[i].out = NULL; conns[i].page = NULL;
        conns[i].since = now; conns[i].address = from.sin_addr.s_addr; conns[i].guest = 0;
        e.events = EPOLLIN; e.data.u32 = i + 2u;
        epoll_ctl(epoll_fd, EPOLL_CTL_ADD, fd, &e);
    }
}

/* ---- once a second ---- */
static void sweep(double now)
{
    U32 i; int gone = 0;
    for (i = 0; i < hall.guest_limit; i++)
    {
        if (!hall.guests[i].memory || !hall_is_over(&hall, i, now)) continue;
        if (guest_conn[i]) conn_drop(guest_conn[i] - 1u);
        else { hall_close(&hall, i); peers[i].used = 0; gone = 1; }
    }
    if (gone) peer_index_build();
    for (i = 0; i < CONNS; i++) if ((conns[i].state == CONN_REQUEST && now - conns[i].since > 10) || (conns[i].state == CONN_REPLY && now - conns[i].since > 120)) conn_drop(i);
}

static void pages_load(const char *dir)
{
    static const struct { const char *name, *type; } known[] = {
        { "/index.html", "text/html; charset=utf-8" }, { "/lanternreach.js", "text/javascript" }, { "/lanternreach.wasm", "application/wasm" }, { "/lanternreach.data", "application/octet-stream" },
        { "/icon.png", "image/png" }, { "/manifest.json", "application/manifest+json" },
    };
    U32 i;
    for (i = 0; i < COUNT_OF(known); i++)
    {
        char path[512]; FILE *f; struct stat s; Page *p = &pages[page_count];
        snprintf(path, sizeof path, "%s%s", dir, known[i].name);
        f = fopen(path, "rb");
        if (!f) continue;
        if (!fstat(fileno(f), &s) && s.st_size > 0 && (p->bytes = malloc((size_t)s.st_size)) && fread(p->bytes, 1, (size_t)s.st_size, f) == (size_t)s.st_size)
        {
            U32 k, h = 2166136261u;
            p->size = (U32)s.st_size; p->type = known[i].type; strcpy(p->path, known[i].name);
            for (k = 0; k < p->size; k++) h = (h ^ p->bytes[k]) * 16777619u;
            snprintf(p->etag, sizeof p->etag, "\"%08x%x\"", h, p->size);
            page_count++;
        }
        fclose(f);
    }
}

static int fail(const char *what) { fprintf(stderr, "%s: %s\n", what, strerror(errno)); return 1; }

int main(int argc, char **argv)
{
    U32 port = LR_PORT, players = 500, wanderers = 8, i, one = 1; int local = 0, k;
    const char *save = "world.marshal", *rules = "rules.marshal", *web = "build/web";
    struct sockaddr_in address; struct epoll_event e, events[256];
    double due, second, worst = 0, busy = 0, report; U64 random = 0; time_t rules_seen = 0;
    int buffer = 4 << 20;

    for (k = 1; k < argc; k++)
    {
        const char *v = k + 1 < argc ? argv[k + 1] : NULL;
        if (!strcmp(argv[k], "--local")) local = 1;
        else if (!v) { fprintf(stderr, "%s needs a value\n", argv[k]); return 2; }
        else if (!strcmp(argv[k], "--port")) port = (U32)atoi(argv[++k]);
        else if (!strcmp(argv[k], "--players")) players = (U32)clampf((F32)atoi(argv[++k]), 1, PLAYER_MAX);
        else if (!strcmp(argv[k], "--travellers")) wanderers = (U32)clampf((F32)atoi(argv[++k]), 0, TRAVELLER_MAX);
        else if (!strcmp(argv[k], "--save")) save = argv[++k];
        else if (!strcmp(argv[k], "--rules")) rules = argv[++k];
        else if (!strcmp(argv[k], "--web")) web = argv[++k];
        else if (!strcmp(argv[k], "--origin")) snprintf(origin, sizeof origin, "%s", argv[++k]);
        else { fprintf(stderr, "unknown option %s; see the top of src/server.c\n", argv[k]); return 2; }
    }
    if (getrandom(&random, sizeof random, 0) != sizeof random) return fail("random");
    if (!hall_init(&hall, players, 200000, random, save)) { fprintf(stderr, "not enough memory for %u players\n", players); return 1; }
    { struct stat s; if (hall.unread && !stat(save, &s)) { fprintf(stderr, "%s is damaged and so is its .prev; move them away to start a new world\n", save); return 1; } }
    conns = calloc(CONNS, sizeof *conns); peers = calloc(hall.guest_limit, sizeof *peers); guest_conn = calloc(hall.guest_limit, sizeof *guest_conn);
    peer_index_size = hall.guest_limit * 2u + 1u; peer_index = calloc(peer_index_size, sizeof *peer_index);
    saver.heroes = malloc(sizeof(Hero) * hall.hero_limit);
    if (!conns || !peers || !guest_conn || !peer_index || !saver.heroes) return fail("memory");
    pages_load(web);
    snprintf(saver.path, sizeof saver.path, "%s", save);
    pthread_mutex_init(&saver.lock, NULL); pthread_cond_init(&saver.wake, NULL);
    if (pthread_create(&saver.thread, NULL, saver_run, NULL)) return fail("thread");

    signal(SIGINT, on_signal); signal(SIGTERM, on_signal); signal(SIGPIPE, SIG_IGN);
    memset(&address, 0, sizeof address); address.sin_family = AF_INET; address.sin_port = htons((U16)port); address.sin_addr.s_addr = htonl(local ? INADDR_LOOPBACK : INADDR_ANY);
    udp_fd = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0); tcp_fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0); epoll_fd = epoll_create1(EPOLL_CLOEXEC);
    setsockopt(tcp_fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one); setsockopt(udp_fd, SOL_SOCKET, SO_RCVBUF, &buffer, sizeof buffer); setsockopt(udp_fd, SOL_SOCKET, SO_SNDBUF, &buffer, sizeof buffer);
    if (bind(udp_fd, (struct sockaddr *)&address, sizeof address) || bind(tcp_fd, (struct sockaddr *)&address, sizeof address) || listen(tcp_fd, 512)) return fail("port");
    e.events = EPOLLIN; e.data.u32 = 0; epoll_ctl(epoll_fd, EPOLL_CTL_ADD, udp_fd, &e); e.data.u32 = 1; epoll_ctl(epoll_fd, EPOLL_CTL_ADD, tcp_fd, &e);
    printf("Lanternreach on port %u for %u players, %u characters known, %u web files\n", port, players, hall.hero_count, page_count); fflush(stdout);

    due = second = report = now_seconds(); hall.save_due = due + HALL_SAVE_SECONDS;
    while (!quitting)
    {
        double now = now_seconds(), start;
        int wait = (int)((due - now) * 1000), n;
        n = epoll_wait(epoll_fd, events, COUNT_OF(events), wait < 0 ? 0 : wait);
        start = now = now_seconds();
        for (k = 0; k < n; k++)
        {
            U32 id = events[k].data.u32;
            if (id == 0) udp_read(now);
            else if (id == 1) tcp_accept(now);
            else
            {
                Conn *c = &conns[id - 2u];
                if (c->state == CONN_FREE) continue;
                if (events[k].events & (EPOLLHUP | EPOLLERR)) { conn_drop(id - 2u); continue; }
                if ((events[k].events & EPOLLOUT) && !conn_flush(id - 2u)) continue;
                if (events[k].events & EPOLLIN) conn_read(id - 2u, now);
            }
        }
        if (now < due) { busy += now_seconds() - start; continue; }
        due += 1.0 / TICK_HZ;
        if (now - due > 0.5) due = now;         /* fell behind: do not chase */
        travellers_tick(&hall, wanderers, now);
        hall_tick(&hall, now);
        for (i = 0; i < hall.guest_limit; i++)
        {
            if (!hall.guests[i].memory) continue;
            peers[i].tokens = minf(90, peers[i].tokens + 1.6f);
            if (guest_conn[i]) { conns[guest_conn[i] - 1u].tokens = minf(90, conns[guest_conn[i] - 1u].tokens + 1.6f); ws_flush(i); }
            else if (peers[i].used) udp_flush(i);
        }
        if (now >= second)
        {
            struct stat s;
            second = now + 1;
            sweep(now);
            if (!stat(rules, &s) ? s.st_mtime != rules_seen : !rules_seen)
            {   /* the rules file changed, or there is none yet */
                if (store_rules(rules, &hall.world->rules)) { if (!stat(rules, &s)) rules_seen = s.st_mtime; printf("rules read from %s\n", rules); fflush(stdout); }
            }
            if (now >= hall.save_due) { hall.save_due = now + HALL_SAVE_SECONDS; if (hall.changed || hall.world->online) save_begin(); }
        }
        now = now_seconds() - start; busy += now; if (now > worst) worst = now;
        if (start - report >= 60)
        {
            double t = start - report;
            printf("%u online, busy %.1f%%, longest tick %.1f ms, out %.1f KB/s, in %.1f KB/s, %.0f packets/s in, %llu skipped\n", people_online(), 100 * busy / t, worst * 1e3, (double)bytes_out / t / 1024, (double)bytes_in / t / 1024, (double)packets_in / t, (unsigned long long)skipped);
            fflush(stdout); report = start; busy = worst = 0; bytes_out = bytes_in = packets_in = 0;
        }
    }
    /* say goodbye properly: everybody's place is written down before we go */
    pthread_mutex_lock(&saver.lock); saver.stop = 1; pthread_cond_signal(&saver.wake); pthread_mutex_unlock(&saver.lock);
    pthread_join(saver.thread, NULL);
    for (i = 0; i < hall.guest_limit; i++) if (hall.guests[i].player) hall_leave(&hall, &hall.guests[i]);
    hall_collect(&hall);
    if (!store_write(save, hall.heroes, hall.hero_count, &hall.save)) return fail(save);
    printf("saved %u characters\n", hall.hero_count);
    return 0;
}
