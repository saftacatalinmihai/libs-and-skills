/* A server on a real port, and real sockets that behave well, badly and very badly. One thread:
   the test pumps the server between its own reads, so every run goes the same way. */
#define MARSHAL_STREAM_IMPLEMENTATION
#define MARSHAL_SERVER_IMPLEMENTATION
#define MARSHAL_CLIENT_IMPLEMENTATION
#include "marshal_server.h"
#include "marshal_client.h"
#include <signal.h>

#define CHECK(c) do { if (!(c)) { printf("server_test.c:%d failed: %s\n", __LINE__, #c); exit(1); } } while (0)
#define SCHEMA 0x54455354u
#define GUESTS 8u

typedef struct Frame { MsU32 tick, seen[GUESTS + 1u]; MsU8 noise[3000]; } Frame;
typedef struct Input { MsU32 value; } Input;

static MsServer *server;
static double now = 1000.0;                     /* the test's own clock */
static MsU32 opened, closed, packets, requests, is_open[GUESTS], last_guest, echo;
static MsU8 last_bytes[MS_DATAGRAM]; static MsU32 last_length;
static MsSession *session;                      /* when set, packets go there */

static void pump(void)
{
    MsU32 round;
    for (round = 0u; round < 4u; round++)
    {
        MsServerEvent e;
        ms_server_wait(server, round == 0u ? 0.001 : 0.0);
        while (ms_server_next(server, now, &e))
        {
            if (e.kind == MS_SERVER_OPEN) { CHECK(!is_open[e.guest]); is_open[e.guest] = 1u; opened++; last_guest = e.guest; }
            else if (e.kind == MS_SERVER_CLOSE) { CHECK(is_open[e.guest]); is_open[e.guest] = 0u; closed++; }
            else if (e.kind == MS_SERVER_PACKET)
            {
                CHECK(is_open[e.guest] && e.length > 0u && e.length <= MS_DATAGRAM);
                packets++; last_length = e.length; memcpy(last_bytes, e.bytes, e.length);
                if (session != NULL) ms_session_packet_receive(session, &e.address, e.bytes, e.length, now);
                if (echo) CHECK(ms_server_send_to(server, &e.address, e.bytes, e.length));
            }
            else
            {
                CHECK(e.kind == MS_SERVER_REQUEST); requests++;
                if (strcmp(e.path, "/health") == 0) ms_server_reply(server, "200 OK", "application/json", "{\"ok\":1}", 8u);
            }
        }
    }
}

static int dial(void)
{
    struct sockaddr_in a; int one = 1, fd = socket(AF_INET, SOCK_STREAM, 0);
    memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(ms_server_port(server)); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    CHECK(fd >= 0 && connect(fd, (struct sockaddr *)&a, sizeof a) == 0 && ms_internal_server_nonblocking(fd));
    (void)setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    return fd;
}
static void put(int fd, const void *bytes, size_t size) { CHECK(send(fd, bytes, size, MSG_NOSIGNAL) == (ssize_t)size); }
/* All there is. Returns the bytes; *ended when the other side hung up. */
static size_t get(int fd, char *out, size_t capacity, int *ended)
{
    size_t used = 0u; int quiet = 0; *ended = 0;
    while (quiet < 3 && used + 1u < capacity)
    {
        ssize_t n;
        pump();
        n = recv(fd, out + used, capacity - 1u - used, 0);
        if (n > 0) { used += (size_t)n; quiet = 0; } else if (n == 0) { *ended = 1; break; } else if (errno == ECONNRESET) { *ended = 2; break; } else quiet++;
    }
    out[used] = 0;
    return used;
}
static char reply[400000];
static const char *ask(const char *request)
{
    int fd = dial(), ended;
    put(fd, request, strlen(request)); (void)get(fd, reply, sizeof reply, &ended); close(fd);
    CHECK(ended == 1);
    return reply;
}
#define HANDSHAKE "GET /play HTTP/1.1\r\nhost: game.example\r\nUPGRADE: WebSocket\r\nConnection: keep-alive, Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
static int browser(const char *more)
{   /* returns the socket after the handshake, or -1 when refused */
    char text[1024]; int fd = dial(), ended; size_t n;
    sprintf(text, "%s%s\r\n", HANDSHAKE, more); put(fd, text, strlen(text));
    n = get(fd, reply, sizeof reply, &ended);
    if (strncmp(reply, "HTTP/1.1 101 ", 13u) != 0) { close(fd); return -1; }
    CHECK(!ended && strstr(reply, "Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=\r\n") != NULL && strcmp(reply + n - 4u, "\r\n\r\n") == 0);
    return fd;
}
static size_t frame_make(MsU8 *out, MsU32 first, const MsU8 *data, MsU32 size)
{
    MsU32 i, head = 2u; const MsU8 mask[4] = { 0x12u, 0x34u, 0x56u, 0x78u };
    out[0] = (MsU8)first; out[1] = (MsU8)(128u | (size < 126u ? size : 126u));
    if (size >= 126u) { out[2] = (MsU8)(size >> 8); out[3] = (MsU8)size; head = 4u; }
    memcpy(out + head, mask, 4u);
    for (i = 0u; i < size; i++) out[head + 4u + i] = (MsU8)(data[i] ^ mask[i & 3u]);
    return head + 4u + size;
}

static void config_make(MsServerConfig *c)
{
    ms_server_config_init(c);
    c->port = 0u; c->loopback_only = 1; c->schema_id = SCHEMA; c->guest_limit = GUESTS;
}
static void server_start(const MsServerConfig *c)
{
    server = ms_server_open(c); if (server == NULL) perror("ms_server_open"); CHECK(server != NULL && ms_server_port(server) != 0u);
    opened = closed = packets = requests = echo = 0u; memset(is_open, 0, sizeof is_open); session = NULL;
}
static void server_stop(void) { ms_server_close(server); server = NULL; }

static void file_put(const char *directory, const char *name, const char *text, size_t size)
{
    char path[512]; FILE *f; sprintf(path, "%s/%s", directory, name);
    f = fopen(path, "wb"); CHECK(f != NULL && fwrite(text, 1u, size, f) == size); fclose(f);
}

static void page(const char *build)
{
    static char big[300000]; char web[300], path[400], request[600], etag[64]; MsServerConfig c; const char *r; size_t i; int fd, ended;
    sprintf(web, "%s/server_test_web", build); (void)mkdir(web, 0755); sprintf(path, "%s/js", web); (void)mkdir(path, 0755);
    for (i = 0u; i < sizeof big; i++) big[i] = (char)(i * 31u >> 3);
    file_put(web, "index.html", "<p>hello", 8u); file_put(web, "js/game.wasm", big, sizeof big); file_put(web, ".secret", "no", 2u); file_put(web, "empty.txt", "", 0u);
    config_make(&c); c.web_dir = web; c.reply_headers = "X-Extra: yes\r\n"; server_start(&c);
    CHECK(ms_server_stats_get(server).files == 3u);
    r = ask("GET /?a=b HTTP/1.1\r\nHost: x\r\n\r\n");
    CHECK(!strncmp(r, "HTTP/1.1 200 OK\r\n", 17u) && strstr(r, "text/html") && strstr(r, "X-Extra: yes\r\n") && strstr(r, "Content-Length: 8\r\n") && strstr(r, "\r\n\r\n<p>hello"));
    CHECK((r = strstr(r, "ETag: ")) != NULL); i = strcspn(r + 6, "\r"); memcpy(etag, r + 6, i); etag[i] = 0;
    sprintf(request, "GET /index.html HTTP/1.1\r\nIf-None-Match: W/%s\r\n\r\n", etag); r = ask(request);
    CHECK(!strncmp(r, "HTTP/1.1 304 ", 13u) && !strcmp(r + strlen(r) - 4u, "\r\n\r\n") && !strstr(r, "<p>"));
    r = ask("HEAD / HTTP/1.1\r\n\r\n"); CHECK(strstr(r, "Content-Length: 8\r\n") && !strstr(r, "<p>"));
    r = ask("GET /empty.txt HTTP/1.1\r\n\r\n"); CHECK(strstr(r, "200 OK") && strstr(r, "Content-Length: 0\r\n"));
    fd = dial(); put(fd, "GET /js/game.wasm HTTP/1.1\r\n\r\n", 31u); i = get(fd, reply, sizeof reply, &ended); close(fd);
    CHECK(ended == 1 && strstr(reply, "application/wasm") && i > sizeof big && !memcmp(reply + i - sizeof big, big, sizeof big));
    CHECK(requests == 0u);
    CHECK(strstr(ask("GET /.secret HTTP/1.1\r\n\r\n"), " 404 ")); CHECK(strstr(ask("GET /js/../../server_test HTTP/1.1\r\n\r\n"), " 404 "));
    CHECK(strstr(ask("GET /js HTTP/1.1\r\n\r\n"), " 404 ")); CHECK(strstr(ask("GET http://x/ HTTP/1.1\r\n\r\n"), " 404 ")); CHECK(strstr(ask("GET \r\n\r\n"), " 404 "));
    CHECK(requests == 3u);
    r = ask("GET /health?x HTTP/1.1\r\n\r\n"); CHECK(strstr(r, "application/json") && strstr(r, "\r\n\r\n{\"ok\":1}") && requests == 4u);
    CHECK(strstr(ask("POST / HTTP/1.1\r\n\r\n"), " 405 "));
    memset(request, 'a', sizeof request); fd = dial(); put(fd, "GET / HTTP/1.1\r\nCookie: ", 24u); for (i = 0u; i < 14u; i++) put(fd, request, sizeof request);
    (void)get(fd, reply, sizeof reply, &ended); CHECK(ended && (ended == 2 || strstr(reply, " 431 "))); close(fd);
    /* half a request is given up after a while, a whole one is not */
    fd = dial(); put(fd, "GET / HT", 8u); (void)get(fd, reply, sizeof reply, &ended); CHECK(!ended);
    now += 11.0; (void)get(fd, reply, sizeof reply, &ended); CHECK(ended); close(fd);
    CHECK(ms_server_stats_get(server).connections == 0u);
    server_stop();
    c.web_dir = "no/such/folder"; CHECK(ms_server_open(&c) == NULL && errno == ENOENT);
}

static void websocket(void)
{
    MsServerConfig c; MsU8 data[MS_DATAGRAM], f[MS_DATAGRAM + 16u]; MsU32 i, before; size_t n, at; int fd, other, ended;
    static const MsU32 sizes[] = { 1u, 125u, 126u, 127u, 1200u };
    config_make(&c); c.origin = "https://elsewhere.example"; server_start(&c); echo = 1u;
    CHECK(browser("") < 0 && strstr(reply, " 403 "));
    CHECK(browser("Origin: https://evil.example\r\n") < 0 && strstr(reply, " 403 "));
    CHECK(browser("Origin: https://game.example.evil\r\n") < 0 && opened == 0u);
    fd = browser("Origin: https://elsewhere.example\r\n"); CHECK(fd >= 0 && opened == 1u); close(fd); pump(); CHECK(closed == 1u);
    fd = browser("Origin: https://Game.Example\r\n"); CHECK(fd >= 0 && opened == 2u);
    for (i = 0u; i < MS_DATAGRAM; i++) data[i] = (MsU8)(i * 7u);
    for (i = 0u; i < 5u; i++)
    {   /* in one piece, then one byte at a time */
        int slowly;
        for (slowly = 0; slowly < 2; slowly++)
        {
            before = packets; n = frame_make(f, 0x82u, data, sizes[i]);
            if (slowly && sizes[i] < 200u) for (at = 0u; at < n; at++) { put(fd, f + at, 1u); pump(); CHECK(packets == before + (at + 1u == n)); }
            else put(fd, f, n);
            n = get(fd, reply, sizeof reply, &ended);
            CHECK(!ended && packets == before + 1u && last_length == sizes[i] && !memcmp(last_bytes, data, sizes[i]));
            CHECK(n == sizes[i] + (sizes[i] < 126u ? 2u : 4u) && (MsU8)reply[0] == 0x82u && !memcmp(reply + n - sizes[i], data, sizes[i]));
        }
    }
    {   /* many messages in one write */
        MsU8 many[600]; before = packets; for (n = 0u, i = 0u; i < 20u; i++) n += frame_make(many + n, 0x82u, data + i, 20u);
        put(fd, many, n); n = get(fd, reply, sizeof reply, &ended); CHECK(packets == before + 20u && n == 20u * 22u && last_bytes[0] == data[19]);
    }
    n = frame_make(f, 0x89u, data, 5u); put(fd, f, n); n = get(fd, reply, sizeof reply, &ended); CHECK(n == 7u && (MsU8)reply[0] == 0x8au && !memcmp(reply + 2, data, 5u));
    data[0] = 3u; data[1] = 232u; n = frame_make(f, 0x88u, data, 2u); put(fd, f, n); n = get(fd, reply, sizeof reply, &ended);
    CHECK(ended == 1 && n == 4u && (MsU8)reply[0] == 0x88u && closed == 2u); close(fd);
    {   /* what no browser sends ends the visit: no mask, a reserved bit, a fragment, text, too long, a long ping */
        static const MsU8 bad[6][4] = { { 0x82u, 0x01u, 0u, 0u }, { 0xc2u, 0x81u, 0u, 0u }, { 0x02u, 0x81u, 0u, 0u }, { 0x81u, 0x80u, 0u, 0u }, { 0x82u, 0xffu, 0u, 0u }, { 0x89u, 0xfeu, 0x01u, 0x00u } };
        for (i = 0u; i < 6u; i++)
        {
            fd = browser("Origin: http://game.example\r\n"); CHECK(fd >= 0); memset(f, 0, 16u); memcpy(f, bad[i], 4u); put(fd, f, 6u);
            (void)get(fd, reply, sizeof reply, &ended); CHECK(ended && closed == 3u + i); close(fd);
        }
    }
    /* full: told so, and a place that comes free is used again */
    { int all[GUESTS]; for (i = 0u; i < GUESTS; i++) { all[i] = browser("Origin: http://game.example\r\n"); CHECK(all[i] >= 0); }
      CHECK(browser("Origin: http://game.example\r\n") < 0 && strstr(reply, " 503 "));
      ms_server_drop(server, 3u); n = get(all[3], reply, sizeof reply, &ended); CHECK(ended == 1 && n == 4u && (MsU8)reply[0] == 0x88u && !is_open[3]);
      other = browser("Origin: http://game.example\r\n"); CHECK(other >= 0 && last_guest == 3u); close(other); for (i = 0u; i < GUESTS; i++) close(all[i]); }
    pump(); CHECK(opened == closed && ms_server_stats_get(server).guests == 0u);
    server_stop();
}

static void floods(void)
{
    MsServerConfig c; MsU8 data[MS_DATAGRAM], f[MS_DATAGRAM + 16u]; MsServerStats s; MsU32 i, sent = 0u, skipped = 0u; size_t n; int fd, ended, small = 4096;
    memset(data, 1, sizeof data); config_make(&c); c.packets_per_second = 50.0f; server_start(&c);
    /* faster than allowed: the first hundred, and fifty more a second later */
    fd = browser("Origin: http://game.example\r\n"); n = frame_make(f, 0x82u, data, 100u);
    for (i = 0u; i < 500u; i++) { put(fd, f, n); if (i % 50u == 0u) pump(); }
    pump(); pump(); s = ms_server_stats_get(server); CHECK(packets == 100u && s.packets_refused == 400u);
    now += 1.0; put(fd, f, n); pump(); CHECK(packets == 101u); close(fd); pump();
    /* somebody who pings and never reads: nothing may pile up without end */
    fd = browser("Origin: http://game.example\r\n"); (void)setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &small, sizeof small); n = frame_make(f, 0x89u, data, 125u);
    for (i = 0u; i < server->conn_limit; i++) if (server->conns[i].fd >= 0) (void)setsockopt(server->conns[i].fd, SOL_SOCKET, SO_SNDBUF, &small, sizeof small);
    for (i = 0u; i < 8000u; i++)
    {
        MsU32 k, most = 0u; now += 0.02; if (send(fd, f, n, MSG_NOSIGNAL) != (ssize_t)n) break;
        if (i % 16u == 0u) pump();
        for (k = 0u; k < server->conn_limit; k++) if (server->conns[k].out_size > most) most = server->conns[k].out_size;
        CHECK(most <= MS_SERVER_BACKLOG_MAX + 200u);
    }
    /* and one who does not read what the game sends: skipped, not dropped, and the others go on */
    CHECK(is_open[last_guest]); close(fd); pump(); fd = browser("Origin: http://game.example\r\n"); (void)setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &small, sizeof small);
    for (i = 0u; i < 6000u; i++) { if (ms_server_send(server, last_guest, data, MS_DATAGRAM)) sent++; else skipped++; if (i % 64u == 0u) ms_server_wait(server, 0.0); }
    CHECK(is_open[last_guest] && sent > 0u && skipped > 0u && ms_server_stats_get(server).packets_skipped >= skipped);
    close(fd); pump(); CHECK(opened == closed);
    /* silence */
    fd = browser("Origin: http://game.example\r\n"); now += 7.0; pump(); CHECK(is_open[last_guest]); now += 2.0; pump(); CHECK(!is_open[last_guest]); (void)get(fd, reply, sizeof reply, &ended); CHECK(ended); close(fd);
    server_stop();
}

static void addresses(void)
{
    MsServerConfig c; int fd[8]; MsU32 i;
    config_make(&c); c.guests_per_address = 2u; c.address_header = "X-Forwarded-For"; server_start(&c);
#define FROM(a) browser("Origin: http://game.example\r\nX-Forwarded-For: " a "\r\n")
    fd[0] = FROM("9.9.9.9, 1.2.3.4"); fd[1] = FROM("1.2.3.4"); CHECK(fd[0] >= 0 && fd[1] >= 0);
    CHECK(FROM("8.8.8.8,1.2.3.4") < 0 && strstr(reply, " 503 "));
    fd[2] = FROM("1.2.3.5"); fd[3] = FROM("2001:db8:1:2::1"); fd[4] = FROM("2001:db8:1:2:ffff::9"); CHECK(fd[2] >= 0 && fd[3] >= 0 && fd[4] >= 0);
    CHECK(FROM("2001:db8:1:2::7") < 0); fd[5] = FROM("2001:db8:1:3::7"); CHECK(fd[5] >= 0);
    close(fd[0]); pump(); fd[0] = FROM("1.2.3.4"); CHECK(fd[0] >= 0);
    for (i = 0u; i < 6u; i++) close(fd[i]);
    pump(); CHECK(opened == closed);
    for (i = 0u; i < 5u; i++) { fd[i] = browser("Origin: http://game.example\r\n"); CHECK(fd[i] >= 0); }      /* no header: this machine */
    for (i = 0u; i < 5u; i++) close(fd[i]);
    server_stop();
}

static void session_make(MsSession **out, MsRole role, MsU64 seed)
{
    MsSessionConfig c; MsU64 size; void *memory;
    ms_session_config_init(&c); c.role = role; c.schema_id = SCHEMA; c.frame_size = sizeof(Frame); c.input_size = sizeof(Input); c.slot_count = GUESTS + 1u; c.random_seed = seed; c.use_zstd = 0;
    size = ms_session_memory_size(&c); memory = malloc((size_t)size); CHECK(size != 0u && memory != NULL);
    *out = ms_session_init(memory, size, &c); CHECK(*out != NULL);
    if (role == MS_ROLE_CLIENT) { MsAddress a = ms_address_opaque_make(1u); ms_session_client_server_set(*out, &a); }
}

static void both_ways(void)
{   /* one MsSession, two desktop players and a browser: all of them see the same world */
    MsServerConfig c; MsServerStats s; MsSession *player[3]; MsClient *client[2]; Frame frame; char address[32]; MsU32 t, i, k; int fd; MsU8 p[MS_DATAGRAM], f[MS_DATAGRAM + 16u]; MsU32 length; MsAddress to, me = ms_address_opaque_make(1u);
    static MsU8 stream[1 << 20]; size_t held = 0u;
    config_make(&c); server_start(&c); session_make(&session, MS_ROLE_HOST, 7u);
    {   /* strangers over UDP: too short, other schema, no greeting */
        MsClient *stranger; sprintf(address, "127.0.0.1:%u", (unsigned)ms_server_port(server)); stranger = ms_client_open(address, 1u); CHECK(stranger != NULL);
        memset(p, 0, sizeof p); ms_client_send(stranger, p, 10u); ms_client_send(stranger, p, 100u); ms_internal_u32_write_le(p, MS_WIRE_MAGIC); ms_internal_u32_write_le(p + 4, SCHEMA + 1u); ms_internal_u32_write_le(p + 8, MS_PKT_HELLO); ms_client_send(stranger, p, 100u);
        ms_internal_u32_write_le(p + 4, SCHEMA); ms_internal_u32_write_le(p + 8, MS_PKT_INPUT); ms_client_send(stranger, p, 100u); pump(); CHECK(opened == 0u); ms_client_close(stranger);
    }
    for (i = 0u; i < 3u; i++) session_make(&player[i], MS_ROLE_CLIENT, 100u + i);
    client[0] = ms_client_open(address, 1u); client[1] = ms_client_open("localhost", ms_server_port(server)); CHECK(client[0] != NULL && client[1] != NULL);
    fd = browser("Origin: http://game.example\r\n"); CHECK(fd >= 0);
    memset(&frame, 0, sizeof frame);
    for (t = 1u; t <= 120u; t++)
    {
        now += 1.0 / 60.0;
        for (i = 0u; i < 3u; i++)
        {
            Input in; in.value = 1000u * (i + 1u) + t;
            ms_session_time_advance(player[i], now); ms_session_client_input_queue(player[i], &in);
            while (ms_session_packet_pop(player[i], &to, p, sizeof p, &length)) { if (i < 2u) CHECK(ms_client_send(client[i], p, length)); else put(fd, f, frame_make(f, 0x82u, p, length)); }
        }
        pump();
        ms_session_time_advance(session, now); frame.tick = t; for (k = 0u; k < 40u; k++) frame.noise[(t * 131u + k * 17u) % 3000u] = (MsU8)(t + k);
        for (k = 1u; k <= GUESTS; k++) { Input in; in.value = 0u; frame.seen[k] = ms_session_host_input_get(session, k, &in) != 0u ? in.value / 1000u : 0u; }
        ms_session_host_publish(session, &frame);
        while (ms_session_packet_pop(session, &to, p, sizeof p, &length)) ms_session_send_account(session, length, ms_server_send_to(server, &to, p, length));
        pump();
        for (i = 0u; i < 2u; i++) while ((length = ms_client_receive(client[i], p, sizeof p)) != 0u) ms_session_packet_receive(player[i], &me, p, length, now);
        for (;;) { ssize_t n = recv(fd, stream + held, sizeof stream - held, 0); if (n <= 0) break; held += (size_t)n; }
        {   size_t at = 0u; while (held - at >= 4u) { MsU32 head = (stream[at + 1u] & 127u) == 126u ? 4u : 2u, size = head == 4u ? (MsU32)stream[at + 2u] << 8 | stream[at + 3u] : stream[at + 1u]; if (held - at < head + size) break; ms_session_packet_receive(player[2], &me, stream + at + head, size, now); at += head + size; }
            memmove(stream, stream + at, held - at); held -= at; }
    }
    for (i = 0u; i < 3u; i++) { const Frame *got = (const Frame *)ms_session_client_frame_latest(player[i]); CHECK(got != NULL && got->tick == 120u && !memcmp(got, &frame, sizeof frame)); }
    CHECK(frame.seen[1] * frame.seen[2] * frame.seen[3] == 6u && opened == 3u && closed == 0u);
    s = ms_server_stats_get(server); CHECK(s.guests == 3u && s.packets_skipped == 0u && s.packets_refused == 0u);
    /* the same desktop program comes back after a silence, and is somebody new; the browser stays */
    for (t = 0u; t < 10u; t++) { Input in; in.value = 3000u; now += 1.0; ms_session_client_input_queue(player[2], &in); while (ms_session_packet_pop(player[2], &to, p, sizeof p, &length)) put(fd, f, frame_make(f, 0x82u, p, length)); pump(); }
    CHECK(closed == 2u && opened == 3u);
    free(player[0]); session_make(&player[0], MS_ROLE_CLIENT, 999u); { Input in; in.value = 1u; ms_session_time_advance(player[0], now); ms_session_client_input_queue(player[0], &in); }
    while (ms_session_packet_pop(player[0], &to, p, sizeof p, &length)) ms_client_send(client[0], p, length);
    pump(); CHECK(opened == 4u && ms_server_stats_get(server).guests == 2u);
    close(fd); ms_client_close(client[0]); ms_client_close(client[1]); for (i = 0u; i < 3u; i++) free(player[i]);
    server_stop(); free(session); session = NULL;
}

static void nonsense(void)
{   /* thousands of broken requests and broken messages; the sanitizers watch */
    static const char *const parts[] = { "GET ", "HEAD ", "/", "/play", " HTTP/1.1", "\r\n", "\r\n\r\n", "Upgrade: websocket\r\n", "Sec-WebSocket-Key: ", "dGhlIHNhbXBsZSBub25jZQ==", "Sec-WebSocket-Version: 13\r\n", "Origin: http://a\r\nHost: a\r\n", ":", "?", "\xff\x00\x01", "If-None-Match", "X-Forwarded-For: ,,::1\r\n" };
    MsServerConfig c; MsU64 random = 42u; MsU32 round; int fd, ended;
    config_make(&c); c.address_header = "X-Forwarded-For"; server_start(&c);
    for (round = 0u; round < 1500u; round++)
    {
        MsU8 b[2048]; size_t n = 0u; MsU32 count = ms_internal_prng_next_nonzero(&random) % 24u, i;
        now += 0.05;
        if (round % 2u == 0u) { fd = dial(); for (i = 0u; i < count; i++) { const char *part = parts[ms_internal_prng_next_nonzero(&random) % (sizeof parts / sizeof parts[0])]; memcpy(b + n, part, strlen(part)); n += strlen(part); } }
        else
        {
            fd = browser("Origin: http://game.example\r\n"); if (fd < 0) { pump(); continue; }
            for (i = 0u; i < count; i++) { MsU8 data[200]; MsU32 size = ms_internal_prng_next_nonzero(&random) % 70u; memset(data, (int)i, sizeof data); n += frame_make(b + n, 0x82u, data, size); }
            for (i = 0u; n > 0u && i < 3u; i++) b[ms_internal_prng_next_nonzero(&random) % n] = (MsU8)ms_internal_prng_next_nonzero(&random);
        }
        if (n > 0u) { ssize_t ignored = send(fd, b, n, MSG_NOSIGNAL); (void)ignored; }
        if (round % 3u == 0u) (void)get(fd, reply, sizeof reply, &ended); else pump();
        close(fd);
    }
    now += 60.0; pump(); CHECK(opened == closed && ms_server_stats_get(server).connections == 0u && ms_server_stats_get(server).guests == 0u);
    printf("server: %u visits of nonsense, %u packets among it\n", (unsigned)opened, (unsigned)packets);
    server_stop();
}

int main(int argc, char **argv)
{
    MsServerConfig c; MsServer *other;
    page(argc > 1 ? argv[1] : "build"); websocket(); floods(); addresses(); both_ways(); nonsense();
    /* a port that is taken is an error, not a surprise */
    config_make(&c); server_start(&c); c.port = ms_server_port(server); other = ms_server_open(&c); CHECK(other == NULL && errno == EADDRINUSE); server_stop();
    printf("server: all fine\n");
    return 0;
}
