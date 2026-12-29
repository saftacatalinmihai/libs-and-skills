/*
 * marshal_server.h - One port for a game: the web page, browser players and desktop players
 *
 * HTTP and WebSocket over TCP, and marshal_stream packets over UDP, on the same port number
 * and in one thread. Players look the same whichever way they came: a small guest number,
 * packets in, packets out. Linux (epoll), IPv4.
 *
 * Usage:
 *   In ONE C/C++ translation unit, with -D_POSIX_C_SOURCE=200809L or a gnu dialect:
 *       #define MARSHAL_STREAM_IMPLEMENTATION
 *       #define MARSHAL_SERVER_IMPLEMENTATION
 *       #include "marshal_server.h"
 *
 *   for (;;)
 *   {
 *       MsServerEvent e;
 *       ms_server_wait(server, seconds_until_next_tick);
 *       while (ms_server_next(server, now, &e))
 *           if (e.kind == MS_SERVER_PACKET)
 *               ms_session_packet_receive(session, &e.address, e.bytes, e.length, now);
 *       if (!tick_is_due) continue;
 *       ... simulate, ms_session_host_publish ...
 *       while (ms_session_packet_pop(session, &to, packet, sizeof packet, &length))
 *           ms_session_send_account(session, length, ms_server_send_to(server, &to, packet, length));
 *   }
 *   examples/together_server.c is a whole one. marshal_client.h is the other end.
 *
 * Like the rest of the library it stores no function pointers: events are pulled. Every
 * MS_SERVER_OPEN is followed by exactly one MS_SERVER_CLOSE for the same guest, whoever ended it.
 *
 * On the open internet: put a TLS proxy in front of the TCP port and let it pass the Host
 * header on (or set origin). UDP is neither encrypted nor authenticated, and a sender's
 * address can be forged; switch it off with config.udp = 0 if browsers are all you need.
 */
#ifndef MARSHAL_SERVER_H
#define MARSHAL_SERVER_H

#include "marshal_stream.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MsServerConfig {
    MsU16       port;                /* 0: any free one, see ms_server_port */
    int         loopback_only;       /* default 0. 1 when a proxy on this machine is the only way in */
    int         udp;                 /* default 1 */
    MsU32       schema_id;           /* UDP senders with another schema are ignored */
    MsU32       guest_limit;         /* players at once, default 64 */
    MsU32       guests_per_address;  /* default 12, 0: no limit. IPv4 loopback (127.0.0.0/8) is never limited */
    MsF32       packets_per_second;  /* what one guest may send, default 120, with bursts of twice that */
    MsF32       silence_seconds;     /* a guest that sends nothing for this long is closed, default 8 */
    const char *web_dir;             /* default NULL. Its files are read into memory once, at the start */
    const char *origin;              /* default NULL. "https://example.org": pages from here may connect too */
    const char *address_header;      /* default NULL. "CF-Connecting-IP", "X-Real-IP": the real address behind a
                                        proxy. Only when nobody can reach the port around that proxy */
    const char *reply_headers;       /* default NULL. Lines for every file, each ending in \r\n */
} MsServerConfig;

typedef enum MsServerEventKind {
    MS_SERVER_NONE = 0,
    MS_SERVER_OPEN = 1,              /* a new guest */
    MS_SERVER_PACKET = 2,            /* bytes, length: one packet for ms_session_packet_receive */
    MS_SERVER_CLOSE = 3,             /* the guest is gone; its number may be used again from the next event on */
    MS_SERVER_REQUEST = 4,           /* GET or HEAD of a path that is no file. Answer with ms_server_reply before
                                        the next ms_server_wait/next, or it becomes a 404 */
    MS_SERVER_EVENT_COUNT = 5
} MsServerEventKind;

typedef struct MsServerEvent {
    MsServerEventKind kind;
    MsU32             guest;         /* 0 .. guest_limit - 1 */
    MsAddress         address;       /* names this visit in an MsSession; never used again for another one */
    const MsU8       *bytes;         /* until the next call of ms_server_next */
    MsU32             length;
    const char       *path;          /* "/health", without what follows a '?' */
} MsServerEvent;

typedef struct MsServerStats {
    MsU32 guests, connections, files;
    MsU64 packets_in, packets_out, bytes_in, bytes_out;     /* game packets, +28 B IPv4/UDP or WS framing header */
    MsU64 packets_refused;           /* a guest sent faster than it may */
    MsU64 packets_skipped;           /* a guest was too far behind to get this one */
} MsServerStats;

typedef struct MsServer MsServer;

MS_API void      ms_server_config_init(MsServerConfig *config);
MS_API MsServer *ms_server_open(const MsServerConfig *config);      /* NULL: errno says why. Copies all strings */
MS_API void      ms_server_close(MsServer *server);
MS_API MsU16     ms_server_port(const MsServer *server);

/* Sends what is queued, then sleeps until something arrives or the time is over. */
MS_API void      ms_server_wait(MsServer *server, double seconds);
/* The next event, or 0 when there is none left: then wait again. now: monotonic seconds. */
MS_API int       ms_server_next(MsServer *server, double now, MsServerEvent *event_out);

/* One packet of at most MS_DATAGRAM bytes. Returns 0 if it was not sent, which a session makes good. */
MS_API int       ms_server_send(MsServer *server, MsU32 guest, const void *bytes, MsU32 length);
MS_API int       ms_server_send_to(MsServer *server, const MsAddress *address, const void *bytes, MsU32 length);
MS_API void      ms_server_drop(MsServer *server, MsU32 guest);     /* MS_SERVER_CLOSE follows */
MS_API void      ms_server_reply(MsServer *server, const char *status, const char *type, const void *body, MsU32 length);
MS_API MsServerStats ms_server_stats_get(const MsServer *server);

#ifdef __cplusplus
}
#endif
#endif /* MARSHAL_SERVER_H */

#ifdef MARSHAL_SERVER_IMPLEMENTATION
#ifndef MARSHAL_SERVER_IMPLEMENTATION_GUARD
#define MARSHAL_SERVER_IMPLEMENTATION_GUARD

#if !defined(__linux__)
#error "marshal_server.h: written for Linux, it needs epoll"
#endif
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/epoll.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#define MS_SERVER_REQUEST_MAX   8192u    /* a request with its cookies, or the packets of one read */
#define MS_SERVER_BACKLOG_MAX   65536u   /* a browser this far behind misses packets instead */
#define MS_SERVER_SPARE_CONNS   256u     /* connections beyond the guests: pages being loaded */
#define MS_SERVER_FILES_MAX     4096u
#define MS_SERVER_PATH_MAX      256u
#define MS_SERVER_UDP_BUDGET    8192u    /* datagrams between two waits */
#define MS_SERVER_EVENTS        256
#define MS_SERVER_REQUEST_SECONDS 10.0
#define MS_SERVER_STUCK_SECONDS 30.0     /* a reply that makes no progress */
#define MS_SERVER_NOBODY        0xffffffffu
#define MS_SERVER_ID_UDP        0xfffffffeu
#define MS_SERVER_ID_TCP        0xffffffffu

enum { MS_CONN_FREE = 0, MS_CONN_REQUEST = 1, MS_CONN_GUEST = 2, MS_CONN_REPLY = 3 };   /* REPLY: goes when all is sent */
enum { MS_GUEST_FREE = 0, MS_GUEST_OPEN = 1, MS_GUEST_ENDED = 2 };                      /* ENDED: MS_SERVER_CLOSE is due */

typedef struct MsServerFile {
    char        path[MS_SERVER_PATH_MAX];
    char        etag[40];
    const char *type;
    MsU8       *bytes;
    MsU32       size;
} MsServerFile;

typedef struct MsServerConn {
    int                 fd;
    MsU32               state, serial, guest, next_free;
    double              since;                  /* accepted, or last progress of a reply */
    MsU8                address[16];
    MsU8               *out;
    MsU32               out_from, out_size, out_capacity;
    const MsServerFile *file;
    MsU32               file_from;
    MsU32               in_from, in_size;       /* unread part of in */
    int                 watches_out, is_dirty, is_head;
    MsU8                in[MS_SERVER_REQUEST_MAX];
} MsServerConn;

typedef struct MsServerGuest {
    MsU32              state, serial, conn;     /* conn: MS_SERVER_NOBODY for UDP */
    struct sockaddr_in peer;
    MsU8               address[16];             /* whom guests_per_address counts */
    double             heard, tokens_time;
    double             tokens;
} MsServerGuest;

struct MsServer {
    MsServerConfig config;                      /* its strings point into the arrays below */
    char           origin[256], address_header[64], reply_headers[1024];
    int            epoll_fd, tcp_fd, udp_fd;
    MsServerConn  *conns;
    MsServerGuest *guests;
    MsU32         *dirty, *ended, *peer_index;  /* conns to flush, guests to close, UDP peer to guest + 1 */
    MsU32          conn_limit, conn_free, conn_count, dirty_count, ended_count, peer_index_size;
    MsU32          guest_serial;
    MsServerFile  *files;
    MsU32          file_count;
    struct epoll_event events[MS_SERVER_EVENTS];
    int            event_count, event_at;
    MsU32          udp_budget;                  /* above 0: reading datagrams */
    MsU32          conn_at;                     /* the connection being read, or MS_SERVER_NOBODY */
    int            conn_was_read;
    MsU32          request_conn;                /* waits for ms_server_reply */
    MsU32          hello_length;                /* the datagram in packet also is the first of a new guest */
    MsU32          hello_guest;
    double         sweep_due, now;
    MsServerStats  stats;
    char           path[MS_SERVER_PATH_MAX + 16u];
    MsU8           packet[MS_DATAGRAM + 1u];
};

MS_API void ms_server_config_init(MsServerConfig *config)
{
    memset(config, 0, sizeof *config);
    config->udp = 1;
    config->guest_limit = 64u;
    config->guests_per_address = 12u;
    config->packets_per_second = 120.0f;
    config->silence_seconds = 8.0f;
}

/* ---- Small tools ---- */

static MsU32 ms_internal_server_u32(const MsU8 *p)
{
    return (MsU32)p[0] | (MsU32)p[1] << 8 | (MsU32)p[2] << 16 | (MsU32)p[3] << 24;
}

static MsU32 ms_internal_server_hash(const MsU8 *bytes, MsU32 size)
{
    MsU32 h = 2166136261u, i;
    for (i = 0u; i < size; i++) h = (h ^ (MsU32)bytes[i]) * 16777619u;
    return h;
}

/* Only for the WebSocket handshake, where it is a magic word and not a secret. size <= 119. */
static void ms_internal_server_sha1(const MsU8 *data, MsU32 size, MsU8 out[20])
{
    MsU32 h[5], i, block, blocks = (size + 9u + 63u) / 64u;
    MsU8 padded[128];
    h[0] = 0x67452301u; h[1] = 0xefcdab89u; h[2] = 0x98badcfeu; h[3] = 0x10325476u; h[4] = 0xc3d2e1f0u;
    memset(padded, 0, sizeof padded);
    memcpy(padded, data, size);
    padded[size] = 0x80u;
    for (i = 0u; i < 4u; i++) padded[blocks * 64u - 1u - i] = (MsU8)((size * 8u) >> (8u * i));
    for (block = 0u; block < blocks; block++)
    {
        MsU32 w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (i = 0u; i < 16u; i++)
        {
            const MsU8 *p = padded + block * 64u + i * 4u;
            w[i] = (MsU32)p[0] << 24 | (MsU32)p[1] << 16 | (MsU32)p[2] << 8 | (MsU32)p[3];
        }
        for (; i < 80u; i++)
        {
            MsU32 x = w[i - 3u] ^ w[i - 8u] ^ w[i - 14u] ^ w[i - 16u];
            w[i] = x << 1 | x >> 31;
        }
        for (i = 0u; i < 80u; i++)
        {
            MsU32 f, t;
            if (i < 20u)      f = ((b & c) | (~b & d)) + 0x5a827999u;
            else if (i < 40u) f = (b ^ c ^ d) + 0x6ed9eba1u;
            else if (i < 60u) f = ((b & c) | (b & d) | (c & d)) + 0x8f1bbcdcu;
            else              f = (b ^ c ^ d) + 0xca62c1d6u;
            t = (a << 5 | a >> 27) + f + e + w[i];
            e = d; d = c; c = b << 30 | b >> 2; b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    for (i = 0u; i < 20u; i++) out[i] = (MsU8)(h[i / 4u] >> (24u - 8u * (i % 4u)));
}

static void ms_internal_server_base64(const MsU8 *in, MsU32 size, char *out)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    MsU32 i;
    for (i = 0u; i < size; i += 3u)
    {
        MsU32 left = size - i;
        MsU32 v = (MsU32)in[i] << 16 | (left > 1u ? (MsU32)in[i + 1u] << 8 : 0u) | (left > 2u ? (MsU32)in[i + 2u] : 0u);
        *out++ = digits[v >> 18];
        *out++ = digits[v >> 12 & 63u];
        *out++ = left > 1u ? digits[v >> 6 & 63u] : '=';
        *out++ = left > 2u ? digits[v & 63u] : '=';
    }
    *out = 0;
}

static int ms_internal_server_text_equal(const char *a, const char *b, MsU32 length)
{   /* ASCII letters of either case are the same */
    MsU32 i;
    for (i = 0u; i < length; i++)
    {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
        if (x != y) return 0;
        if (x == 0) return 1;
    }
    return 1;
}

/* Copies the value of a header, without blanks around it. Returns 0 and "" when it is missing or too long. */
static int ms_internal_server_header(const char *head, const char *name, char *out, MsU32 capacity)
{
    MsU32 length = (MsU32)strlen(name), n = 0u;
    const char *line = strstr(head, "\r\n");
    out[0] = 0;
    for (; line != NULL && line[2] != 0 && line[2] != '\r'; line = strstr(line + 2, "\r\n"))
    {
        const char *v = line + 2;
        if (!ms_internal_server_text_equal(v, name, length) || v[length] != ':') continue;
        v += length + 1u;
        while (*v == ' ' || *v == '\t') v++;
        while (*v != 0 && *v != '\r')
        {
            if (n + 1u >= capacity) { out[0] = 0; return 0; }
            out[n++] = *v++;
        }
        while (n > 0u && (out[n - 1u] == ' ' || out[n - 1u] == '\t')) n--;
        out[n] = 0;
        return 1;
    }
    return 0;
}

static int ms_internal_server_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0 && fcntl(fd, F_SETFD, FD_CLOEXEC) == 0;
}

/* ---- The page ---- */

static const char *ms_internal_server_type(const char *path)
{
    static const char *const known[][2] = {
        { ".html", "text/html; charset=utf-8" }, { ".js", "text/javascript" }, { ".mjs", "text/javascript" },
        { ".css", "text/css; charset=utf-8" }, { ".wasm", "application/wasm" }, { ".json", "application/json" },
        { ".webmanifest", "application/manifest+json" }, { ".txt", "text/plain; charset=utf-8" }, { ".png", "image/png" },
        { ".jpg", "image/jpeg" }, { ".jpeg", "image/jpeg" }, { ".webp", "image/webp" }, { ".gif", "image/gif" },
        { ".svg", "image/svg+xml" }, { ".ico", "image/x-icon" }, { ".ogg", "audio/ogg" }, { ".mp3", "audio/mpeg" },
        { ".wav", "audio/wav" }, { ".woff2", "font/woff2" }, { ".ttf", "font/ttf" }
    };
    const char *dot = strrchr(path, '.');
    MsU32 i;
    for (i = 0u; dot != NULL && i < (MsU32)(sizeof known / sizeof known[0]); i++)
        if (strcmp(dot, known[i][0]) == 0) return known[i][1];
    return "application/octet-stream";
}

static int ms_internal_server_file_load(MsServer *s, const char *disk_path, const char *path, MsU32 size)
{
    MsServerFile *f;
    FILE *in;
    MsU32 i;
    if ((s->file_count & (s->file_count - 1u)) == 0u)
    {   /* full at every power of two */
        MsServerFile *grown = (MsServerFile *)realloc(s->files, sizeof *grown * (s->file_count != 0u ? s->file_count * 2u : 1u));
        if (grown == NULL) return 0;
        s->files = grown;
    }
    f = &s->files[s->file_count];
    f->bytes = (MsU8 *)malloc(size != 0u ? size : 1u);
    in = fopen(disk_path, "rb");
    if (f->bytes == NULL || in == NULL || fread(f->bytes, 1u, size, in) != size)
    {
        if (in != NULL) fclose(in);
        free(f->bytes);
        return 0;
    }
    fclose(in);
    strcpy(f->path, path);
    f->size = size;
    f->type = ms_internal_server_type(path);
    {   /* two different sums: 64 bits against an old page that looks current */
        MsU32 other = 5381u;
        for (i = 0u; i < size; i++) other = other * 33u + (MsU32)f->bytes[i];
        sprintf(f->etag, "\"%08lx%08lx\"", (unsigned long)ms_internal_server_hash(f->bytes, size), (unsigned long)other);
    }
    s->file_count++;
    return 1;
}

/* Reads a folder and those in it. Names that begin with a dot stay private. Returns 0 on failure. */
static int ms_internal_server_folder_load(MsServer *s, const char *path)
{
    char disk[4096], inner[MS_SERVER_PATH_MAX];
    size_t root_length = strlen(s->config.web_dir), folder_length = strlen(path);
    struct dirent *entry;
    DIR *folder;
    int ok = 1;
    if (root_length + sizeof inner > sizeof disk || folder_length >= sizeof inner) { errno = ENAMETOOLONG; return 0; }
    memcpy(disk, s->config.web_dir, root_length);
    memcpy(disk + root_length, path, folder_length + 1u);
    folder = opendir(disk);
    if (folder == NULL) return 0;
    while (ok && (entry = readdir(folder)) != NULL)
    {
        struct stat info;
        size_t name_length;
        if (entry->d_name[0] == '.') continue;
        name_length = strlen(entry->d_name);
        if (folder_length + name_length + 2u > sizeof inner) { errno = ENAMETOOLONG; ok = 0; break; }
        memcpy(inner, path, folder_length);
        inner[folder_length] = '/';
        memcpy(inner + folder_length + 1u, entry->d_name, name_length + 1u);
        memcpy(disk + root_length, inner, folder_length + name_length + 2u);
        if (lstat(disk, &info) != 0) { ok = 0; break; }
        if (S_ISDIR(info.st_mode)) { ok = ms_internal_server_folder_load(s, inner); continue; }
        /* a link to a file is followed, one to a folder is not: it could lead round in a circle */
        if (stat(disk, &info) != 0 || !S_ISREG(info.st_mode)) continue;
        if (s->file_count == MS_SERVER_FILES_MAX || info.st_size > (off_t)0x7fffffff) { errno = EFBIG; ok = 0; break; }
        ok = ms_internal_server_file_load(s, disk, inner, (MsU32)info.st_size);
    }
    closedir(folder);
    return ok;
}

/* ---- Guests ---- */

static MsU32 ms_internal_server_peer_slot(const MsServer *s, const struct sockaddr_in *a)
{   /* where this sender is in peer_index, or the free place where it belongs */
    MsU8 key[6];
    MsU32 at, k;
    memcpy(key, &a->sin_addr.s_addr, 4u);
    memcpy(key + 4, &a->sin_port, 2u);
    at = ms_internal_server_hash(key, 6u) % s->peer_index_size;
    for (k = 0u; k < s->peer_index_size; k++)
    {
        MsU32 v = s->peer_index[at];
        if (v == 0u) break;
        if (s->guests[v - 1u].peer.sin_addr.s_addr == a->sin_addr.s_addr && s->guests[v - 1u].peer.sin_port == a->sin_port) break;
        at = at + 1u == s->peer_index_size ? 0u : at + 1u;
    }
    return at;
}

static MsAddress ms_internal_server_guest_address(const MsServer *s, MsU32 guest)
{
    return ms_address_opaque_make((MsU64)s->guests[guest].serial << 32 | (MsU64)(guest + 1u));
}

/* Returns MS_SERVER_NOBODY when there is no room for somebody from there. */
static MsU32 ms_internal_server_guest_open(MsServer *s, const MsU8 address[16], MsU32 conn)
{
    MsU32 i, found = MS_SERVER_NOBODY, same = 0u;
    MsServerGuest *g;
    int is_local = memcmp(address, "\0\0\0\0\0\0\0\0\0\0\377\377\177", 13u) == 0;
    for (i = 0u; i < s->config.guest_limit; i++)
    {
        if (s->guests[i].state == MS_GUEST_FREE) { if (found == MS_SERVER_NOBODY) found = i; }
        else if (memcmp(s->guests[i].address, address, 16u) == 0) same++;
    }
    if (found == MS_SERVER_NOBODY) return found;
    if (s->config.guests_per_address != 0u && !is_local && same >= s->config.guests_per_address) return MS_SERVER_NOBODY;
    g = &s->guests[found];
    g->state = MS_GUEST_OPEN;
    g->serial = ++s->guest_serial;
    g->conn = conn;
    memset(&g->peer, 0, sizeof g->peer);
    memcpy(g->address, address, 16u);
    g->heard = g->tokens_time = s->now;
    g->tokens = 2.0 * (double)s->config.packets_per_second;
    s->stats.guests++;
    return found;
}

static void ms_internal_server_guest_end(MsServer *s, MsU32 guest)
{
    MsServerGuest *g = &s->guests[guest];
    MsU32 i;
    if (g->state != MS_GUEST_OPEN) return;
    g->state = MS_GUEST_ENDED;
    s->ended[s->ended_count++] = guest;
    s->stats.guests--;
    if (g->conn == MS_SERVER_NOBODY)
    {   /* rare enough to make the index again */
        memset(s->peer_index, 0, sizeof *s->peer_index * s->peer_index_size);
        for (i = 0u; i < s->config.guest_limit; i++)
            if (s->guests[i].state == MS_GUEST_OPEN && s->guests[i].conn == MS_SERVER_NOBODY)
                s->peer_index[ms_internal_server_peer_slot(s, &s->guests[i].peer)] = i + 1u;
    }
    g->conn = MS_SERVER_NOBODY;
}

/* 0: this guest has sent too much lately. */
static int ms_internal_server_guest_heard(MsServer *s, MsU32 guest)
{
    MsServerGuest *g = &s->guests[guest];
    double most = 2.0 * (double)s->config.packets_per_second;
    g->heard = s->now;
    if (s->now > g->tokens_time) g->tokens += (s->now - g->tokens_time) * (double)s->config.packets_per_second;
    g->tokens_time = s->now;
    if (g->tokens > most) g->tokens = most;
    if (g->tokens < 1.0) { s->stats.packets_refused++; return 0; }
    g->tokens -= 1.0;
    return 1;
}

/* ---- Connections ---- */

static void ms_internal_server_conn_watch(MsServer *s, MsU32 index, int operation)
{
    struct epoll_event e;
    memset(&e, 0, sizeof e);
    e.events = EPOLLIN | (s->conns[index].watches_out ? (MsU32)EPOLLOUT : 0u);
    e.data.u64 = (MsU64)s->conns[index].serial << 32 | (MsU64)index;
    (void)epoll_ctl(s->epoll_fd, operation, s->conns[index].fd, &e);
}

static void ms_internal_server_conn_drop(MsServer *s, MsU32 index)
{
    MsServerConn *c = &s->conns[index];
    if (c->state == MS_CONN_FREE) return;
    if (c->state == MS_CONN_GUEST) ms_internal_server_guest_end(s, c->guest);
    close(c->fd);
    free(c->out);
    c->out = NULL;
    c->fd = -1;
    c->state = MS_CONN_FREE;
    c->serial++;                /* events that are still in the list are not for the next one here */
    c->next_free = s->conn_free;
    s->conn_free = index;
    s->conn_count--;
}

static void ms_internal_server_conn_flush(MsServer *s, MsU32 index)
{
    MsServerConn *c = &s->conns[index];
    int is_waiting;
    for (;;)
    {
        const MsU8 *from;
        MsU32 left;
        ssize_t n;
        if (c->out_size > 0u) { from = c->out + c->out_from; left = c->out_size; }
        else if (c->file != NULL && c->file_from < c->file->size) { from = c->file->bytes + c->file_from; left = c->file->size - c->file_from; }
        else break;
        n = send(c->fd, from, left, MSG_NOSIGNAL);
        if (n < 0)
        {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            ms_internal_server_conn_drop(s, index);
            return;
        }
        c->since = s->now;
        if (c->out_size > 0u) { c->out_from += (MsU32)n; c->out_size -= (MsU32)n; }
        else c->file_from += (MsU32)n;
    }
    if (c->out_size == 0u) c->out_from = 0u;
    is_waiting = c->out_size > 0u || (c->file != NULL && c->file_from < c->file->size);
    if (!is_waiting && c->state == MS_CONN_REPLY)
    {
        (void)shutdown(c->fd, SHUT_WR);
        ms_internal_server_conn_drop(s, index);
        return;
    }
    if (is_waiting != c->watches_out)
    {
        c->watches_out = is_waiting;
        ms_internal_server_conn_watch(s, index, EPOLL_CTL_MOD);
    }
}

/* Queued until ms_server_wait: the packets of one tick leave together. Returns 0 without memory. */
static int ms_internal_server_conn_put(MsServer *s, MsU32 index, const void *bytes, MsU32 size)
{
    MsServerConn *c = &s->conns[index];
    if (size == 0u) return 1;
    if (size > 0x7fffffffu || c->out_size > 0x7fffffffu - size) return 0;
    if (c->out_from > c->out_capacity || size > c->out_capacity - c->out_from ||
        c->out_size > c->out_capacity - c->out_from - size)
    {
        if (c->out_from > 0u) { memmove(c->out, c->out + c->out_from, c->out_size); c->out_from = 0u; }
        if (c->out_size + size > c->out_capacity)
        {
            MsU32 want = (c->out_size + size) * 2u;
            MsU8 *grown;
            if (want < 4096u) want = 4096u;
            grown = (MsU8 *)realloc(c->out, want);
            if (grown == NULL) return 0;
            c->out = grown;
            c->out_capacity = want;
        }
    }
    memcpy(c->out + c->out_from + c->out_size, bytes, size);
    c->out_size += size;
    if (!c->is_dirty) { c->is_dirty = 1; s->dirty[s->dirty_count++] = index; }
    return 1;
}

/* One whole post-handshake WebSocket message. Caps per-guest frame backlog at MS_SERVER_BACKLOG_MAX
   (HTTP replies and WS 101 upgrades call conn_put directly). */
static int ms_internal_server_frame_put(MsServer *s, MsU32 index, MsU32 opcode, const void *bytes, MsU32 size)
{
    MsU8 frame[MS_DATAGRAM + 4u];
    MsU32 head = size < 126u ? 2u : 4u;
    if (s->conns[index].out_size > MS_SERVER_BACKLOG_MAX) return 0;
    frame[0] = (MsU8)(0x80u | opcode);
    if (head == 2u) frame[1] = (MsU8)size;
    else { frame[1] = 126u; frame[2] = (MsU8)(size >> 8); frame[3] = (MsU8)size; }
    if (size > 0u) memcpy(frame + head, bytes, size);
    return ms_internal_server_conn_put(s, index, frame, size + head);
}

/* Says goodbye the WebSocket way; the connection goes when that is sent. code: big-endian on the wire. */
static void ms_internal_server_conn_bye(MsServer *s, MsU32 index, MsU32 code)
{
    MsServerConn *c = &s->conns[index];
    MsU8 bytes[2];
    if (c->state != MS_CONN_GUEST) return;
    bytes[0] = (MsU8)(code >> 8);
    bytes[1] = (MsU8)code;
    ms_internal_server_guest_end(s, c->guest);
    c->state = MS_CONN_REPLY;
    c->since = s->now;
    c->in_size = 0u;
    if (!ms_internal_server_frame_put(s, index, 8u, bytes, 2u)) ms_internal_server_conn_drop(s, index);
}

static void ms_internal_server_answer(MsServer *s, MsU32 index, const char *status, const char *more, const char *type,
                                      const void *body, MsU32 size, const MsServerFile *file)
{
    MsServerConn *c = &s->conns[index];
    char head[512];
    int is_empty = strncmp(status, "304", 3u) == 0;
    c->state = MS_CONN_REPLY;
    c->since = s->now;
    c->in_size = 0u;
    sprintf(head, "HTTP/1.1 %.80s\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\n", status);
    if (!is_empty) sprintf(head + strlen(head), "Content-Type: %.80s\r\nContent-Length: %lu\r\n", type, (unsigned long)(file != NULL ? file->size : size));
    if (!ms_internal_server_conn_put(s, index, head, (MsU32)strlen(head))
        || !ms_internal_server_conn_put(s, index, more, (MsU32)strlen(more))
        || !ms_internal_server_conn_put(s, index, "\r\n", 2u)
        || (!c->is_head && !is_empty && file == NULL && !ms_internal_server_conn_put(s, index, body, size)))
    {
        ms_internal_server_conn_drop(s, index);
        return;
    }
    if (file != NULL && !c->is_head && !is_empty) { c->file = file; c->file_from = 0u; }
}

static void ms_internal_server_refuse(MsServer *s, MsU32 index, const char *status, const char *more)
{
    ms_internal_server_answer(s, index, status, more, "text/plain", status, (MsU32)strlen(status), NULL);
}

/* The address a proxy reports. IPv6 homes have a whole /64, so the rest of it is left out. */
static void ms_internal_server_address_from_header(const MsServer *s, const char *head, MsU8 address[16])
{
    char value[256];
    const char *last;
    MsU8 parsed[16];
    if (s->config.address_header == NULL || !ms_internal_server_header(head, s->config.address_header, value, sizeof value)) return;
    last = strrchr(value, ',');                 /* X-Forwarded-For: the last one is what our proxy saw itself */
    last = last != NULL ? last + 1 : value;
    while (*last == ' ') last++;
    memset(parsed, 0, sizeof parsed);
    if (inet_pton(AF_INET, last, parsed + 12) == 1) parsed[10] = parsed[11] = 0xffu;
    else if (inet_pton(AF_INET6, last, parsed) == 1) memset(parsed + 8, 0, 8u);
    else return;
    memcpy(address, parsed, 16u);
}

/* A page on another site must not play with somebody's browser. */
static int ms_internal_server_origin_allowed(const MsServer *s, const char *head)
{
    char origin[256], host[256];
    const char *bare;
    if (!ms_internal_server_header(head, "Origin", origin, sizeof origin)) return 0;
    if (s->config.origin != NULL && strcmp(origin, s->config.origin) == 0) return 1;
    if (!ms_internal_server_header(head, "Host", host, sizeof host) || host[0] == 0) return 0;
    bare = strstr(origin, "://");
    return bare != NULL && ms_internal_server_text_equal(bare + 3, host, (MsU32)sizeof host);
}

/* head: the request with a zero after it. Returns 1 when there is an event for the caller. */
static int ms_internal_server_request(MsServer *s, MsU32 index, const char *head, MsServerEvent *event)
{
    MsServerConn *c = &s->conns[index];
    char value[256], more[1280];
    const char *at, *end;
    MsU32 i, length;
    c->is_head = strncmp(head, "HEAD ", 5u) == 0;
    if (!c->is_head && strncmp(head, "GET ", 4u) != 0) { ms_internal_server_refuse(s, index, "405 Method Not Allowed", "Allow: GET, HEAD\r\n"); return 0; }
    at = head + (c->is_head ? 5 : 4);
    end = at + strcspn(at, " ?\r\n");
    length = (MsU32)(end - at);
    if (at[0] != '/' || length >= MS_SERVER_PATH_MAX) { ms_internal_server_refuse(s, index, "404 Not Found", ""); return 0; }

    if (ms_internal_server_header(head, "Upgrade", value, sizeof value) && ms_internal_server_text_equal(value, "websocket", 10u))
    {
        MsU8 joined[60], digest[20], address[16];
        char key[32], accept_key[32];
        MsU32 guest;
        int one = 1;
        if (!ms_internal_server_origin_allowed(s, head)) { ms_internal_server_refuse(s, index, "403 Forbidden", ""); return 0; }
        if (!ms_internal_server_header(head, "Sec-WebSocket-Version", value, sizeof value) || strcmp(value, "13") != 0)
        { ms_internal_server_refuse(s, index, "426 Upgrade Required", "Sec-WebSocket-Version: 13\r\n"); return 0; }
        if (c->is_head || !ms_internal_server_header(head, "Sec-WebSocket-Key", key, sizeof key) || strlen(key) != 24u)
        { ms_internal_server_refuse(s, index, "400 Bad Request", ""); return 0; }
        memcpy(address, c->address, 16u);
        ms_internal_server_address_from_header(s, head, address);
        guest = ms_internal_server_guest_open(s, address, index);
        if (guest == MS_SERVER_NOBODY) { ms_internal_server_refuse(s, index, "503 Service Unavailable", "Retry-After: 5\r\n"); return 0; }
        memcpy(joined, key, 24u);
        memcpy(joined + 24, "258EAFA5-E914-47DA-95CA-C5AB0DC85B11", 36u);
        ms_internal_server_sha1(joined, 60u, digest);
        ms_internal_server_base64(digest, 20u, accept_key);
        (void)setsockopt(c->fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
        sprintf(more, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n", accept_key);
        if (!ms_internal_server_conn_put(s, index, more, (MsU32)strlen(more)))
        {
            s->guests[guest].state = MS_GUEST_FREE;
            s->guests[guest].conn = MS_SERVER_NOBODY;
            s->stats.guests--;
            ms_internal_server_conn_drop(s, index);
            return 0;
        }
        c->state = MS_CONN_GUEST;
        c->guest = guest;
        event->kind = MS_SERVER_OPEN;
        event->guest = guest;
        event->address = ms_internal_server_guest_address(s, guest);
        return 1;
    }

    memcpy(s->path, at, length);
    s->path[length] = 0;
    if (s->path[length - 1u] == '/') strcpy(s->path + length, "index.html");
    for (i = 0u; i < s->file_count; i++)
    {
        const MsServerFile *f = &s->files[i];
        if (strcmp(f->path, s->path) != 0) continue;
        sprintf(more, "ETag: %s\r\nCache-Control: no-cache\r\n%s", f->etag, s->config.reply_headers != NULL ? s->config.reply_headers : "");
        if (ms_internal_server_header(head, "If-None-Match", value, sizeof value) && strstr(value, f->etag) != NULL)
            ms_internal_server_answer(s, index, "304 Not Modified", more, "", NULL, 0u, NULL);
        else ms_internal_server_answer(s, index, "200 OK", more, f->type, NULL, 0u, f);
        return 0;
    }
    s->path[length] = 0;
    s->request_conn = index;
    event->kind = MS_SERVER_REQUEST;
    event->path = s->path;
    return 1;
}

/* Works on what has been read. Returns 1 for an event, 0 when it needs more bytes or the connection is done. */
static int ms_internal_server_conn_step(MsServer *s, MsU32 index, MsServerEvent *event)
{
    MsServerConn *c = &s->conns[index];
    while (c->state == MS_CONN_GUEST)
    {
        MsU8 *f = c->in + c->in_from, *mask, *data;
        MsU32 opcode, length, head = 2u, i;
        if (c->in_size < 2u) return 0;
        opcode = f[0] & 15u;
        length = f[1] & 127u;
        if (length == 126u)
        {
            if (c->in_size < 4u) return 0;
            length = (MsU32)f[2] << 8 | (MsU32)f[3];
            head = 4u;
        }
        /* a browser masks every message and sends ours in one piece */
        if ((f[1] & 128u) == 0u || (f[0] & 0xf0u) != 0x80u || (f[1] & 127u) == 127u || length > MS_DATAGRAM || (opcode >= 8u && length > 125u))
        { ms_internal_server_conn_bye(s, index, 1002u); return 0; }
        if (c->in_size < head + 4u + length) return 0;
        mask = f + head;
        data = mask + 4;
        for (i = 0u; i < length; i++) data[i] ^= mask[i & 3u];
        c->in_from += head + 4u + length;
        c->in_size -= head + 4u + length;
        if (opcode == 8u) { ms_internal_server_conn_bye(s, index, 1000u); return 0; }
        if (!ms_internal_server_guest_heard(s, c->guest)) continue;
        if (opcode == 9u) { (void)ms_internal_server_frame_put(s, index, 10u, data, length); continue; }
        if (opcode == 10u || (opcode == 2u && length == 0u)) continue;
        if (opcode != 2u) { ms_internal_server_conn_bye(s, index, 1003u); return 0; }
        s->stats.packets_in++;
        s->stats.bytes_in += head + 4u + length;
        event->kind = MS_SERVER_PACKET;
        event->guest = c->guest;
        event->address = ms_internal_server_guest_address(s, c->guest);
        event->bytes = data;
        event->length = length;
        return 1;
    }
    if (c->state == MS_CONN_REQUEST)
    {
        char head[MS_SERVER_REQUEST_MAX + 1u];
        const char *end;
        memcpy(head, c->in, c->in_size);
        head[c->in_size] = 0;
        end = strstr(head, "\r\n\r\n");
        if (end != NULL)
        {
            MsU32 used = (MsU32)(end - head) + 4u;
            c->in_from = used;
            c->in_size -= used;
            head[used] = 0;
            return ms_internal_server_request(s, index, head, event);
        }
        if (c->in_size == MS_SERVER_REQUEST_MAX) ms_internal_server_refuse(s, index, "431 Request Header Fields Too Large", "");
    }
    return 0;
}

/* One read for each time epoll names it, so nobody can keep the others waiting. */
static void ms_internal_server_conn_read(MsServer *s, MsU32 index)
{
    MsServerConn *c = &s->conns[index];
    ssize_t n;
    if (c->in_from > 0u) { memmove(c->in, c->in + c->in_from, c->in_size); c->in_from = 0u; }
    do n = recv(c->fd, c->in + c->in_size, MS_SERVER_REQUEST_MAX - c->in_size, 0); while (n < 0 && errno == EINTR);
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;
    if (n <= 0) { ms_internal_server_conn_drop(s, index); return; }
    if (c->state != MS_CONN_REPLY) c->in_size += (MsU32)n;          /* whatever else it says is not heard */
}

static void ms_internal_server_accept(MsServer *s)
{
    MsU32 budget;
    for (budget = 0u; budget < 1024u; budget++)
    {
        struct sockaddr_in from;
        socklen_t size = sizeof from;
        MsServerConn *c;
        MsU32 index;
        int fd = accept(s->tcp_fd, (struct sockaddr *)&from, &size);
        if (fd < 0) { if (errno == EINTR || errno == ECONNABORTED) continue; return; }
        if (s->conn_free == MS_SERVER_NOBODY || !ms_internal_server_nonblocking(fd)) { close(fd); continue; }
        index = s->conn_free;
        c = &s->conns[index];
        s->conn_free = c->next_free;
        s->conn_count++;
        c->fd = fd;
        c->state = MS_CONN_REQUEST;
        c->guest = MS_SERVER_NOBODY;
        c->since = s->now;
        memset(c->address, 0, sizeof c->address);
        c->address[10] = c->address[11] = 0xffu;
        memcpy(c->address + 12, &from.sin_addr.s_addr, 4u);
        c->out = NULL;
        c->out_from = c->out_size = c->out_capacity = 0u;
        c->file = NULL;
        c->file_from = 0u;
        c->in_from = c->in_size = 0u;
        c->watches_out = c->is_head = 0;        /* is_dirty stays: the index may still be in the list */
        ms_internal_server_conn_watch(s, index, EPOLL_CTL_ADD);
    }
}

/* ---- UDP ---- */

/* Returns 1 for an event. Leaves udp_budget at 0 when nothing is left to read. */
static int ms_internal_server_udp_step(MsServer *s, MsServerEvent *event)
{
    if (s->hello_length > 0u)
    {   /* the greeting that opened the door is a packet too */
        MsU32 length = s->hello_length;
        s->hello_length = 0u;
        if (s->guests[s->hello_guest].state == MS_GUEST_OPEN)
        {
            event->kind = MS_SERVER_PACKET;
            event->guest = s->hello_guest;
            event->address = ms_internal_server_guest_address(s, s->hello_guest);
            event->bytes = s->packet;
            event->length = length;
            return 1;
        }
    }
    while (s->udp_budget > 0u)
    {
        struct sockaddr_in from;
        socklen_t size = sizeof from;
        MsU32 slot, guest;
        ssize_t n = recvfrom(s->udp_fd, s->packet, sizeof s->packet, 0, (struct sockaddr *)&from, &size);
        s->udp_budget--;
        if (n < 0) { if (errno == EINTR) continue; s->udp_budget = 0u; break; }
        if (n < (ssize_t)MS_HEADER_BYTES || n > (ssize_t)MS_DATAGRAM) continue;
        slot = ms_internal_server_peer_slot(s, &from);
        if (s->peer_index[slot] == 0u)
        {   /* only a proper greeting opens a door */
            MsU8 address[16];
            if (ms_internal_server_u32(s->packet) != MS_WIRE_MAGIC || ms_internal_server_u32(s->packet + 4) != s->config.schema_id
                || ms_internal_server_u32(s->packet + 8) != (MsU32)MS_PKT_HELLO) continue;
            memset(address, 0, sizeof address);
            address[10] = address[11] = 0xffu;
            memcpy(address + 12, &from.sin_addr.s_addr, 4u);
            guest = ms_internal_server_guest_open(s, address, MS_SERVER_NOBODY);
            if (guest == MS_SERVER_NOBODY) continue;
            s->guests[guest].peer = from;
            s->peer_index[slot] = guest + 1u;
            (void)ms_internal_server_guest_heard(s, guest);
            s->hello_length = (MsU32)n;
            s->hello_guest = guest;
            event->kind = MS_SERVER_OPEN;
        }
        else
        {
            guest = s->peer_index[slot] - 1u;
            if (!ms_internal_server_guest_heard(s, guest)) continue;
            event->kind = MS_SERVER_PACKET;
            event->bytes = s->packet;
            event->length = (MsU32)n;
        }
        s->stats.packets_in++;
        s->stats.bytes_in += (MsU64)n + 28u;
        event->guest = guest;
        event->address = ms_internal_server_guest_address(s, guest);
        return 1;
    }
    return 0;
}

/* ---- The caller's side ---- */

static int ms_internal_server_string_copy(char *out, size_t capacity, const char **string)
{
    if (*string == NULL) return 1;
    if (strlen(*string) >= capacity) { errno = ENAMETOOLONG; return 0; }
    strcpy(out, *string);
    *string = out;
    return 1;
}

static int ms_internal_server_bind(MsServer *s)
{   /* the same number for both; when any will do, the one TCP got can be taken for UDP: then try again */
    int attempt, one = 1, buffer = 4 << 20;
    for (attempt = 0; attempt < 16; attempt++)
    {
        struct sockaddr_in a;
        socklen_t size = sizeof a;
        int error;
        memset(&a, 0, sizeof a);
        a.sin_family = AF_INET;
        a.sin_port = htons(s->config.port);
        a.sin_addr.s_addr = htonl(s->config.loopback_only ? INADDR_LOOPBACK : INADDR_ANY);
        s->tcp_fd = socket(AF_INET, SOCK_STREAM, 0);
        if (s->config.udp) s->udp_fd = socket(AF_INET, SOCK_DGRAM, 0);
        if (s->tcp_fd < 0 || (s->config.udp && s->udp_fd < 0)) return 0;
        (void)setsockopt(s->tcp_fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        if (bind(s->tcp_fd, (struct sockaddr *)&a, sizeof a) != 0 || getsockname(s->tcp_fd, (struct sockaddr *)&a, &size) != 0) return 0;
        if (!s->config.udp || bind(s->udp_fd, (struct sockaddr *)&a, sizeof a) == 0)
        {
            s->config.port = ntohs(a.sin_port);
            if (s->config.udp)
            {
                (void)setsockopt(s->udp_fd, SOL_SOCKET, SO_RCVBUF, &buffer, sizeof buffer);
                (void)setsockopt(s->udp_fd, SOL_SOCKET, SO_SNDBUF, &buffer, sizeof buffer);
                if (!ms_internal_server_nonblocking(s->udp_fd)) return 0;
            }
            return ms_internal_server_nonblocking(s->tcp_fd) && listen(s->tcp_fd, 512) == 0;
        }
        error = errno;
        if (s->config.port != 0u || error != EADDRINUSE) return 0;
        close(s->tcp_fd);
        close(s->udp_fd);
        s->tcp_fd = s->udp_fd = -1;
    }
    return 0;
}

MS_API MsServer *ms_server_open(const MsServerConfig *config)
{
    MsServer *s;
    struct rlimit limit;
    struct epoll_event e;
    MsU32 i;
    int error;
    if (config == NULL || config->guest_limit == 0u || config->guest_limit > 1000000u
        || !(config->packets_per_second > 0.0f) || !(config->silence_seconds > 0.0f)) { errno = EINVAL; return NULL; }
    s = (MsServer *)calloc(1u, sizeof *s);
    if (s == NULL) return NULL;
    s->config = *config;
    s->epoll_fd = s->tcp_fd = s->udp_fd = -1;
    s->conn_free = s->conn_at = s->request_conn = MS_SERVER_NOBODY;
    s->conn_limit = config->guest_limit + MS_SERVER_SPARE_CONNS;
    s->peer_index_size = config->guest_limit * 2u + 1u;
    if (!ms_internal_server_string_copy(s->origin, sizeof s->origin, &s->config.origin)
        || !ms_internal_server_string_copy(s->address_header, sizeof s->address_header, &s->config.address_header)
        || !ms_internal_server_string_copy(s->reply_headers, sizeof s->reply_headers, &s->config.reply_headers)) goto failed;

    /* Every browser needs a file descriptor and the usual limit is 1024: take what the system allows. */
    if (getrlimit(RLIMIT_NOFILE, &limit) == 0)
    {
        rlim_t want = (rlim_t)s->conn_limit + 64u;
        if (limit.rlim_cur != RLIM_INFINITY && limit.rlim_cur < want)
        {
            limit.rlim_cur = limit.rlim_max == RLIM_INFINITY || limit.rlim_max > want ? want : limit.rlim_max;
            (void)setrlimit(RLIMIT_NOFILE, &limit);
            if (getrlimit(RLIMIT_NOFILE, &limit) == 0 && limit.rlim_cur < want)
                s->conn_limit = limit.rlim_cur > 128u ? (MsU32)limit.rlim_cur - 64u : 64u;
        }
    }
    s->conns = (MsServerConn *)calloc(s->conn_limit, sizeof *s->conns);
    s->guests = (MsServerGuest *)calloc(config->guest_limit, sizeof *s->guests);
    s->dirty = (MsU32 *)calloc(s->conn_limit, sizeof *s->dirty);
    s->ended = (MsU32 *)calloc(config->guest_limit, sizeof *s->ended);
    s->peer_index = (MsU32 *)calloc(s->peer_index_size, sizeof *s->peer_index);
    if (s->conns == NULL || s->guests == NULL || s->dirty == NULL || s->ended == NULL || s->peer_index == NULL) { errno = ENOMEM; goto failed; }
    for (i = s->conn_limit; i-- > 0u;) { s->conns[i].fd = -1; s->conns[i].next_free = s->conn_free; s->conn_free = i; }

    if (s->config.web_dir != NULL && !ms_internal_server_folder_load(s, "")) goto failed;
    s->config.web_dir = NULL;
    if (!ms_internal_server_bind(s)) goto failed;
    s->epoll_fd = epoll_create1(EPOLL_CLOEXEC);
    if (s->epoll_fd < 0) goto failed;
    memset(&e, 0, sizeof e);
    e.events = EPOLLIN;
    e.data.u64 = MS_SERVER_ID_TCP;
    if (epoll_ctl(s->epoll_fd, EPOLL_CTL_ADD, s->tcp_fd, &e) != 0) goto failed;
    e.data.u64 = MS_SERVER_ID_UDP;
    if (s->config.udp && epoll_ctl(s->epoll_fd, EPOLL_CTL_ADD, s->udp_fd, &e) != 0) goto failed;
    return s;

failed:
    error = errno;
    ms_server_close(s);
    errno = error;
    return NULL;
}

MS_API void ms_server_close(MsServer *s)
{
    MsU32 i;
    if (s == NULL) return;
    for (i = 0u; s->conns != NULL && i < s->conn_limit; i++)
    {
        if (s->conns[i].state == MS_CONN_GUEST) ms_internal_server_conn_bye(s, i, 1001u);
        if (s->conns[i].state != MS_CONN_FREE) ms_internal_server_conn_flush(s, i);
        ms_internal_server_conn_drop(s, i);
    }
    if (s->tcp_fd >= 0) close(s->tcp_fd);
    if (s->udp_fd >= 0) close(s->udp_fd);
    if (s->epoll_fd >= 0) close(s->epoll_fd);
    for (i = 0u; i < s->file_count; i++) free(s->files[i].bytes);
    free(s->files);
    free(s->conns);
    free(s->guests);
    free(s->dirty);
    free(s->ended);
    free(s->peer_index);
    free(s);
}

MS_API MsU16 ms_server_port(const MsServer *server) { return server->config.port; }

MS_API MsServerStats ms_server_stats_get(const MsServer *server)
{
    MsServerStats stats = server->stats;
    stats.connections = server->conn_count;
    stats.files = server->file_count;
    return stats;
}

MS_API void ms_server_reply(MsServer *s, const char *status, const char *type, const void *body, MsU32 length)
{
    MsU32 index = s->request_conn;
    if (index == MS_SERVER_NOBODY) return;
    s->request_conn = MS_SERVER_NOBODY;
    ms_internal_server_answer(s, index, status, "Cache-Control: no-store\r\n", type, body, length, NULL);
}

MS_API void ms_server_wait(MsServer *s, double seconds)
{
    MsU32 i;
    int milliseconds = seconds > 0.0 ? (seconds < 3600.0 ? (int)(seconds * 1000.0 + 0.999) : 3600000) : 0;
    if (s->request_conn != MS_SERVER_NOBODY) ms_server_reply(s, "404 Not Found", "text/plain", "404 Not Found", 13u);
    for (i = 0u; i < s->dirty_count; i++)
    {
        MsU32 index = s->dirty[i];
        s->conns[index].is_dirty = 0;
        if (s->conns[index].state != MS_CONN_FREE) ms_internal_server_conn_flush(s, index);
    }
    s->dirty_count = 0u;
    if (s->event_at < s->event_count || s->ended_count > 0u || s->hello_length > 0u || s->udp_budget > 0u || s->conn_at != MS_SERVER_NOBODY) return;
    s->event_at = 0;
    s->event_count = epoll_wait(s->epoll_fd, s->events, MS_SERVER_EVENTS, milliseconds);
    if (s->event_count < 0) s->event_count = 0;         /* a signal: the caller looks at its flag */
}

/* Once a second. Runs after everything that has arrived was read, so a program that was
   stopped for a while does not take its own pause for the silence of its guests. */
static void ms_internal_server_sweep(MsServer *s)
{
    MsU32 i;
    for (i = 0u; i < s->config.guest_limit; i++)
        if (s->guests[i].state == MS_GUEST_OPEN && s->now - s->guests[i].heard > (double)s->config.silence_seconds) ms_server_drop(s, i);
    for (i = 0u; i < s->conn_limit; i++)
    {
        double age = s->now - s->conns[i].since;
        if ((s->conns[i].state == MS_CONN_REQUEST && age > MS_SERVER_REQUEST_SECONDS)
            || (s->conns[i].state == MS_CONN_REPLY && age > MS_SERVER_STUCK_SECONDS)) ms_internal_server_conn_drop(s, i);
    }
}

MS_API int ms_server_next(MsServer *s, double now, MsServerEvent *event)
{
    s->now = now;
    if (s->request_conn != MS_SERVER_NOBODY) ms_server_reply(s, "404 Not Found", "text/plain", "404 Not Found", 13u);
    for (;;)
    {
        memset(event, 0, sizeof *event);
        if (s->ended_count > 0u)
        {
            MsU32 guest = s->ended[--s->ended_count];
            event->kind = MS_SERVER_CLOSE;
            event->guest = guest;
            event->address = ms_internal_server_guest_address(s, guest);
            s->guests[guest].state = MS_GUEST_FREE;
            return 1;
        }
        if ((s->udp_budget > 0u || s->hello_length > 0u) && ms_internal_server_udp_step(s, event)) return 1;
        if (s->conn_at != MS_SERVER_NOBODY)
        {
            if (ms_internal_server_conn_step(s, s->conn_at, event)) return 1;
            if (s->ended_count > 0u) continue;
            if (s->conn_was_read || s->conns[s->conn_at].state == MS_CONN_FREE) { s->conn_at = MS_SERVER_NOBODY; continue; }
            s->conn_was_read = 1;
            ms_internal_server_conn_read(s, s->conn_at);
            continue;
        }
        if (s->event_at < s->event_count)
        {
            MsU64 id = s->events[s->event_at].data.u64;
            MsU32 what = s->events[s->event_at].events, index = (MsU32)id;
            s->event_at++;
            if (id == MS_SERVER_ID_UDP) { s->udp_budget = MS_SERVER_UDP_BUDGET; continue; }
            if (id == MS_SERVER_ID_TCP) { ms_internal_server_accept(s); continue; }
            if (s->conns[index].state == MS_CONN_FREE || s->conns[index].serial != (MsU32)(id >> 32)) continue;
            if ((what & (MsU32)EPOLLOUT) != 0u) ms_internal_server_conn_flush(s, index);
            if (s->conns[index].state == MS_CONN_FREE) continue;
            if ((what & (MsU32)(EPOLLIN | EPOLLHUP | EPOLLERR)) != 0u) { s->conn_at = index; s->conn_was_read = 0; }
            continue;
        }
        if (now >= s->sweep_due)
        {
            s->sweep_due = now + 1.0;
            ms_internal_server_sweep(s);
            if (s->ended_count > 0u) continue;
        }
        return 0;
    }
}

MS_API int ms_server_send(MsServer *s, MsU32 guest, const void *bytes, MsU32 length)
{
    MsServerGuest *g;
    if (guest >= s->config.guest_limit || length == 0u || length > MS_DATAGRAM) return 0;
    g = &s->guests[guest];
    if (g->state != MS_GUEST_OPEN) return 0;
    if (g->conn != MS_SERVER_NOBODY ? !ms_internal_server_frame_put(s, g->conn, 2u, bytes, length)
        : sendto(s->udp_fd, bytes, length, 0, (const struct sockaddr *)&g->peer, sizeof g->peer) != (ssize_t)length)
    {
        s->stats.packets_skipped++;
        return 0;
    }
    s->stats.packets_out++;
    s->stats.bytes_out += (MsU64)length + (g->conn == MS_SERVER_NOBODY ? 28u : length < 126u ? 2u : 4u);
    return 1;
}

MS_API int ms_server_send_to(MsServer *s, const MsAddress *address, const void *bytes, MsU32 length)
{
    MsU32 guest = ms_internal_server_u32(address->bytes) - 1u;
    if (address->family != (MsU8)MS_ADDR_OPAQUE || guest >= s->config.guest_limit
        || s->guests[guest].serial != ms_internal_server_u32(address->bytes + 4)) return 0;
    return ms_server_send(s, guest, bytes, length);
}

MS_API void ms_server_drop(MsServer *s, MsU32 guest)
{
    if (guest >= s->config.guest_limit || s->guests[guest].state != MS_GUEST_OPEN) return;
    if (s->guests[guest].conn != MS_SERVER_NOBODY) ms_internal_server_conn_bye(s, s->guests[guest].conn, 1000u);
    else ms_internal_server_guest_end(s, guest);
}

#endif /* MARSHAL_SERVER_IMPLEMENTATION_GUARD */
#endif /* MARSHAL_SERVER_IMPLEMENTATION */
