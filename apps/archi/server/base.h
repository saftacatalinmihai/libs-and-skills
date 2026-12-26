/* base.h: types, memory and byte strings. Everything else is built on this. */
#ifndef BASE_H
#define BASE_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t  U8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef uint64_t U64;
typedef int64_t  S64;
typedef double   F64;

#define internal static
#define ARRAY_COUNT(array) (sizeof (array) / sizeof *(array))

internal void *memory_allocate(U64 size)
{
    void *memory = malloc((size_t)size);
    if (memory == NULL) { fputs("out of memory\n", stderr); abort(); } /* systemd starts it again, SQLite keeps the data */
    return memory;
}

/* ---- Slice: a view of bytes that live somewhere else ---- */

typedef struct Slice { const U8 *str; U64 size; } Slice;

internal Slice slice_make(const void *str, U64 size)
{
    Slice slice;
    slice.str = (const U8 *)str;
    slice.size = size;
    return slice;
}

internal Slice slice_from_text(const char *text) { return slice_make(text, strlen(text)); }

internal int slice_match(Slice a, Slice b)
{
    return a.size == b.size && (a.size == 0 || memcmp(a.str, b.str, (size_t)a.size) == 0);
}

internal int slice_match_text(Slice a, const char *text) { return slice_match(a, slice_from_text(text)); }

/* ---- Arena: many small pushes, one release. Grows by adding blocks, so pointers stay valid. ---- */

#define ARENA_BLOCK_SIZE (64u * 1024u)

typedef struct ArenaBlock { struct ArenaBlock *previous; U64 capacity; U64 position; U64 padding; } ArenaBlock;
typedef struct Arena { ArenaBlock *last; } Arena;

internal void arena_init(Arena *arena) { arena->last = NULL; }

internal void *arena_push(Arena *arena, U64 size)
{
    ArenaBlock *block = arena->last;
    void *result;
    size = (size + 15u) & ~(U64)15u;
    if (block == NULL || size > block->capacity - block->position) {
        U64 capacity = size > ARENA_BLOCK_SIZE ? size : ARENA_BLOCK_SIZE;
        block = (ArenaBlock *)memory_allocate(sizeof *block + capacity);
        block->previous = arena->last;
        block->capacity = capacity;
        block->position = 0;
        block->padding = 0;
        arena->last = block;
    }
    result = (U8 *)(block + 1) + block->position;
    block->position += size;
    return result;
}

/* Keeps the first block, so the next round of work allocates nothing. */
internal void arena_clear(Arena *arena)
{
    while (arena->last != NULL && (arena->last->previous != NULL || arena->last->capacity > ARENA_BLOCK_SIZE)) {
        ArenaBlock *block = arena->last;
        arena->last = block->previous;
        free(block);
    }
    if (arena->last != NULL) arena->last->position = 0;
}

internal Slice arena_copy(Arena *arena, Slice slice)
{
    U8 *memory = (U8 *)arena_push(arena, slice.size + 1);
    if (slice.size != 0) memcpy(memory, slice.str, (size_t)slice.size);
    memory[slice.size] = 0;
    return slice_make(memory, slice.size);
}

/* ---- Buffer: bytes appended one piece after another ---- */

typedef struct Buffer { U8 *data; U64 size; U64 capacity; } Buffer;

internal void buffer_init(Buffer *buffer)
{
    buffer->data = NULL;
    buffer->size = 0;
    buffer->capacity = 0;
}

internal void buffer_reserve(Buffer *buffer, U64 more)
{
    U64 capacity;
    if (more <= buffer->capacity - buffer->size) return;
    capacity = buffer->capacity * 2u;
    if (capacity < buffer->size + more) capacity = buffer->size + more;
    if (capacity < 256u) capacity = 256u;
    buffer->data = (U8 *)realloc(buffer->data, (size_t)capacity);
    if (buffer->data == NULL) { fputs("out of memory\n", stderr); abort(); }
    buffer->capacity = capacity;
}

internal void buffer_free(Buffer *buffer) { free(buffer->data); buffer_init(buffer); }

/* Empties it, and gives the memory back if one large job made it grow. */
internal void buffer_clear(Buffer *buffer, U64 keep)
{
    buffer->size = 0;
    if (buffer->capacity > keep) buffer_free(buffer);
}

internal void buffer_append(Buffer *buffer, const void *data, U64 size)
{
    if (size == 0) return;
    buffer_reserve(buffer, size);
    memcpy(buffer->data + buffer->size, data, (size_t)size);
    buffer->size += size;
}

internal void buffer_append_slice(Buffer *buffer, Slice slice) { buffer_append(buffer, slice.str, slice.size); }
internal void buffer_append_text(Buffer *buffer, const char *text) { buffer_append(buffer, text, strlen(text)); }

internal void buffer_append_byte(Buffer *buffer, U8 byte)
{
    buffer_reserve(buffer, 1);
    buffer->data[buffer->size] = byte;
    buffer->size += 1;
}

internal void buffer_append_number(Buffer *buffer, U64 value)
{
    U8 digits[20];
    U32 at = 20;
    do { at -= 1; digits[at] = (U8)('0' + (U32)(value % 10u)); value /= 10u; } while (value != 0);
    buffer_append(buffer, digits + at, 20u - at);
}

internal Slice buffer_slice(const Buffer *buffer, U64 from) { return slice_make(buffer->data + from, buffer->size - from); }

#endif
