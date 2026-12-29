/*
 * marshal_save.h - Save files that survive crashes and new versions of the program
 *
 * Arrays of plain C structs go into one Marshal file and come back. Needs Marshal and
 * POSIX files (Linux, macOS, the browser through Emscripten), and nothing from
 * marshal_stream.h, so a program without any networking can use it alone.
 *
 * Usage:
 *   In ONE C99 (or later) translation unit, with -D_POSIX_C_SOURCE=200809L or a gnu dialect:
 *       #define MARSHAL_SAVE_IMPLEMENTATION
 *       #include "marshal_save.h"
 *
 *   static const MsMarshalField HERO[] = {
 *       MS_SAVE_FIELD(Hero, name, MARSHAL_TYPE_UINT8, 16),
 *       MS_SAVE_FIELD(Hero, gold, MARSHAL_TYPE_UINT32, 1),
 *   };
 *   MsSaveTable table;
 *   ms_save_table_init(&table, "heroes", HERO, 2, heroes, sizeof *heroes, hero_count);
 *   ms_save_write("world.marshal", "MyGame", &table, 1);
 *
 * What a file promises:
 *   - A crash or power cut while saving leaves the old file or the new one, never a mixture.
 *   - The save before the last one stays as "<path>.prev". Reading falls back to it when
 *     the newest file is missing or fails its checksum, and says so.
 *   - Fields are matched by name. Fields may be added, removed, reordered, made longer or
 *     shorter, or given another number type. A field that the file does not have keeps the
 *     value the caller put there before reading. A renamed field counts as a new one.
 *   - Files are readable by their owner only (0600).
 *
 * The file uses native endianness and its checksum finds accidents, not forgery.
 * Do not read files that strangers can write.
 */
#ifndef MARSHAL_SAVE_H
#define MARSHAL_SAVE_H

#include <stddef.h>
#include <stdio.h>      /* before marshal.h, which otherwise declares its own FILE */
#ifndef MARSHAL_TYPE_ROOT_STRUCT
#include "marshal.h"
#endif
typedef char ms_save_check_marshal_uint32[sizeof(uint32) == 4 ? 1 : -1];

#ifndef MS_API
#define MS_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* The same table can describe a struct to marshal_stream.h and to this header. */
#ifndef MS_MARSHAL_FIELD_DEFINED
#define MS_MARSHAL_FIELD_DEFINED
typedef struct MsMarshalField {
    const char    *name;
    MarshalTypeID  type;          /* MARSHAL_TYPE_INT8..64, UINT8..64, REAL32, REAL64 or BOOLEAN */
    uint32         vector_count;  /* elements in a C array, 1 for a single value */
    size_t         byte_offset;
} MsMarshalField;
#endif

#define MS_SAVE_FIELD(type_name, member, marshal_type, count) \
    { #member, (marshal_type), (count), offsetof(type_name, member) }

typedef struct MsSaveTable {
    const char           *name;         /* unique within the file */
    const MsMarshalField *fields;
    uint32                field_count;
    void                 *rows;         /* the first C struct; only read when writing */
    size_t                row_size;     /* sizeof the C struct */
    uint32                row_count;    /* in: rows to write, or room for reading. out: rows read (0 on file-level failure) */
    uint32                stored_count; /* out: rows in the file, more than row_count if there was no room */
} MsSaveTable;

typedef enum MsSaveResult {
    MS_SAVE_NONE = 0,        /* there is no save yet: start afresh */
    MS_SAVE_UNREADABLE = 1,  /* bad arguments or an unreadable save: do not write over it unasked */
    MS_SAVE_LATEST = 2,      /* read the newest save */
    MS_SAVE_RECOVERED = 3    /* recovered from .prev or a complete orphaned .tmp */
} MsSaveResult;

MS_API void ms_save_table_init(MsSaveTable *table, const char *name, const MsMarshalField *fields,
                               uint32 field_count, void *rows, size_t row_size, uint32 row_count);

/* Returns 1 when the save is on the disk. On 0 the save that was there before is still
   good and errno may say why. Touches no globals, so another thread can write a copy of
   the rows while the program goes on; one thread at a time for each path. */
MS_API int ms_save_write(const char *path, const char *title, const MsSaveTable *tables, uint32 table_count);

/* Rows are changed only on MS_SAVE_LATEST and MS_SAVE_RECOVERED. To learn how many rows
   to make room for, read once with row_count 0 and look at stored_count. */
MS_API MsSaveResult ms_save_read(const char *path, MsSaveTable *tables, uint32 table_count);

#ifdef __cplusplus
}
#endif
#endif /* MARSHAL_SAVE_H */

#ifdef MARSHAL_SAVE_IMPLEMENTATION
#ifndef MARSHAL_SAVE_IMPLEMENTATION_GUARD
#define MARSHAL_SAVE_IMPLEMENTATION_GUARD

#if defined(_WIN32)
#error "marshal_save.h: the file part is written for POSIX"
#endif
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MS_SAVE_MEMBER_BYTES 256u   /* a Marshal member holds at most 256 bytes: longer arrays become several */
#define MS_SAVE_MEMBERS_MAX  1024u  /* members in one table, after that splitting */
#define MS_SAVE_PATH_MAX     4096u

MS_API void ms_save_table_init(MsSaveTable *table, const char *name, const MsMarshalField *fields,
                               uint32 field_count, void *rows, size_t row_size, uint32 row_count)
{
    table->name = name;
    table->fields = fields;
    table->field_count = field_count;
    table->rows = rows;
    table->row_size = row_size;
    table->row_count = row_count;
    table->stored_count = 0u;
}

static uint32 ms_internal_save_number_size(MarshalTypeID type)
{
    switch (type)
    {
        case MARSHAL_TYPE_BOOLEAN: case MARSHAL_TYPE_INT8: case MARSHAL_TYPE_UINT8: return 1u;
        case MARSHAL_TYPE_INT16: case MARSHAL_TYPE_UINT16: return 2u;
        case MARSHAL_TYPE_INT32: case MARSHAL_TYPE_UINT32: case MARSHAL_TYPE_REAL32: return 4u;
        case MARSHAL_TYPE_INT64: case MARSHAL_TYPE_UINT64: case MARSHAL_TYPE_REAL64: return 8u;
        default: return 0u;
    }
}

/* Part 0 of "bag" is stored as "bag", part 1 as "bag.1". */
static int ms_internal_save_part_name(char *out, const char *name, uint32 part)
{
    int n = part == 0u ? snprintf(out, MARSHAL_LIMIT_NAME_SIZE_MAX, "%s", name)
                       : snprintf(out, MARSHAL_LIMIT_NAME_SIZE_MAX, "%s.%u", name, (unsigned)part);
    return n > 0 && n < MARSHAL_LIMIT_NAME_SIZE_MAX;
}

static uint64 ms_internal_save_checksum(const uint8 *bytes, size_t size)
{   /* 64-bit FNV-1a with a non-standard offset basis kept for existing-file compatibility */
    uint64 h = ((uint64)0x14650fb0u << 32) | (uint64)0x739d0383u;
    uint64 prime = ((uint64)1u << 40) | (uint64)0x1b3u;
    size_t i;
    for (i = 0u; i < size; i++) h = (h ^ (uint64)bytes[i]) * prime;
    return h;
}

/* ---- Files ---- */

/* The directory entry of a renamed file is only certain to be on the disk after this. */
static void ms_internal_save_directory_sync(const char *path)
{
    char directory[MS_SAVE_PATH_MAX];
    const char *slash = strrchr(path, '/');
    size_t n = slash != NULL ? (size_t)(slash - path) : 0u;
    int fd;
    if (slash == NULL) strcpy(directory, ".");
    else if (n == 0u) strcpy(directory, "/");
    else { memcpy(directory, path, n); directory[n] = 0; }
    fd = open(directory, O_RDONLY);
    if (fd < 0) return;
    (void)fsync(fd);        /* some file systems refuse this for directories; nothing more can be done there */
    close(fd);
}

static int ms_internal_save_file_valid(const char *path);

static int ms_internal_save_file_write(const char *path, const uint8 *bytes, size_t size)
{
    char tmp[MS_SAVE_PATH_MAX + 8u], prev[MS_SAVE_PATH_MAX + 8u];
    size_t done = 0u;
    int fd, ok, error, current;
    if (strlen(path) >= MS_SAVE_PATH_MAX) { errno = ENAMETOOLONG; return 0; }
    sprintf(tmp, "%s.tmp", path);
    sprintf(prev, "%s.prev", path);
    /* Protect whichever file a reader would recover. In particular, .tmp can
       be the only complete save after an interrupted first write. */
    current = ms_internal_save_file_valid(path);
    if (current < 0) return 0;
    if (!current)
    {
        int backup = ms_internal_save_file_valid(prev);
        if (backup < 0) return 0;
        if (!backup)
        {
            int pending = ms_internal_save_file_valid(tmp);
            if (pending < 0) return 0;
            if (pending)
            {
                if (rename(tmp, prev) != 0) return 0;
                ms_internal_save_directory_sync(path);
            }
        }
    }
    if (unlink(tmp) != 0 && errno != ENOENT) return 0;
    fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) return 0;
    while (done < size)
    {
        ssize_t n = write(fd, bytes + done, size - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        done += (size_t)n;
    }
    ok = done == size && fsync(fd) == 0;
    error = errno;
    if (close(fd) != 0 && ok) { ok = 0; error = errno; }
    if (!ok) { unlink(tmp); errno = error; return 0; }

    /* From here a complete new save exists as .tmp, and reading knows to look there last.
       A hard link keeps <path> in place all the while. Where there are no links, moving
       it leaves a moment with only .prev, which reading also knows. */
    if (current)
    {
        if (unlink(prev) != 0 && errno != ENOENT) return 0;
        if (link(path, prev) != 0 && rename(path, prev) != 0) return 0;
        ms_internal_save_directory_sync(path);
    }
    if (rename(tmp, path) != 0) return 0;
    ms_internal_save_directory_sync(path);
    return 1;
}

/* A writer must distinguish damage from a file it could not check. */
enum { MS_SAVE_FILE_ERROR = -1, MS_SAVE_FILE_MISSING, MS_SAVE_FILE_DAMAGED, MS_SAVE_FILE_VALID };

static uint8 *ms_internal_save_file_read(const char *path, MarshalHandleHeader *view, int *status)
{
    struct stat info;
    uint8 *bytes = NULL;
    size_t size = 0u, done = 0u;
    uint64 sum;
    int error, fd = open(path, O_RDONLY);
    *status = fd < 0 && errno == ENOENT ? MS_SAVE_FILE_MISSING : MS_SAVE_FILE_ERROR;
    if (fd < 0) return NULL;
    if (fstat(fd, &info) == 0)
    {
        if (!S_ISREG(info.st_mode)) errno = EINVAL;
        else if (info.st_size <= 8) *status = MS_SAVE_FILE_DAMAGED;
        else
        {
            size = (size_t)info.st_size;
            if ((off_t)size != info.st_size) errno = EFBIG;
            else bytes = (uint8 *)malloc(size);
        }
    }
    while (bytes != NULL && done < size)
    {
        ssize_t n = read(fd, bytes + done, size - done);
        if (n < 0 && errno == EINTR) continue;
        if (n == 0) errno = EIO;
        if (n <= 0) break;
        done += (size_t)n;
    }
    error = errno;
    close(fd);
    if (bytes == NULL || done != size) { free(bytes); errno = error; return NULL; }
    /* This checksum decides. Marshal's own verification can pass damage and refuse good files. */
    memcpy(&sum, bytes + size - 8u, 8u);
    *status = MS_SAVE_FILE_DAMAGED;
    if (sum != ms_internal_save_checksum(bytes, size - 8u) ||
        marshal_handle_create_static(view, bytes, size - 8u, MARSHAL_VL_NONE) == NULL) { free(bytes); return NULL; }
    *status = MS_SAVE_FILE_VALID;
    return bytes;
}

static int ms_internal_save_file_valid(const char *path)
{
    MarshalHandleHeader view;
    int status;
    free(ms_internal_save_file_read(path, &view, &status));
    return status == MS_SAVE_FILE_ERROR ? -1 : status == MS_SAVE_FILE_VALID;
}

/* ---- Writing ---- */

static void ms_internal_save_member_make(MarshalStructMember *m, MarshalTypeID type, uint32 vector, char *name)
{
    m->type = type;
    m->has_range = FALSE;
    m->has_default = FALSE;
    m->unit = MARSHAL_MEMBER_UNIT_NONE;
    m->vector = vector;
    m->name = name;
    m->comment = NULL;
}

/* Not marshal_pointer_root_set_create: for numbers that would store the element type. */
static int ms_internal_save_pointer_set(MarshalHandleHeader *h, const char *name, MarshalTypeID type, MarshalAllocationID id)
{
    MarshalStructMember m;
    MarshalAccessReturnCode code;
    ms_internal_save_member_make(&m, type, 1u, (char *)name);
    code = marshal_member_access_pointer(h, (char *)name, MARSHAL_ALLOCATION_ROOT_ID, 0u, type, &id, TRUE, &m);
    return code == MARSHAL_ARC_SUCCESS || code == MARSHAL_ARC_SUCCESS_CREATED;
}

/* How many Marshal members the table needs and how many bytes a stored row has. 0 if the table is wrong. */
static uint32 ms_internal_save_table_measure(const MsSaveTable *t, size_t *stored_size)
{
    uint32 i, k, members = 0u;
    char name[MARSHAL_LIMIT_NAME_SIZE_MAX];
    *stored_size = 0u;
    if (t->name == NULL || !ms_internal_save_part_name(name, t->name, 0u) || t->fields == NULL) return 0u;
    if (t->row_count > 0u && t->rows == NULL) return 0u;
    for (i = 0u; i < t->field_count; i++)
    {
        const MsMarshalField *f = &t->fields[i];
        size_t bytes = (size_t)ms_internal_save_number_size(f->type) * f->vector_count;
        uint32 parts = (uint32)((bytes + MS_SAVE_MEMBER_BYTES - 1u) / MS_SAVE_MEMBER_BYTES);
        if (bytes == 0u || f->name == NULL || f->byte_offset > t->row_size || bytes > t->row_size - f->byte_offset) return 0u;
        if (parts > MS_SAVE_MEMBERS_MAX - members || !ms_internal_save_part_name(name, f->name, parts - 1u)) return 0u;
        for (k = 0u; k < i; k++) if (strcmp(t->fields[k].name, f->name) == 0) return 0u;
        members += parts;
        *stored_size += bytes;
    }
    return members;
}

static MarshalTypeID ms_internal_save_struct_make(MarshalHandleHeader *h, const MsSaveTable *t, uint32 member_count)
{
    MarshalStructMember *members = (MarshalStructMember *)malloc(sizeof *members * member_count);
    char (*names)[MARSHAL_LIMIT_NAME_SIZE_MAX] = (char (*)[MARSHAL_LIMIT_NAME_SIZE_MAX])malloc(sizeof *names * member_count);
    MarshalTypeID type = 0;
    uint32 i, part, at = 0u;
    if (members != NULL && names != NULL)
    {
        for (i = 0u; i < t->field_count; i++)
        {
            uint32 size = ms_internal_save_number_size(t->fields[i].type), left = t->fields[i].vector_count;
            for (part = 0u; left > 0u; part++, at++)
            {
                uint32 count = left < MS_SAVE_MEMBER_BYTES / size ? left : MS_SAVE_MEMBER_BYTES / size;
                (void)ms_internal_save_part_name(names[at], t->fields[i].name, part);
                ms_internal_save_member_make(&members[at], t->fields[i].type, count, names[at]);
                left -= count;
            }
        }
        type = marshal_struct_allocate(h, (char *)t->name, NULL, MARSHAL_STRUCT_UNIT_NONE, member_count, members);
    }
    free(members);
    free(names);
    return type;
}

static int ms_internal_save_rows_add(MarshalHandleHeader *h, const MsSaveTable *t, MarshalTypeID type)
{
    MarshalAllocationID id = MARSHAL_ALLOCATION_NULL;
    uint8 *at = marshal_allocation_allocate(h, t->row_count, type, &id, NULL, 0u, FALSE);
    uint32 row, i;
    if (at == NULL) return 0;
    /* Marshal packs members one after another, C pads them: field by field */
    for (row = 0u; row < t->row_count; row++)
        for (i = 0u; i < t->field_count; i++)
        {
            size_t bytes = (size_t)ms_internal_save_number_size(t->fields[i].type) * t->fields[i].vector_count;
            memcpy(at, (const uint8 *)t->rows + (size_t)row * t->row_size + t->fields[i].byte_offset, bytes);
            at += bytes;
        }
    return ms_internal_save_pointer_set(h, t->name, type, id);
}

MS_API int ms_save_write(const char *path, const char *title, const MsSaveTable *tables, uint32 table_count)
{
    MarshalHandleHeader *h;
    MarshalTypeID *types;
    uint8 *bytes = NULL;
    uint64 sum;
    size_t total = 32768u, stored, size;
    uint32 i, k;
    int ok = 1;
    if (path == NULL || title == NULL || tables == NULL || table_count == 0u) { errno = EINVAL; return 0; }
    for (i = 0u; i < table_count; i++)
    {
        if (ms_internal_save_table_measure(&tables[i], &stored) == 0u) { errno = EINVAL; return 0; }
        for (k = 0u; k < i; k++) if (strcmp(tables[k].name, tables[i].name) == 0) { errno = EINVAL; return 0; }
        total += stored * tables[i].row_count;
    }
    /* Marshal gives a quarter of this to the allocations, so four times the data. It also keeps
       the size away from 64 to 88 KiB, where marshal_handle_create_root promises more than it has. */
    types = (MarshalTypeID *)malloc(sizeof *types * table_count);
    h = types != NULL ? marshal_handle_create_root(4u * total, (char *)title, MARSHAL_STRUCT_UNIT_NONE, NULL) : NULL;
    if (h == NULL) { free(types); errno = ENOMEM; return 0; }
    /* Every pointer of the root exists before the first array does: growing the root later would move them. */
    for (i = 0u; i < table_count && ok; i++)
    {
        types[i] = ms_internal_save_struct_make(h, &tables[i], ms_internal_save_table_measure(&tables[i], &stored));
        ok = types[i] != 0 && ms_internal_save_pointer_set(h, tables[i].name, types[i], MARSHAL_ALLOCATION_NULL);
    }
    for (i = 0u; i < table_count && ok; i++)
        if (tables[i].row_count > 0u) ok = ms_internal_save_rows_add(h, &tables[i], types[i]);
    if (ok)
    {
        size = marshal_handle_write_buffer_size(h);
        bytes = (uint8 *)malloc(size + 8u);
        if (bytes != NULL)
        {
            marshal_handle_write_buffer(h, bytes);
            sum = ms_internal_save_checksum(bytes, size);
            memcpy(bytes + size, &sum, 8u);
        }
    }
    marshal_handle_free(h);
    free(types);
    if (bytes == NULL) { errno = ENOMEM; return 0; }
    ok = ms_internal_save_file_write(path, bytes, size + 8u);
    k = (uint32)errno;
    free(bytes);
    errno = (int)k;
    return ok;
}

/* ---- Reading ---- */

/* Copies one number into another type. Values that do not fit stop at the nearest one that does. */
static void ms_internal_save_number_convert(uint8 *dst, MarshalTypeID to, const uint8 *src, MarshalTypeID from)
{
    double real = 0.0;
    uint64 whole = 0u;          /* the size of a whole number, its sign apart */
    int negative = 0, is_real = 0;
    switch (from)
    {
        case MARSHAL_TYPE_BOOLEAN: case MARSHAL_TYPE_UINT8: whole = src[0]; break;
        case MARSHAL_TYPE_UINT16: { uint16 v; memcpy(&v, src, 2u); whole = v; } break;
        case MARSHAL_TYPE_UINT32: { uint32 v; memcpy(&v, src, 4u); whole = v; } break;
        case MARSHAL_TYPE_UINT64: memcpy(&whole, src, 8u); break;
        case MARSHAL_TYPE_REAL32: { float v; memcpy(&v, src, 4u); real = (double)v; is_real = 1; } break;
        case MARSHAL_TYPE_REAL64: memcpy(&real, src, 8u); is_real = 1; break;
        default:
        {
            int64 v = 0;
            if (from == MARSHAL_TYPE_INT8) { int8 x; memcpy(&x, src, 1u); v = x; }
            else if (from == MARSHAL_TYPE_INT16) { int16 x; memcpy(&x, src, 2u); v = x; }
            else if (from == MARSHAL_TYPE_INT32) { int32 x; memcpy(&x, src, 4u); v = x; }
            else memcpy(&v, src, 8u);
            negative = v < 0;
            whole = negative ? (uint64)0 - (uint64)v : (uint64)v;
        }
        break;
    }
    if (to == MARSHAL_TYPE_REAL32 || to == MARSHAL_TYPE_REAL64)
    {
        if (!is_real) real = negative ? -(double)whole : (double)whole;
        if (to == MARSHAL_TYPE_REAL64) memcpy(dst, &real, 8u);
        else
        {
            float v = real > 3.4028234e38 ? 3.4028234e38f : real < -3.4028234e38 ? -3.4028234e38f : (float)real;
            memcpy(dst, &v, 4u);
        }
        return;
    }
    if (is_real)
    {   /* toward zero, and not-a-number becomes 0 */
        negative = real < 0.0;
        if (negative) real = -real;
        whole = real >= 18446744073709551615.0 ? ~(uint64)0 : real >= 1.0 ? (uint64)real : 0u;
    }
    if (to == MARSHAL_TYPE_BOOLEAN) { dst[0] = whole != 0u; return; }
    {
        uint32 size = ms_internal_save_number_size(to), is_signed = to <= MARSHAL_TYPE_INT64;
        uint64 top = ~(uint64)0 >> (64u - size * 8u + is_signed);
        if (negative && !is_signed) whole = 0u;
        else if (whole > top) whole = negative ? top + 1u : top;
        if (negative) whole = (uint64)0 - whole;
        if (size == 1u) { uint8 v = (uint8)whole; memcpy(dst, &v, 1u); }
        else if (size == 2u) { uint16 v = (uint16)whole; memcpy(dst, &v, 2u); }
        else if (size == 4u) { uint32 v = (uint32)whole; memcpy(dst, &v, 4u); }
        else memcpy(dst, &whole, 8u);
    }
}

static void ms_internal_save_table_read(MarshalHandleHeader *h, MsSaveTable *t)
{
    MarshalAccessReturnCode code;
    MarshalAllocationID id = marshal_pointer_root_get(h, (char *)t->name, &code);
    MarshalTypeID type;
    MarshalStructMembersHandle handle = NULL;
    MarshalStructMember m;
    uint32 dimensions[MARSHAL_LIMIT_ALLOCATION_DIMENSIONS_FOLD_MAX], room = t->row_count, i, k, row, part;
    uint folds, member_count = 0u, at;
    size_t size = 0u, stored = 0u, offset = 0u;
    const uint8 *data;
    t->row_count = 0u;
    t->stored_count = 0u;
    if (code != MARSHAL_ARC_SUCCESS || id == MARSHAL_ALLOCATION_NULL) return;
    data = marshal_allocation_get(h, id, &size, &type, dimensions, &folds);
    if (data == NULL || !MARSHAL_TYPE_IS_STRUCT(type)) return;
    if (!marshal_struct_get(h, type, NULL, NULL, NULL, NULL, &member_count, &handle)) return;
    for (at = 0u; at < member_count; at++)
    {
        marshal_struct_members(handle, &m, 1u, at);
        stored += marshal_type_sizeof(h, m.type) * m.vector;
    }
    if (stored == 0u) return;
    t->stored_count = (uint32)(size / stored);
    t->row_count = t->stored_count < room ? t->stored_count : room;
    for (at = 0u; at < member_count; at++, offset += marshal_type_sizeof(h, m.type) * m.vector)
    {
        uint32 from_size;
        marshal_struct_members(handle, &m, 1u, at);
        from_size = ms_internal_save_number_size(m.type);
        if (from_size == 0u) continue;
        for (i = 0u; i < t->field_count; i++)
        {   /* "bag" or "bag.1": which field, and where in it does this part begin? */
            const MsMarshalField *f = &t->fields[i];
            size_t length = strlen(f->name);
            char whole_name[MARSHAL_LIMIT_NAME_SIZE_MAX];
            uint32 to_size = ms_internal_save_number_size(f->type), first, count;
            uint8 *to;
            if (strncmp(m.name, f->name, length) != 0 || (m.name[length] != 0 && m.name[length] != '.')) continue;
            part = m.name[length] == '.' ? (uint32)strtoul(m.name + length + 1u, NULL, 10) : 0u;
            if (part >= MS_SAVE_MEMBERS_MAX || !ms_internal_save_part_name(whole_name, f->name, part) || strcmp(whole_name, m.name) != 0) continue;
            first = part * (MS_SAVE_MEMBER_BYTES / from_size);
            if (to_size == 0u || first >= f->vector_count) break;
            count = f->vector_count - first < m.vector ? f->vector_count - first : m.vector;
            for (row = 0u; row < t->row_count; row++)
            {
                const uint8 *from = data + (size_t)row * stored + offset;
                to = (uint8 *)t->rows + (size_t)row * t->row_size + f->byte_offset + (size_t)first * to_size;
                if (m.type == f->type) memcpy(to, from, (size_t)count * to_size);
                else for (k = 0u; k < count; k++) ms_internal_save_number_convert(to + k * to_size, f->type, from + k * from_size, m.type);
            }
            break;
        }
    }
}

MS_API MsSaveResult ms_save_read(const char *path, MsSaveTable *tables, uint32 table_count)
{
    static const char *const endings[3] = { "", ".prev", ".tmp" };
    char name[MS_SAVE_PATH_MAX + 8u];
    uint32 attempt, i;
    int status, found = 0;
    if (path == NULL || tables == NULL || strlen(path) >= MS_SAVE_PATH_MAX) return MS_SAVE_UNREADABLE;
    for (i = 0u; i < table_count; i++)
    {
        size_t stored;
        if (ms_internal_save_table_measure(&tables[i], &stored) == 0u)
        {
            uint32 j;
            for (j = 0u; j < table_count; j++) tables[j].row_count = tables[j].stored_count = 0u;
            return MS_SAVE_UNREADABLE;
        }
    }
    for (attempt = 0u; attempt < 3u; attempt++)
    {
        MarshalHandleHeader view;
        uint8 *bytes;
        sprintf(name, "%s%s", path, endings[attempt]);
        bytes = ms_internal_save_file_read(name, &view, &status);
        /* A transient I/O or permission error on the primary save must not silently roll back to .prev. */
        if (status == MS_SAVE_FILE_ERROR)
        {
            found = 1;
            if (attempt == 0u) break;
            continue;
        }
        /* a torn .tmp beside nothing is a first save that never happened */
        if (status != MS_SAVE_FILE_MISSING && attempt < 2u) found = 1;
        if (bytes == NULL) continue;
        for (i = 0u; i < table_count; i++) ms_internal_save_table_read(&view, &tables[i]);
        free(bytes);
        return attempt == 0u ? MS_SAVE_LATEST : MS_SAVE_RECOVERED;
    }
    for (i = 0u; i < table_count; i++) tables[i].row_count = tables[i].stored_count = 0u;
    return found ? MS_SAVE_UNREADABLE : MS_SAVE_NONE;
}

#endif /* MARSHAL_SAVE_IMPLEMENTATION_GUARD */
#endif /* MARSHAL_SAVE_IMPLEMENTATION */
