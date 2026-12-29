---
name: marshal-save
description: >-
  Write and read save files in C with marshal_save.h: arrays of plain structs that
  survive crashes, power cuts, damaged files and new versions of the structs. Use when
  adding saves, persistence, settings or a world file to a C game, server or tool,
  adding or changing fields of a struct that is already saved, recovering a damaged
  save, or replacing fwrite of raw structs. Needs Marshal and POSIX files, no networking.
---

# marshal_save.h: save files that last

You describe each struct with a table of fields. `ms_save_write` puts arrays of those structs in
one file and `ms_save_read` brings them back, also when the struct has changed since. A crash
while saving leaves the old file or the new one, never a mixture, and the save before stays as
`<path>.prev`.

For live settings with on-screen controls use the `marshal-raylib-ui` skill, which saves its own
config. For sending state to other players use `marshal-stream`.

## Get the library

From https://github.com/saftacatalinmihai/libs-and-skills copy `libs/marshal_stream/marshal_save.h`
and the folder `vendor/marshal/`, and note the commit. `marshal_stream.h` is not needed. Linux,
macOS and Emscripten work; Windows does not.

Marshal's sources give warnings, so build them apart from your own code:

```sh
mkdir -p build/marshal && for f in vendor/marshal/*.c; do
    cc -g -O1 -w -Ivendor/marshal -c "$f" -o "build/marshal/$(basename "$f" .c).o"; done
cc -std=c99 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -I. -isystem vendor/marshal game.c build/marshal/*.o -lm
```

Use C99 or later. Under `-std=c89` on 64-bit Linux, Marshal's `uint32` has the wrong size.

## Workflow

### 1. Describe the structs

```c
#define MARSHAL_SAVE_IMPLEMENTATION       /* in exactly one .c file */
#include "marshal_save.h"                 /* before other headers that include marshal.h */

typedef struct Hero { char name[16]; uint32 gold; float x, y; uint8 is_alive; } Hero;

static const MsMarshalField HERO[] = {
    MS_SAVE_FIELD(Hero, name,     MARSHAL_TYPE_UINT8,  16),
    MS_SAVE_FIELD(Hero, gold,     MARSHAL_TYPE_UINT32, 1),
    MS_SAVE_FIELD(Hero, x,        MARSHAL_TYPE_REAL32, 1),
    MS_SAVE_FIELD(Hero, y,        MARSHAL_TYPE_REAL32, 1),
    MS_SAVE_FIELD(Hero, is_alive, MARSHAL_TYPE_BOOLEAN, 1),
};
```

The compiler cannot check that the type matches the member, so match the size yourself:

| C member | Marshal type |
| :--- | :--- |
| `int8`..`int64`, `uint8`..`uint64` | `MARSHAL_TYPE_INT8`..`INT64`, `MARSHAL_TYPE_UINT8`..`UINT64` |
| `float`, `double` | `MARSHAL_TYPE_REAL32`, `MARSHAL_TYPE_REAL64` |
| A flag of 1 byte (`uint8`, `bool`) | `MARSHAL_TYPE_BOOLEAN` |
| A flag or enum kept in an `int` | `MARSHAL_TYPE_INT32` |
| `char text[N]` | `MARSHAL_TYPE_UINT8` with count `N` |

- No pointers. Save an index or an id, and rebuild pointers after loading.
- For a member of a nested struct write the entry by hand:
  `{ "pos_x", MARSHAL_TYPE_REAL32, 1, offsetof(Hero, pos.x) }`.
- Save what cannot be worked out again. Leave out caches, handles and what is on the screen.

### 2. Write

```c
MsSaveTable t[2];
ms_save_table_init(&t[0], "world",  WORLD, WORLD_FIELDS, &world, sizeof world, 1);
ms_save_table_init(&t[1], "heroes", HERO,  HERO_FIELDS,  heroes, sizeof *heroes, hero_count);
if (!ms_save_write("world.marshal", "MyGame", t, 2)) perror("save");
```

Everything that has to agree goes into one call, so it is replaced together. Single values are a
table with one row. A failed write leaves the save before it in place: report it and go on.

### 3. Read

```c
world_defaults(&world);                                   /* fields missing from the file keep these */
for (i = 0; i < HERO_MAX; i++) hero_defaults(&heroes[i]);
/* the same two ms_save_table_init calls, but the row count is the room: HERO_MAX */
switch (ms_save_read("world.marshal", t, 2))
{
    case MS_SAVE_NONE:       /* a new game */ break;
    case MS_SAVE_LATEST:     hero_count = t[1].row_count; break;
    case MS_SAVE_RECOVERED:  hero_count = t[1].row_count; /* tell the player: recovered from .prev or complete .tmp */ break;
    case MS_SAVE_UNREADABLE: /* stop, say which file, write nothing */ return 1;
}
```

- `row_count` goes in as room and comes out as rows read. Set it again before the next write.
- `stored_count > row_count` means that rows were left out. Saving now would lose them.
- To size an array first, read once with `rows` NULL and `row_count` 0 and look at `stored_count`.
- Check loaded values as you would check input: clamp indices and terminate strings.

### 4. Change a struct later

Add, remove, reorder, lengthen, shorten or change the number type of fields freely. No version
number and no migration code are needed.

- **Never rename a field or a table.** The old value is lost. If the C name must change, keep the
  old name in the file: `{ "gold", MARSHAL_TYPE_UINT32, 1, offsetof(Hero, coins) }`.
- Give each new field a default before reading.
- Never use an old name for something with another meaning.
- Numbers that do not fit a narrower type stop at the nearest value that does.

## Saving without a pause

`ms_save_write` waits for the disk. In a game copy the rows and write the copy from another
thread. It touches no globals, but only one thread at a time may write a given path. Save every
30 seconds or so and at a clean exit, not every frame.

## Check your work

Build with `-fsanitize=address,undefined` and test these, as [examples/minimal_save.c](./examples/minimal_save.c)
does: a round trip, an old struct read by a new one with a default for the new field, and a
damaged newest file that gives `MS_SAVE_RECOVERED`.

## Traps

- Treating `MS_SAVE_UNREADABLE` like `MS_SAVE_NONE` starts a new game and then overwrites a save
  that could have been repaired.
- `ms_save_write` fails with `EINVAL` when a table is wrong: a name used twice, a field that
  reaches past `row_size`, a type that is not a number, or a name of 64 characters or more. Arrays
  larger than 256 bytes are split into suffixed members, so keep their names short enough for the
  suffix to fit within 63 characters.
- The path is used as given. Build it from a fixed folder, not from where the program was started.
- The checksum finds accidents, not cheating. Do not read files that strangers can write.
