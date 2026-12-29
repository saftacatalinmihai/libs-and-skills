/* room.c: one open model. It checks everyone's edits, puts them in one order, saves them and
 * sends them on. Rooms open on the first visit and close a minute after the last one.
 *
 * Access: a model has two random keys. Whoever holds the edit key can edit; the view key can
 * only read. Keys live after the # of a link, so they never appear in request logs. */
#include <dirent.h>
#include <math.h>
#include <sys/stat.h>
#include <sys/statvfs.h>

#define MODEL_ID_SIZE      16u
#define PATH_SIZE          1024u
#define LOG_KEEP           5000u     /* transactions kept for history and reconnects */
#define REPLAY_MAX         500u      /* a client further behind loads a snapshot instead */
#define IN_FLIGHT_MAX      32u       /* sent edits to check after a snapshot, IN_FLIGHT in sync.js */
#define REPLAY_BYTES_MAX   (12u * 1024u * 1024u)
#define RECORDS_MAX        20000000u /* in one model */
#define MODEL_BYTES_MAX    8000000000ll
#define DISK_RESERVE       1000000000ull  /* models stop growing when less is free */
#define ANNOUNCE_MS        250       /* people coming and going are told at most this often */
#define RESTORE_BYTES      300000u   /* of operations in one transaction */
#define EMPTY_MS           60000
#define CALM_PEOPLE        50u       /* in a larger crowd edits are collected for a moment */
#define NEWS_MS_MAX        250u
#define NEWS_BYTES         32768u

struct Room {
    char id[MODEL_ID_SIZE + 1];
    char path[PATH_SIZE];
    Store store;
    Conn **people;                   /* by slot, which is also the number others know a person by */
    U32 people_capacity, slot_end, connections;
    U32 announce_count;
    U16 *gone;                       /* slots freed since the last announcement */
    U32 gone_count, gone_capacity;
    Group *groups;
    Buffer news;                     /* edits collected for everybody */
    U32 ready_count;
    S64 news_at;                     /* when some were last sent */
    S64 announced_at, empty_since;
    U64 snapshot_version;
    U8 has_snapshot, snapshot_too_old, snapshot_running;
};

static struct {
    char folder[PATH_SIZE - 80];
    Room **rooms;
    U32 room_count, room_capacity;
    Arena arena;                     /* for one message; empty between them */
    Buffer text, inverse, scratch;
    Packer packer;
    Operation *operations;           /* OPS_MAX of them */
    int any_unsaved;
    int disk_has_room;
    S64 disk_checked_at;             /* 0: never */
} rooms;

/* ---- The thread that writes snapshots ---- */

typedef struct SnapshotJob { struct SnapshotJob *next; Room *room; char source[PATH_SIZE], partial[PATH_SIZE + 16]; U64 version; int ok; } SnapshotJob;

static struct { pthread_mutex_t lock; pthread_cond_t wake; SnapshotJob *waiting, *finished; int is_running, event; } writer_thread =
    { PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, NULL, NULL, 0, -1 };

internal void *snapshot_thread(void *unused)
{
    U64 one = 1;
    (void)unused;
    pthread_mutex_lock(&writer_thread.lock);
    for (;;) {
        SnapshotJob *job = writer_thread.waiting;
        if (job == NULL) { pthread_cond_wait(&writer_thread.wake, &writer_thread.lock); continue; }
        writer_thread.waiting = job->next;
        pthread_mutex_unlock(&writer_thread.lock);
        job->ok = snapshot_build(job->source, job->partial, &job->version);
        pthread_mutex_lock(&writer_thread.lock);
        job->next = writer_thread.finished;
        writer_thread.finished = job;
        if (write(writer_thread.event, &one, sizeof one) < 0) { /* full: the loop is awake already */ }
    }
    return NULL;
}

internal void room_snapshot_path(const Room *room, U64 version, char out[PATH_SIZE])
{
    snprintf(out, PATH_SIZE, "%s/%s.%llu.snapshot.gz", rooms.folder, room->id, (unsigned long long)version);
}

internal int room_snapshot_usable(const Room *room)
{
    return room->has_snapshot && !room->snapshot_too_old && room->snapshot_version <= room->store.version &&
           room->store.version - room->snapshot_version <= REPLAY_MAX && room->snapshot_version + 1 >= room->store.first_logged;
}

internal void room_snapshot_start(Room *room)
{
    SnapshotJob *job;
    pthread_t thread;
    if (room->snapshot_running) return;
    room->snapshot_running = 1;
    job = (SnapshotJob *)memory_allocate(sizeof *job);
    job->room = room;
    job->version = 0;
    job->ok = 0;
    snprintf(job->source, sizeof job->source, "%s", room->path);
    snprintf(job->partial, sizeof job->partial, "%s/%s.partial", rooms.folder, room->id);
    pthread_mutex_lock(&writer_thread.lock);
    job->next = writer_thread.waiting;
    writer_thread.waiting = job;
    if (!writer_thread.is_running) {
        writer_thread.is_running = pthread_create(&thread, NULL, snapshot_thread, NULL) == 0;
        if (writer_thread.is_running) pthread_detach(thread); else abort();
    }
    pthread_cond_signal(&writer_thread.wake);
    pthread_mutex_unlock(&writer_thread.lock);
}

/* ---- Opening and closing ---- */

internal int model_id_check(Slice id)
{
    U64 i;
    if (id.size != MODEL_ID_SIZE) return 0;
    for (i = 0; i < id.size; i += 1) if (!isalnum(id.str[i]) && id.str[i] != '_' && id.str[i] != '-') return 0;
    return 1;
}

internal void model_path_write(Slice id, char out[PATH_SIZE]) { snprintf(out, PATH_SIZE, "%s/%.*s.db", rooms.folder, (int)id.size, (const char *)id.str); }

/* "<id>.<version>.snapshot.gz": the version, or -1 for another file. */
internal S64 snapshot_name_version(const char *name, const char *id)
{
    char *end;
    unsigned long long version;
    if (strncmp(name, id, MODEL_ID_SIZE) != 0 || name[MODEL_ID_SIZE] != '.' || !byte_is_digit((U8)name[MODEL_ID_SIZE + 1])) return -1;
    version = strtoull(name + MODEL_ID_SIZE + 1, &end, 10);
    return strcmp(end, ".snapshot.gz") == 0 ? (S64)version : -1;
}

/* The open room of a model, opened if need be. NULL if there is no such model. */
internal Room *room_find(Slice id, int *is_broken)
{
    Room *room;
    DIR *folder;
    struct dirent *entry;
    struct stat info;
    U32 i;
    *is_broken = 0;
    if (!model_id_check(id)) return NULL;
    for (i = 0; i < rooms.room_count; i += 1) if (memcmp(rooms.rooms[i]->id, id.str, MODEL_ID_SIZE) == 0) return rooms.rooms[i];
    room = (Room *)memory_allocate(sizeof *room);
    memcpy(room->id, id.str, MODEL_ID_SIZE);
    room->id[MODEL_ID_SIZE] = 0;
    model_path_write(id, room->path);
    if (stat(room->path, &info) != 0) { free(room); return NULL; }
    if (!store_open(&room->store, room->path)) { *is_broken = 1; free(room); return NULL; }
    room->people = NULL;
    room->people_capacity = room->connections = room->announce_count = 0;
    room->slot_end = 1;
    room->gone = NULL;
    room->gone_count = room->gone_capacity = 0;
    room->groups = NULL;
    buffer_init(&room->news);
    room->ready_count = 0;
    room->news_at = room->announced_at = 0;
    room->empty_since = net.now;
    room->snapshot_version = 0;
    room->has_snapshot = room->snapshot_too_old = room->snapshot_running = 0;
    folder = opendir(rooms.folder);
    while (folder != NULL && (entry = readdir(folder)) != NULL) {
        S64 version = snapshot_name_version(entry->d_name, room->id);
        if (version < 0 || (room->has_snapshot && (U64)version <= room->snapshot_version)) continue;
        room->has_snapshot = 1;
        room->snapshot_version = (U64)version;
    }
    if (folder != NULL) closedir(folder);
    if (rooms.room_count == rooms.room_capacity) {
        rooms.room_capacity = rooms.room_capacity == 0 ? 16u : rooms.room_capacity * 2u;
        rooms.rooms = (Room **)realloc(rooms.rooms, rooms.room_capacity * sizeof *rooms.rooms);
        if (rooms.rooms == NULL) abort();
    }
    rooms.rooms[rooms.room_count] = room;
    rooms.room_count += 1;
    return room;
}

internal void room_close(U32 index)
{
    Room *room = rooms.rooms[index];
    rooms.room_count -= 1;
    rooms.rooms[index] = rooms.rooms[rooms.room_count];
    store_close(&room->store);
    free(room->people);
    free(room->gone);
    buffer_free(&room->news);
    free(room);
}

/* Compares every byte, so the time it takes tells nothing about the key. */
internal int key_match(Slice given, const char *key)
{
    U64 size = strlen(key), i;
    U8 differs = 0;
    if (given.size != size) return 0;
    for (i = 0; i < size; i += 1) differs |= (U8)(given.str[i] ^ (U8)key[i]);
    return differs == 0;
}

typedef enum Role { ROLE_NONE, ROLE_VIEW, ROLE_EDIT } Role;
internal Role room_role(const Room *room, Slice key) { return key_match(key, room->store.edit_key) ? ROLE_EDIT : key_match(key, room->store.view_key) ? ROLE_VIEW : ROLE_NONE; }

/* ---- Answers ---- */

internal Buffer *answer_begin(const char *text)
{
    rooms.scratch.size = 0;
    buffer_append_text(&rooms.scratch, text);
    return &rooms.scratch;
}

internal void conn_notice(Conn *conn, const char *text)
{
    Buffer *answer = answer_begin("{\"t\":\"notice\",\"text\":");
    json_string_append(answer, slice_from_text(text));
    buffer_append_text(answer, "}");
    conn_send_buffer(conn, answer);
}

internal void conn_reject(Conn *conn, Slice txn, const char *reason)
{
    Buffer *answer = answer_begin("{\"t\":\"reject\",\"id\":");
    json_string_append(answer, txn);
    buffer_append_text(answer, ",\"reason\":");
    json_string_append(answer, slice_from_text(reason));
    buffer_append_text(answer, "}");
    conn_send_buffer(conn, answer);
}

internal void conn_acknowledge(Conn *conn, Slice txn, U64 version)
{
    Buffer *answer = answer_begin("{\"t\":\"ack\",\"id\":");
    json_string_append(answer, txn);
    buffer_append_text(answer, ",\"version\":");
    buffer_append_number(answer, version);
    buffer_append_text(answer, "}");
    conn_send_buffer(conn, answer);
}

/* Asks the system at most once a second. */
internal int disk_has_room(void)
{
    struct statvfs disk;
    if (rooms.disk_checked_at != 0 && net.now - rooms.disk_checked_at < 1000) return rooms.disk_has_room;
    rooms.disk_checked_at = net.now;
    rooms.disk_has_room = statvfs(rooms.folder, &disk) == 0 && (U64)disk.f_bavail * disk.f_frsize >= DISK_RESERVE;
    return rooms.disk_has_room;
}

/* ---- Edits ---- */

/* Sending.
 *
 * With few people around, everyone gets an edit in the same turn of the loop, and its author a
 * short "ack". In a crowd a packet for each reader of each edit would mostly be packet headers.
 * There edits are collected, for 1 ms per 20 people, and everyone gets the same message with all
 * of them, compressed once. The author recognizes their own edits in it. */

internal U32 room_news_delay(const Room *room)
{
    U32 delay = room->ready_count / 20u;
    return room->ready_count < CALM_PEOPLE ? 0 : delay < NEWS_MS_MAX ? delay : NEWS_MS_MAX;
}

internal void room_news_send(Room *room)
{
    Blob *blob;
    U32 i;
    if (room->news.size == 0) return;
    buffer_append_text(&room->news, "]}");
    blob = frame_make_packed(buffer_slice(&room->news, 0));
    for (i = 1; i < room->slot_end; i += 1) if (room->people[i] != NULL && room->people[i]->ready) conn_send(room->people[i], blob);
    blob_release(blob);
    buffer_clear(&room->news, NEWS_BYTES * 2);
    room->news_at = net.now;
}

/* Applies, numbers, logs and announces one transaction. The event loop saves it before anything is sent. */
internal void room_transact(Room *room, Conn *sender, Slice txn, Slice author, Slice label, const Operation *operations, U32 count)
{
    Buffer *text = &rooms.text;
    Inverse *inverse;
    Blob *blob;
    Slice ops;
    U64 from;
    U32 i;
    store_begin(&room->store);
    rooms.any_unsaved = 1;
    inverse = store_apply(&room->store, &rooms.arena, &rooms.scratch, operations, count);
    text->size = 0;
    buffer_append_text(text, "{\"version\":");
    buffer_append_number(text, room->store.version + 1);
    buffer_append_text(text, ",\"id\":");
    json_string_append(text, txn);
    buffer_append_text(text, ",\"ops\":");
    from = text->size;
    for (i = 0; i < count; i += 1) { buffer_append_byte(text, i == 0 ? '[' : ','); operation_append(text, &operations[i]); }
    buffer_append_byte(text, ']');
    ops = buffer_slice(text, from);
    rooms.inverse.size = 0;
    buffer_append_byte(&rooms.inverse, '[');
    for (; inverse != NULL; inverse = inverse->previous) { operation_append(&rooms.inverse, &inverse->operation); if (inverse->previous != NULL) buffer_append_byte(&rooms.inverse, ','); }
    buffer_append_byte(&rooms.inverse, ']');
    store_log(&room->store, &rooms.packer, &rooms.arena, txn, author, label, ops, buffer_slice(&rooms.inverse, 0));
    /* Not during a restore, which still reads the old entries. */
    if (sender != NULL && room->store.version % 100 == 0 && room->store.version > LOG_KEEP) store_prune(&room->store, room->store.version - LOG_KEEP);
    buffer_append_byte(text, '}');
    if (room_news_delay(room) != 0 && text->size <= NEWS_BYTES) {
        buffer_append_text(&room->news, room->news.size == 0 ? "{\"t\":\"txns\",\"list\":[" : ",");
        buffer_append_slice(&room->news, buffer_slice(text, 0));
        if (room->news.size > NEWS_BYTES) room_news_send(room); else crowd_due(room->news_at + room_news_delay(room));
        return;
    }
    room_news_send(room); /* what is waiting comes first */
    rooms.scratch.size = 0;
    buffer_append_text(&rooms.scratch, "{\"t\":\"txns\",\"list\":[");
    buffer_append_slice(&rooms.scratch, buffer_slice(text, 0));
    buffer_append_text(&rooms.scratch, "]}");
    blob = frame_make_packed(buffer_slice(&rooms.scratch, 0));
    for (i = 1; i < room->slot_end; i += 1) {
        Conn *conn = room->people[i];
        if (conn == NULL || !conn->ready) continue;
        if (conn == sender) conn_acknowledge(conn, txn, room->store.version); else conn_send(conn, blob);
    }
    blob_release(blob);
}

internal int txn_id_check(Slice id)
{
    U64 i;
    if (id.size == 0 || id.size > 80) return 0;
    for (i = 0; i < id.size; i += 1) if (!isalnum(id.str[i]) && id.str[i] != '_' && id.str[i] != '-') return 0;
    return 1;
}

internal void room_receive_txn(Conn *conn, Slice txn, Slice label, Slice ops)
{
    Room *room = conn->room;
    struct stat info;
    U64 seen;
    U32 count, i, adds = 0;
    if (!txn_id_check(txn)) { conn_close(conn, 4000, "bad transaction"); return; }
    seen = store_version_find(&room->store, txn);
    if (seen != 0) { room_news_send(room); conn_acknowledge(conn, txn, seen); return; } /* resent after a reconnect */
    count = operations_clean(&rooms.arena, ops, rooms.operations);
    if (count == 0) { conn_reject(conn, txn, "The change was not valid."); return; }
    for (i = 0; i < count; i += 1) adds += rooms.operations[i].verb == V_ADD;
    /* The file is looked at now and then: it grows slowly compared to the limit. */
    if (adds != 0 && (room->store.records + adds > RECORDS_MAX || (room->store.version % 64 == 0 && stat(room->path, &info) == 0 && info.st_size > MODEL_BYTES_MAX))) {
        conn_reject(conn, txn, "This model has reached its size limit.");
        return;
    }
    if (adds != 0 && !disk_has_room()) { conn_reject(conn, txn, "The server's disk is almost full, so nothing can be added."); return; }
    room_transact(room, conn, txn, json_string_decode(&rooms.arena, buffer_slice(&conn->name, 0)), utf8_prefix(label, 120), rooms.operations, count);
}

internal void room_restore_part(Conn *conn, const char *label, U32 count)
{
    char txn[32] = "restore-";
    random_text_write(9, txn + 8);
    room_transact(conn->room, NULL, slice_from_text(txn), json_string_decode(&rooms.arena, buffer_slice(&conn->name, 0)), slice_from_text(label), rooms.operations, count);
}

/* Goes back to an earlier version by applying the inverses as new edits. Nothing is lost: the
   restore is itself in the history. */
internal void room_restore(Conn *conn, U64 version)
{
    Room *room = conn->room;
    Store *store = &room->store;
    char label[64], done[64];
    Buffer row;
    U64 newest = store->version, at, bytes = 0;
    U32 count = 0;
    if (version >= newest) return;
    if (version + 1 < store->first_logged) { conn_notice(conn, "That version is too old to restore."); return; }
    snprintf(label, sizeof label, "Restored version %llu", (unsigned long long)version);
    snprintf(done, sizeof done, "Version %llu restored.", (unsigned long long)version);
    buffer_init(&row);
    store_begin(store);
    rooms.any_unsaved = 1;
    for (at = newest; at > version && !store->failed; at -= 1) {
        sqlite3_stmt *query = store->queries[SQ_INVERSES];
        JsonWalk walk;
        Slice entry;
        int found = 0;
        row.size = 0;
        sqlite3_bind_int64(query, 1, (sqlite3_int64)at);
        if (query_next(store, SQ_INVERSES)) { found = query_unpack(query, 0, &rooms.packer, &row, UNPACK_MAX); sqlite3_reset(query); }
        if (!found) { store_fail(store, "reading the history"); break; }
        walk = json_walk_begin(arena_copy(&rooms.arena, buffer_slice(&row, 0)));
        while (json_walk_next(&walk, NULL, &entry)) {
            if (operation_clean(&rooms.arena, entry, 1, &rooms.operations[count])) { count += 1; bytes += entry.size; }
            if (count == OPS_MAX || bytes > RESTORE_BYTES) { room_restore_part(conn, label, count); count = 0; bytes = 0; }
        }
        if (count > OPS_MAX / 2 || bytes > RESTORE_BYTES / 2) { room_restore_part(conn, label, count); count = 0; bytes = 0; }
        if (count == 0) arena_clear(&rooms.arena);
    }
    if (count != 0 && !store->failed) room_restore_part(conn, label, count);
    buffer_free(&row);
    if (!store->failed) conn_notice(conn, done);
}

internal void room_send_log(Conn *conn)
{
    Store *store = &conn->room->store;
    sqlite3_stmt *query = store->queries[SQ_RECENT];
    Buffer *answer = answer_begin("{\"t\":\"log\",\"rows\":[");
    int is_first = 1;
    while (query_next(store, SQ_RECENT)) {
        buffer_append_text(answer, is_first ? "{\"version\":" : ",{\"version\":");
        buffer_append_number(answer, (U64)sqlite3_column_int64(query, 0));
        buffer_append_text(answer, ",\"author\":");
        json_string_append(answer, query_column(query, 1));
        buffer_append_text(answer, ",\"at\":");
        buffer_append_number(answer, (U64)sqlite3_column_int64(query, 2));
        buffer_append_text(answer, ",\"label\":");
        json_string_append(answer, query_column(query, 3));
        buffer_append_text(answer, "}");
        is_first = 0;
    }
    buffer_append_text(answer, "]}");
    conn_send_buffer(conn, answer);
}

/* ---- Joining ----
 *
 * join -> welcome { load }. When load is true the client fetches the snapshot over HTTP and
 * answers with "loaded" and its version. Then come the edits since, and "ready". */

internal void room_announce_soon(Room *room) { room->announce_count += 1; crowd_due(room->announced_at + ANNOUNCE_MS); }

/* A snapshot has values but no transaction IDs. Check the client's in-flight
   edits against the log at the same version as "ready", after replay. */
internal void room_committed_append(Store *store, Buffer *answer, Slice pending)
{
    JsonWalk walk;
    Slice item;
    U32 i, found = 0;
    if (pending.size < 2 || pending.str[0] != '[') return;
    walk = json_walk_begin(pending);
    buffer_append_text(answer, ",\"committed\":[");
    for (i = 0; i < IN_FLIGHT_MAX && json_walk_next(&walk, NULL, &item); i += 1) {
        Slice id;
        if (!json_is_string(item)) continue;
        id = json_string_decode(&rooms.arena, item);
        if (!txn_id_check(id) || store_version_find(store, id) == 0) continue;
        if (found != 0) buffer_append_byte(answer, ',');
        json_string_append(answer, id);
        found += 1;
    }
    buffer_append_byte(answer, ']');
}

internal void room_catch_up(Conn *conn, S64 since, U64 behind_most, Slice pending)
{
    Room *room = conn->room;
    Store *store = &room->store;
    /* Small and new: the log is the model. */
    int is_fresh = since == -1 && store->version <= REPLAY_MAX && store->first_logged <= 1;
    U64 from = is_fresh || since < 0 ? 0 : (U64)since, i;
    int must_load = (since < 0 && !is_fresh) || from > store->version || store->version - from > behind_most || (from < store->version && from + 1 < store->first_logged);
    Buffer replay, *answer;
    buffer_init(&replay);
    if (!must_load && from < store->version) {
        sqlite3_stmt *query = store->queries[SQ_SINCE];
        sqlite3_bind_int64(query, 1, (sqlite3_int64)from);
        while (query_next(store, SQ_SINCE)) {
            U64 length_at = replay.size, length;
            buffer_reserve(&replay, sizeof length);
            replay.size += sizeof length;
            buffer_append_text(&replay, "{\"t\":\"txns\",\"list\":[{\"version\":");
            buffer_append_number(&replay, (U64)sqlite3_column_int64(query, 0));
            buffer_append_text(&replay, ",\"id\":");
            json_string_append(&replay, query_column(query, 1));
            buffer_append_text(&replay, ",\"ops\":");
            if (!query_unpack(query, 2, &rooms.packer, &replay, REPLAY_BYTES_MAX)) {
                /* Too much to send this way: a newer snapshot is smaller. */
                must_load = 1;
                room->snapshot_too_old = 1;
                sqlite3_reset(query);
                break;
            }
            buffer_append_text(&replay, "}]}");
            length = replay.size - length_at - sizeof length;
            memcpy(replay.data + length_at, &length, sizeof length);
        }
    }
    answer = answer_begin("{\"t\":\"welcome\",\"peer\":");
    buffer_append_number(answer, conn->slot);
    buffer_append_text(answer, conn->can_edit ? ",\"role\":\"edit\"" : ",\"role\":\"view\"");
    buffer_append_text(answer, must_load ? ",\"load\":true,\"fresh\":false" : is_fresh ? ",\"load\":false,\"fresh\":true" : ",\"load\":false,\"fresh\":false");
    buffer_append_text(answer, ",\"viewKey\":\"");
    buffer_append_text(answer, store->view_key);
    buffer_append_text(answer, "\",\"editKey\":\"");
    if (conn->can_edit) buffer_append_text(answer, store->edit_key);
    buffer_append_text(answer, "\"}");
    conn_send_buffer(conn, answer);
    if (!must_load) {
        for (i = 0; i < replay.size;) {
            U64 length;
            Blob *blob;
            memcpy(&length, replay.data + i, sizeof length);
            blob = frame_make_packed(slice_make(replay.data + i + sizeof length, length));
            conn_send(conn, blob);
            blob_release(blob);
            i += sizeof length + length;
        }
        answer = answer_begin("{\"t\":\"ready\",\"version\":");
        buffer_append_number(answer, store->version);
        if (conn->can_edit) room_committed_append(store, answer, pending);
        buffer_append_text(answer, "}");
        conn_send_buffer(conn, answer);
        conn->ready = 1;
        room->ready_count += 1;
        conn->announce = 1;
        room_announce_soon(room);
    }
    buffer_free(&replay);
}

internal void conn_describe(Conn *conn, Slice name, Slice color)
{
    U64 from = 0, i;
    /* Trim what a name may start or end with, count at most 40 letters. */
    while (from < name.size && (name.str[from] <= ' ')) from += 1;
    while (name.size > from && name.str[name.size - 1] <= ' ') name.size -= 1;
    name = utf8_prefix(slice_make(name.str + from, name.size - from), 40);
    conn->name.size = 0;
    json_string_append(&conn->name, name.size == 0 ? slice_from_text("Guest") : name);
    memcpy(conn->color, "#5b6b8c", 8);
    if (color.size != 7 || color.str[0] != '#') return;
    for (i = 1; i < 7; i += 1) if (hex_digit_value(color.str[i]) > 15u) return;
    memcpy(conn->color, color.str, 7);
}

internal void room_join(Conn *conn, Room *room, Slice key, Slice name, Slice color, S64 since)
{
    Role role = room_role(room, key);
    U32 slot = 1;
    if (role == ROLE_NONE) { conn_send_frame(conn, WS_TEXT, slice_from_text("{\"t\":\"denied\",\"reason\":\"key\"}")); conn_close(conn, 4003, "wrong key"); return; }
    while (slot < room->slot_end && room->people[slot] != NULL) slot += 1;
    if (slot == PRESENCE_PEOPLE_MAX) { conn_close(conn, 4005, "This model is full"); return; }
    if (slot >= room->people_capacity) {
        room->people_capacity = room->people_capacity == 0 ? 8u : room->people_capacity * 2u;
        room->people = (Conn **)realloc(room->people, room->people_capacity * sizeof *room->people);
        if (room->people == NULL) abort();
    }
    room->people[slot] = conn;
    if (slot == room->slot_end) room->slot_end += 1;
    conn->slot = slot;
    conn->can_edit = role == ROLE_EDIT;
    conn_describe(conn, name, color);
    room_catch_up(conn, since, REPLAY_MAX, slice_make(NULL, 0));
}

internal void room_follow(Conn *conn, U32 follow)
{
    Room *room = conn->room;
    Conn *old = conn->follow != 0 && conn->follow < room->slot_end ? room->people[conn->follow] : NULL;
    Conn *now = follow != 0 && follow < room->slot_end ? room->people[follow] : NULL;
    if (old != NULL && old->followers != 0) old->followers -= 1;
    conn->follow = now != NULL && now != conn ? follow : 0;
    if (conn->follow == 0) return;
    now->followers += 1;
    now->changed = 1; /* the others don't know its screen yet */
    if (now->group != NULL) group_change(now->group);
}

/* After a connection closed. */
internal void room_leave(Conn *conn)
{
    Room *room = conn->room;
    U32 slot = conn->slot, i;
    conn->room = NULL;
    room->connections -= 1;
    if (room->connections == 0) room->empty_since = net.now;
    if (slot == 0) return;
    if (conn->follow != 0 && room->people[conn->follow] != NULL) room->people[conn->follow]->followers -= 1;
    if (conn->followers != 0) for (i = 1; i < room->slot_end; i += 1) if (room->people[i] != NULL && room->people[i]->follow == slot) room->people[i]->follow = 0;
    group_leave(&room->groups, conn);
    room->people[slot] = NULL;
    while (room->slot_end > 1 && room->people[room->slot_end - 1] == NULL) room->slot_end -= 1;
    if (conn->ready) room->ready_count -= 1;
    if (conn->introduced) slot_list_insert(&room->gone, &room->gone_count, &room->gone_capacity, slot);
    room_announce_soon(room);
}

internal void room_people_append(Buffer *text, const Room *room, int everyone)
{
    U32 i, count = 0;
    buffer_append_text(text, ",\"here\":[");
    for (i = 1; i < room->slot_end; i += 1) {
        const Conn *conn = room->people[i];
        if (conn == NULL || !conn->ready || !(everyone || conn->announce)) continue;
        buffer_append_text(text, count++ == 0 ? "[" : ",[");
        buffer_append_number(text, conn->slot);
        buffer_append_byte(text, ',');
        buffer_append_slice(text, buffer_slice(&conn->name, 0));
        buffer_append_text(text, ",\"");
        buffer_append_text(text, conn->color);
        buffer_append_text(text, conn->can_edit ? "\",\"edit\"]" : "\",\"view\"]");
    }
    count = 0;
    buffer_append_text(text, "],\"at\":[");
    for (i = 1; i < room->slot_end; i += 1) {
        const Conn *conn = room->people[i];
        if (conn == NULL || !conn->ready || !(everyone ? conn->told.view != 0 : conn->view_moved)) continue;
        buffer_append_text(text, count++ == 0 ? "[" : ",[");
        buffer_append_number(text, conn->slot);
        buffer_append_byte(text, ',');
        buffer_append_number(text, conn->told.view);
        buffer_append_byte(text, ']');
    }
    buffer_append_text(text, "]}");
}

/* Tells who came, went, changed their name or opened another view. New arrivals get everyone. */
internal void room_announce(Room *room)
{
    Buffer text;
    Blob *news = NULL, *all = NULL;
    U32 i;
    buffer_init(&text);
    for (i = 1; i < room->slot_end; i += 1) {
        Conn *conn = room->people[i];
        if (conn == NULL || !conn->ready) continue;
        if (conn->introduced && news == NULL) {
            U32 k;
            text.size = 0;
            buffer_append_text(&text, "{\"t\":\"peers\",\"gone\":[");
            for (k = 0; k < room->gone_count; k += 1) { if (k != 0) buffer_append_byte(&text, ','); buffer_append_number(&text, room->gone[k]); }
            buffer_append_byte(&text, ']');
            room_people_append(&text, room, 0);
            news = frame_make_packed(buffer_slice(&text, 0));
        } else if (!conn->introduced && all == NULL) {
            text.size = 0;
            buffer_append_text(&text, "{\"t\":\"peers\",\"all\":true");
            room_people_append(&text, room, 1);
            all = frame_make_packed(buffer_slice(&text, 0));
        }
        conn_send(conn, conn->introduced ? news : all);
    }
    for (i = 1; i < room->slot_end; i += 1) {
        Conn *conn = room->people[i];
        if (conn == NULL || !conn->ready) continue;
        conn->introduced = 1;
        conn->announce = conn->view_moved = 0;
    }
    if (news != NULL) blob_release(news);
    if (all != NULL) blob_release(all);
    buffer_free(&text);
    room->gone_count = 0;
    room->announce_count = 0;
    room->announced_at = net.now;
}

/* ---- Messages ---- */

internal void room_receive_presence(Conn *conn, Slice packet)
{
    U32 view = conn->told.view, follow;
    if (!crowd_update_read(conn, packet, &follow)) { conn_close(conn, 4000, "bad message"); return; }
    if (follow != conn->follow) room_follow(conn, follow);
    if (conn->told.view != view) {
        group_leave(&conn->room->groups, conn);
        if (conn->told.view != 0) group_enter(&conn->room->groups, conn, conn->told.view);
        conn->view_moved = 1;
        room_announce_soon(conn->room);
    }
    if (conn->group == NULL) return;
    conn->changed = 1;
    group_change(conn->group);
}

/* A whole number, or `otherwise`. */
internal S64 json_integer(Slice raw, S64 otherwise)
{
    F64 value;
    if (raw.size == 0 || raw.size > NUMBER_TEXT_MAX || !(raw.str[0] == '-' || byte_is_digit(raw.str[0]))) return otherwise;
    value = strtod((const char *)arena_copy(&rooms.arena, raw).str, NULL);
    return value == floor(value) && fabs(value) < 9e15 ? (S64)value : otherwise;
}

internal void room_receive_text(Conn *conn, Slice text)
{
    enum { MK_T, MK_ID, MK_LABEL, MK_OPS, MK_KEY, MK_NAME, MK_COLOR, MK_SINCE, MK_VERSION, MK_PENDING, MK_COUNT };
    static const char *const KEYS[MK_COUNT] = { "t", "id", "label", "ops", "key", "name", "color", "since", "version", "pending" };
    Slice part[MK_COUNT], key, value, type, words[MK_COUNT];
    const U8 *at = text.str, *end = text.str + text.size;
    JsonWalk walk;
    U32 i;
    if (slice_match_text(text, "ping")) { conn_send_frame(conn, WS_TEXT, slice_from_text("pong")); return; }
    if (!utf8_check(text.str, text.size) || !json_value_skip(&at, end) || json_space_skip(at, end) != end) { conn_close(conn, 4000, "bad message"); return; }
    at = json_space_skip(text.str, end);
    if (*at != '{') { conn_close(conn, 4000, "bad message"); return; }
    while (byte_is_space(end[-1])) end -= 1;
    for (i = 0; i < MK_COUNT; i += 1) part[i] = slice_make(NULL, 0);
    walk = json_walk_begin(slice_make(at, (U64)(end - at)));
    while (json_walk_next(&walk, &key, &value)) for (i = 0; i < MK_COUNT; i += 1) if (slice_match_text(key, KEYS[i])) part[i] = value;
    for (i = 0; i < MK_COUNT; i += 1) words[i] = json_is_string(part[i]) ? json_string_decode(&rooms.arena, part[i]) : slice_make("", 0);
    type = words[MK_T];
    if (slice_match_text(type, "join")) {
        if (conn->slot == 0) room_join(conn, conn->room, words[MK_KEY], words[MK_NAME], words[MK_COLOR], json_integer(part[MK_SINCE], -1));
        return;
    }
    if (conn->slot == 0) { conn_close(conn, 4001, "join first"); return; }
    if (slice_match_text(type, "loaded")) {
        /* Catch up from the log (up to LOG_KEEP edits / 12 MB); otherwise room_catch_up asks the client to reload. */
        if (!conn->ready) room_catch_up(conn, json_integer(part[MK_VERSION], -1), LOG_KEEP, part[MK_PENDING]);
        return;
    }
    if (!conn->ready) return;
    if (slice_match_text(type, "me")) { conn_describe(conn, words[MK_NAME], words[MK_COLOR]); conn->announce = 1; room_announce_soon(conn->room); return; }
    if (slice_match_text(type, "log")) { room_send_log(conn); return; }
    if (!conn->can_edit) { conn_reject(conn, utf8_prefix(words[MK_ID], 80), "This link can only view."); return; }
    if (slice_match_text(type, "txn")) room_receive_txn(conn, words[MK_ID], words[MK_LABEL], part[MK_OPS]);
    else if (slice_match_text(type, "restore")) { S64 version = json_integer(part[MK_VERSION], -1); if (version >= 0) room_restore(conn, (U64)version); }
}

/* ---- Work that waits: announcements, cursors, saving ---- */

internal void rooms_share(void)
{
    U32 i;
    Group *group;
    crowd.due = TIME_NEVER;
    for (i = 0; i < rooms.room_count; i += 1) {
        Room *room = rooms.rooms[i];
        if (room->news.size != 0) { if (room->news_at + room_news_delay(room) <= net.now) room_news_send(room); else crowd_due(room->news_at + room_news_delay(room)); }
        if (room->announce_count != 0) { if (room->announced_at + ANNOUNCE_MS <= net.now) room_announce(room); else crowd_due(room->announced_at + ANNOUNCE_MS); }
        for (group = room->groups; group != NULL; group = group->next) {
            if (!group->changed) continue;
            if (group->sent_at + group->interval <= net.now) { group_share(group, room->people, &rooms.arena); arena_clear(&rooms.arena); }
            else crowd_due(group->sent_at + group->interval);
        }
    }
}

/* Saves what this turn of the loop changed. If that fails nobody is told that it worked:
   everyone is disconnected, and their browsers send again what was not confirmed. */
internal void rooms_save(void)
{
    U32 i, k;
    if (!rooms.any_unsaved) return;
    rooms.any_unsaved = 0;
    for (i = 0; i < rooms.room_count; i += 1) {
        Room *room = rooms.rooms[i];
        struct stat info;
        if (!room->store.in_transaction && !room->store.failed) continue;
        if (store_commit(&room->store)) continue;
        fprintf(stderr, "could not save %s, disconnecting everyone there\n", room->id);
        for (k = 0; k < net.conns.count; k += 1) if (net.conns.items[k]->room == room) conn_abort(net.conns.items[k]);
        room->news.size = 0;
        store_close(&room->store);
        if (stat(room->path, &info) != 0 || !store_open(&room->store, room->path)) { fprintf(stderr, "could not open %s again\n", room->id); abort(); }
    }
}

/* ---- Snapshots that are finished, rooms that are empty, models nobody ever used ---- */

/* Puts a finished snapshot in place. */
internal void room_snapshot_finish(Room *room, const SnapshotJob *job)
{
    char path[PATH_SIZE], old[PATH_SIZE];
    room->snapshot_running = 0;
    if (!job->ok) return;
    room_snapshot_path(room, job->version, path);
    if (rename(job->partial, path) != 0) return;
    if (room->has_snapshot && room->snapshot_version != job->version) { room_snapshot_path(room, room->snapshot_version, old); remove(old); }
    room->has_snapshot = 1;
    room->snapshot_too_old = 0;
    room->snapshot_version = job->version;
}

internal void rooms_tidy(void)
{
    U32 i = 0;
    while (i < rooms.room_count) {
        Room *room = rooms.rooms[i];
        if (room->connections == 0 && !room->snapshot_running && net.now - room->empty_since >= EMPTY_MS) room_close(i); else i += 1;
    }
}

/* Deletes models that nobody ever edited, two days after they were made. */
internal void rooms_sweep(void)
{
    DIR *folder = opendir(rooms.folder);
    struct dirent *entry;
    Buffer found;
    U64 i;
    if (folder == NULL) return;
    buffer_init(&found);
    while ((entry = readdir(folder)) != NULL) if (strlen(entry->d_name) == MODEL_ID_SIZE + 3 && strcmp(entry->d_name + MODEL_ID_SIZE, ".db") == 0) buffer_append(&found, entry->d_name, MODEL_ID_SIZE);
    for (i = 0; i < found.size; i += MODEL_ID_SIZE) {
        Slice id = slice_make(found.data + i, MODEL_ID_SIZE);
        char path[PATH_SIZE];
        struct stat info;
        Store store;
        U32 k;
        int is_open = 0, is_unused;
        for (k = 0; k < rooms.room_count; k += 1) is_open |= memcmp(rooms.rooms[k]->id, id.str, MODEL_ID_SIZE) == 0;
        model_path_write(id, path);
        if (is_open || stat(path, &info) != 0 || info.st_size > 100000 || time(NULL) - info.st_mtime < 48 * 3600 || !store_open(&store, path)) continue;
        is_unused = store.version == 0;
        store_close(&store);
        if (!is_unused) continue;
        rewinddir(folder);
        while ((entry = readdir(folder)) != NULL) if (strncmp(entry->d_name, (const char *)id.str, MODEL_ID_SIZE) == 0 && entry->d_name[MODEL_ID_SIZE] == '.') unlinkat(dirfd(folder), entry->d_name, 0);
    }
    buffer_free(&found);
    closedir(folder);
}
