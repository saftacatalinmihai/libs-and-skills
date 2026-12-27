/* net.c: connections, what waits to be sent on them, and WebSocket frames.
 *
 * A message that goes to many people is encoded once, into a Blob. Every connection's queue
 * then holds a pointer to it, and the kernel copies it straight from there. A connection that
 * is quiet costs one Conn and no buffers: bytes are read into one shared buffer, and only an
 * incomplete rest is kept. */
#include <ctype.h>
#include <errno.h>
#include <sys/epoll.h>
#include <sys/random.h>
#include <sys/sendfile.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <unistd.h>

#define SLOW_BYTES     (16u * 1024u * 1024u)  /* unsent bytes after which a stuck client is dropped */
#define GATHER_MAX     64u
#define FRAME_HEAD_MAX 10u

/* Bytes to send, shared by everyone who gets them; they follow the struct. `packed` is the same
   message compressed, for the clients that can read that. */
typedef struct Blob { struct Blob *packed; U32 references; U32 size; } Blob;
typedef struct Pending { Blob *blob; U64 at, size; int file; } Pending;   /* bytes of a blob, or of a file */

typedef enum ConnState { CS_HTTP, CS_SOCKET, CS_CLOSING, CS_DEAD } ConnState;

typedef struct Room Room;
typedef struct Group Group;

typedef struct Conn {
    int fd;
    U32 index;                       /* in server.conns */
    ConnState state;
    U8 is_dirty, waits_to_write, closes_after, waits_for_snapshot;
    U8 ready, can_edit, introduced, announce, view_moved;    /* in a room */
    U8 changed, needs_key;           /* live cursors, see crowd.c */
    U8 fragment_opcode;              /* of the unfinished message, with FRAME_PACKED if it is */
    U8 can_unpack;                   /* the client agreed to compressed messages */
    U32 slot, follow, followers;
    U64 body_left;                   /* of a request, to be ignored */
    S64 heard, budget_at;            /* milliseconds */
    F64 budget;
    Buffer in;                       /* an incomplete request or frame */
    Buffer message;                  /* the fragments of one message */
    Pending *out;
    U32 out_at, out_count, out_capacity;
    U64 out_bytes;
    Room *room;
    Group *group;
    Buffer name;                     /* as JSON, with quotes */
    char color[8];
    Person told, sent;               /* my state as I sent it, and as the others know it */
} Conn;

typedef struct ConnList { Conn **items; U32 count, capacity; } ConnList;

internal void conn_list_push(ConnList *list, Conn *conn)
{
    if (list->count == list->capacity) {
        list->capacity = list->capacity == 0 ? 64u : list->capacity * 2u;
        list->items = (Conn **)realloc(list->items, list->capacity * sizeof *list->items);
        if (list->items == NULL) abort();
    }
    list->items[list->count] = conn;
    list->count += 1;
}

static struct {
    int epoll;
    ConnList conns, dirty;
    S64 now;                         /* milliseconds, monotonic; read once per turn of the loop */
    U64 bytes_out, messages_out;
    z_stream deflate, inflate;       /* for messages, see frame_make_packed() */
    Buffer unpacked;
} net;

/* ---- Small tools ---- */

internal U32 rotate_left(U32 value, U32 by) { return value << by | value >> (32u - by); }

/* SHA-1, which the WebSocket handshake asks for. It protects nothing here. */
internal void sha1_compute(const U8 *data, U64 size, U8 out[20])
{
    U32 h[5], w[80], i;
    U64 total = (size + 9u + 63u) / 64u * 64u, block;
    h[0] = 0x67452301u; h[1] = 0xEFCDAB89u; h[2] = 0x98BADCFEu; h[3] = 0x10325476u; h[4] = 0xC3D2E1F0u;
    for (block = 0; block < total; block += 64) {
        U32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (i = 0; i < 64; i += 1) {
            U64 at = block + i;
            U32 byte = at < size ? data[at] : at == size ? 0x80u : at >= total - 8u ? (U32)(size * 8u >> (8u * (total - 1u - at)) & 0xFFu) : 0u;
            w[i / 4] = i % 4 == 0 ? byte << 24 : w[i / 4] | byte << (24u - 8u * (i % 4));
        }
        for (i = 16; i < 80; i += 1) w[i] = rotate_left(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        for (i = 0; i < 80; i += 1) {
            U32 f = i < 20 ? ((b & c) | (~b & d)) + 0x5A827999u : i < 40 ? (b ^ c ^ d) + 0x6ED9EBA1u : i < 60 ? ((b & c) | (b & d) | (c & d)) + 0x8F1BBCDCu : (b ^ c ^ d) + 0xCA62C1D6u;
            U32 next = rotate_left(a, 5) + f + e + w[i];
            e = d; d = c; c = rotate_left(b, 30); b = a; a = next;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    for (i = 0; i < 20; i += 1) out[i] = (U8)(h[i / 4] >> (24u - 8u * (i % 4)));
}

/* `out` needs 4 * ((size + 2) / 3) + 1 bytes. For links: no padding, and no letters that need escaping. */
internal void base64_write(const U8 *data, U32 size, int for_links, char *out)
{
    const char *letters = for_links ? "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_" : "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    U32 i;
    for (i = 0; i < size; i += 3) {
        U32 left = size - i, bits = (U32)data[i] << 16 | (left > 1 ? (U32)data[i + 1] << 8 : 0u) | (left > 2 ? (U32)data[i + 2] : 0u);
        *out++ = letters[bits >> 18];
        *out++ = letters[bits >> 12 & 63u];
        if (left > 1) *out++ = letters[bits >> 6 & 63u]; else if (!for_links) *out++ = '=';
        if (left > 2) *out++ = letters[bits & 63u]; else if (!for_links) *out++ = '=';
    }
    *out = 0;
}

internal void random_text_write(U32 bytes, char *out)
{
    U8 data[32];
    if (bytes > sizeof data || getrandom(data, bytes, 0) != (ssize_t)bytes) abort();
    base64_write(data, bytes, 1, out);
}

/* ---- Blobs ---- */

internal U8 *blob_data(Blob *blob) { return (U8 *)(blob + 1); }

internal Blob *blob_make(U64 size)
{
    Blob *blob = (Blob *)memory_allocate(sizeof *blob + size);
    blob->packed = NULL;
    blob->references = 1;
    blob->size = (U32)size;
    return blob;
}

internal Blob *blob_from_slice(Slice slice)
{
    Blob *blob = blob_make(slice.size);
    if (slice.size != 0) memcpy(blob_data(blob), slice.str, (size_t)slice.size);
    return blob;
}

internal void blob_release(Blob *blob)
{
    blob->references -= 1;
    if (blob->references != 0) return;
    if (blob->packed != NULL) blob_release(blob->packed);
    free(blob);
}

enum { WS_CONTINUE = 0, WS_TEXT = 1, WS_BINARY = 2, WS_CLOSE = 8, WS_PING = 9, WS_PONG = 10 };

#define FRAME_PACKED 0x40u               /* the bit that says so in the first byte of a frame */

/* A whole message as one WebSocket frame. Frames to clients are not masked, so all get the same bytes. */
internal Blob *frame_make(U32 opcode, Slice payload)
{
    U8 head[FRAME_HEAD_MAX];
    U32 head_size = 2, i;
    Blob *blob;
    head[0] = (U8)(0x80u | opcode);
    if (payload.size < 126) head[1] = (U8)payload.size;
    else if (payload.size < 65536) { head[1] = 126; head[2] = (U8)(payload.size >> 8); head[3] = (U8)payload.size; head_size = 4; }
    else { head[1] = 127; for (i = 0; i < 8; i += 1) head[2 + i] = (U8)(payload.size >> (56u - 8u * i)); head_size = 10; }
    blob = blob_make(head_size + payload.size);
    memcpy(blob_data(blob), head, head_size);
    if (payload.size != 0) memcpy(blob_data(blob) + head_size, payload.str, (size_t)payload.size);
    return blob;
}

/* ---- Compressed messages (permessage-deflate, RFC 7692) ----
 *
 * Every message is compressed on its own, without the ones before it. That gives up a little
 * size, but then one compressed copy serves everybody, and connections need no memory for it. */

internal void messages_init(void)
{
    memset(&net.deflate, 0, sizeof net.deflate); /* zlib asks for zeroed streams */
    memset(&net.inflate, 0, sizeof net.inflate);
    if (deflateInit2(&net.deflate, 6, Z_DEFLATED, -13, 6, Z_DEFAULT_STRATEGY) != Z_OK || inflateInit2(&net.inflate, -15) != Z_OK) abort();
    buffer_init(&net.unpacked);
}

/* A text message for many people: plain, and compressed if that is smaller. */
internal Blob *frame_make_packed(Slice payload)
{
    Blob *blob = frame_make(WS_TEXT, payload);
    z_stream *z = &net.deflate;
    Buffer packed;
    if (payload.size < 100) return blob;
    buffer_init(&packed);
    buffer_reserve(&packed, payload.size + 64);
    deflateReset(z);
    z->next_in = (Bytef *)payload.str;
    z->avail_in = (uInt)payload.size;
    z->next_out = packed.data;
    z->avail_out = (uInt)payload.size;      /* no room left: not worth it */
    if (deflate(z, Z_SYNC_FLUSH) == Z_OK && z->avail_out > 0 && z->total_out > 4)
        blob->packed = frame_make(FRAME_PACKED | WS_TEXT, slice_make(packed.data, z->total_out - 4)); /* the format leaves out 00 00 ff ff */
    buffer_free(&packed);
    return blob;
}

/* Returns 0 if it is damaged or longer than `most`. The result is valid until the next call. */
internal int message_unpack(Slice packed, U64 most, Slice *out)
{
    static const U8 TAIL[4] = { 0, 0, 0xff, 0xff };
    z_stream *z = &net.inflate;
    U32 part;
    inflateReset(z);
    net.unpacked.size = 0;
    for (part = 0; part < 2; part += 1) {
        z->next_in = part == 0 ? (Bytef *)packed.str : (Bytef *)TAIL;
        z->avail_in = part == 0 ? (uInt)packed.size : 4u;
        do {
            int result;
            U64 room;
            buffer_reserve(&net.unpacked, 4096);
            room = net.unpacked.capacity - net.unpacked.size;
            z->next_out = net.unpacked.data + net.unpacked.size;
            z->avail_out = (uInt)room;
            result = inflate(z, Z_SYNC_FLUSH);
            net.unpacked.size += room - z->avail_out;
            if (net.unpacked.size > most || (result != Z_OK && result != Z_BUF_ERROR)) return 0;
            if (result == Z_BUF_ERROR && z->avail_out != 0) break;
        } while (z->avail_in != 0 || z->avail_out == 0);
    }
    *out = buffer_slice(&net.unpacked, 0);
    return 1;
}

/* ---- Connections ---- */

internal void conn_touch(Conn *conn)
{
    if (conn->is_dirty) return;
    conn->is_dirty = 1;
    conn_list_push(&net.dirty, conn);
}

internal void conn_out_clear(Conn *conn)
{
    U32 i;
    for (i = conn->out_at; i < conn->out_count; i += 1) {
        if (conn->out[i].blob != NULL) blob_release(conn->out[i].blob);
        if (conn->out[i].file >= 0) close(conn->out[i].file);
    }
    conn->out_at = conn->out_count = 0;
    conn->out_bytes = 0;
}

/* Gone at once. The memory follows at the end of the turn. */
internal void conn_abort(Conn *conn)
{
    if (conn->state == CS_DEAD) return;
    conn->state = CS_DEAD;
    conn_out_clear(conn);
    close(conn->fd); /* leaves the epoll set by itself */
    conn->fd = -1;
    conn_touch(conn);
}

internal void conn_push(Conn *conn, Pending pending)
{
    if (conn->out_count == conn->out_capacity) {
        if (conn->out_at > conn->out_capacity / 2) {
            memmove(conn->out, conn->out + conn->out_at, (conn->out_count - conn->out_at) * sizeof *conn->out);
            conn->out_count -= conn->out_at;
            conn->out_at = 0;
        } else {
            conn->out_capacity = conn->out_capacity == 0 ? 4u : conn->out_capacity * 2u;
            conn->out = (Pending *)realloc(conn->out, conn->out_capacity * sizeof *conn->out);
            if (conn->out == NULL) abort();
        }
    }
    conn->out[conn->out_count] = pending;
    conn->out_count += 1;
    conn->out_bytes += pending.size;
    conn_touch(conn);
}

/* Queues a blob; the caller keeps its own reference. It leaves at the end of the turn. */
internal void conn_send(Conn *conn, Blob *blob)
{
    Pending pending;
    if (conn->state == CS_DEAD || conn->state == CS_CLOSING) return;
    if (conn->out_bytes > SLOW_BYTES && conn->state == CS_SOCKET) { conn_abort(conn); return; }
    if (conn->can_unpack && blob->packed != NULL) blob = blob->packed;
    blob->references += 1;
    pending.blob = blob;
    pending.at = 0;
    pending.size = blob->size;
    pending.file = -1;
    net.messages_out += 1;
    conn_push(conn, pending);
}

internal void conn_send_file(Conn *conn, int file, U64 size)
{
    Pending pending;
    pending.blob = NULL;
    pending.at = 0;
    pending.size = size;
    pending.file = file;
    conn_push(conn, pending);
}

internal void conn_send_frame(Conn *conn, U32 opcode, Slice payload)
{
    Blob *blob = frame_make(opcode, payload);
    conn_send(conn, blob);
    blob_release(blob);
}

internal void conn_send_buffer(Conn *conn, const Buffer *text) { conn_send_frame(conn, WS_TEXT, buffer_slice(text, 0)); }

/* Says goodbye with a code the browser can read, then closes once everything is sent. */
internal void conn_close(Conn *conn, U32 code, const char *reason)
{
    U8 payload[125];
    U64 size = strlen(reason);
    if (conn->state != CS_SOCKET) return;
    payload[0] = (U8)(code >> 8);
    payload[1] = (U8)code;
    if (size > sizeof payload - 2) size = sizeof payload - 2;
    memcpy(payload + 2, reason, (size_t)size);
    conn_send_frame(conn, WS_CLOSE, slice_make(payload, code == 0 ? 0 : size + 2));
    if (conn->state != CS_SOCKET) return;
    conn->state = CS_CLOSING;
    conn->closes_after = 1;
    conn->heard = net.now;
    conn_touch(conn);
}

internal void conn_watch(Conn *conn, int also_write)
{
    struct epoll_event event;
    if (conn->waits_to_write == also_write) return;
    conn->waits_to_write = (U8)also_write;
    event.events = EPOLLIN | EPOLLRDHUP | (also_write ? (U32)EPOLLOUT : 0u);
    event.data.ptr = conn;
    epoll_ctl(net.epoll, EPOLL_CTL_MOD, conn->fd, &event);
}

/* Sends as much as the socket takes, many messages in one system call. */
internal void conn_flush(Conn *conn)
{
    while (conn->state != CS_DEAD && conn->out_at < conn->out_count) {
        ssize_t sent;
        Pending *first = &conn->out[conn->out_at];
        if (first->file >= 0) {
            sent = sendfile(conn->fd, first->file, NULL, (size_t)(first->size < (1u << 20) ? first->size : (1u << 20)));
            if (sent == 0) { conn_abort(conn); return; } /* the file is shorter than it was */
        } else {
            struct iovec parts[GATHER_MAX];
            struct msghdr message;
            U32 count = 0;
            while (count < GATHER_MAX && conn->out_at + count < conn->out_count && conn->out[conn->out_at + count].file < 0) {
                Pending *pending = &conn->out[conn->out_at + count];
                parts[count].iov_base = blob_data(pending->blob) + pending->at;
                parts[count].iov_len = (size_t)pending->size;
                count += 1;
            }
            memset(&message, 0, sizeof message);
            message.msg_iov = parts;
            message.msg_iovlen = count;
            sent = sendmsg(conn->fd, &message, MSG_NOSIGNAL | MSG_DONTWAIT);
        }
        if (sent < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) conn_watch(conn, 1); else conn_abort(conn);
            return;
        }
        net.bytes_out += (U64)sent;
        conn->out_bytes -= (U64)sent;
        while (sent > 0) {
            Pending *pending = &conn->out[conn->out_at];
            U64 part = (U64)sent < pending->size ? (U64)sent : pending->size;
            pending->at += part;
            pending->size -= part;
            sent -= (ssize_t)part;
            if (pending->size != 0) break;
            if (pending->blob != NULL) blob_release(pending->blob);
            if (pending->file >= 0) close(pending->file);
            conn->out_at += 1;
        }
    }
    if (conn->state == CS_DEAD) return;
    conn->out_at = conn->out_count = 0;
    conn_watch(conn, 0);
    /* The other end closes once it has read the goodbye; closing here could discard that. */
    if (conn->closes_after) { conn->closes_after = 0; conn->state = CS_CLOSING; conn->heard = net.now; shutdown(conn->fd, SHUT_WR); }
}

internal Conn *conn_create(int fd)
{
    struct epoll_event event;
    Conn *conn = (Conn *)memory_allocate(sizeof *conn);
    conn->fd = fd;
    conn->index = net.conns.count;
    conn->state = CS_HTTP;
    conn->is_dirty = conn->waits_to_write = conn->closes_after = conn->waits_for_snapshot = 0;
    conn->ready = conn->can_edit = conn->introduced = conn->announce = conn->view_moved = 0;
    conn->changed = conn->needs_key = conn->fragment_opcode = conn->can_unpack = 0;
    conn->slot = conn->follow = conn->followers = 0;
    conn->body_left = 0;
    conn->heard = conn->budget_at = net.now;
    conn->budget = 0;
    buffer_init(&conn->in);
    buffer_init(&conn->message);
    buffer_init(&conn->name);
    conn->out = NULL;
    conn->out_at = conn->out_count = conn->out_capacity = 0;
    conn->out_bytes = 0;
    conn->room = NULL;
    conn->group = NULL;
    conn->color[0] = 0;
    person_init(&conn->told);
    person_init(&conn->sent);
    event.events = EPOLLIN | EPOLLRDHUP;
    event.data.ptr = conn;
    if (epoll_ctl(net.epoll, EPOLL_CTL_ADD, fd, &event) != 0) { close(fd); free(conn); return NULL; }
    conn_list_push(&net.conns, conn);
    return conn;
}

internal void conn_free(Conn *conn)
{
    Conn *last = net.conns.items[net.conns.count - 1];
    net.conns.items[conn->index] = last;
    last->index = conn->index;
    net.conns.count -= 1;
    buffer_free(&conn->in);
    buffer_free(&conn->message);
    buffer_free(&conn->name);
    free(conn->out);
    free(conn);
}

/* ---- Reading frames ---- */

typedef struct Frame { U32 opcode; int is_last, is_packed; Slice payload; U64 total; } Frame;
typedef enum FrameResult { FR_WAIT, FR_DONE, FR_BAD, FR_TOO_LARGE } FrameResult;

/* Finds the frame at the start of `data` and unmasks it in place. FR_WAIT: `total` is what it needs, if known. */
internal FrameResult frame_read(U8 *data, U64 size, U64 most, int can_be_packed, Frame *frame)
{
    U64 length, head = 6, i;
    U8 mask[4], *payload;
    U64 wide;
    frame->total = 0;
    if (size < 2) return FR_WAIT;
    frame->opcode = data[0] & 15u;
    frame->is_last = data[0] >> 7;
    frame->is_packed = (data[0] & FRAME_PACKED) != 0;
    if ((data[0] & 0x30u) != 0 || (data[1] & 0x80u) == 0) return FR_BAD; /* clients must mask */
    if (frame->is_packed && (!can_be_packed || (frame->opcode != WS_TEXT && frame->opcode != WS_BINARY))) return FR_BAD;
    length = data[1] & 127u;
    if (frame->opcode >= 8 && (length > 125 || !frame->is_last)) return FR_BAD;
    if (length == 126) {
        if (size < 4) return FR_WAIT;
        length = (U64)data[2] << 8 | data[3];
        head = 8;
    } else if (length == 127) {
        if (size < 10) return FR_WAIT;
        for (length = 0, i = 2; i < 10; i += 1) length = length << 8 | data[i];
        head = 14;
    }
    if (length > most) return FR_TOO_LARGE;
    frame->total = head + length;
    if (size < frame->total) return FR_WAIT;
    memcpy(mask, data + head - 4, 4);
    payload = data + head;
    memcpy(&wide, mask, 4);
    memcpy((U8 *)&wide + 4, mask, 4);
    for (i = 0; i + 8 <= length; i += 8) {
        U64 word;
        memcpy(&word, payload + i, 8);
        word ^= wide;
        memcpy(payload + i, &word, 8);
    }
    for (; i < length; i += 1) payload[i] ^= mask[i & 3u];
    frame->payload = slice_make(payload, length);
    return FR_DONE;
}
