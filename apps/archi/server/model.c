/* model.c: what a record may contain, and reading one transaction from the network.
 * The rules are the ones in public/js/model.js. Both must agree, because browsers apply every
 * edit themselves; tests/compare.mjs runs the two side by side.
 *
 * A record is one slice of JSON text per field. An empty slice means the default value, which
 * is also how records are stored and sent. Equal values are equal bytes, so comparing two
 * fields is memcmp and writing a record is a few copies. */
#include "metamodel.h"

typedef enum Table { T_INFO, T_ELEMENT, T_RELATION, T_VIEW, T_NODE, T_EDGE, T_COUNT } Table;
static const char *const TABLE_NAMES[T_COUNT] = { "info", "element", "relation", "view", "node", "edge" };

typedef enum FieldKind { FK_TEXT, FK_NUMBER, FK_NAME, FK_MULTIPLICITY, FK_ID, FK_ID_OR_EMPTY, FK_FLAG, FK_COLOR, FK_PROPERTIES, FK_POINTS } FieldKind;

#define FIELDS_MAX        16u
#define LINK_NONE         255u
#define OPS_MAX           500u      /* in one transaction */
#define SPLIT_BYTES       900000u
#define PROPERTIES_MAX    200u
#define POINTS_MAX        60u
#define NUMBER_TEXT_MAX   40u

typedef struct Field {
    const char *name;
    FieldKind kind;
    const char *fallback;            /* JSON of the default. NULL: the field is required */
    F64 low, high;                   /* FK_NUMBER: its range. FK_TEXT: high is the longest text */
    const char *const *names;        /* FK_NAME: the permitted ones */
    U32 link;                        /* the number of this pointer in the `link` table, see store.c */
} Field;

static const char *const KIND_NAMES[] = { "element", "note", "group", NULL };
static const char *const FIGURE_NAMES[] = { "box", "icon", NULL };

/* A NULL name ends each table. The order is the order in which fields are written. */
static const Field FIELDS[T_COUNT][FIELDS_MAX] = {
    {
        { "name", FK_TEXT, "\"\"", 0, 1000, NULL, LINK_NONE },
        { "documentation", FK_TEXT, "\"\"", 0, 60000, NULL, LINK_NONE },
        { NULL, FK_TEXT, NULL, 0, 0, NULL, LINK_NONE }
    }, {
        { "type", FK_NAME, NULL, 0, 0, CONCEPT_NAMES, LINK_NONE },
        { "name", FK_TEXT, "\"\"", 0, 1000, NULL, LINK_NONE },
        { "documentation", FK_TEXT, "\"\"", 0, 60000, NULL, LINK_NONE },
        { "specialization", FK_TEXT, "\"\"", 0, 200, NULL, LINK_NONE },
        { "properties", FK_PROPERTIES, "[]", 0, 0, NULL, LINK_NONE },
        { NULL, FK_TEXT, NULL, 0, 0, NULL, LINK_NONE }
    }, {
        { "type", FK_NAME, NULL, 0, 0, RELATION_NAMES, LINK_NONE },
        { "source", FK_ID, NULL, 0, 0, NULL, 0 },
        { "target", FK_ID, NULL, 0, 0, NULL, 1 },
        { "name", FK_TEXT, "\"\"", 0, 1000, NULL, LINK_NONE },
        { "documentation", FK_TEXT, "\"\"", 0, 60000, NULL, LINK_NONE },
        { "specialization", FK_TEXT, "\"\"", 0, 200, NULL, LINK_NONE },
        { "properties", FK_PROPERTIES, "[]", 0, 0, NULL, LINK_NONE },
        { "sourceMultiplicity", FK_MULTIPLICITY, "\"\"", 0, 0, NULL, LINK_NONE },
        { "targetMultiplicity", FK_MULTIPLICITY, "\"\"", 0, 0, NULL, LINK_NONE },
        { "access", FK_NAME, "\"Access\"", 0, 0, ACCESS_NAMES, LINK_NONE },
        { "strength", FK_TEXT, "\"\"", 0, 20, NULL, LINK_NONE },
        { "directed", FK_FLAG, "false", 0, 0, NULL, LINK_NONE },
        { NULL, FK_TEXT, NULL, 0, 0, NULL, LINK_NONE }
    }, {
        { "name", FK_TEXT, "\"\"", 0, 1000, NULL, LINK_NONE },
        { "documentation", FK_TEXT, "\"\"", 0, 60000, NULL, LINK_NONE },
        { "viewpoint", FK_NAME, "\"\"", 0, 0, VIEWPOINT_NAMES, LINK_NONE },
        { "properties", FK_PROPERTIES, "[]", 0, 0, NULL, LINK_NONE },
        { NULL, FK_TEXT, NULL, 0, 0, NULL, LINK_NONE }
    }, {
        { "view", FK_ID, NULL, 0, 0, NULL, 2 },
        { "kind", FK_NAME, NULL, 0, 0, KIND_NAMES, LINK_NONE },
        { "element", FK_ID_OR_EMPTY, "\"\"", 0, 0, NULL, 3 },
        { "parent", FK_ID_OR_EMPTY, "\"\"", 0, 0, NULL, 4 },
        { "x", FK_NUMBER, NULL, -1e6, 1e6, NULL, LINK_NONE },
        { "y", FK_NUMBER, NULL, -1e6, 1e6, NULL, LINK_NONE },
        { "w", FK_NUMBER, NULL, 4, 20000, NULL, LINK_NONE },
        { "h", FK_NUMBER, NULL, 4, 20000, NULL, LINK_NONE },
        { "z", FK_NUMBER, "0", -1e12, 1e12, NULL, LINK_NONE },
        { "text", FK_TEXT, "\"\"", 0, 60000, NULL, LINK_NONE },
        { "fill", FK_COLOR, "\"\"", 0, 0, NULL, LINK_NONE },
        { "line", FK_COLOR, "\"\"", 0, 0, NULL, LINK_NONE },
        { "ink", FK_COLOR, "\"\"", 0, 0, NULL, LINK_NONE },
        { "fontSize", FK_NUMBER, "12", 6, 72, NULL, LINK_NONE },
        { "figure", FK_NAME, "\"box\"", 0, 0, FIGURE_NAMES, LINK_NONE },
        { NULL, FK_TEXT, NULL, 0, 0, NULL, LINK_NONE }
    }, {
        { "view", FK_ID, NULL, 0, 0, NULL, 5 },
        { "relation", FK_ID_OR_EMPTY, "\"\"", 0, 0, NULL, 6 },
        { "source", FK_ID, NULL, 0, 0, NULL, 7 },
        { "target", FK_ID, NULL, 0, 0, NULL, 8 },
        { "bends", FK_POINTS, "[]", 0, 0, NULL, LINK_NONE },
        { "line", FK_COLOR, "\"\"", 0, 0, NULL, LINK_NONE },
        { "width", FK_NUMBER, "1", 1, 6, NULL, LINK_NONE },
        { "showLabel", FK_FLAG, "true", 0, 0, NULL, LINK_NONE },
        { NULL, FK_TEXT, NULL, 0, 0, NULL, LINK_NONE }
    }
};

/* Positions in FIELDS that the rules need by name. */
enum { RELATION_SOURCE = 1, RELATION_TARGET = 2 };
enum { NODE_VIEW = 0, NODE_KIND = 1, NODE_ELEMENT = 2, NODE_PARENT = 3 };
enum { EDGE_VIEW = 0, EDGE_RELATION = 1, EDGE_SOURCE = 2, EDGE_TARGET = 3 };

typedef struct Record { Slice fields[FIELDS_MAX]; } Record;

typedef enum Verb { V_ADD, V_SET, V_DELETE } Verb;
typedef struct Operation { Verb verb; Table table; Slice id; Record record; } Operation;

internal void record_init(Record *record)
{
    U32 i;
    for (i = 0; i < FIELDS_MAX; i += 1) record->fields[i] = slice_make(NULL, 0);
}

/* ---- Checking one value. `out` gets it in canonical form. ---- */

internal int id_check(Slice id) /* the text between the quotes */
{
    U64 i;
    if (id.size == 0 || id.size > 120) return 0;
    for (i = 0; i < id.size; i += 1) {
        U8 c = id.str[i];
        if (!(byte_is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '.' || c == '-')) return 0;
    }
    return !slice_match_text(id, "__proto__");
}

internal Slice json_string_inside(Slice raw) { return slice_make(raw.str + 1, raw.size - 2); }

/* The id in a pointer field, or an empty slice. */
internal Slice field_id(Slice raw) { return raw.size > 2 ? json_string_inside(raw) : slice_make(NULL, 0); }

internal int text_check(Arena *arena, Slice raw, F64 longest, Slice *out)
{
    if (!json_is_string(raw)) return 0;
    *out = json_string_canonical(arena, raw);
    return (F64)(out->size - 2) <= longest || (F64)json_string_length(*out) <= longest; /* never more units than bytes */
}

internal int number_check(Arena *arena, Slice raw, F64 low, F64 high, Slice *out)
{
    F64 value;
    if (raw.size > NUMBER_TEXT_MAX || !(raw.str[0] == '-' || byte_is_digit(raw.str[0]))) return 0;
    value = strtod((const char *)arena_copy(arena, raw).str, NULL);
    if (!(value >= low && value <= high)) return 0;
    *out = value == 0 ? slice_from_text("0") : raw;
    return 1;
}

/* "1", "*", "0..1", "2..*" */
internal int multiplicity_check(Slice text)
{
    U32 low = 0, high = 0;
    U64 at = 0, from;
    if (text.size == 0 || slice_match_text(text, "*")) return 1;
    while (at < text.size && byte_is_digit(text.str[at]) && at < 6) { low = low * 10u + (U32)(text.str[at] - '0'); at += 1; }
    if (at == 0) return 0;
    if (at == text.size) return 1;
    if (text.size - at < 3 || text.str[at] != '.' || text.str[at + 1] != '.') return 0;
    at += 2;
    if (text.str[at] == '*') return at + 1 == text.size;
    from = at;
    while (at < text.size && byte_is_digit(text.str[at]) && at - from < 6) { high = high * 10u + (U32)(text.str[at] - '0'); at += 1; }
    return at > from && at == text.size && low <= high;
}

/* A list of pairs: [[key, value], ...] or [[x, y], ...]. */
internal int pairs_check(Arena *arena, Slice raw, U32 longest, int are_points, Slice *out)
{
    JsonWalk list, pair;
    Slice entry, value;
    U8 *memory, *to;
    U32 count = 0;
    if (raw.str[0] != '[') return 0;
    memory = to = (U8 *)arena_push(arena, raw.size);
    *to++ = '[';
    list = json_walk_begin(raw);
    while (json_walk_next(&list, NULL, &entry)) {
        U32 part = 0;
        if (entry.str[0] != '[' || ++count > longest) return 0;
        if (count > 1) *to++ = ',';
        pair = json_walk_begin(entry);
        while (json_walk_next(&pair, NULL, &value)) {
            Slice clean;
            if (part == 2 || !(are_points ? number_check(arena, value, -1e6, 1e6, &clean) : text_check(arena, value, part == 0 ? 400 : 8000, &clean))) return 0;
            *to++ = part == 0 ? '[' : ',';
            memcpy(to, clean.str, (size_t)clean.size);
            to += clean.size;
            part += 1;
        }
        if (part != 2) return 0;
        *to++ = ']';
    }
    *to++ = ']';
    *out = slice_make(memory, (U64)(to - memory));
    return 1;
}

internal int field_check(Arena *arena, const Field *field, Slice raw, Slice *out)
{
    U32 i;
    *out = raw;
    switch (field->kind) {
    case FK_TEXT: return text_check(arena, raw, field->high, out);
    case FK_NUMBER: return number_check(arena, raw, field->low, field->high, out);
    case FK_FLAG: return raw.str[0] == 't' || raw.str[0] == 'f';
    case FK_PROPERTIES: return pairs_check(arena, raw, PROPERTIES_MAX, 0, out);
    case FK_POINTS: return pairs_check(arena, raw, POINTS_MAX, 1, out);
    default: break;
    }
    if (!json_is_string(raw)) return 0;
    *out = json_string_canonical(arena, raw);
    raw = json_string_inside(*out);
    switch (field->kind) {
    case FK_NAME:
        for (i = 0; field->names[i] != NULL; i += 1) if (slice_match_text(raw, field->names[i])) return 1;
        return 0;
    case FK_MULTIPLICITY: return multiplicity_check(raw);
    case FK_ID: return id_check(raw);
    case FK_ID_OR_EMPTY: return raw.size == 0 || id_check(raw);
    case FK_COLOR:
        if (raw.size == 0) return 1;
        if (raw.size != 7 || raw.str[0] != '#') return 0;
        for (i = 1; i < 7; i += 1) if (hex_digit_value(raw.str[i]) > 15u) return 0;
        return 1;
    default: return 0;
    }
}

internal int field_is_default(const Field *field, Slice value) { return field->fallback != NULL && slice_match_text(value, field->fallback); }

internal U32 field_find(Table table, Slice name)
{
    U32 i;
    for (i = 0; FIELDS[table][i].name != NULL; i += 1) if (slice_match_text(name, FIELDS[table][i].name)) return i;
    return FIELDS_MAX;
}

/* Reads the known, valid fields of an object. For V_ADD defaults stay empty slices, and a
   required field that is missing or wrong refuses the record. For V_SET every slice that is
   not empty is a field to change, defaults included. */
internal int record_clean(Arena *arena, Table table, Verb verb, Slice body, Record *out)
{
    JsonWalk walk;
    Slice key, value;
    Record raw;
    U32 i;
    if (body.str[0] != '{') return 0;
    record_init(&raw);
    record_init(out);
    walk = json_walk_begin(body);
    while (json_walk_next(&walk, &key, &value)) {
        if (memchr(key.str, '\\', (size_t)key.size) != NULL) key = json_string_decode(arena, slice_make(key.str - 1, key.size + 2));
        i = field_find(table, key);
        if (i < FIELDS_MAX) raw.fields[i] = value; /* the last one counts, as in JavaScript */
    }
    for (i = 0; FIELDS[table][i].name != NULL; i += 1) {
        const Field *field = &FIELDS[table][i];
        Slice clean;
        /* A figure stays in its view, because others in there need it. */
        int is_fixed = verb == V_SET && ((table == T_NODE && i == NODE_VIEW) || (table == T_EDGE && i == EDGE_VIEW));
        int is_valid = !is_fixed && raw.fields[i].size != 0 && field_check(arena, field, raw.fields[i], &clean);
        if (is_valid && !(verb == V_ADD && field_is_default(field, clean))) out->fields[i] = clean;
        if (!is_valid && verb == V_ADD && field->fallback == NULL) return 0;
    }
    return 1;
}

/* Reads a stored record, or an inverse: checked when it was written, so this only finds the parts. */
internal void record_read(Table table, Slice json, Record *out)
{
    JsonWalk walk = json_walk_begin(json);
    Slice key, value;
    record_init(out);
    while (json_walk_next(&walk, &key, &value)) {
        U32 i = field_find(table, key);
        if (i < FIELDS_MAX) out->fields[i] = value;
    }
}

internal void record_append(Buffer *buffer, Table table, const Record *record)
{
    U32 i, count = 0;
    buffer_append_byte(buffer, '{');
    for (i = 0; FIELDS[table][i].name != NULL; i += 1) {
        if (record->fields[i].size == 0) continue;
        buffer_append_text(buffer, count++ == 0 ? "\"" : ",\"");
        buffer_append_text(buffer, FIELDS[table][i].name);
        buffer_append_text(buffer, "\":");
        buffer_append_slice(buffer, record->fields[i]);
    }
    buffer_append_byte(buffer, '}');
}

/* `trusted` skips the checks of field values, for text this server wrote itself. */
internal int operation_clean(Arena *arena, Slice raw, int trusted, Operation *out)
{
    JsonWalk walk;
    Slice part[4], verb;
    U32 count = 0, table;
    if (raw.str[0] != '[') return 0;
    walk = json_walk_begin(raw);
    while (count < 4 && json_walk_next(&walk, NULL, &part[count])) count += 1;
    if (count < 3 || !json_is_string(part[0]) || !json_is_string(part[1]) || !json_is_string(part[2])) return 0;
    verb = json_string_decode(arena, part[0]);
    part[1] = json_string_decode(arena, part[1]);
    out->id = json_string_decode(arena, part[2]);
    for (table = 0; table < T_COUNT && !slice_match_text(part[1], TABLE_NAMES[table]); table += 1) { }
    if (table == T_COUNT || !id_check(out->id)) return 0;
    out->table = (Table)table;
    if (slice_match_text(verb, "add")) out->verb = V_ADD;
    else if (slice_match_text(verb, "set")) out->verb = V_SET;
    else if (slice_match_text(verb, "del")) out->verb = V_DELETE;
    else return 0;
    if (table == T_INFO && (out->verb != V_SET || !slice_match_text(out->id, "model"))) return 0;
    record_init(&out->record);
    if (out->verb == V_DELETE) return 1;
    if (count < 4 || part[3].str[0] != '{') return 0;
    if (trusted) { record_read(out->table, part[3], &out->record); return 1; }
    return record_clean(arena, out->table, out->verb, part[3], &out->record);
}

/* Checks the shape of a transaction from outside. Returns the number of operations, 0 if it is refused. */
internal U32 operations_clean(Arena *arena, Slice raw, Operation *out)
{
    JsonWalk walk;
    Slice entry;
    U32 count = 0;
    if (raw.size == 0 || raw.str[0] != '[') return 0;
    walk = json_walk_begin(raw);
    while (json_walk_next(&walk, NULL, &entry)) {
        if (count == OPS_MAX || !operation_clean(arena, entry, 0, &out[count])) return 0;
        count += 1;
    }
    return count;
}

internal void operation_append(Buffer *buffer, const Operation *operation)
{
    static const char *const VERBS[] = { "[\"add\",\"", "[\"set\",\"", "[\"del\",\"" };
    buffer_append_text(buffer, VERBS[operation->verb]);
    buffer_append_text(buffer, TABLE_NAMES[operation->table]);
    buffer_append_text(buffer, "\",\"");
    buffer_append_slice(buffer, operation->id);
    buffer_append_byte(buffer, '"');
    if (operation->verb != V_DELETE) { buffer_append_byte(buffer, ','); record_append(buffer, operation->table, &operation->record); }
    buffer_append_byte(buffer, ']');
}
