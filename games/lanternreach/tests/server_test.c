/* server_test.c - a browser that behaves badly against the real server: it sends pings, or orders, as fast as it can
   and never reads. The server has to stay small, go on answering others in time, stop properly, and start again
   from what it saved, even when nobody had played yet. A save that is really damaged is still refused.
   server_test [SERVER [PORT]] */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define GROWS_AT_MOST 24000l        /* KB */
static unsigned port = 17977;
static int bad;
static void check(int good, const char *what) { printf("%-58s %s\n", what, good ? "fine" : "WRONG"); if (!good) bad = 1; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }

static int join(void)
{
    struct sockaddr_in a; struct timeval wait = { 3, 0 }; int s = socket(AF_INET, SOCK_STREAM, 0);
    memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    if (connect(s, (struct sockaddr *)&a, sizeof a)) { close(s); return -1; }
    return s;
}
/* Asks for /health; returns how long the answer took, or 99. */
static double health(void)
{
    char text[600]; double from = now(); int s = join(); ssize_t n;
    if (s < 0) return 99;
    snprintf(text, sizeof text, "GET /health HTTP/1.1\r\nHost: 127.0.0.1:%u\r\n\r\n", port);
    if (send(s, text, strlen(text), MSG_NOSIGNAL) < 0) { close(s); return 99; }
    n = recv(s, text, sizeof text - 1u, 0); close(s);
    return n > 12 && !memcmp(text, "HTTP/1.1 200", 12) ? now() - from : 99;
}
static int socket_open(void)
{
    char text[600]; int s = join(); ssize_t n;
    if (s < 0) return -1;
    snprintf(text, sizeof text, "GET / HTTP/1.1\r\nHost: 127.0.0.1:%u\r\nOrigin: http://127.0.0.1:%u\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: AAAAAAAAAAAAAAAAAAAAAA==\r\n\r\n", port, port);
    if (send(s, text, strlen(text), MSG_NOSIGNAL) < 0 || (n = recv(s, text, 12, MSG_WAITALL)) != 12 || memcmp(text, "HTTP/1.1 101", 12)) { close(s); return -1; }
    return s;
}
static long memory_of(pid_t who)
{
    char path[64], line[200]; long size = -1; FILE *f; snprintf(path, sizeof path, "/proc/%d/status", (int)who); f = fopen(path, "r"); if (!f) return -1;
    while (fgets(line, sizeof line, f)) if (sscanf(line, "VmRSS: %ld", &size) == 1) break;
    fclose(f); return size;
}
/* Sends frames of one kind for a while from a few connections. Returns the most memory seen. */
static long flood(pid_t server, unsigned op, unsigned length, int reads, double seconds, double *slowest)
{
    static unsigned char block[65536], away[65536]; unsigned size = 0, i; int s[4]; double end, next = 0; long most = 0;
    while (size + 6u + length <= sizeof block) { block[size] = (unsigned char)(0x80u | op); block[size + 1u] = (unsigned char)(0x80u | length); memset(block + size + 2u, 0, 4u + length); size += 6u + length; }
    for (i = 0; i < 4u; i++) { s[i] = socket_open(); if (s[i] >= 0) fcntl(s[i], F_SETFL, O_NONBLOCK); }
    { unsigned from[4] = { 0, 0, 0, 0 }; end = now() + seconds; *slowest = 0;
    while (now() < end)
    {
        for (i = 0; i < 4u; i++)
        {
            ssize_t n; if (s[i] < 0) continue;
            n = send(s[i], block + from[i], size - from[i], MSG_NOSIGNAL); if (n > 0) from[i] = (from[i] + (unsigned)n) % size; else if (n < 0 && errno != EAGAIN) { close(s[i]); s[i] = -1; }
            if (reads && s[i] >= 0) while (recv(s[i], away, sizeof away, 0) > 0) { }
        }
        if (now() > next) { double took = health(); long m = memory_of(server); if (took > *slowest) *slowest = took; if (m > most) most = m; if (m < 0) most = 1l << 40; next = now() + 0.2; if (most > 600000l) break; }
    } }
    for (i = 0; i < 4u; i++) if (s[i] >= 0) close(s[i]);
    return most;
}

static pid_t start(const char *path, const char *number, const char *save, const char *rules, const char *web)
{
    pid_t p = fork();
    if (!p) { execl(path, path, "--local", "--port", number, "--players", "32", "--travellers", "0", "--save", save, "--rules", rules, "--web", web, (char *)NULL); _exit(127); }
    return p;
}
static int stop(pid_t server)
{
    int i, status = -1; kill(server, SIGTERM); for (i = 0; i < 100 && waitpid(server, &status, WNOHANG) == 0; i++) usleep(50000);
    if (i == 100) { kill(server, SIGKILL); waitpid(server, &status, 0); }
    return status;
}

int main(int count, char **words)
{
    const char *path = count > 1 ? words[1] : "build/lanternreach-server"; char dir[] = "/tmp/lr_flood_XXXXXX", save[80], rules[80], number[16]; pid_t server; int i, status = 0; long before, most; double slowest;
    static const struct { unsigned op, length; int reads; const char *what; } KINDS[] = { { 9, 125, 0, "pings, never reading" }, { 9, 0, 1, "empty pings, reading" }, { 2, 60, 0, "orders, never reading" }, { 10, 0, 0, "pongs nobody asked for" } };
    if (count > 2) port = (unsigned)atoi(words[2]);
    if (!mkdtemp(dir)) return 1;
    snprintf(save, sizeof save, "%s/world.marshal", dir); snprintf(rules, sizeof rules, "%s/rules.marshal", dir); snprintf(number, sizeof number, "%u", port);
    server = start(path, number, save, rules, dir); if (server < 0) return 1;
    for (i = 0; i < 100 && health() > 90; i++) usleep(50000);
    before = memory_of(server); check(i < 100 && before > 0, "the server answers");
    for (i = 0; i < 4 && !bad; i++)
    {
        most = flood(server, KINDS[i].op, KINDS[i].length, KINDS[i].reads, 2.0, &slowest);
        printf("%s: from %ld to %ld KB, slowest answer %.0f ms\n", KINDS[i].what, before, most, slowest * 1000);
        check(most - before < GROWS_AT_MOST, "  it stays small"); check(slowest < 1.0, "  others are answered in time");
    }
    status = stop(server); check(WIFEXITED(status) && WEXITSTATUS(status) == 0, "it stops properly and saves");
    server = start(path, number, save, rules, dir); for (i = 0; i < 100 && health() > 90; i++) usleep(50000);
    check(i < 100, "it starts again from a save without characters"); stop(server);
    { char prev[100]; FILE *f = fopen(save, "r+b"); snprintf(prev, sizeof prev, "%s.prev", save); unlink(prev); if (f) { fseek(f, 200, SEEK_SET); fputs("rubbish", f); fclose(f); } }
    server = start(path, number, save, rules, dir); for (i = 0; i < 60 && waitpid(server, &status, WNOHANG) == 0; i++) usleep(50000);
    if (i == 60) status = stop(server);
    check(i < 60 && WIFEXITED(status) && WEXITSTATUS(status) == 1, "it refuses a damaged save instead of losing it");
    unlink(save); unlink(rules); { char other[100]; snprintf(other, sizeof other, "%s.prev", save); unlink(other); } rmdir(dir);
    puts(bad ? "server: WRONG" : "server: all fine"); return bad;
}
