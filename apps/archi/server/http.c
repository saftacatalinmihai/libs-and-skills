/* http.c: the files of the editor, the small API, and the step from HTTP to a WebSocket.
 *
 * Every file is read, compressed and given its headers once, at the start. Answering a request
 * for one is then queueing a pointer. TLS is the work of the web server or tunnel in front. */
#include <ctype.h>
#include <strings.h>

#define REQUEST_MAX        16384u
#define CREATE_PER_MINUTE  20u            /* new models per address */
#define CREATORS_MAX       4096u

/* plausible.io is named for public/js/stats.js, which counts visits on the public site. */
#define COMMON_HEADERS \
    "content-security-policy: default-src 'self'; script-src 'self' 'wasm-unsafe-eval' https://plausible.io; style-src 'self' 'unsafe-inline'; img-src 'self' data: blob:;" \
    " connect-src 'self' https://plausible.io; object-src 'none'; base-uri 'none'; form-action 'none'; frame-ancestors 'self' https://mihai-safta.dev\r\n" \
    "referrer-policy: no-referrer\r\nx-content-type-options: nosniff\r\n"

typedef struct StaticFile {
    char path[128];                       /* as in the URL */
    char tag[40];                         /* the ETag, with quotes */
    Blob *plain, *gzip, *plain_head, *gzip_head, *unchanged;   /* whole answers */
} StaticFile;

typedef struct Creator { U64 address; U32 count; } Creator;

static struct {
    StaticFile *files;
    U32 file_count;
    U64 version;                          /* of all files together */
    int trust_proxy;
    Creator creators[CREATORS_MAX];       /* who made models in this minute */
    U32 creator_count;
} http;

typedef struct Request {
    Slice method, path;
    Slice accept_encoding, if_none_match, authorization, forwarded_for, upgrade, websocket_key, websocket_extensions;
    int is_read, is_head, closes;
} Request;

/* ---- Files ---- */

internal const char *file_type(const char *name)
{
    static const char *const TYPES[][2] = {
        { ".html", "text/html; charset=utf-8" }, { ".js", "text/javascript; charset=utf-8" }, { ".css", "text/css; charset=utf-8" },
        { ".svg", "image/svg+xml" }, { ".wasm", "application/wasm" }
    };
    const char *dot = strrchr(name, '.');
    U32 i;
    for (i = 0; dot != NULL && i < ARRAY_COUNT(TYPES); i += 1) if (strcmp(dot, TYPES[i][0]) == 0) return TYPES[i][1];
    return NULL;
}

internal Blob *file_answer(const char *type, const char *tag, const char *encoding, Slice body, int has_body)
{
    char head[1200];
    int size = snprintf(head, sizeof head, "HTTP/1.1 200 OK\r\n" COMMON_HEADERS "content-type: %s\r\netag: %s\r\ncache-control: no-cache\r\nvary: accept-encoding\r\n%scontent-length: %llu\r\n\r\n",
                        type, tag, encoding, (unsigned long long)body.size);
    Blob *blob = blob_make((U64)size + (has_body ? body.size : 0));
    memcpy(blob_data(blob), head, (size_t)size);
    if (has_body) memcpy(blob_data(blob) + size, body.str, (size_t)body.size);
    return blob;
}

/* A cache in front may tell browsers to keep the files for hours, whatever the headers here say:
 * Cloudflare does. So the page names its files under /v/<version>/, which changes with any of
 * them, and a reload after an update can't get old ones. Modules import each other by relative
 * paths, so they follow. */
#define VERSION_MARK "/v/0000000000000000/"

internal void file_load(const char *path, const char *url, const char *type)
{
    FILE *source = fopen(path, "rb");
    Buffer body, packed;
    U8 digest[20], chunk[4096];
    char text[32], head[1200];
    size_t got;
    z_stream z;
    StaticFile *file;
    U32 i;
    if (source == NULL) return;
    buffer_init(&body);
    buffer_init(&packed);
    while ((got = fread(chunk, 1, sizeof chunk, source)) != 0) buffer_append(&body, chunk, got);
    fclose(source);
    sha1_compute(body.data, body.size, digest);
    if (strcmp(url, "/index.html") != 0) {
        for (i = 0; i < 8; i += 1) http.version = http.version * 257 + digest[i];
    } else {
        char mark[sizeof VERSION_MARK];
        U64 at;
        snprintf(mark, sizeof mark, "/v/%016llx/", (unsigned long long)http.version);
        for (at = 0; at + sizeof mark - 1 <= body.size; at += 1) if (memcmp(body.data + at, VERSION_MARK, sizeof mark - 1) == 0) memcpy(body.data + at, mark, sizeof mark - 1);
        sha1_compute(body.data, body.size, digest);
    }
    memset(&z, 0, sizeof z);
    if (deflateInit2(&z, 9, Z_DEFLATED, 15 + 16, 9, Z_DEFAULT_STRATEGY) != Z_OK) abort();
    buffer_reserve(&packed, deflateBound(&z, body.size) + 1);
    z.next_in = body.data;
    z.avail_in = (uInt)body.size;
    z.next_out = packed.data;
    z.avail_out = (uInt)packed.capacity;
    if (deflate(&z, Z_FINISH) != Z_STREAM_END) abort();
    packed.size = z.total_out;
    deflateEnd(&z);
    http.files = (StaticFile *)realloc(http.files, (http.file_count + 1) * sizeof *http.files);
    if (http.files == NULL) abort();
    file = &http.files[http.file_count];
    http.file_count += 1;
    snprintf(file->path, sizeof file->path, "%s", url);
    base64_write(digest, 15, 1, text);
    snprintf(file->tag, sizeof file->tag, "\"%s\"", text);
    file->plain = file_answer(type, file->tag, "", buffer_slice(&body, 0), 1);
    file->plain_head = file_answer(type, file->tag, "", buffer_slice(&body, 0), 0);
    file->gzip = file_answer(type, file->tag, "content-encoding: gzip\r\n", buffer_slice(&packed, 0), 1);
    file->gzip_head = file_answer(type, file->tag, "content-encoding: gzip\r\n", buffer_slice(&packed, 0), 0);
    snprintf(head, sizeof head, "HTTP/1.1 304 Not Modified\r\n" COMMON_HEADERS "etag: %s\r\ncache-control: no-cache\r\nvary: accept-encoding\r\n\r\n", file->tag);
    file->unchanged = blob_from_slice(slice_from_text(head));
    buffer_free(&body);
    buffer_free(&packed);
}

internal void files_load(const char *folder, const char *url)
{
    struct dirent **entries;
    int count = scandir(folder, &entries, NULL, alphasort), i; /* in order, for the version */
    if (count < 0) { fprintf(stderr, "cannot read %s\n", folder); exit(1); }
    for (i = 0; i < count; i += 1) {
        const struct dirent *entry = entries[i];
        char path[PATH_SIZE], inner[128];
        struct stat info;
        int url_size = snprintf(inner, sizeof inner, "%s/%s", url, entry->d_name);
        if (entry->d_name[0] == '.' || url_size >= (int)sizeof inner || snprintf(path, sizeof path, "%s/%s", folder, entry->d_name) >= (int)sizeof path || stat(path, &info) != 0) continue;
        if (S_ISDIR(info.st_mode)) files_load(path, inner);
        else if (file_type(entry->d_name) != NULL && strcmp(inner, "/index.html") != 0) file_load(path, inner, file_type(entry->d_name));
    }
    for (i = 0; i < count; i += 1) free(entries[i]);
    free(entries);
    if (url[0] == 0) {                    /* the page comes last: it carries the version of the rest */
        char path[PATH_SIZE];
        if (snprintf(path, sizeof path, "%s/index.html", folder) < (int)sizeof path) file_load(path, "/index.html", file_type("index.html"));
    }
}

internal StaticFile *file_find(Slice path)
{
    U32 i;
    for (i = 0; i < http.file_count; i += 1) if (slice_match_text(path, http.files[i].path)) return &http.files[i];
    return NULL;
}

/* ---- Answers ---- */

/* After an answer: the connection waits for the next request, or closes. */
internal void conn_answered(Conn *conn, const Request *request)
{
    if (conn->state != CS_HTTP || !request->closes) return;
    conn->closes_after = 1;
    conn->state = CS_CLOSING;
    conn_touch(conn);
}

internal void conn_answer(Conn *conn, const Request *request, const char *status, const char *type, Slice body)
{
    Buffer *answer = answer_begin("HTTP/1.1 ");
    Blob *blob;
    buffer_append_text(answer, status);
    buffer_append_text(answer, "\r\n" COMMON_HEADERS "cache-control: no-store\r\ncontent-type: ");
    buffer_append_text(answer, type);
    if (request->closes) buffer_append_text(answer, "\r\nconnection: close");
    buffer_append_text(answer, "\r\ncontent-length: ");
    buffer_append_number(answer, body.size);
    buffer_append_text(answer, "\r\n\r\n");
    if (!request->is_head) buffer_append_slice(answer, body);
    blob = blob_from_slice(buffer_slice(answer, 0));
    conn_send(conn, blob);
    blob_release(blob);
    conn_answered(conn, request);
}

internal void conn_answer_json(Conn *conn, const Request *request, const char *status, const char *json) { conn_answer(conn, request, status, "application/json", slice_from_text(json)); }

internal void conn_answer_snapshot(Conn *conn, const Request *request, const Room *room)
{
    char path[PATH_SIZE], head[1200];
    struct stat info;
    Blob *blob;
    int file;
    room_snapshot_path(room, room->snapshot_version, path);
    file = room->has_snapshot ? open(path, O_RDONLY | O_CLOEXEC) : -1;
    if (file < 0 || fstat(file, &info) != 0) {
        if (file >= 0) close(file);
        conn_answer_json(conn, request, "500 Internal Server Error", "{\"error\":\"The model could not be read\"}");
        return;
    }
    snprintf(head, sizeof head, "HTTP/1.1 200 OK\r\n" COMMON_HEADERS "content-type: application/x-ndjson\r\ncontent-encoding: gzip\r\ncache-control: no-store\r\ncontent-length: %llu\r\n\r\n",
             (unsigned long long)info.st_size);
    blob = blob_from_slice(slice_from_text(head));
    conn_send(conn, blob);
    blob_release(blob);
    if (request->is_head) close(file); else conn_send_file(conn, file, (U64)info.st_size);
    conn_answered(conn, request);
}

/* ---- Requests ---- */

internal int slice_match_nocase(Slice a, const char *text) { return a.size == strlen(text) && strncasecmp((const char *)a.str, text, (size_t)a.size) == 0; }

/* Is `word` in a header such as "gzip, br;q=0.5"? */
internal int slice_contains(Slice text, const char *word)
{
    U64 size = strlen(word), i;
    for (i = 0; i + size <= text.size; i += 1) if (strncasecmp((const char *)text.str + i, word, (size_t)size) == 0) return 1;
    return 0;
}

/* Reads a request up to its empty line. Returns 0 if it makes no sense. */
internal int request_read(Slice text, Request *request, U64 *body)
{
    const U8 *at = text.str, *end = text.str + text.size;
    int is_first = 1;
    request->method = request->path = slice_make(NULL, 0);
    request->accept_encoding = request->if_none_match = request->authorization = slice_make("", 0);
    request->forwarded_for = request->upgrade = request->websocket_key = request->websocket_extensions = slice_make("", 0);
    request->closes = 0;
    *body = 0;
    while (at < end) {
        const U8 *line = at, *stop, *colon;
        Slice name, value;
        while (at < end && *at != '\n') at += 1;
        stop = at > line && at[-1] == '\r' ? at - 1 : at;
        at += 1;
        if (stop == line) break;
        if (is_first) {
            const U8 *space = memchr(line, ' ', (size_t)(stop - line)), *last = space, *question;
            if (space == NULL) return 0;
            request->method = slice_make(line, (U64)(space - line));
            last = memchr(space + 1, ' ', (size_t)(stop - space - 1));
            if (last == NULL || stop - last != 9 || memcmp(last + 1, "HTTP/1.", 7) != 0 || space[1] != '/') return 0;
            question = memchr(space + 1, '?', (size_t)(last - space - 1));
            request->path = slice_make(space + 1, (U64)((question != NULL ? question : last) - space - 1));
            request->closes = last[8] == '0';
            is_first = 0;
            continue;
        }
        colon = memchr(line, ':', (size_t)(stop - line));
        if (colon == NULL || colon == line || byte_is_space(line[0]) || byte_is_space(colon[-1])) return 0;
        name = slice_make(line, (U64)(colon - line));
        colon += 1;
        while (colon < stop && byte_is_space(*colon)) colon += 1;
        while (stop > colon && byte_is_space(stop[-1])) stop -= 1;
        value = slice_make(colon, (U64)(stop - colon));
        if (slice_match_nocase(name, "accept-encoding")) request->accept_encoding = value;
        else if (slice_match_nocase(name, "if-none-match")) request->if_none_match = value;
        else if (slice_match_nocase(name, "authorization")) request->authorization = value;
        else if (slice_match_nocase(name, "x-forwarded-for")) request->forwarded_for = value;
        else if (slice_match_nocase(name, "upgrade")) request->upgrade = value;
        else if (slice_match_nocase(name, "sec-websocket-key")) request->websocket_key = value;
        else if (slice_match_nocase(name, "sec-websocket-extensions")) request->websocket_extensions = value;
        else if (slice_match_nocase(name, "connection")) { if (slice_contains(value, "close")) request->closes = 1; }
        else if (slice_match_nocase(name, "transfer-encoding")) return 0; /* nothing here takes a body */
        else if (slice_match_nocase(name, "content-length")) {
            U64 i;
            if (value.size == 0 || value.size > 9 || *body != 0) return 0;
            for (i = 0; i < value.size; i += 1) { if (!byte_is_digit(value.str[i])) return 0; *body = *body * 10 + (value.str[i] - '0'); }
        }
    }
    request->is_head = slice_match_text(request->method, "HEAD");
    request->is_read = request->is_head || slice_match_text(request->method, "GET");
    return !is_first;
}

/* Counts a new model for an address. Returns 0 if it has had enough for this minute. */
internal int creator_count_up(const Conn *conn, const Request *request)
{
    char text[INET6_ADDRSTRLEN + 8];
    Slice address = slice_make(text, 0);
    U64 hash = 14695981039346656037ull, i;
    if (http.trust_proxy && request->forwarded_for.size != 0) {
        /* The last entry is the one our own proxy added. */
        U64 from = request->forwarded_for.size;
        while (from > 0 && request->forwarded_for.str[from - 1] != ',' && !byte_is_space(request->forwarded_for.str[from - 1])) from -= 1;
        address = slice_make(request->forwarded_for.str + from, request->forwarded_for.size - from);
    } else {
        struct sockaddr_storage peer;
        socklen_t size = sizeof peer;
        if (getpeername(conn->fd, (struct sockaddr *)&peer, &size) == 0 && getnameinfo((struct sockaddr *)&peer, size, text, sizeof text, NULL, 0, NI_NUMERICHOST) == 0) address = slice_from_text(text);
    }
    for (i = 0; i < address.size; i += 1) hash = (hash ^ address.str[i]) * 1099511628211ull;
    for (i = 0; i < http.creator_count; i += 1) if (http.creators[i].address == hash) return http.creators[i].count++ < CREATE_PER_MINUTE;
    if (http.creator_count == CREATORS_MAX) return 0;
    http.creators[http.creator_count].address = hash;
    http.creators[http.creator_count].count = 1;
    http.creator_count += 1;
    return 1;
}

internal void answer_new_model(Conn *conn, const Request *request)
{
    char id[MODEL_ID_SIZE + 1], edit[KEY_TEXT_MAX + 1], view[KEY_TEXT_MAX + 1], path[PATH_SIZE], json[160];
    if (!creator_count_up(conn, request)) { conn_answer_json(conn, request, "429 Too Many Requests", "{\"error\":\"Too many new models from this address. Wait a minute.\"}"); return; }
    if (!disk_has_room()) {
        conn_answer_json(conn, request, "507 Insufficient Storage", "{\"error\":\"The server's disk is almost full, so it is not taking new models.\"}");
        return;
    }
    random_text_write(12, id);
    random_text_write(18, edit);
    random_text_write(18, view);
    model_path_write(slice_from_text(id), path);
    if (!store_create(path, edit, view)) { conn_answer_json(conn, request, "500 Internal Server Error", "{\"error\":\"The model could not be saved\"}"); return; }
    snprintf(json, sizeof json, "{\"id\":\"%s\",\"edit\":\"%s\",\"view\":\"%s\"}", id, edit, view);
    conn_answer_json(conn, request, "200 OK", json);
}

internal void answer_snapshot(Conn *conn, const Request *request, Slice id)
{
    int is_broken;
    Room *room = room_find(id, &is_broken);
    Slice key = request->authorization;
    if (key.size > 7 && strncasecmp((const char *)key.str, "Bearer ", 7) == 0) key = slice_make(key.str + 7, key.size - 7);
    if (room == NULL || room_role(room, key) == ROLE_NONE) { conn_answer_json(conn, request, "403 Forbidden", "{\"error\":\"This link does not open the model\"}"); return; }
    if (room_snapshot_usable(room)) { conn_answer_snapshot(conn, request, room); return; }
    room_snapshot_start(room);
    conn->room = room;
    room->connections += 1;
    conn->waits_for_snapshot = (U8)(1 + request->closes + 2 * request->is_head);
}

/* Called when the thread finished a snapshot, whether it worked or not. */
internal void snapshot_deliver(Room *room)
{
    U32 i;
    for (i = 0; i < net.conns.count; i += 1) {
        Conn *conn = net.conns.items[i];
        Request request;
        if (conn->waits_for_snapshot == 0 || conn->room != room || conn->state == CS_DEAD) continue;
        request.closes = (conn->waits_for_snapshot - 1) & 1;
        request.is_head = (conn->waits_for_snapshot - 1) >> 1;
        conn->waits_for_snapshot = 0;
        conn->heard = net.now;
        room_leave(conn);
        conn_answer_snapshot(conn, &request, room);
    }
}

internal void answer_socket(Conn *conn, const Request *request, Slice id)
{
    U8 digest[20];
    char accept[32];
    int is_broken = 0;
    Room *room;
    Buffer *answer;
    Blob *blob;
    if (!slice_match_nocase(request->upgrade, "websocket") || request->websocket_key.size != 24 || !request->is_read) {
        conn_answer_json(conn, request, "426 Upgrade Required", "{\"error\":\"This address is for WebSockets\"}");
        return;
    }
    answer = answer_begin("");
    buffer_append_slice(answer, request->websocket_key);
    buffer_append_text(answer, "258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
    sha1_compute(answer->data, answer->size, digest);
    base64_write(digest, 20, 0, accept);
    answer = answer_begin("HTTP/1.1 101 Switching Protocols\r\nupgrade: websocket\r\nconnection: Upgrade\r\nsec-websocket-accept: ");
    buffer_append_text(answer, accept);
    /* A client that also wants to limit the window is rare, and works without compression. */
    conn->can_unpack = slice_contains(request->websocket_extensions, "permessage-deflate") && !slice_contains(request->websocket_extensions, "server_max_window_bits");
    if (conn->can_unpack) buffer_append_text(answer, "\r\nsec-websocket-extensions: permessage-deflate; server_no_context_takeover; client_no_context_takeover");
    buffer_append_text(answer, "\r\n\r\n");
    blob = blob_from_slice(buffer_slice(answer, 0));
    conn_send(conn, blob);
    blob_release(blob);
    conn->state = CS_SOCKET;
    conn->budget = 2000;
    room = room_find(id, &is_broken);
    if (room == NULL) {
        if (is_broken) { conn_close(conn, 1011, "could not open the model"); return; }
        conn_send_frame(conn, WS_TEXT, slice_from_text("{\"t\":\"denied\",\"reason\":\"missing\"}"));
        conn_close(conn, 4004, "missing");
        return;
    }
    conn->room = room;
    room->connections += 1;
}

internal void conn_request(Conn *conn, const Request *request)
{
    static const char MODELS[] = "/api/models/";
    Slice path = request->path;
    StaticFile *file;
    if (path.size >= 5 && memcmp(path.str, "/api/", 5) == 0) {
        if (slice_match_text(path, "/api/health")) { conn_answer_json(conn, request, "200 OK", "{\"ok\":true}"); return; }
        if (slice_match_text(path, "/api/models")) {
            if (slice_match_text(request->method, "POST")) answer_new_model(conn, request); else conn_answer_json(conn, request, "405 Method Not Allowed", "{\"error\":\"Use POST\"}");
            return;
        }
        if (path.size > sizeof MODELS - 1 + MODEL_ID_SIZE && memcmp(path.str, MODELS, sizeof MODELS - 1) == 0) {
            Slice id = slice_make(path.str + sizeof MODELS - 1, MODEL_ID_SIZE), rest = slice_make(id.str + id.size, path.size - (sizeof MODELS - 1) - id.size);
            if (model_id_check(id) && slice_match_text(rest, "/snapshot") && request->is_read) { answer_snapshot(conn, request, id); return; }
            if (model_id_check(id) && slice_match_text(rest, "/socket")) { answer_socket(conn, request, id); return; }
        }
        conn_answer_json(conn, request, "404 Not Found", "{\"error\":\"Not found\"}");
        return;
    }
    if (!request->is_read) { conn_answer_json(conn, request, "405 Method Not Allowed", "{\"error\":\"Use GET\"}"); return; }
    if (slice_match_text(path, "/") || (path.size >= 3 && memcmp(path.str, "/m/", 3) == 0)) path = slice_from_text("/index.html");
    else if (path.size > sizeof VERSION_MARK - 1 && memcmp(path.str, "/v/", 3) == 0 && path.str[sizeof VERSION_MARK - 2] == '/')
        path = slice_make(path.str + sizeof VERSION_MARK - 2, path.size - (sizeof VERSION_MARK - 2));
    file = file_find(path);
    if (file == NULL) { conn_answer(conn, request, "404 Not Found", "text/plain", slice_from_text("Not found\n")); return; }
    if (slice_contains(request->if_none_match, file->tag)) conn_send(conn, file->unchanged);
    else if (slice_contains(request->accept_encoding, "gzip")) conn_send(conn, request->is_head ? file->gzip_head : file->gzip);
    else conn_send(conn, request->is_head ? file->plain_head : file->plain);
    conn_answered(conn, request);
}

/* ---- Bytes that arrived ---- */

/* Handles the request at the start of `data`. Returns the bytes used, 0 if it is not complete. */
internal U64 conn_read_http(Conn *conn, U8 *data, U64 size)
{
    Request request;
    U64 end, body;
    if (conn->body_left != 0) { U64 part = size < conn->body_left ? size : conn->body_left; conn->body_left -= part; return part; }
    if (conn->waits_for_snapshot) { if (size > REQUEST_MAX) conn_abort(conn); return 0; }
    for (end = 3; end < size && end < REQUEST_MAX; end += 1) if (data[end] == '\n' && data[end - 1] == '\r' && data[end - 2] == '\n') break;
    if (end >= size && size < REQUEST_MAX) return 0;
    end += 1;
    if (end > REQUEST_MAX || !request_read(slice_make(data, end), &request, &body)) {
        request.closes = 1;
        request.is_head = 0;
        conn_answer(conn, &request, "400 Bad Request", "text/plain", slice_from_text("Bad request\n"));
        return size;
    }
    conn->body_left = body;
    conn_request(conn, &request);
    return end;
}

/* Handles the frame at the start of `data`. */
internal U64 conn_read_frame(Conn *conn, U8 *data, U64 size)
{
    U64 most = conn->can_edit ? 2u * 1024u * 1024u : 4096u;
    Frame frame;
    Slice message;
    U32 opcode;
    FrameResult result = frame_read(data, size, most, conn->can_unpack, &frame);
    if (result == FR_WAIT) { if (frame.total > size) buffer_reserve(&conn->in, frame.total - conn->in.size); return 0; }
    if (result == FR_TOO_LARGE) { conn_close(conn, 1009, "too large"); return size; }
    if (result == FR_BAD) { conn_close(conn, 1002, "protocol error"); return size; }
    if (frame.opcode == WS_CLOSE) { conn_close(conn, frame.payload.size >= 2 ? 1000 : 0, ""); return size; }
    if (frame.opcode == WS_PING) { conn_send_frame(conn, WS_PONG, frame.payload); return frame.total; }
    if (frame.opcode == WS_PONG) return frame.total;
    if (frame.opcode > WS_BINARY || (frame.opcode == WS_CONTINUE) != (conn->fragment_opcode != 0)) { conn_close(conn, 1002, "protocol error"); return size; }
    message = frame.payload;
    opcode = frame.opcode | (frame.is_packed ? FRAME_PACKED : 0);
    if (!frame.is_last || frame.opcode == WS_CONTINUE) {
        if (conn->message.size + message.size > most) { conn_close(conn, 1009, "too large"); return size; }
        buffer_append_slice(&conn->message, message);
        if (frame.opcode != WS_CONTINUE) conn->fragment_opcode = (U8)opcode;
        if (!frame.is_last) return frame.total;
        opcode = conn->fragment_opcode;
        message = buffer_slice(&conn->message, 0);
    }
    conn->budget += (F64)(net.now - conn->budget_at) * 0.4;
    if (conn->budget > 2000) conn->budget = 2000;
    conn->budget_at = net.now;
    conn->budget -= 1;
    if (conn->budget < 0) { conn_close(conn, 4008, "too many messages"); return size; }
    if ((opcode & FRAME_PACKED) != 0 && !message_unpack(message, most, &message)) { conn_close(conn, 1007, "damaged or too large"); return size; }
    if ((opcode & 15u) == WS_TEXT) room_receive_text(conn, message);
    else if (conn->slot != 0) room_receive_presence(conn, message);
    arena_clear(&rooms.arena);
    if (conn->fragment_opcode != 0) { conn->fragment_opcode = 0; buffer_free(&conn->message); }
    return frame.total;
}

/* Handles everything complete in `data`. Returns how many bytes that was. */
internal U64 conn_read(Conn *conn, U8 *data, U64 size)
{
    U64 used = 0, part;
    while (used < size) {
        if (conn->state == CS_HTTP) part = conn_read_http(conn, data + used, size - used);
        else if (conn->state == CS_SOCKET) part = conn_read_frame(conn, data + used, size - used);
        else return size; /* closing: nothing more is of interest */
        if (part == 0) break;
        used += part;
    }
    return used;
}
