/* json.c: reads JSON that arrives from the network, without building a tree.
 *
 * json_value_skip() checks one value and finds its end. Everything else walks text that has
 * passed that check, and hands out slices of it. Numbers and strings are kept as text: the
 * server stores and forwards values, and almost never needs to calculate with one. */

#define JSON_DEPTH_MAX 64u

internal int byte_is_space(U8 c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; }
internal int byte_is_digit(U8 c) { return c >= '0' && c <= '9'; }

internal U32 hex_digit_value(U8 c) /* 16 if it is not one */
{
    if (c >= '0' && c <= '9') return (U32)c - '0';
    if (c >= 'a' && c <= 'f') return (U32)c - 'a' + 10u;
    if (c >= 'A' && c <= 'F') return (U32)c - 'A' + 10u;
    return 16u;
}

/* Eight bytes at a time while they are plain ASCII, which is nearly always. */
internal int utf8_check(const U8 *at, U64 size)
{
    const U8 *end = at + size;
    while (at < end) {
        U32 more, code, low, i;
        while (end - at >= 8) {
            U64 word;
            memcpy(&word, at, 8);
            if (word & 0x8080808080808080ull) break;
            at += 8;
        }
        if (at == end) break;
        if (*at < 0x80) { at += 1; continue; }
        if (*at >= 0xC2 && *at <= 0xDF) { more = 1; code = *at & 0x1Fu; low = 0x80; }
        else if ((*at & 0xF0) == 0xE0) { more = 2; code = *at & 0x0Fu; low = 0x800; }
        else if (*at >= 0xF0 && *at <= 0xF4) { more = 3; code = *at & 0x07u; low = 0x10000; }
        else return 0;
        if ((U64)(end - at) <= more) return 0;
        for (i = 1; i <= more; i += 1) {
            if ((at[i] & 0xC0) != 0x80) return 0;
            code = (code << 6) | (at[i] & 0x3Fu);
        }
        if (code < low || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) return 0;
        at += more + 1u;
    }
    return 1;
}

/* *cursor is just after the opening quote; on success, just after the closing one. */
internal int json_string_skip(const U8 **cursor, const U8 *end)
{
    const U8 *at = *cursor;
    while (at < end) {
        U8 c = *at;
        at += 1;
        if (c == '"') { *cursor = at; return 1; }
        if (c < 0x20) return 0;
        if (c != '\\') continue;
        if (at == end) return 0;
        c = *at;
        at += 1;
        if (c == 'u') {
            U32 i;
            if (end - at < 4) return 0;
            for (i = 0; i < 4; i += 1) if (hex_digit_value(at[i]) > 15u) return 0;
            at += 4;
        } else if (c == 0 || strchr("\"\\/bfnrt", c) == NULL) return 0;
    }
    return 0;
}

internal int json_number_skip(const U8 **cursor, const U8 *end)
{
    const U8 *at = *cursor;
    if (at < end && *at == '-') at += 1;
    if (at == end || !byte_is_digit(*at)) return 0;
    if (*at == '0') at += 1; else while (at < end && byte_is_digit(*at)) at += 1;
    if (at < end && *at == '.') {
        at += 1;
        if (at == end || !byte_is_digit(*at)) return 0;
        while (at < end && byte_is_digit(*at)) at += 1;
    }
    if (at < end && (*at == 'e' || *at == 'E')) {
        at += 1;
        if (at < end && (*at == '+' || *at == '-')) at += 1;
        if (at == end || !byte_is_digit(*at)) return 0;
        while (at < end && byte_is_digit(*at)) at += 1;
    }
    *cursor = at;
    return 1;
}

internal const U8 *json_space_skip(const U8 *at, const U8 *end)
{
    while (at < end && byte_is_space(*at)) at += 1;
    return at;
}

/* Checks the value at *cursor and moves past it. Uses no recursion, so input can't exhaust the stack. */
internal int json_value_skip(const U8 **cursor, const U8 *end)
{
    const U8 *at = *cursor;
    U64 objects = 0; /* one bit per open level: object or array */
    U32 depth = 0;
    int wants_key = 0;
    for (;;) {
        at = json_space_skip(at, end);
        if (at == end) return 0;
        if (wants_key) {
            if (*at != '"') return 0;
            at += 1;
            if (!json_string_skip(&at, end)) return 0;
            at = json_space_skip(at, end);
            if (at == end || *at != ':') return 0;
            at = json_space_skip(at + 1, end);
            if (at == end) return 0;
            wants_key = 0;
        }
        if (*at == '{' || *at == '[') {
            int is_object = *at == '{';
            if (depth == JSON_DEPTH_MAX) return 0;
            objects = (objects << 1) | (U64)is_object;
            depth += 1;
            at = json_space_skip(at + 1, end);
            if (at == end) return 0;
            if (*at != (is_object ? '}' : ']')) { wants_key = is_object; continue; }
        } else if (*at == '"') {
            at += 1;
            if (!json_string_skip(&at, end)) return 0;
        } else if (*at == '-' || byte_is_digit(*at)) {
            if (!json_number_skip(&at, end)) return 0;
        } else if (end - at >= 4 && (memcmp(at, "true", 4) == 0 || memcmp(at, "null", 4) == 0)) at += 4;
        else if (end - at >= 5 && memcmp(at, "false", 5) == 0) at += 5;
        else return 0;
        /* After a value: close what ends here, then a comma or the end. */
        for (;;) {
            if (depth == 0) { *cursor = at; return 1; }
            at = json_space_skip(at, end);
            if (at == end) return 0;
            if (*at == ',') { at += 1; wants_key = (int)(objects & 1u); break; }
            if (*at != ((objects & 1u) ? '}' : ']')) return 0;
            at += 1;
            objects >>= 1;
            depth -= 1;
        }
    }
}

/* Walks the members of an object or array that json_value_skip() has accepted. */
typedef struct JsonWalk { const U8 *at; const U8 *end; } JsonWalk;

internal JsonWalk json_walk_begin(Slice container)
{
    JsonWalk walk;
    walk.at = container.str + 1;
    walk.end = container.str + container.size - 1;
    return walk;
}

/* key is NULL for arrays; otherwise it gets the text between the quotes. */
internal int json_walk_next(JsonWalk *walk, Slice *key, Slice *value)
{
    const U8 *from;
    walk->at = json_space_skip(walk->at, walk->end);
    if (walk->at < walk->end && *walk->at == ',') walk->at = json_space_skip(walk->at + 1, walk->end);
    if (walk->at >= walk->end) return 0;
    if (key != NULL) {
        from = walk->at + 1;
        walk->at = from;
        if (!json_string_skip(&walk->at, walk->end)) return 0;
        *key = slice_make(from, (U64)(walk->at - from) - 1u);
        walk->at = json_space_skip(walk->at, walk->end) + 1; /* the colon */
        walk->at = json_space_skip(walk->at, walk->end);
    }
    from = walk->at;
    if (!json_value_skip(&walk->at, walk->end)) return 0;
    *value = slice_make(from, (U64)(walk->at - from));
    return 1;
}

internal int json_is_string(Slice value) { return value.size >= 2 && value.str[0] == '"'; }

/* ---- Strings ---- */

internal U32 json_hex4_read(const U8 *at)
{
    return hex_digit_value(at[0]) << 12 | hex_digit_value(at[1]) << 8 | hex_digit_value(at[2]) << 4 | hex_digit_value(at[3]);
}

internal U8 *utf8_write(U8 *to, U32 code)
{
    if (code < 0x80) { *to++ = (U8)code; }
    else if (code < 0x800) { *to++ = (U8)(0xC0 | code >> 6); *to++ = (U8)(0x80 | (code & 0x3F)); }
    else if (code < 0x10000) { *to++ = (U8)(0xE0 | code >> 12); *to++ = (U8)(0x80 | (code >> 6 & 0x3F)); *to++ = (U8)(0x80 | (code & 0x3F)); }
    else { *to++ = (U8)(0xF0 | code >> 18); *to++ = (U8)(0x80 | (code >> 12 & 0x3F)); *to++ = (U8)(0x80 | (code >> 6 & 0x3F)); *to++ = (U8)(0x80 | (code & 0x3F)); }
    return to;
}

/* One character of text as JSON writes it, the same way JSON.stringify does. */
internal U8 *json_character_write(U8 *to, U32 code)
{
    static const char HEX[] = "0123456789abcdef";
    U8 letter = 0;
    switch (code) {
    case '"': letter = '"'; break;
    case '\\': letter = '\\'; break;
    case '\b': letter = 'b'; break;
    case '\f': letter = 'f'; break;
    case '\n': letter = 'n'; break;
    case '\r': letter = 'r'; break;
    case '\t': letter = 't'; break;
    default: break;
    }
    if (letter != 0) { *to++ = '\\'; *to++ = letter; return to; }
    if (code < 0x20 || (code >= 0xD800 && code <= 0xDFFF)) { /* half of a pair can't be written as UTF-8 */
        *to++ = '\\'; *to++ = 'u';
        *to++ = (U8)HEX[code >> 12 & 15u]; *to++ = (U8)HEX[code >> 8 & 15u]; *to++ = (U8)HEX[code >> 4 & 15u]; *to++ = (U8)HEX[code & 15u];
        return to;
    }
    return utf8_write(to, code);
}

/* Reads one character at *cursor, which is before `end`: an escape, a pair of escapes, or one byte. */
internal U32 json_character_read(const U8 **cursor, const U8 *end, int *is_byte)
{
    const U8 *at = *cursor;
    U32 code;
    *is_byte = 0;
    if (*at != '\\') { *is_byte = 1; *cursor = at + 1; return *at; }
    switch (at[1]) {
    case 'b': code = '\b'; break;
    case 'f': code = '\f'; break;
    case 'n': code = '\n'; break;
    case 'r': code = '\r'; break;
    case 't': code = '\t'; break;
    case 'u':
        code = json_hex4_read(at + 2);
        at += 4;
        if (code >= 0xD800 && code <= 0xDBFF && end - at >= 8 && at[2] == '\\' && at[3] == 'u') {
            U32 low = json_hex4_read(at + 4);
            if (low >= 0xDC00 && low <= 0xDFFF) { code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00); at += 6; }
        }
        break;
    default: code = at[1]; break;
    }
    *cursor = at + 2;
    return code;
}

/* The string, quotes included, written the one way JSON.stringify would. Then equal text is equal bytes. */
internal Slice json_string_canonical(Arena *arena, Slice raw)
{
    const U8 *at = raw.str, *end = raw.str + raw.size;
    U8 *memory, *to;
    if (memchr(raw.str, '\\', (size_t)raw.size) == NULL) return raw;
    memory = to = (U8 *)arena_push(arena, raw.size);
    *to++ = *at++;
    end -= 1;
    while (at < end) {
        int is_byte;
        U32 code = json_character_read(&at, end, &is_byte);
        if (is_byte) *to++ = (U8)code; else to = json_character_write(to, code);
    }
    *to++ = '"';
    return slice_make(memory, (U64)(to - memory));
}

/* The text a JSON string stands for, as UTF-8. */
internal Slice json_string_decode(Arena *arena, Slice raw)
{
    const U8 *at = raw.str + 1, *end = raw.str + raw.size - 1;
    U8 *memory, *to;
    if (memchr(raw.str, '\\', (size_t)raw.size) == NULL) return slice_make(at, raw.size - 2);
    memory = to = (U8 *)arena_push(arena, raw.size);
    while (at < end) {
        int is_byte;
        U32 code = json_character_read(&at, end, &is_byte);
        if (is_byte) *to++ = (U8)code;
        else to = utf8_write(to, code >= 0xD800 && code <= 0xDFFF ? 0xFFFD : code);
    }
    return slice_make(memory, (U64)(to - memory));
}

internal void json_string_append(Buffer *buffer, Slice text)
{
    U64 i;
    buffer_append_byte(buffer, '"');
    for (i = 0; i < text.size; i += 1) {
        if (text.str[i] < 0x20 || text.str[i] == '"' || text.str[i] == '\\') {
            U8 escape[6];
            buffer_append(buffer, escape, (U64)(json_character_write(escape, text.str[i]) - escape));
        } else buffer_append_byte(buffer, text.str[i]);
    }
    buffer_append_byte(buffer, '"');
}

/* Length the way JavaScript counts it, in UTF-16 units. `raw` is a canonical JSON string. */
internal U64 json_string_length(Slice raw)
{
    U64 i, units = 0;
    for (i = 1; i + 1 < raw.size; i += 1) {
        U8 c = raw.str[i];
        if (c == '\\') { i += raw.str[i + 1] == 'u' ? 5u : 1u; units += 1; }
        else if (c < 0x80 || (c >= 0xC0 && c < 0xF0)) units += 1;
        else if (c >= 0xF0) units += 2;
    }
    return units;
}

/* The first `units` UTF-16 units of plain UTF-8 text. */
internal Slice utf8_prefix(Slice text, U64 units)
{
    U64 i, used = 0;
    for (i = 0; i < text.size; i += 1) {
        U8 c = text.str[i];
        U64 cost = c < 0x80 || (c >= 0xC0 && c < 0xF0) ? 1u : c >= 0xF0 ? 2u : 0u;
        if (used + cost > units) break;
        used += cost;
    }
    return slice_make(text.str, i);
}
