/*
 * marshal_client.h - A player's end of marshal_server.h: UDP on a desktop, WebSocket in a browser
 *
 * The same five calls either way, so a game needs no #if for its network. It moves packets
 * and nothing else; an MsSession in the client role decides what they say.
 *
 * Usage:
 *   In ONE C/C++ translation unit:
 *       #define MARSHAL_CLIENT_IMPLEMENTATION
 *       #include "marshal_client.h"
 *   Desktop (POSIX): with -D_POSIX_C_SOURCE=200809L or a gnu dialect.
 *   Browser: Emscripten with a gnu dialect, and -lwebsocket.js when linking.
 *
 *   MsClient *client = ms_client_open("play.example.org", 7777);
 *   each frame:
 *       while ((n = ms_client_receive(client, packet, sizeof packet)) != 0)
 *           ms_session_packet_receive(session, &server, packet, n, now);
 *   each tick:
 *       while (ms_session_packet_pop(session, &to, packet, sizeof packet, &n))
 *           ms_client_send(client, packet, n);
 */
#ifndef MARSHAL_CLIENT_H
#define MARSHAL_CLIENT_H

#include "marshal_stream.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum MsClientState {
    MS_CLIENT_CONNECTING = 0,    /* a browser is still asking; packets sent now are lost, which a session makes good */
    MS_CLIENT_OPEN = 1,          /* over UDP always: whether anybody answers is for the session to find out */
    MS_CLIENT_CLOSED = 2         /* refused, full or gone. Close it and open another one to try again */
} MsClientState;

typedef struct MsClient MsClient;

/* address: "host" or "host:port". In a browser also a whole "wss://host/path", or "" for the
   server the page came from; there the port matters only if the address has none and is not "".
   NULL: no such host, or no memory. On a desktop the name is looked up while you wait. */
MS_API MsClient     *ms_client_open(const char *address, MsU16 port);
MS_API void          ms_client_close(MsClient *client);
MS_API MsClientState ms_client_state(const MsClient *client);
/* The next packet's length, or 0 when there is none. Give it room for MS_DATAGRAM bytes. */
MS_API MsU32         ms_client_receive(MsClient *client, MsU8 *dst, MsU32 capacity);
MS_API int           ms_client_send(MsClient *client, const MsU8 *bytes, MsU32 length);

#ifdef __cplusplus
}
#endif
#endif /* MARSHAL_CLIENT_H */

#ifdef MARSHAL_CLIENT_IMPLEMENTATION
#ifndef MARSHAL_CLIENT_IMPLEMENTATION_GUARD
#define MARSHAL_CLIENT_IMPLEMENTATION_GUARD

#include <stdio.h>
#include <stdlib.h>

#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
#include <emscripten/websocket.h>

#define MS_CLIENT_QUEUE 256u     /* packets between two frames: enough for a keyframe of 300 KB */

struct MsClient {
    EMSCRIPTEN_WEBSOCKET_T socket;
    MsClientState state;
    MsU32 head, tail;            /* count up for ever */
    MsU16 lengths[MS_CLIENT_QUEUE];
    MsU8  packets[MS_CLIENT_QUEUE][MS_DATAGRAM];
};

/* wss for a page that came over https, because browsers refuse anything else there. */
EM_JS(int, ms_internal_client_url, (char *out, int capacity, const char *address, int port), {
    var a = UTF8ToString(address), url, i;
    if (a.indexOf("://") >= 0) url = a;
    else
    {
        if (a === "") a = location.host;
        else if (a.indexOf(":") < 0) a += ":" + port;
        url = (location.protocol === "https:" ? "wss://" : "ws://") + a + "/play";
    }
    if (url.length >= capacity) return 0;
    for (i = 0; i < url.length; i++) HEAPU8[out + i] = url.charCodeAt(i);
    HEAPU8[out + url.length] = 0;
    return 1;
});

static EM_BOOL ms_internal_client_on_open(int type, const EmscriptenWebSocketOpenEvent *e, void *user)
{
    (void)type; (void)e;
    ((MsClient *)user)->state = MS_CLIENT_OPEN;
    return EM_TRUE;
}
static EM_BOOL ms_internal_client_on_message(int type, const EmscriptenWebSocketMessageEvent *e, void *user)
{
    MsClient *c = (MsClient *)user;
    (void)type;
    if (!e->isText && e->numBytes > 0u && e->numBytes <= MS_DATAGRAM && c->head - c->tail < MS_CLIENT_QUEUE)
    {   /* a page in the background reads nothing: what does not fit is lost, as with UDP */
        MsU32 at = c->head++ % MS_CLIENT_QUEUE;
        memcpy(c->packets[at], e->data, e->numBytes);
        c->lengths[at] = (MsU16)e->numBytes;
    }
    return EM_TRUE;
}
static EM_BOOL ms_internal_client_on_error(int type, const EmscriptenWebSocketErrorEvent *e, void *user)
{
    (void)type; (void)e;
    ((MsClient *)user)->state = MS_CLIENT_CLOSED;
    return EM_TRUE;
}
static EM_BOOL ms_internal_client_on_close(int type, const EmscriptenWebSocketCloseEvent *e, void *user)
{
    (void)type; (void)e;
    ((MsClient *)user)->state = MS_CLIENT_CLOSED;
    return EM_TRUE;
}

MS_API MsClient *ms_client_open(const char *address, MsU16 port)
{
    EmscriptenWebSocketCreateAttributes attributes;
    char url[512];
    MsClient *c;
    if (!emscripten_websocket_is_supported() || !ms_internal_client_url(url, (int)sizeof url, address, (int)port)) return NULL;
    c = (MsClient *)calloc(1u, sizeof *c);
    if (c == NULL) return NULL;
    emscripten_websocket_init_create_attributes(&attributes);
    attributes.url = url;
    attributes.protocols = NULL;
    attributes.createOnMainThread = EM_TRUE;
    c->socket = emscripten_websocket_new(&attributes);
    if (c->socket <= 0) { free(c); return NULL; }
    emscripten_websocket_set_onopen_callback(c->socket, c, ms_internal_client_on_open);
    emscripten_websocket_set_onmessage_callback(c->socket, c, ms_internal_client_on_message);
    emscripten_websocket_set_onerror_callback(c->socket, c, ms_internal_client_on_error);
    emscripten_websocket_set_onclose_callback(c->socket, c, ms_internal_client_on_close);
    return c;
}

MS_API void ms_client_close(MsClient *c)
{
    if (c == NULL) return;
    /* no callback may find the freed memory */
    emscripten_websocket_set_onopen_callback(c->socket, NULL, NULL);
    emscripten_websocket_set_onmessage_callback(c->socket, NULL, NULL);
    emscripten_websocket_set_onerror_callback(c->socket, NULL, NULL);
    emscripten_websocket_set_onclose_callback(c->socket, NULL, NULL);
    emscripten_websocket_close(c->socket, 1000, NULL);
    emscripten_websocket_delete(c->socket);
    free(c);
}

MS_API MsClientState ms_client_state(const MsClient *c) { return c->state; }

MS_API MsU32 ms_client_receive(MsClient *c, MsU8 *dst, MsU32 capacity)
{
    while (c->tail != c->head)
    {
        MsU32 at = c->tail++ % MS_CLIENT_QUEUE, length = c->lengths[at];
        if (length > capacity) continue;
        memcpy(dst, c->packets[at], length);
        return length;
    }
    return 0u;
}

MS_API int ms_client_send(MsClient *c, const MsU8 *bytes, MsU32 length)
{
    if (c->state != MS_CLIENT_OPEN || length == 0u || length > MS_DATAGRAM) return 0;
    return emscripten_websocket_send_binary(c->socket, (void *)bytes, length) == EMSCRIPTEN_RESULT_SUCCESS;
}

#elif defined(_WIN32)
#error "marshal_client.h: the desktop half is written for POSIX sockets"
#else
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

struct MsClient { int fd; };

MS_API MsClient *ms_client_open(const char *address, MsU16 port)
{
    struct addrinfo want, *found = NULL;
    char host[256], service[16];
    const char *colon = strrchr(address, ':');
    size_t length = colon != NULL ? (size_t)(colon - address) : strlen(address);
    MsClient *c;
    int flags;
    if (length == 0u || length >= sizeof host || (colon != NULL && strlen(colon + 1) >= sizeof service)) { errno = EINVAL; return NULL; }
    memcpy(host, address, length);
    host[length] = 0;
    if (colon != NULL) strcpy(service, colon + 1);
    else sprintf(service, "%u", (unsigned)port);
    memset(&want, 0, sizeof want);
    want.ai_family = AF_INET;           /* as the server */
    want.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host, service, &want, &found) != 0 || found == NULL) { errno = EHOSTUNREACH; return NULL; }
    c = (MsClient *)malloc(sizeof *c);
    if (c != NULL)
    {
        c->fd = socket(found->ai_family, SOCK_DGRAM, 0);
        flags = c->fd >= 0 ? fcntl(c->fd, F_GETFL, 0) : -1;
        /* connected: datagrams from anybody else never reach us */
        if (flags < 0 || fcntl(c->fd, F_SETFL, flags | O_NONBLOCK) != 0 || connect(c->fd, found->ai_addr, found->ai_addrlen) != 0)
        {
            if (c->fd >= 0) close(c->fd);
            free(c);
            c = NULL;
        }
    }
    freeaddrinfo(found);
    return c;
}

MS_API void ms_client_close(MsClient *c)
{
    if (c == NULL) return;
    close(c->fd);
    free(c);
}

MS_API MsClientState ms_client_state(const MsClient *c) { (void)c; return MS_CLIENT_OPEN; }

MS_API MsU32 ms_client_receive(MsClient *c, MsU8 *dst, MsU32 capacity)
{
    int attempt;
    for (attempt = 0; attempt < 4; attempt++)
    {   /* an error here is an old "nobody listens there": the server may be back by now */
        ssize_t n = recv(c->fd, dst, capacity, 0);
        if (n > 0) return (MsU32)n;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
    }
    return 0u;
}

MS_API int ms_client_send(MsClient *c, const MsU8 *bytes, MsU32 length)
{
    return length > 0u && length <= MS_DATAGRAM && send(c->fd, bytes, length, 0) == (ssize_t)length;
}
#endif

#endif /* MARSHAL_CLIENT_IMPLEMENTATION_GUARD */
#endif /* MARSHAL_CLIENT_IMPLEMENTATION */
