/* main.c: the Archi editor's server. One file to compile, one process, one event loop.
 *
 *   archi-server                          settings: PORT, HOST, DATA_DIR, PUBLIC_DIR, TRUST_PROXY, CURSOR_KB
 *   archi-server backup <data> <backup>   copies every model that changed, while the server runs
 *
 * The loop sleeps until something arrives. Then, in one turn, it reads what every ready
 * connection sent, applies the edits, saves them all with one commit, and only then sends what
 * is queued for each connection with one system call. The busier it gets the more fits into a
 * turn, so the cost of an edit or a message falls as the load rises. A second thread sleeps
 * until a snapshot is needed. */
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <signal.h>
#include <sys/eventfd.h>
#include <sys/resource.h>

#include "base.h"
#include "json.c"
#include "model.c"
#include "store.c"
#define MARSHAL_STREAM_IMPLEMENTATION
#define MS_API static
#include "marshal_stream.h"
#include "../presence/presence.h"
#include "net.c"
#include "crowd.c"
#include "room.c"
#include "http.c"
#include "backup.c"

#define RECEIVE_SIZE  (256u * 1024u)
#define EVENTS_MAX    1024
#define QUIET_MS      90000       /* browsers say "ping" every 25 seconds */
#define TIDY_MS       30000
#define SWEEP_MS      (24ll * 3600 * 1000)

static volatile sig_atomic_t is_stopping;
internal void on_signal(int number) { (void)number; is_stopping = 1; }

internal S64 clock_milliseconds(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (S64)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

internal const char *setting(const char *name, const char *otherwise)
{
    const char *value = getenv(name);
    return value != NULL && value[0] != 0 ? value : otherwise;
}

internal int listener_open(const char *host, const char *port)
{
    struct addrinfo hints, *found = NULL;
    int fd, on = 1;
    memset(&hints, 0, sizeof hints);
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;
    if (getaddrinfo(host, port, &hints, &found) != 0 || found == NULL) return -1;
    fd = socket(found->ai_family, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd >= 0) setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    if (fd >= 0 && (bind(fd, found->ai_addr, found->ai_addrlen) != 0 || listen(fd, 4096) != 0)) { close(fd); fd = -1; }
    freeaddrinfo(found);
    return fd;
}

internal void listener_accept(int listener, int *spare)
{
    U32 i;
    for (i = 0; i < 256; i += 1) {
        int on = 1, fd = accept4(listener, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd < 0) {
            if (errno != EMFILE && errno != ENFILE) return;
            /* No file numbers left: use the spare one to turn this visitor away, or it would wait forever. */
            close(*spare);
            fd = accept4(listener, NULL, NULL, SOCK_CLOEXEC);
            if (fd >= 0) close(fd);
            *spare = open("/dev/null", O_RDONLY | O_CLOEXEC);
            return;
        }
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
        conn_create(fd);
    }
}

/* Reads once: what is left makes epoll report the connection again, after the others had their turn. */
internal void conn_receive(Conn *conn, U8 *shared)
{
    int is_kept = conn->in.size != 0;
    U64 used, size;
    ssize_t got;
    if (is_kept) {
        if (conn->in.capacity - conn->in.size < 4096) buffer_reserve(&conn->in, 16384);
        got = recv(conn->fd, conn->in.data + conn->in.size, (size_t)(conn->in.capacity - conn->in.size), 0);
    } else got = recv(conn->fd, shared, RECEIVE_SIZE, 0);
    if (got < 0 && (errno == EAGAIN || errno == EINTR)) return;
    if (got <= 0) { conn_abort(conn); return; }
    conn->heard = net.now;
    if (is_kept) {
        conn->in.size += (U64)got;
        size = conn->in.size;
        used = conn_read(conn, conn->in.data, size);
        if (used == size) buffer_free(&conn->in);
        else if (used != 0) { memmove(conn->in.data, conn->in.data + used, (size_t)(size - used)); conn->in.size = size - used; }
    } else {
        used = conn_read(conn, shared, (U64)got);
        if (used != (U64)got && conn->state != CS_DEAD) buffer_append(&conn->in, shared + used, (U64)got - used);
    }
}

/* Sends what is queued and clears away who left. The list can grow meanwhile. */
internal void conns_flush(void)
{
    U32 i;
    for (i = 0; i < net.dirty.count; i += 1) {
        Conn *conn = net.dirty.items[i];
        conn->is_dirty = 0;
        if (conn->state != CS_DEAD && !conn->waits_to_write) conn_flush(conn);
        if (conn->state != CS_DEAD) continue;
        if (conn->is_dirty) continue; /* died just now: it is in the list again, further down */
        if (conn->room != NULL) room_leave(conn);
        conn_free(conn);
    }
    net.dirty.count = 0;
}

internal void snapshots_collect(void)
{
    SnapshotJob *job, *next;
    U64 count;
    if (read(writer_thread.event, &count, sizeof count) < 0) return;
    pthread_mutex_lock(&writer_thread.lock);
    job = writer_thread.finished;
    writer_thread.finished = NULL;
    pthread_mutex_unlock(&writer_thread.lock);
    for (; job != NULL; job = next) {
        next = job->next;
        room_snapshot_finish(job->room, job);
        snapshot_deliver(job->room);
        free(job);
    }
}

internal void quiet_conns_drop(void)
{
    U32 i;
    for (i = 0; i < net.conns.count; i += 1) {
        Conn *conn = net.conns.items[i];
        S64 quiet = net.now - conn->heard;
        /* A slow download still makes progress: `at` moves, and the kernel closes dead connections. */
        if (conn->state == CS_CLOSING ? quiet > 10000 && conn->out_bytes == 0 : quiet > QUIET_MS && !conn->waits_for_snapshot && (conn->state == CS_SOCKET || conn->out_bytes == 0)) conn_abort(conn);
    }
}

int main(int count, char **arguments)
{
    static struct epoll_event events[EVENTS_MAX];
    static U8 shared[RECEIVE_SIZE];
    static char listener_mark, snapshot_mark;
    const char *host = setting("HOST", "127.0.0.1"), *port = setting("PORT", "8788");
    struct epoll_event event;
    struct sigaction action;
    struct rlimit files;
    sigset_t blocked, unblocked;
    S64 tidy_at, sweep_at, minute_at;
    int listener, spare;
    U32 i;

    if (count == 4 && strcmp(arguments[1], "backup") == 0) return backup_run(arguments[2], arguments[3]);
    if (count != 1) { fprintf(stderr, "Usage: archi-server, or archi-server backup <data folder> <backup folder>\n"); return 2; }

    if (getrlimit(RLIMIT_NOFILE, &files) == 0) { files.rlim_cur = files.rlim_max; setrlimit(RLIMIT_NOFILE, &files); }
    umask(077);
    snprintf(rooms.folder, sizeof rooms.folder, "%s", setting("DATA_DIR", "data"));
    if (mkdir(rooms.folder, 0700) != 0 && errno != EEXIST) { fprintf(stderr, "cannot make %s: %s\n", rooms.folder, strerror(errno)); return 1; }
    sqlite3_config(SQLITE_CONFIG_PAGECACHE, NULL, 0, 0); /* no 20 pages in advance for each open model */
    sqlite3_config(SQLITE_CONFIG_MULTITHREAD);           /* every connection is used by one thread only */
    sqlite3_soft_heap_limit64(64 * 1024 * 1024);
    http.trust_proxy = strcmp(setting("TRUST_PROXY", "0"), "1") == 0;
    files_load(setting("PUBLIC_DIR", "public"), "");
    arena_init(&rooms.arena);
    buffer_init(&rooms.text);
    buffer_init(&rooms.inverse);
    buffer_init(&rooms.scratch);
    packer_init(&rooms.packer);
    messages_init();
    rooms.operations = (Operation *)memory_allocate(OPS_MAX * sizeof *rooms.operations);
    crowd.budget = strtod(setting("CURSOR_KB", "4000"), NULL) * 1000;
    if (!(crowd.budget >= 1000)) crowd.budget = 1000;
    crowd.due = TIME_NEVER;

    net.now = clock_milliseconds();
    net.epoll = epoll_create1(EPOLL_CLOEXEC);
    writer_thread.event = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    spare = open("/dev/null", O_RDONLY | O_CLOEXEC);
    listener = listener_open(host, port);
    if (listener < 0) { fprintf(stderr, "cannot listen on %s port %s: %s\n", host, port, strerror(errno)); return 1; }
    event.events = EPOLLIN;
    event.data.ptr = &listener_mark;
    epoll_ctl(net.epoll, EPOLL_CTL_ADD, listener, &event);
    event.data.ptr = &snapshot_mark;
    epoll_ctl(net.epoll, EPOLL_CTL_ADD, writer_thread.event, &event);

    /* Signals arrive only while the loop sleeps. */
    memset(&action, 0, sizeof action);
    action.sa_handler = on_signal;
    sigaction(SIGTERM, &action, NULL);
    sigaction(SIGINT, &action, NULL);
    signal(SIGPIPE, SIG_IGN);
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGTERM);
    sigaddset(&blocked, SIGINT);
    sigprocmask(SIG_BLOCK, &blocked, &unblocked);

    rooms_sweep();
    tidy_at = net.now + TIDY_MS;
    minute_at = net.now + 60000;
    sweep_at = net.now + SWEEP_MS;
    printf("Listening on http://%s:%s, models in %s\n", host, port, rooms.folder);
    fflush(stdout);

    while (!is_stopping) {
        S64 wake = crowd.due < sweep_at ? crowd.due : sweep_at;
        int ready, k;
        if ((net.conns.count != 0 || rooms.room_count != 0) && tidy_at < wake) wake = tidy_at;
        if (http.creator_count != 0 && minute_at < wake) wake = minute_at;
        wake -= clock_milliseconds();
        ready = epoll_pwait(net.epoll, events, EVENTS_MAX, wake < 0 ? 0 : (int)wake, &unblocked);
        net.now = clock_milliseconds();
        for (k = 0; k < ready; k += 1) {
            Conn *conn;
            if (events[k].data.ptr == &listener_mark) { listener_accept(listener, &spare); continue; }
            if (events[k].data.ptr == &snapshot_mark) { snapshots_collect(); continue; }
            conn = (Conn *)events[k].data.ptr;
            if (conn->state != CS_DEAD && (events[k].events & EPOLLOUT) != 0) { conn->waits_to_write = 1; conn_flush(conn); }
            if (conn->state != CS_DEAD && (events[k].events & (EPOLLIN | EPOLLRDHUP | EPOLLHUP | EPOLLERR)) != 0) conn_receive(conn, shared);
        }
        if (crowd.due <= net.now) rooms_share();
        if (minute_at <= net.now) { http.creator_count = 0; minute_at = net.now + 60000; }
        if (tidy_at <= net.now) { quiet_conns_drop(); rooms_tidy(); tidy_at = net.now + TIDY_MS; }
        if (sweep_at <= net.now) { rooms_sweep(); sweep_at = net.now + SWEEP_MS; }
        rooms_save();
        conns_flush();
    }

    for (i = 0; i < net.conns.count; i += 1) if (net.conns.items[i]->state == CS_SOCKET) conn_close(net.conns.items[i], 1012, "restarting");
    rooms_save();
    conns_flush();
    while (rooms.room_count != 0) room_close(0);
    return 0;
}
