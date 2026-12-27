/*
 * server.c - Tollmere's server: one C program, one thread, one port.
 *
 * It serves the page, holds the WebSockets and runs the mere (src/mere.h) ten times
 * a second. The shape follows Delve's gateway: plain HTTP/1.1 on loopback, TLS and
 * the public name in front (a Cloudflare Tunnel). A second thread only flushes the
 * journal to the disk.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/epoll.h>
#include <sys/random.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define MARSHAL_STREAM_IMPLEMENTATION
#include "marshal_stream.h"
#include "../src/mere.h"

#define HEAD_MAX     4096u      /* a request, or a browser's largest message, must fit */
#define OUT_MAX      262144u    /* a browser this far behind is let go */
#define NETWORKS     65536u     /* addresses remembered for the limits, a power of two */
#define FILES_MAX    8u

typedef struct Conn {
    int fd; U32 seat, next_free;
    U32 player, closing, body, wants_out;         /* player: the WebSocket is open. body: file being sent + 1 */
    U32 in_used, out_used, out_sent, body_sent;
    double seen; float says;                      /* token bucket for messages */
    U32 network;
    U8 *out; U32 out_size;
    U8 in[HEAD_MAX];
} Conn;
typedef struct Network { U8 address[16]; U32 used, players; float joins, requests; double at; } Network;
typedef struct File { char name[64]; const char *type; U8 *data; U32 size; char etag[24]; } File;

static struct { U32 port, tides, max_per_ip, bridge_step, account_slots, trust_cf; const char *origin, *frame, *web, *journal, *bind; } options;
static Mere mere;
static Conn **conns; static U32 conns_max, conns_used, conn_free;
static U32 *seat_conn;                            /* seat -> conn, or SEAT_NONE */
static Network *networks;
static File files[FILES_MAX]; static U32 file_count;
static int epoll_fd, listen_fd;
static volatile sig_atomic_t quitting;
static U64 bytes_out, messages_in, joins_total, dropped_slow;
static double tick_worst, tick_sum; static U32 tick_count;

static void on_signal(int n) { (void)n; quitting = 1; }
static double now_get(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec; }
static void fail(const char *format, ...) { va_list a; va_start(a, format); fputs("tollmere: ", stderr); vfprintf(stderr, format, a); fputc('\n', stderr); va_end(a); exit(1); }

/* ---- the journal: what must survive ----
   Records are appended: [U16 size][U8 kind][body][U32 checksum]. A later account record
   replaces an earlier one. At the start everything is read back and written out once,
   shorter. A torn last record, after a power cut, ends the reading. */
static struct { FILE *file; pthread_t thread; pthread_mutex_t lock; pthread_cond_t wake; int fd, dirty, stop; U64 records, failures; } journal;

static U32 checksum(const U8 *p, U32 n) { U32 h = 2166136261u, i; for (i = 0u; i < n; i++) h = (h ^ p[i]) * 16777619u; return h; }
static void journal_write(FILE *f, U32 kind, const void *body, U32 size)
{
    U8 r[PUZZLE_MOVES + 128u]; Bytes b = bytes_make(r, sizeof r);
    put_n(&b, size, 2u); put_n(&b, kind, 1u); put_bytes(&b, (const U8 *)body, size); put_n(&b, checksum(r, b.used), 4u);
    if (!b.ok || fwrite(r, 1u, b.used, f) != b.used) journal.failures++;
    journal.records++;
}
static void account_write(FILE *f, const Account *a)
{
    U8 r[40]; Bytes b = bytes_make(r, sizeof r); U32 i;
    for (i = 0u; i < 2u; i++) { put_n(&b, (U32)a->token[i], 4u); put_n(&b, (U32)(a->token[i] >> 32), 4u); }
    put_n(&b, a->seed, 4u); put_n(&b, a->solved, 4u); put_n(&b, a->helped, 4u); put_n(&b, a->cell, 2u);
    journal_write(f, 'A', r, b.used);
}
static void echo_write(FILE *f, U32 isle, U32 role, const Echo *e)
{
    U8 r[PUZZLE_MOVES + 64u]; Bytes b = bytes_make(r, sizeof r); const Account *a = e->account != SEAT_NONE ? &mere.account[e->account] : NULL; U32 i;
    put_n(&b, isle, 1u); put_n(&b, role, 1u); put_n(&b, e->id, 4u); put_n(&b, e->seed, 4u);
    for (i = 0u; i < 2u; i++) { U64 t = a != NULL ? a->token[i] : 0u; put_n(&b, (U32)t, 4u); put_n(&b, (U32)(t >> 32), 4u); }
    put_n(&b, e->uses, 4u); put_n(&b, e->count, 2u); put_bytes(&b, e->moves, e->count);
    journal_write(f, 'E', r, b.used);
}
static void mere_account_changed(const Account *a) { if (journal.file != NULL) account_write(journal.file, a); }
static void mere_echo_added(U32 isle, U32 role, const Echo *e) { if (journal.file != NULL) echo_write(journal.file, isle, role, e); }

static U64 get_token(Bytes *b) { U64 low = get_n(b, 4u); return low | (U64)get_n(b, 4u) << 32; }
static U32 journal_read(const char *path)
{
    FILE *f = fopen(path, "rb"); U8 r[65536u + 8u]; U32 records = 0u;
    if (f == NULL) { if (errno != ENOENT) fail("%s: %s", path, strerror(errno)); return 0u; }
    while (fread(r, 1u, 3u, f) == 3u)
    {
        U32 size = r[0] | (U32)r[1] << 8, kind = r[2]; Bytes b, c; U64 token[2]; U32 at;
        if (fread(r + 3, 1u, size + 4u, f) != size + 4u) { fprintf(stderr, "journal: the last record is torn and left out\n"); break; }
        c = bytes_make(r + 3u + size, 4u);
        if (get_n(&c, 4u) != checksum(r, size + 3u)) { fprintf(stderr, "journal: damaged after %u records, the rest is left out (see %s.prev)\n", records, path); break; }
        b = bytes_make(r + 3, size);
        if (kind == 'A')
        {
            U32 seed, solved, helped, cell; token[0] = get_token(&b); token[1] = get_token(&b);
            seed = get_n(&b, 4u); solved = get_n(&b, 4u); helped = get_n(&b, 4u); cell = get_n(&b, 2u);
            at = account_find(&mere, token); if (at == SEAT_NONE) at = account_add(&mere, token, seed);
            if (b.ok && at != SEAT_NONE) { account_solve(&mere, &mere.account[at], solved); mere.account[at].helped = helped; mere.account[at].cell = (U16)cell; }
        }
        else if (kind == 'E')
        {
            U32 isle = get_n(&b, 1u), role = get_n(&b, 1u), id = get_n(&b, 4u), seed = get_n(&b, 4u), uses, count; const U8 *moves;
            token[0] = get_token(&b); token[1] = get_token(&b); uses = get_n(&b, 4u); count = get_n(&b, 2u); moves = get_bytes(&b, count);
            at = token[0] || token[1] ? account_find(&mere, token) : SEAT_NONE;
            if (b.ok && isle < LEVEL_COUNT && role < 2u) echo_add(&mere, isle, role, id, seed, at, uses, moves, count);
        }
        records++;
    }
    fclose(f);
    return records;
}
static void *journal_thread(void *unused)
{
    (void)unused;
    pthread_mutex_lock(&journal.lock);
    while (!journal.stop)
    {
        while (!journal.dirty && !journal.stop) pthread_cond_wait(&journal.wake, &journal.lock);
        journal.dirty = 0;
        pthread_mutex_unlock(&journal.lock);
        fdatasync(journal.fd);
        pthread_mutex_lock(&journal.lock);
    }
    pthread_mutex_unlock(&journal.lock);
    return NULL;
}
static void journal_open(const char *path)
{
    char temporary[4096], previous[4096]; FILE *f; U32 i, r, k, records = journal_read(path);
    snprintf(temporary, sizeof temporary, "%s.tmp", path); snprintf(previous, sizeof previous, "%s.prev", path);
    f = fopen(temporary, "wb");
    if (f == NULL) fail("%s: %s", temporary, strerror(errno));
    fchmod(fileno(f), 0600);                                              /* it holds the keepers' tokens */
    for (i = 0u; i < mere.account_slots; i++) if (mere.account[i].token[0] || mere.account[i].token[1]) account_write(f, &mere.account[i]);
    for (i = 0u; i < LEVEL_COUNT; i++) for (r = 0u; r < 2u; r++)
    {
        U32 count = mere.echo_count[i][r], first = count > ECHO_POOL ? count - ECHO_POOL : 0u;
        for (k = first; k < count; k++) if (mere.echo[i][r][k % ECHO_POOL].id >= 2u * LEVEL_COUNT) echo_write(f, i, r, &mere.echo[i][r][k % ECHO_POOL]);
    }
    if (journal.failures || fflush(f) || fsync(fileno(f))) fail("%s could not be written", temporary);
    if (records && rename(path, previous)) fail("%s: %s", previous, strerror(errno));
    if (rename(temporary, path)) fail("%s: %s", path, strerror(errno));
    journal.file = f; journal.fd = fileno(f);
    pthread_mutex_init(&journal.lock, NULL); pthread_cond_init(&journal.wake, NULL);
    pthread_create(&journal.thread, NULL, journal_thread, NULL);
    printf("journal %s: %u keepers, %u isles woken\n", path, mere.account_count, mere.woken);
}
static void journal_flush(void)
{
    static U64 flushed;
    if (journal.file == NULL || flushed == journal.records) return;
    flushed = journal.records;
    if (fflush(journal.file)) journal.failures++;
    pthread_mutex_lock(&journal.lock); journal.dirty = 1; pthread_cond_signal(&journal.wake); pthread_mutex_unlock(&journal.lock);
}

/* ---- connections ---- */

static U32 network_find(const U8 address[16], double now)
{
    U32 h = checksum(address, 16u), i, oldest = SEAT_NONE; Network *n;
    for (i = 0u; i < 16u; i++)
    {
        U32 at = (h + i) & (NETWORKS - 1u);
        n = &networks[at];
        if (n->used && !memcmp(n->address, address, 16u))
        {
            float passed = (float)(now - n->at);
            n->at = now;
            n->joins += passed * 0.5f; if (n->joins > 12.0f) n->joins = 12.0f;
            n->requests += passed * 5.0f; if (n->requests > 60.0f) n->requests = 60.0f;
            return at;
        }
        if (!n->players && (oldest == SEAT_NONE || !n->used || (networks[oldest].used && n->at < networks[oldest].at))) oldest = at;
    }
    if (oldest == SEAT_NONE) return SEAT_NONE;
    n = &networks[oldest];
    memcpy(n->address, address, 16u); n->used = 1u; n->players = 0u; n->joins = 12.0f; n->requests = 60.0f; n->at = now;
    return oldest;
}

static void conn_watch(Conn *c, U32 index, int op)
{
    struct epoll_event e; e.events = EPOLLIN | (c->wants_out ? EPOLLOUT : 0u); e.data.u32 = index;
    epoll_ctl(epoll_fd, op, c->fd, &e);
}
static void conn_close(U32 index)
{
    Conn *c = conns[index];
    if (c->fd < 0) return;
    if (c->player) { U32 seat = c->seat; c->player = 0u; seat_conn[seat] = SEAT_NONE; mere_leave(&mere, seat); if (c->network != SEAT_NONE) networks[c->network].players--; }
    close(c->fd); c->fd = -1;
    free(c->out); c->out = NULL; c->out_size = 0u;
    c->next_free = conn_free; conn_free = index;
}
static void conn_flush(U32 index)
{
    Conn *c = conns[index];
    for (;;)
    {
        const U8 *from; U32 left; ssize_t n;
        if (c->out_sent < c->out_used) { from = c->out + c->out_sent; left = c->out_used - c->out_sent; }
        else if (c->body && c->body_sent < files[c->body - 1u].size) { from = files[c->body - 1u].data + c->body_sent; left = files[c->body - 1u].size - c->body_sent; }
        else break;
        n = send(c->fd, from, left, MSG_NOSIGNAL);
        if (n < 0)
        {
            if (errno == EINTR) continue;
            if (errno != EAGAIN && errno != EWOULDBLOCK) { c->closing = 2u; return; }
            if (!c->wants_out) { c->wants_out = 1u; conn_watch(c, index, EPOLL_CTL_MOD); }
            return;
        }
        bytes_out += (U64)n;
        if (c->out_sent < c->out_used) c->out_sent += (U32)n; else c->body_sent += (U32)n;
    }
    c->out_sent = c->out_used = 0u; c->body = 0u; c->body_sent = 0u;
    if (c->wants_out) { c->wants_out = 0u; conn_watch(c, index, EPOLL_CTL_MOD); }
    if (c->closing) c->closing = 2u;
}
static void conn_put(U32 index, const void *data, U32 size)
{
    Conn *c = conns[index];
    if (c->fd < 0 || c->closing) return;
    if (c->out_used + size > c->out_size)
    {
        U32 need = c->out_used + size, grown = c->out_size ? c->out_size : 512u; U8 *out;
        if (need > OUT_MAX) { dropped_slow++; c->closing = 2u; return; }
        while (grown < need) grown *= 2u;
        out = (U8 *)realloc(c->out, grown);
        if (out == NULL) { c->closing = 2u; return; }
        c->out = out; c->out_size = grown;
    }
    memcpy(c->out + c->out_used, data, size); c->out_used += size;
}
static void frame_put(U32 index, U32 opcode, const U8 *data, U32 size)
{
    U8 head[4]; U32 n = 2u;
    head[0] = (U8)(0x80u | opcode);
    if (size < 126u) head[1] = (U8)size; else { head[1] = 126u; head[2] = (U8)(size >> 8); head[3] = (U8)size; n = 4u; }
    conn_put(index, head, n); if (size) conn_put(index, data, size);
}
static void mere_send(U32 seat, const U8 *bytes, U32 size) { if (seat_conn[seat] != SEAT_NONE) frame_put(seat_conn[seat], 2u, bytes, size); }

/* ---- HTTP ---- */

static void sha1(const U8 *data, U32 size, U8 out[20])
{
    U32 h[5] = { 0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u, 0xc3d2e1f0u }, w[80], i, k, at, total = (size + 9u + 63u) / 64u * 64u; U8 block[256];
    memset(block, 0, sizeof block); memcpy(block, data, size); block[size] = 0x80u;
    for (i = 0u; i < 4u; i++) block[total - 1u - i] = (U8)((size * 8u) >> (8u * i));
    for (at = 0u; at < total; at += 64u)
    {
        U32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], t, f;
        for (i = 0u; i < 16u; i++) w[i] = (U32)block[at+i*4u] << 24 | (U32)block[at+i*4u+1u] << 16 | (U32)block[at+i*4u+2u] << 8 | block[at+i*4u+3u];
        for (; i < 80u; i++) { t = w[i-3u] ^ w[i-8u] ^ w[i-14u] ^ w[i-16u]; w[i] = t << 1 | t >> 31; }
        for (i = 0u; i < 80u; i++)
        {
            if (i < 20u) { f = (b & c) | (~b & d); k = 0x5a827999u; } else if (i < 40u) { f = b ^ c ^ d; k = 0x6ed9eba1u; }
            else if (i < 60u) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdcu; } else { f = b ^ c ^ d; k = 0xca62c1d6u; }
            t = (a << 5 | a >> 27) + f + e + k + w[i]; e = d; d = c; c = b << 30 | b >> 2; b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    for (i = 0u; i < 20u; i++) out[i] = (U8)(h[i / 4u] >> (24u - 8u * (i % 4u)));
}
static void base64(const U8 *in, U32 size, char *out)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; U32 i;
    for (i = 0u; i < size; i += 3u)
    {
        U32 v = (U32)in[i] << 16 | (i + 1u < size ? (U32)in[i+1u] << 8 : 0u) | (i + 2u < size ? in[i+2u] : 0u);
        *out++ = digits[v >> 18]; *out++ = digits[v >> 12 & 63u]; *out++ = i + 1u < size ? digits[v >> 6 & 63u] : '='; *out++ = i + 2u < size ? digits[v & 63u] : '=';
    }
    *out = 0;
}
/* The value of a header, cut at size; 0 if it is missing or too long. head ends with a zero. */
static int header_get(const char *head, const char *name, char *out, U32 size)
{
    const char *line = strstr(head, "\r\n"); size_t n = strlen(name), k;
    for (; line != NULL && line[2] && line[2] != '\r'; line = strstr(line + 2, "\r\n"))
        if (!strncasecmp(line + 2, name, n) && line[2 + n] == ':')
        {
            line += 3 + n; while (*line == ' ') line++;
            k = strcspn(line, "\r"); if (k >= size) return 0;
            memcpy(out, line, k); out[k] = 0; return 1;
        }
    return 0;
}
static void reply(U32 index, const char *status, const char *headers, const char *text)
{
    char head[768]; int n = snprintf(head, sizeof head, "HTTP/1.1 %s\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: %u\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\n%s\r\n%s", status, (U32)strlen(text), headers, text);
    conn_put(index, head, (U32)n); if (!conns[index]->closing) conns[index]->closing = 1u;
}
static int hex_token(const char *text, U64 token[2])
{
    U32 i, v; token[0] = token[1] = 0u;
    for (i = 0u; i < 32u; i++)
    {
        char c = text[i];
        if (c >= '0' && c <= '9') v = (U32)(c - '0'); else if (c >= 'a' && c <= 'f') v = (U32)(c - 'a') + 10u; else return 0;
        token[i / 16u] = token[i / 16u] << 4 | v;
    }
    return token[0] || token[1];
}

static void conn_join(U32 index, char *head, const char *path)
{
    Conn *c = conns[index]; char value[512], key[128], accept[32], answer[640], proto[32]; U8 digest[20]; U64 token[2] = { 0u, 0u }; U32 account = SEAT_NONE, seat, wanted = SEAT_NONE; const char *cookie; int n;
    const char *cookie_name = options.origin != NULL && !strncmp(options.origin, "https:", 6u) ? "__Host-tollmere" : "tollmere"; Network *net = c->network != SEAT_NONE ? &networks[c->network] : NULL;
    if (options.origin != NULL && (!header_get(head, "Origin", value, sizeof value) || strcmp(value, options.origin))) { reply(index, "403 Forbidden", "", "wrong origin"); return; }
    snprintf(proto, sizeof proto, "tollmere-%08x", WIRE_SCHEMA);
    if (!header_get(head, "Sec-WebSocket-Key", key, 64u) || !header_get(head, "Sec-WebSocket-Protocol", value, sizeof value) || strcmp(value, proto)) { reply(index, "426 Upgrade Required", "", "this page is from another version, reload it"); return; }
    if (net == NULL || net->joins < 1.0f || net->players >= options.max_per_ip) { reply(index, "429 Too Many Requests", "Retry-After: 5\r\n", "too many keepers from this address"); return; }
    net->joins -= 1.0f;
    if (header_get(head, "Cookie", value, sizeof value))
        for (cookie = value; cookie != NULL; cookie = strchr(cookie, ';'))
        {
            while (*cookie == ';' || *cookie == ' ') cookie++;
            if (!strncmp(cookie, cookie_name, strlen(cookie_name)) && cookie[strlen(cookie_name)] == '=' && strlen(cookie) >= strlen(cookie_name) + 33u && hex_token(cookie + strlen(cookie_name) + 1u, token)) break;
        }
    if (token[0] || token[1]) account = account_find(&mere, token);         /* only tokens given out here count */
    if (account == SEAT_NONE)
    {
        U32 seed;
        if (getrandom(token, sizeof token, 0) != (ssize_t)sizeof token || getrandom(&seed, sizeof seed, 0) != (ssize_t)sizeof seed) { reply(index, "503 Service Unavailable", "", "no randomness"); return; }
        account = account_add(&mere, token, seed | 1u);                      /* 0 is the old keeper */
    }
    if (account == SEAT_NONE) { reply(index, "503 Service Unavailable", "Retry-After: 60\r\n", "the mere knows too many keepers"); return; }
    if ((cookie = strstr(path, "?tide=")) != NULL) wanted = (U32)strtoul(cookie + 6, NULL, 10);
    if (mere.keepers >= mere.tides * TIDE_KEEPERS) { reply(index, "503 Service Unavailable", "Retry-After: 15\r\n", "every tide is full"); return; }
    strcat(key, "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"); sha1((const U8 *)key, (U32)strlen(key), digest); base64(digest, 20u, accept);
    n = snprintf(answer, sizeof answer, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\nSec-WebSocket-Protocol: %s\r\nSet-Cookie: %s=%016llx%016llx; Path=/; Max-Age=34560000; HttpOnly; SameSite=Lax%s\r\n\r\n",
                 accept, proto, cookie_name, (unsigned long long)token[0], (unsigned long long)token[1], cookie_name[0] == '_' ? "; Secure" : "");
    conn_put(index, answer, (U32)n);
    seat = mere_seat_choose(&mere, wanted);
    if (seat == SEAT_NONE) { c->closing = 2u; return; }
    seat_conn[seat] = index; c->seat = seat;                                 /* first, because the welcome is sent inside */
    c->player = 1u; joins_total++; net->players++;
    mere_join(&mere, account, seat);
}

static void health(U32 index)
{
    char text[512]; Conn *c = conns[index];
    snprintf(text, sizeof text, "{\"schema\":\"tollmere-%08x\",\"keepers\":%u,\"limit\":%u,\"tides\":%u,\"woken\":%u,\"chorus\":%u,\"known\":%u,\"tick_ms_mean\":%.3f,\"tick_ms_worst\":%.3f,\"bytes_out\":%llu,\"messages_in\":%llu,\"joins\":%llu,\"slow_dropped\":%llu,\"solves_checked\":%u,\"persistent\":%s,\"journal_failures\":%llu,\"ip_full\":%s}\n",
             WIRE_SCHEMA, mere.keepers, mere.tides * TIDE_KEEPERS, mere.tides, mere.woken, mere.chorus, mere.account_count, tick_count ? 1e3 * tick_sum / tick_count : 0.0, 1e3 * tick_worst,
             (unsigned long long)bytes_out, (unsigned long long)messages_in, (unsigned long long)joins_total, (unsigned long long)dropped_slow, mere.solves_checked, journal.file != NULL ? "true" : "false", (unsigned long long)journal.failures,
             c->network != SEAT_NONE && networks[c->network].players >= options.max_per_ip ? "true" : "false");
    reply(index, "200 OK", "Cache-Control: no-store\r\n", text);
}

static void request(U32 index, char *head, double now)
{
    Conn *c = conns[index]; char path[256], value[128], out[768]; U32 i; const char *end; int n;
    if (options.trust_cf && header_get(head, "CF-Connecting-IP", value, sizeof value))
    {
        U8 address[16]; memset(address, 0, sizeof address);
        if (inet_pton(AF_INET, value, address + 12) != 1) { memset(address, 0, sizeof address); if (inet_pton(AF_INET6, value, address) == 1) memset(address + 8, 0, 8u); }     /* an IPv6 /64 is one home */
        c->network = network_find(address, now);
    }
    if (strncmp(head, "GET /", 5u) || (end = strchr(head + 4, ' ')) == NULL || (size_t)(end - head - 4) >= sizeof path) { reply(index, "400 Bad Request", "", "only GET"); return; }
    memcpy(path, head + 4, (size_t)(end - head - 4)); path[end - head - 4] = 0;
    if (!strncmp(path, "/play/tollmere/tide", 19u)) { conn_join(index, head, path); return; }
    if (c->network == SEAT_NONE || networks[c->network].requests < 1.0f) { reply(index, "429 Too Many Requests", "Retry-After: 5\r\n", "slower, please"); return; }
    networks[c->network].requests -= 1.0f;
    if (!strcmp(path, "/healthz")) { health(index); return; }
    path[strcspn(path, "?")] = 0;
    if (!strcmp(path, "/")) strcpy(path, "/index.html");
    for (i = 0u; i < file_count; i++) if (!strcmp(path + 1, files[i].name)) break;
    if (i == file_count) { reply(index, "404 Not Found", "", "nothing here"); return; }
    if (header_get(head, "If-None-Match", value, sizeof value) && strstr(value, files[i].etag) != NULL)
    { n = snprintf(out, sizeof out, "HTTP/1.1 304 Not Modified\r\nETag: \"%s\"\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n", files[i].etag); conn_put(index, out, (U32)n); c->closing = c->closing ? c->closing : 1u; return; }
    n = snprintf(out, sizeof out, "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Encoding: gzip\r\nContent-Length: %u\r\nETag: \"%s\"\r\nCache-Control: no-cache\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: strict-origin-when-cross-origin\r\nContent-Security-Policy: frame-ancestors 'self'%s%s\r\nConnection: close\r\n\r\n",
                 files[i].type, files[i].size, files[i].etag, options.frame ? " " : "", options.frame ? options.frame : "");
    conn_put(index, out, (U32)n);
    c->body = i + 1u; c->body_sent = 0u; c->closing = c->closing ? c->closing : 1u;
}

/* Browser frames: always masked, never fragmented by ours, small. */
static void player_frames(U32 index, double now)
{
    Conn *c = conns[index]; U32 used = 0u;
    while (c->player && !c->closing)
    {
        U8 *p = c->in + used; U32 have = c->in_used - used, size, head = 2u, i, opcode;
        if (have < 2u) break;
        size = p[1] & 127u; opcode = p[0] & 15u;
        if (size == 126u) { if (have < 4u) break; size = (U32)p[2] << 8 | p[3]; head = 4u; }
        if (!(p[1] & 128u) || !(p[0] & 128u) || (p[0] & 0x70u) || size == 127u || size + head + 4u > HEAD_MAX) { c->closing = 2u; return; }
        if (have < head + 4u + size) break;
        for (i = 0u; i < size; i++) p[head + 4u + i] ^= p[head + (i & 3u)];
        c->says += (float)(now - c->seen) * 25.0f; if (c->says > 60.0f) c->says = 60.0f;
        c->seen = now; c->says -= 1.0f; messages_in++;
        if (opcode == 8u) { frame_put(index, 8u, p + head + 4u, size < 2u ? 0u : 2u); c->closing = c->closing ? c->closing : 1u; }
        else if (opcode == 9u) frame_put(index, 10u, p + head + 4u, size < 126u ? size : 0u);
        else if (opcode == 2u) { if (c->says < 0.0f || !mere_hear(&mere, c->seat, p + head + 4u, size)) { c->closing = 2u; return; } }
        else if (opcode != 10u) { c->closing = 2u; return; }
        used += head + 4u + size;
    }
    c->in_used -= used; memmove(c->in, c->in + used, c->in_used);
}

static void conn_read(U32 index, double now)
{
    Conn *c = conns[index];
    for (;;)
    {
        ssize_t n = recv(c->fd, c->in + c->in_used, HEAD_MAX - 1u - c->in_used, 0);
        if (n == 0) { c->closing = 2u; return; }
        if (n < 0) { if (errno == EINTR) continue; if (errno != EAGAIN && errno != EWOULDBLOCK) c->closing = 2u; return; }
        c->in_used += (U32)n;
        if (c->closing) { c->in_used = 0u; continue; }
        if (!c->player)
        {
            char *end; c->in[c->in_used] = 0;
            end = strstr((char *)c->in, "\r\n\r\n");
            if (end != NULL) { U32 used = (U32)(end + 4 - (char *)c->in); end[2] = 0; c->seen = now; request(index, (char *)c->in, now); c->in_used -= used; memmove(c->in, c->in + used, c->in_used); }
            else if (c->in_used >= HEAD_MAX - 1u) { reply(index, "431 Request Header Fields Too Large", "", ""); }
        }
        if (c->player) player_frames(index, now);
        if (c->closing == 2u) return;
    }
}

static void accept_all(double now)
{
    for (;;)
    {
        struct sockaddr_in from; socklen_t length = sizeof from; U32 index; Conn *c; int one = 1; U8 address[16];
        int fd = accept4(listen_fd, (struct sockaddr *)&from, &length, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd < 0) return;
        if (conn_free != SEAT_NONE) { index = conn_free; conn_free = conns[index]->next_free; }
        else if (conns_used < conns_max && (conns[conns_used] = (Conn *)malloc(sizeof **conns)) != NULL) index = conns_used++;
        else { close(fd); return; }
        c = conns[index]; memset(c, 0, offsetof(Conn, in));
        c->fd = fd; c->seat = SEAT_NONE; c->next_free = SEAT_NONE; c->seen = now; c->says = 60.0f;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
        memset(address, 0, sizeof address); memcpy(address + 12, &from.sin_addr, 4u); c->network = network_find(address, now);
        conn_watch(c, index, EPOLL_CTL_ADD);
    }
}

static void files_load(const char *directory)
{
    static const char *const names[][2] = { { "index.html", "text/html; charset=utf-8" }, { "index.js", "text/javascript" }, { "index.wasm", "application/wasm" }, { "index.data", "application/octet-stream" } }; U32 i;
    for (i = 0u; i < sizeof names / sizeof *names; i++)
    {
        char path[4096]; FILE *f; long size; File *t = &files[file_count];
        snprintf(path, sizeof path, "%s/%s.gz", directory, names[i][0]);
        if ((f = fopen(path, "rb")) == NULL) continue;
        fseek(f, 0, SEEK_END); size = ftell(f); rewind(f);
        t->data = (U8 *)malloc((size_t)size); t->size = (U32)size; t->type = names[i][1]; snprintf(t->name, sizeof t->name, "%s", names[i][0]);
        if (t->data == NULL || fread(t->data, 1u, (size_t)size, f) != (size_t)size) fail("%s could not be read", path);
        fclose(f);
        snprintf(t->etag, sizeof t->etag, "%08x%x", checksum(t->data, t->size), t->size); file_count++;
    }
    if (!file_count) fprintf(stderr, "no page in %s: only the WebSocket will answer\n", directory);
}

int main(int argc, char **argv)
{
    int i, one = 1; struct sockaddr_in at; struct epoll_event events[1024]; double next, now; struct rlimit limit; U32 k; struct sigaction action;
    options.port = 8788u; options.tides = 16u; options.max_per_ip = 6u; options.bridge_step = 3u; options.account_slots = 1u << 18; options.bind = "127.0.0.1"; options.web = "build/web";
    for (i = 1; i < argc; i++)
    {
        const char *o = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(o, "--trust-cf-ip")) { options.trust_cf = 1u; continue; }
        if (!strcmp(o, "--schema")) { printf("tollmere-%08x\n", WIRE_SCHEMA); return 0; }
        if (!strcmp(o, "--help") || v == NULL)
        {
            puts("tollmere-server [--port 8788] [--bind 127.0.0.1] [--web build/web] [--tides 16] (128 keepers each)\n"
                 "                [--journal FILE] (without it, nothing survives a restart)\n"
                 "                [--origin https://...] [--frame-ancestor https://...] [--trust-cf-ip]\n"
                 "                [--max-per-ip 6] [--bridge-step 3] (isles woken by everyone together, per bridge)");
            return strcmp(o, "--help") ? 1 : 0;
        }
        i++;
        if (!strcmp(o, "--port")) options.port = (U32)atoi(v); else if (!strcmp(o, "--bind")) options.bind = v; else if (!strcmp(o, "--web")) options.web = v;
        else if (!strcmp(o, "--tides")) options.tides = (U32)atoi(v); else if (!strcmp(o, "--journal")) options.journal = v; else if (!strcmp(o, "--origin")) options.origin = v;
        else if (!strcmp(o, "--frame-ancestor")) options.frame = v; else if (!strcmp(o, "--max-per-ip")) options.max_per_ip = (U32)atoi(v); else if (!strcmp(o, "--bridge-step")) options.bridge_step = (U32)atoi(v);
        else fail("unknown option %s", o);
    }
    if (options.tides < 1u || options.tides > 4096u || !options.bridge_step) fail("--tides 1..4096, --bridge-step 1 or more");
    getrlimit(RLIMIT_NOFILE, &limit); limit.rlim_cur = limit.rlim_max; setrlimit(RLIMIT_NOFILE, &limit);
    conns_max = (U32)limit.rlim_cur - 32u; if (conns_max > options.tides * TIDE_KEEPERS + 256u) conns_max = options.tides * TIDE_KEEPERS + 256u;
    conn_free = SEAT_NONE;
    conns = (Conn **)calloc(conns_max, sizeof *conns); networks = (Network *)calloc(NETWORKS, sizeof *networks); seat_conn = (U32 *)malloc(sizeof *seat_conn * options.tides * TIDE_KEEPERS);
    if (conns == NULL || networks == NULL || seat_conn == NULL || !mere_init(&mere, options.tides, options.account_slots, options.bridge_step)) fail("out of memory");
    for (k = 0u; k < options.tides * TIDE_KEEPERS; k++) seat_conn[k] = SEAT_NONE;
    files_load(options.web);
    if (options.journal != NULL) journal_open(options.journal);
    memset(&action, 0, sizeof action); action.sa_handler = on_signal; sigaction(SIGINT, &action, NULL); sigaction(SIGTERM, &action, NULL); signal(SIGPIPE, SIG_IGN);
    listen_fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0); setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    memset(&at, 0, sizeof at); at.sin_family = AF_INET; at.sin_port = htons((U16)options.port);
    if (inet_pton(AF_INET, options.bind, &at.sin_addr) != 1 || bind(listen_fd, (struct sockaddr *)&at, sizeof at) || listen(listen_fd, 4096)) fail("%s:%u: %s", options.bind, options.port, strerror(errno));
    epoll_fd = epoll_create1(EPOLL_CLOEXEC); events[0].events = EPOLLIN; events[0].data.u32 = SEAT_NONE; epoll_ctl(epoll_fd, EPOLL_CTL_ADD, listen_fd, &events[0]);
    printf("tollmere on http://%s:%u/, %u tides, room for %u keepers\n", options.bind, options.port, options.tides, conns_max > 256u ? conns_max - 256u : conns_max); fflush(stdout);

    next = now_get() + 1.0 / TICKS_PER_SECOND;
    while (!quitting)
    {
        int n, wait; double begun;
        now = now_get(); wait = next > now ? (int)((next - now) * 1000.0) + 1 : 0;
        n = epoll_wait(epoll_fd, events, 1024, wait); now = now_get();
        for (i = 0; i < n; i++)
        {
            U32 index = events[i].data.u32;
            if (index == SEAT_NONE) { accept_all(now); continue; }
            if (conns[index]->fd < 0) continue;
            if (events[i].events & (EPOLLIN | EPOLLHUP | EPOLLERR)) conn_read(index, now);
            /* Answers to a request leave at once; a player's wait for the tick, all in one packet. */
            if (conns[index]->closing != 2u && ((events[i].events & EPOLLOUT) || (conns[index]->out_used && (!conns[index]->player || conns[index]->closing)))) conn_flush(index);
            if (conns[index]->closing == 2u) conn_close(index);
        }
        if (now < next) continue;
        begun = now_get();
        mere_tick(&mere);
        for (k = 0u; k < conns_used; k++)
        {
            Conn *c = conns[k];
            if (c->fd < 0) continue;
            if (c->out_used && !c->wants_out && c->closing != 2u) conn_flush(k);
            if (c->closing == 2u || now - c->seen > (c->player ? 60.0 : 15.0)) conn_close(k);       /* the page says something at least every 20 s */
        }
        if (mere.tick % (2u * TICKS_PER_SECOND) == 0u) journal_flush();
        now = now_get(); tick_sum += now - begun; tick_count++; if (now - begun > tick_worst) tick_worst = now - begun;
        next += 1.0 / TICKS_PER_SECOND; if (next < now) next = now;                                     /* late: do not try to catch up */
    }
    for (k = 0u; k < conns_used; k++) if (conns[k]->fd >= 0) { if (conns[k]->player) { static const U8 going[2] = { 3u, 233u }; frame_put(k, 8u, going, 2u); conn_flush(k); } conn_close(k); }
    if (journal.file != NULL)
    {
        fflush(journal.file); pthread_mutex_lock(&journal.lock); journal.stop = 1; pthread_cond_signal(&journal.wake); pthread_mutex_unlock(&journal.lock);
        pthread_join(journal.thread, NULL); fsync(journal.fd); fclose(journal.file);
    }
    puts("the mere is still");
    return 0;
}
