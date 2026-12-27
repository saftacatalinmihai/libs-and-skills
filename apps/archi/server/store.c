/* store.c: one model on disk, a SQLite file, and the function that applies edits to it.
 *
 * Nothing of a model is kept in memory besides SQLite's page cache, however large it is.
 * Edits that arrive together are saved together: the first one opens a SQLite transaction and
 * the event loop commits it before any answer leaves the machine. That is what makes many
 * people editing at once cheap, because one commit costs about as much as thirty edits. */
#include <sqlite3.h>
#include <zlib.h>
#include <pthread.h>
#include <time.h>

#define PACK_FROM      2000u      /* bytes; shorter log entries are not worth compressing */
#define UNPACK_MAX     (64u * 1024u * 1024u)
#define LINK_KINDS     9u
#define NESTING_MAX    100u

typedef enum StoreQuery {
    SQ_GET, SQ_HAS, SQ_SAVE, SQ_REMOVE, SQ_LINKED, SQ_LINK, SQ_UNLINK, SQ_COUNT_SET, SQ_LOG, SQ_PRUNE, SQ_SINCE,
    SQ_FIND, SQ_RANGE, SQ_RECENT, SQ_INVERSES, SQ_BEGIN, SQ_COMMIT, SQ_ROLLBACK, SQ_COUNT
} StoreQuery;

static const char *const QUERY_TEXT[SQ_COUNT] = {
    "SELECT json FROM record WHERE tbl = ? AND id = ?",
    "SELECT 1 FROM record WHERE tbl = ? AND id = ?",
    "INSERT OR REPLACE INTO record VALUES (?, ?, ?)",
    "DELETE FROM record WHERE tbl = ? AND id = ?",
    "SELECT id FROM link WHERE target = ? AND kind = ?",
    "INSERT OR IGNORE INTO link VALUES (?, ?, ?)",
    "DELETE FROM link WHERE target = ? AND kind = ? AND id = ?",
    "UPDATE meta SET value = ? WHERE key = 'records'",
    "INSERT INTO txn VALUES (?, ?, ?, ?, ?, ?, ?)",
    "DELETE FROM txn WHERE version <= ?",
    "SELECT version, id, ops FROM txn WHERE version > ? ORDER BY version",
    "SELECT version FROM txn WHERE id = ?",
    "SELECT COALESCE(MIN(version), 0), COALESCE(MAX(version), 0) FROM txn",
    "SELECT version, author, at, label, length(inverse) > 0 FROM txn ORDER BY version DESC LIMIT 1000",
    "SELECT inverse FROM txn WHERE version = ?",
    "BEGIN IMMEDIATE", "COMMIT", "ROLLBACK"
};

#define KEY_TEXT_MAX 24u              /* 18 random bytes as base64url */

typedef struct Store {
    sqlite3 *db;
    sqlite3_stmt *queries[SQ_COUNT];
    U64 version, first_logged, records, records_saved;
    char edit_key[KEY_TEXT_MAX + 1], view_key[KEY_TEXT_MAX + 1];
    U8 in_transaction;
    U8 failed;                        /* SQLite refused something: nothing since the last commit counts */
} Store;

internal void store_fail(Store *store, const char *what)
{
    if (!store->failed) fprintf(stderr, "sqlite, %s: %s\n", what, sqlite3_errmsg(store->db));
    store->failed = 1;
}

internal void query_bind_slice(sqlite3_stmt *query, int at, Slice slice)
{
    sqlite3_bind_text(query, at, slice.str == NULL ? "" : (const char *)slice.str, (int)slice.size, SQLITE_STATIC);
}

internal Slice query_column(sqlite3_stmt *query, int column)
{
    const void *data = sqlite3_column_blob(query, column); /* the bytes as they are, for TEXT too */
    return slice_make(data, (U64)sqlite3_column_bytes(query, column));
}

/* Runs a query that returns nothing. */
internal void query_run(Store *store, StoreQuery which)
{
    sqlite3_stmt *query = store->queries[which];
    if (sqlite3_step(query) != SQLITE_DONE) store_fail(store, QUERY_TEXT[which]);
    sqlite3_reset(query);
}

/* Returns 1 while there are rows, and gets the query ready for the next use at the end. */
internal int query_next(Store *store, StoreQuery which)
{
    int result = sqlite3_step(store->queries[which]);
    if (result == SQLITE_ROW) return 1;
    if (result != SQLITE_DONE) store_fail(store, QUERY_TEXT[which]);
    sqlite3_reset(store->queries[which]);
    return 0;
}

/* ---- Compressed log entries: text when short, raw deflate when long ---- */

typedef struct Packer { z_stream deflate, inflate; } Packer;

internal void packer_init(Packer *packer)
{
    memset(packer, 0, sizeof *packer); /* zlib asks for zeroed streams */
    if (deflateInit2(&packer->deflate, 1, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) != Z_OK || inflateInit2(&packer->inflate, -15) != Z_OK) abort();
}

internal void query_bind_packed(sqlite3_stmt *query, int at, Packer *packer, Arena *arena, Slice text)
{
    z_stream *z = &packer->deflate;
    U64 bound;
    U8 *memory;
    if (text.size < PACK_FROM) { query_bind_slice(query, at, text); return; }
    deflateReset(z);
    bound = deflateBound(z, text.size);
    memory = (U8 *)arena_push(arena, bound);
    z->next_in = (Bytef *)text.str;
    z->avail_in = (uInt)text.size;
    z->next_out = memory;
    z->avail_out = (uInt)bound;
    if (deflate(z, Z_FINISH) != Z_STREAM_END) abort(); /* deflateBound() was wrong */
    sqlite3_bind_blob(query, at, memory, (int)(bound - z->avail_out), SQLITE_STATIC);
}

/* Appends the text of a log entry. Returns 0 if it is damaged or would pass `most` bytes. */
internal int query_unpack(sqlite3_stmt *query, int column, Packer *packer, Buffer *out, U64 most)
{
    Slice stored = query_column(query, column);
    z_stream *z = &packer->inflate;
    int result;
    if (sqlite3_column_type(query, column) == SQLITE_TEXT) {
        if (out->size + stored.size > most) return 0;
        buffer_append_slice(out, stored);
        return 1;
    }
    inflateReset(z);
    z->next_in = (Bytef *)stored.str;
    z->avail_in = (uInt)stored.size;
    do {
        buffer_reserve(out, stored.size * 4u + 1024u);
        z->next_out = out->data + out->size;
        z->avail_out = (uInt)(out->capacity - out->size);
        result = inflate(z, Z_NO_FLUSH);
        out->size = out->capacity - z->avail_out;
        if (out->size > most) return 0;
    } while (result == Z_OK);
    return result == Z_STREAM_END;
}

/* ---- Opening and closing ---- */

internal int store_create(const char *path, const char *edit_key, const char *view_key)
{
    static const char SCHEMA[] =
        "PRAGMA journal_mode = WAL; PRAGMA synchronous = NORMAL; BEGIN;"
        "CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT NOT NULL) WITHOUT ROWID;"
        "CREATE TABLE record (tbl INTEGER NOT NULL, id TEXT NOT NULL, json TEXT NOT NULL, PRIMARY KEY (tbl, id)) WITHOUT ROWID;"
        "CREATE TABLE link (target TEXT NOT NULL, kind INTEGER NOT NULL, id TEXT NOT NULL, PRIMARY KEY (target, kind, id)) WITHOUT ROWID;"
        "CREATE TABLE txn (version INTEGER PRIMARY KEY, id TEXT NOT NULL UNIQUE, author TEXT NOT NULL, at INTEGER NOT NULL,"
        " label TEXT NOT NULL, ops BLOB NOT NULL, inverse BLOB NOT NULL);"
        "INSERT INTO meta VALUES ('records', '1');"
        "INSERT INTO record VALUES (0, 'model', '{\"name\":\"Untitled model\"}');";
    char keys[200];
    sqlite3 *db = NULL;
    int ok;
    /* The keys are base64url made by this server, so they need no quoting. */
    snprintf(keys, sizeof keys, "INSERT INTO meta VALUES ('edit', '%s'), ('view', '%s'); COMMIT;", edit_key, view_key);
    ok = sqlite3_open_v2(path, &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_EXRESCODE, NULL) == SQLITE_OK &&
         sqlite3_exec(db, SCHEMA, NULL, NULL, NULL) == SQLITE_OK && sqlite3_exec(db, keys, NULL, NULL, NULL) == SQLITE_OK;
    if (!ok) fprintf(stderr, "sqlite, creating %s: %s\n", path, sqlite3_errmsg(db));
    sqlite3_close(db);
    return ok;
}

internal void store_close(Store *store)
{
    U32 i;
    for (i = 0; i < SQ_COUNT; i += 1) sqlite3_finalize(store->queries[i]);
    sqlite3_close(store->db);
    store->db = NULL;
}

internal int store_open(Store *store, const char *path)
{
    U32 i;
    sqlite3_stmt *meta = NULL;
    store->db = NULL;
    store->version = store->first_logged = store->records = store->records_saved = 0;
    store->edit_key[0] = store->view_key[0] = 0;
    store->in_transaction = store->failed = 0;
    for (i = 0; i < SQ_COUNT; i += 1) store->queries[i] = NULL;
    if (sqlite3_open_v2(path, &store->db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_EXRESCODE, NULL) != SQLITE_OK) { store_fail(store, path); store_close(store); return 0; }
    /* By default SQLite sets 120 KB aside per file for small allocations. With thousands of models open that adds up. */
    sqlite3_db_config(store->db, SQLITE_DBCONFIG_LOOKASIDE, NULL, 256, 64);
    sqlite3_busy_timeout(store->db, 2000);
    /* The cache is a limit, not a reservation: only a large import fills it, and sqlite3_soft_heap_limit64() caps all of them together.
       NORMAL: a power cut can lose the last moments of edits but never damages the file. */
    if (sqlite3_exec(store->db, "PRAGMA journal_mode = WAL; PRAGMA synchronous = NORMAL; PRAGMA cache_size = -32768; PRAGMA journal_size_limit = 16000000;", NULL, NULL, NULL) != SQLITE_OK) store_fail(store, path);
    for (i = 0; i < SQ_COUNT && !store->failed; i += 1)
        if (sqlite3_prepare_v3(store->db, QUERY_TEXT[i], -1, SQLITE_PREPARE_PERSISTENT, &store->queries[i], NULL) != SQLITE_OK) store_fail(store, QUERY_TEXT[i]);
    if (!store->failed && sqlite3_prepare_v2(store->db, "SELECT key, value FROM meta", -1, &meta, NULL) == SQLITE_OK) {
        while (sqlite3_step(meta) == SQLITE_ROW) {
            Slice key = query_column(meta, 0);
            const char *value = (const char *)sqlite3_column_text(meta, 1);
            if (slice_match_text(key, "edit")) snprintf(store->edit_key, sizeof store->edit_key, "%s", value);
            if (slice_match_text(key, "view")) snprintf(store->view_key, sizeof store->view_key, "%s", value);
            if (slice_match_text(key, "records")) store->records = store->records_saved = strtoull(value, NULL, 10);
        }
        sqlite3_finalize(meta);
        while (query_next(store, SQ_RANGE)) {
            store->first_logged = (U64)sqlite3_column_int64(store->queries[SQ_RANGE], 0);
            store->version = (U64)sqlite3_column_int64(store->queries[SQ_RANGE], 1);
        }
    }
    if (store->edit_key[0] == 0 || store->view_key[0] == 0) store_fail(store, "reading the keys");
    if (store->failed) { store_close(store); return 0; }
    return 1;
}

internal void store_begin(Store *store)
{
    if (store->in_transaction) return;
    store->in_transaction = 1;
    query_run(store, SQ_BEGIN);
}

/* Makes everything since store_begin() permanent. Returns 0 if it could not, and then none of it happened. */
internal int store_commit(Store *store)
{
    if (!store->in_transaction) return !store->failed;
    if (store->records != store->records_saved) {
        char digits[24];
        snprintf(digits, sizeof digits, "%llu", (unsigned long long)store->records);
        query_bind_slice(store->queries[SQ_COUNT_SET], 1, slice_from_text(digits));
        query_run(store, SQ_COUNT_SET);
        store->records_saved = store->records;
    }
    if (!store->failed) query_run(store, SQ_COMMIT);
    if (store->failed) { sqlite3_step(store->queries[SQ_ROLLBACK]); sqlite3_reset(store->queries[SQ_ROLLBACK]); }
    store->in_transaction = 0;
    return !store->failed;
}

/* ---- Records ---- */

internal int store_has(Store *store, Table table, Slice id)
{
    sqlite3_stmt *query = store->queries[SQ_HAS];
    int found;
    if (id.size == 0) return 0;
    sqlite3_bind_int(query, 1, (int)table);
    query_bind_slice(query, 2, id);
    found = query_next(store, SQ_HAS);
    if (found) sqlite3_reset(query);
    return found;
}

internal int store_get(Store *store, Arena *arena, Table table, Slice id, Record *out)
{
    sqlite3_stmt *query = store->queries[SQ_GET];
    if (id.size == 0) return 0;
    sqlite3_bind_int(query, 1, (int)table);
    query_bind_slice(query, 2, id);
    if (!query_next(store, SQ_GET)) return 0;
    record_read(table, arena_copy(arena, query_column(query, 0)), out);
    sqlite3_reset(query);
    return 1;
}

/* Saves `after`, or removes the record if it is NULL, and keeps the pointers in `link` right. */
internal void store_put(Store *store, Buffer *scratch, Table table, Slice id, const Record *before, const Record *after)
{
    sqlite3_stmt *query;
    U32 i;
    for (i = 0; FIELDS[table][i].name != NULL; i += 1) {
        Slice old, now;
        if (FIELDS[table][i].link == LINK_NONE) continue;
        old = before != NULL ? field_id(before->fields[i]) : slice_make(NULL, 0);
        now = after != NULL ? field_id(after->fields[i]) : slice_make(NULL, 0);
        if (slice_match(old, now)) continue;
        if (old.size != 0) {
            query = store->queries[SQ_UNLINK];
            query_bind_slice(query, 1, old);
            sqlite3_bind_int(query, 2, (int)FIELDS[table][i].link);
            query_bind_slice(query, 3, id);
            query_run(store, SQ_UNLINK);
        }
        if (now.size != 0) {
            query = store->queries[SQ_LINK];
            query_bind_slice(query, 1, now);
            sqlite3_bind_int(query, 2, (int)FIELDS[table][i].link);
            query_bind_slice(query, 3, id);
            query_run(store, SQ_LINK);
        }
    }
    query = store->queries[after != NULL ? SQ_SAVE : SQ_REMOVE];
    sqlite3_bind_int(query, 1, (int)table);
    query_bind_slice(query, 2, id);
    if (after != NULL) {
        scratch->size = 0;
        record_append(scratch, table, after);
        query_bind_slice(query, 3, buffer_slice(scratch, 0));
    }
    query_run(store, after != NULL ? SQ_SAVE : SQ_REMOVE);
    if (before == NULL) store->records += 1;
    if (after == NULL) store->records -= 1;
}

/* ---- Applying edits: the twin of apply() in public/js/model.js ---- */

internal int store_is_concept(Store *store, Slice id) { return store_has(store, T_ELEMENT, id) || store_has(store, T_RELATION, id); }

internal int store_is_figure(Store *store, Arena *arena, Slice id, Slice view)
{
    Record figure;
    if (store_get(store, arena, T_NODE, id, &figure)) return slice_match(field_id(figure.fields[NODE_VIEW]), view);
    return store_get(store, arena, T_EDGE, id, &figure) && slice_match(field_id(figure.fields[EDGE_VIEW]), view);
}

#define RING_MOST 100u

/* Would a line end up connected to itself, through other lines? Following more than RING_MOST
   of them counts as yes. A ring could not be put back after a delete, because each one needs
   the other first. */
internal int store_is_ring(Store *store, Arena *arena, Table table, Slice id, const Record *record)
{
    U32 from = table == T_RELATION ? RELATION_SOURCE : EDGE_SOURCE, to = table == T_RELATION ? RELATION_TARGET : EDGE_TARGET;
    Slice seen[RING_MOST + 1], next[RING_MOST + 3];
    U32 seen_count = 0, next_count = 2, i;
    next[0] = field_id(record->fields[from]);
    next[1] = field_id(record->fields[to]);
    while (next_count != 0) {
        Slice at = next[--next_count];
        Record line;
        if (slice_match(at, id) || seen_count > RING_MOST) return 1;
        for (i = 0; i < seen_count && !slice_match(seen[i], at); i += 1) {}
        if (i < seen_count || !store_get(store, arena, table, at, &line)) continue;
        seen[seen_count++] = at;
        next[next_count++] = field_id(line.fields[from]);
        next[next_count++] = field_id(line.fields[to]);
    }
    return 0;
}

/* Would the record leave the model consistent? If not, the operation is skipped, on every
   machine alike. This is how "you deleted it while I was connecting to it" resolves. */
internal int store_consistent(Store *store, Arena *arena, Table table, Slice id, const Record *record)
{
    if (table == T_RELATION) {
        Slice source = field_id(record->fields[RELATION_SOURCE]), target = field_id(record->fields[RELATION_TARGET]);
        return store_is_concept(store, source) && store_is_concept(store, target) && !store_is_ring(store, arena, table, id, record);
    }
    if (table == T_NODE) {
        Slice view = field_id(record->fields[NODE_VIEW]), up = field_id(record->fields[NODE_PARENT]);
        Slice element = field_id(record->fields[NODE_ELEMENT]);
        U32 depth;
        if (!store_has(store, T_VIEW, view)) return 0;
        if ((element.size != 0 || slice_match_text(record->fields[NODE_KIND], "\"element\"")) && !store_has(store, T_ELEMENT, element)) return 0;
        for (depth = 0; up.size != 0; depth += 1) {
            Record parent;
            if (slice_match(up, id) || depth > NESTING_MAX || !store_get(store, arena, T_NODE, up, &parent)) return 0;
            if (!slice_match(field_id(parent.fields[NODE_VIEW]), view)) return 0;
            up = field_id(parent.fields[NODE_PARENT]);
        }
        return 1;
    }
    if (table == T_EDGE) {
        Slice view = field_id(record->fields[EDGE_VIEW]), relation = field_id(record->fields[EDGE_RELATION]);
        Slice source = field_id(record->fields[EDGE_SOURCE]), target = field_id(record->fields[EDGE_TARGET]);
        return store_has(store, T_VIEW, view) && (relation.size == 0 || store_has(store, T_RELATION, relation)) &&
               store_is_figure(store, arena, source, view) && store_is_figure(store, arena, target, view) && !store_is_ring(store, arena, table, id, record);
    }
    return 1;
}

/* Everything that cannot exist without a record of this table: which table, through which pointer. */
typedef struct Dependent { Table table; U32 link; } Dependent;
static const Dependent DEPENDENTS[T_COUNT][4] = {
    { { T_COUNT, 0 }, { T_COUNT, 0 }, { T_COUNT, 0 }, { T_COUNT, 0 } },
    { { T_RELATION, 0 }, { T_RELATION, 1 }, { T_NODE, 3 }, { T_COUNT, 0 } },
    { { T_RELATION, 0 }, { T_RELATION, 1 }, { T_EDGE, 6 }, { T_COUNT, 0 } },
    { { T_EDGE, 5 }, { T_NODE, 2 }, { T_COUNT, 0 }, { T_COUNT, 0 } },
    { { T_NODE, 4 }, { T_EDGE, 7 }, { T_EDGE, 8 }, { T_COUNT, 0 } },
    { { T_EDGE, 7 }, { T_EDGE, 8 }, { T_COUNT, 0 }, { T_COUNT, 0 } }
};

typedef struct Inverse { struct Inverse *previous; Operation operation; } Inverse;

internal Operation *inverse_push(Arena *arena, Inverse **last, Verb verb, Table table, Slice id)
{
    Inverse *inverse = (Inverse *)arena_push(arena, sizeof *inverse);
    inverse->previous = *last;
    inverse->operation.verb = verb;
    inverse->operation.table = table;
    inverse->operation.id = id;
    record_init(&inverse->operation.record);
    *last = inverse;
    return &inverse->operation;
}

typedef struct Removal {
    struct Removal *outer;
    Table table;
    Slice id;
    Record record;
    U32 dependent;                   /* the row of DEPENDENTS being worked on */
    Slice *ids;                      /* what it found */
    U32 id_count, id_at;
} Removal;

/* Deletes a record with everything that depends on it. Each record goes before the ones that
   need it are looked up, so a ring of relationships ends by itself. The steps are kept in the
   arena instead of on the stack, because a chain can be as long as the model. */
internal void store_remove(Store *store, Arena *arena, Buffer *scratch, Table table, Slice id, Inverse **last)
{
    Removal *top = NULL;
    for (;;) {
        Record record;
        if (store_get(store, arena, table, id, &record)) {
            Removal *removal = (Removal *)arena_push(arena, sizeof *removal);
            store_put(store, scratch, table, id, &record, NULL);
            removal->outer = top;
            removal->table = table;
            removal->id = id;
            removal->record = record;
            removal->dependent = 0;
            removal->ids = NULL;
            removal->id_count = removal->id_at = 0;
            top = removal;
        }
        /* Find the next one to delete, finishing removals that have nothing left. */
        while (top != NULL && top->id_at == top->id_count) {
            const Dependent *dependent = &DEPENDENTS[top->table][top->dependent < 4 ? top->dependent : 3];
            if (top->dependent == 4 || dependent->table == T_COUNT) {
                inverse_push(arena, last, V_ADD, top->table, top->id)->record = top->record;
                top = top->outer;
                continue;
            }
            {
                sqlite3_stmt *query = store->queries[SQ_LINKED];
                U32 capacity = 16;
                top->ids = (Slice *)arena_push(arena, capacity * sizeof *top->ids);
                top->id_count = top->id_at = 0;
                query_bind_slice(query, 1, top->id);
                sqlite3_bind_int(query, 2, (int)dependent->link);
                while (query_next(store, SQ_LINKED)) {
                    if (top->id_count == capacity) {
                        Slice *more = (Slice *)arena_push(arena, 2u * (U64)capacity * sizeof *more);
                        memcpy(more, top->ids, capacity * sizeof *more);
                        top->ids = more;
                        capacity *= 2u;
                    }
                    top->ids[top->id_count] = arena_copy(arena, query_column(query, 0));
                    top->id_count += 1;
                }
                top->dependent += 1;
            }
        }
        if (top == NULL || store->failed) return;
        table = DEPENDENTS[top->table][top->dependent - 1].table;
        id = top->ids[top->id_at];
        top->id_at += 1;
    }
}

/* Applies operations in place. Returns the operations that undo exactly what happened, newest first. */
internal Inverse *store_apply(Store *store, Arena *arena, Buffer *scratch, const Operation *operations, U32 count)
{
    Inverse *last = NULL;
    U32 at, i;
    for (at = 0; at < count && !store->failed; at += 1) {
        const Operation *operation = &operations[at];
        Table table = operation->table;
        Record before, after, old;
        int differs = 0;
        if (operation->verb == V_DELETE) { if (table != T_INFO) store_remove(store, arena, scratch, table, operation->id, &last); continue; }
        if (operation->verb == V_ADD) {
            if (store_has(store, table, operation->id) || !store_consistent(store, arena, table, operation->id, &operation->record)) continue;
            store_put(store, scratch, table, operation->id, NULL, &operation->record);
            inverse_push(arena, &last, V_DELETE, table, operation->id);
            continue;
        }
        if (!store_get(store, arena, table, operation->id, &before)) continue;
        after = before;
        record_init(&old);
        for (i = 0; FIELDS[table][i].name != NULL; i += 1) {
            const Field *field = &FIELDS[table][i];
            Slice now = operation->record.fields[i], was = before.fields[i].size != 0 ? before.fields[i] : slice_from_text(field->fallback != NULL ? field->fallback : "null");
            if (now.size == 0 || slice_match(now, was)) continue;
            after.fields[i] = field_is_default(field, now) ? slice_make(NULL, 0) : now;
            old.fields[i] = was;
            differs = 1;
        }
        if (!differs || !store_consistent(store, arena, table, operation->id, &after)) continue;
        store_put(store, scratch, table, operation->id, &before, &after);
        inverse_push(arena, &last, V_SET, table, operation->id)->record = old;
    }
    return last;
}

/* ---- The log ---- */

internal void store_log(Store *store, Packer *packer, Arena *arena, Slice txn, Slice author, Slice label, Slice ops, Slice inverse)
{
    sqlite3_stmt *query = store->queries[SQ_LOG];
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    sqlite3_bind_int64(query, 1, (sqlite3_int64)(store->version + 1));
    query_bind_slice(query, 2, txn);
    query_bind_slice(query, 3, author);
    sqlite3_bind_int64(query, 4, (sqlite3_int64)now.tv_sec * 1000 + now.tv_nsec / 1000000);
    query_bind_slice(query, 5, label);
    query_bind_packed(query, 6, packer, arena, ops);
    query_bind_packed(query, 7, packer, arena, inverse);
    query_run(store, SQ_LOG);
    store->version += 1;
    if (store->first_logged == 0) store->first_logged = store->version;
}

internal void store_prune(Store *store, U64 version)
{
    sqlite3_bind_int64(store->queries[SQ_PRUNE], 1, (sqlite3_int64)version);
    query_run(store, SQ_PRUNE);
    while (query_next(store, SQ_RANGE)) store->first_logged = (U64)sqlite3_column_int64(store->queries[SQ_RANGE], 0);
}

/* The version that already holds this transaction, or 0. */
internal U64 store_version_find(Store *store, Slice txn)
{
    U64 version = 0;
    query_bind_slice(store->queries[SQ_FIND], 1, txn);
    while (query_next(store, SQ_FIND)) version = (U64)sqlite3_column_int64(store->queries[SQ_FIND], 0);
    return version;
}

/* ---- Snapshots: the whole model as one compressed file ----
 *
 * Every record as lines of JSON, [table, id, record, id, record, ...], after a header line.
 * It runs on its own thread with its own connection, so edits made meanwhile neither wait nor
 * show. Records are stored the way they are sent, so this only copies text into the compressor. */

typedef struct SnapshotWriter { FILE *file; z_stream z; U8 out[65536]; int ok; } SnapshotWriter;

internal void snapshot_write(SnapshotWriter *writer, const void *data, U64 size, int flush)
{
    writer->z.next_in = (Bytef *)data;
    writer->z.avail_in = (uInt)size;
    do {
        U64 made;
        writer->z.next_out = writer->out;
        writer->z.avail_out = sizeof writer->out;
        if (deflate(&writer->z, flush) == Z_STREAM_ERROR) { writer->ok = 0; return; }
        made = sizeof writer->out - writer->z.avail_out;
        if (made != 0 && fwrite(writer->out, 1, (size_t)made, writer->file) != made) { writer->ok = 0; return; }
    } while (writer->z.avail_out == 0);
}

/* Writes the snapshot of the model at `source` to `target`. Returns 1 and its version if it worked. */
internal int snapshot_build(const char *source, const char *target, U64 *version)
{
    SnapshotWriter *writer = (SnapshotWriter *)memory_allocate(sizeof *writer);
    sqlite3 *db = NULL;
    sqlite3_stmt *query = NULL;
    Buffer line;
    U32 in_line = 0;
    int table = -1, result = SQLITE_ERROR;
    buffer_init(&line);
    memset(&writer->z, 0, sizeof writer->z);
    writer->ok = deflateInit2(&writer->z, 4, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY) == Z_OK;
    writer->file = fopen(target, "wb");
    if (writer->file != NULL && writer->ok && sqlite3_open_v2(source, &db, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK) {
        sqlite3_busy_timeout(db, 2000);
        sqlite3_exec(db, "PRAGMA cache_size = -2048; BEGIN", NULL, NULL, NULL);
        if (sqlite3_prepare_v2(db, "SELECT (SELECT COALESCE(MAX(version), 0) FROM txn), value FROM meta WHERE key = 'records'", -1, &query, NULL) == SQLITE_OK &&
            sqlite3_step(query) == SQLITE_ROW) {
            *version = (U64)sqlite3_column_int64(query, 0);
            buffer_append_text(&line, "{\"version\":");
            buffer_append_number(&line, *version);
            buffer_append_text(&line, ",\"records\":");
            buffer_append_slice(&line, query_column(query, 1));
            buffer_append_text(&line, "}\n");
        }
        sqlite3_finalize(query);
        query = NULL;
        if (line.size != 0 && sqlite3_prepare_v2(db, "SELECT tbl, id, json FROM record ORDER BY tbl, id", -1, &query, NULL) == SQLITE_OK) {
            while ((result = sqlite3_step(query)) == SQLITE_ROW && writer->ok) {
                int now = sqlite3_column_int(query, 0);
                if (now < 0 || now >= T_COUNT) { result = SQLITE_CORRUPT; break; }
                if (now != table || in_line == 400) {
                    if (table >= 0) buffer_append_text(&line, "]\n");
                    if (line.size > 0) snapshot_write(writer, line.data, line.size, Z_NO_FLUSH);
                    line.size = 0;
                    table = now;
                    in_line = 0;
                    buffer_append_text(&line, "[\"");
                    buffer_append_text(&line, TABLE_NAMES[table]);
                    buffer_append_byte(&line, '"');
                }
                buffer_append_text(&line, ",\""); /* ids have no characters that need escaping */
                buffer_append_slice(&line, query_column(query, 1));
                buffer_append_text(&line, "\",");
                buffer_append_slice(&line, query_column(query, 2));
                in_line += 1;
            }
            if (table >= 0) buffer_append_text(&line, "]\n");
        }
        sqlite3_finalize(query);
        snapshot_write(writer, line.data, line.size, Z_FINISH);
    }
    if (result != SQLITE_DONE) { writer->ok = 0; fprintf(stderr, "snapshot of %s: %s\n", source, db != NULL ? sqlite3_errmsg(db) : "cannot write"); }
    sqlite3_close(db);
    deflateEnd(&writer->z);
    if (writer->file == NULL || fclose(writer->file) != 0) writer->ok = 0;
    result = writer->ok;
    buffer_free(&line);
    free(writer);
    if (!result) remove(target);
    return result;
}
