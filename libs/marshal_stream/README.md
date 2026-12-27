# Marshal Stream (Single-Header C Library)

`marshal_stream.h` is a standalone, stb-style single-header Dependable C library
for multiplayer fixed-layout state replication, delta coding, adaptive range
coding, and optional LAN UDP / Marshal integration.

With no optional flags defined, it compiles cleanly as strict C89
(`-std=c89 -pedantic -Wall -Wextra -Wsign-compare -Wsign-conversion`), C99,
C11, C17, C23, and C++ with **only the C standard library**.

## Quick start

In **one** C/C++ translation unit:

```c
#define MARSHAL_STREAM_IMPLEMENTATION
/* Optional feature flags: */
/* #define MARSHAL_STREAM_USE_ZSTD       -- Zstd level-1 keyframes & dense deltas (-lzstd) */
/* #define MARSHAL_STREAM_USE_UDP        -- Nonblocking IPv4 UDP wrapper (POSIX / Winsock) */
/* #define MARSHAL_STREAM_USE_MARSHAL    -- Marshal schema hash, layout verify & config sync */
/* #define MARSHAL_STREAM_USE_RAYLIB_UI  -- NETWORK MarshalUiContextGroup + ensure helper */
#include "marshal_stream.h"
```

Include `"marshal_stream.h"` anywhere else for declarations only.

AI agents: use the skills [marshal-stream](../../skills/marshal-stream/SKILL.md) for networking and
[marshal-save](../../skills/marshal-save/SKILL.md) for save files.

## Layered architecture

1. **Layer 0 — Range coder & wire primitives** (`MsRangeCoder`, `MsRangeModel`,
   `ms_range_u32`, `ms_range_s32`, `ms_varint_write/read`): symmetric,
   zero-allocation, bounds-checked adaptive arithmetic coder.
2. **Layer 1 — Delta frame codec** (`MsCodec`, `ms_frame_encode`, `ms_frame_decode`):
   16-byte block deltas (`RAW` / `BLOCKS`) plus optional Zstd (`ZSTD_FRAME` /
   `ZSTD_BLOCKS`). Caller supplies scratch memory; no stack bloat.
3. **Layer 2 — Transport-agnostic replication state machine** (`MsSession`):
   - Caller owns memory via `ms_session_memory_size(&cfg)` + `ms_session_init(mem, size, &cfg)`
     (sized strictly to `frame_size`, `input_size`, `slot_count`, and `role`).
   - Caller owns entropy (`cfg.random_seed`) and packet I/O via pull-based
     `ms_session_packet_receive()` and `ms_session_packet_pop()`.
   - Zero stored function pointers -> safe across `dlopen` hot reloads, deterministic
     unit testing, packet-loss simulation, and fuzzing.
4. **Layer 3 — Session helpers** (`MsEdgeStamp`, `MsInputRing`, `MsSlotTable`,
   `MsInterpClock`, `MsRateMeter`): pure-data helpers for client-side prediction
   replay, unreliable-UDP edge-event latching, slot-to-entity reuse tracking, and
   remote smoothing.
5. **Layer 4 — Optional adapters**:
   - `MARSHAL_STREAM_USE_UDP`: nonblocking IPv4 UDP wrapper (`ms_open`, `ms_poll`,
     `ms_publish`, `ms_send`, `ms_latest`, `ms_input`, `ms_stats`, `ms_close`).
   - `MARSHAL_STREAM_USE_MARSHAL`: FNV-1a schema hashing (`ms_marshal_schema_hash`),
     safe struct verification (`ms_marshal_struct_verify`), pointer workaround
     (`ms_marshal_pointer_set`), and whitelisted root config sync
     (`ms_marshal_config_pack/unpack`).
   - `MARSHAL_STREAM_USE_RAYLIB_UI`: ready-made `NETWORK` contextual pod for
     `marshal_raylib_ui.h`.

## Three more headers beside it

Each is a separate header, so `marshal_stream.h` alone still needs only the C library.

| Header | What it adds | Needs |
| :--- | :--- | :--- |
| [marshal_server.h](marshal_server.h) | One port for the web page (HTTP), browser players (WebSocket) and desktop players (UDP). Events are pulled, one thread, no callbacks. | Linux, `marshal_stream.h` |
| [marshal_client.h](marshal_client.h) | The player's end: the same five calls over UDP on a desktop and WebSocket in a browser. | POSIX or Emscripten, `marshal_stream.h` |
| [marshal_save.h](marshal_save.h) | Save files that survive a crash, damage and new versions of your structs. Works without any networking. | POSIX files, Marshal |

[examples/together_server.c](examples/together_server.c) uses all three in one small
game: everybody moves a dot and puts down stones, and the stones outlive the server.

```sh
make together && build/together_server      # then build/together_client 127.0.0.1
make together-web                           # needs emcc; open http://localhost:7788 in a few browsers
```

### Server

`ms_server_wait` sleeps, `ms_server_next` returns one event at a time, and
`ms_server_send_to` takes the address that `ms_session_packet_pop` gives. That is enough
for one `MsSession` shared by everybody. For a private view per player keep a session for
each guest number: create it on `MS_SERVER_OPEN`, free it on `MS_SERVER_CLOSE`.

* A guest that floods, stops reading or goes silent is limited, skipped or closed; it
  cannot hold up the others or make memory grow without end.
* WebSockets are accepted only from pages of the same host, or from `config.origin`.
* Browsers need a TLS proxy in front (Caddy, nginx, a tunnel). Then set
  `config.address_header`, or the limit per address cannot see who is who.
* Files are read once at the start. There is no compression and no `%20` in names: the proxy
  can do the first, and the second is not needed for a game's own files.
* UDP senders can forge their address and take guest places until they time out. On the
  open internet use `config.udp = 0` unless you need desktop players.

### Saves

Describe each struct with a table of `MS_SAVE_FIELD`, the same table that
`ms_marshal_schema_hash` takes. Fields are matched by name: add, remove, reorder, resize
or change the number type freely, and set defaults before reading. Renaming a field loses
its value. Structs may have padding, and arrays may be longer than Marshal's 256 elements.

`ms_save_read` says which case it is. Treat `MS_SAVE_UNREADABLE` as an error and not as
a new game, or the next save replaces what might have been repaired by hand. To save
without a pause, copy the rows and call `ms_save_write` from another thread.

## Data contract & security

- Replicate only contiguous, pointer-free, little-endian data with initialized padding.
- Never place raw Marshal handle bytes on the wire; validate received frames first,
  then copy into locally owned Marshal allocations.
- Use on a trusted LAN. The UDP protocol is unencrypted and unauthenticated.

## Session sizing and delivery

Use the same frame layout, datagram size, history size and codec features on both
ends. Input travels in one packet. Keep `input_size` at or below both
`MS_INPUT_MAX` and `datagram_max - MS_HEADER_BYTES`. For example, a 104-byte
datagram carries up to 64 input bytes. Invalid settings return zero from
`ms_session_memory_size` and NULL from `ms_session_init`.

Drain `ms_session_packet_pop` after each publish. The host budgets enough packets
per peer to finish a keyframe before its next scheduled refresh on a lossless
link. A short history can increase burst size. With two history entries, a
32 KiB uncompressed keyframe needs all 29 default-size packets in one publish.
Prefer the default 32 entries when bandwidth is limited.

## Benchmark and coverage

Run `make bench` at the repository root. The benchmark repeats each 32 KiB
encode and decode 2,000 times and verifies the round trip. It uses a repeating
251-byte pattern, which compresses well, and compares a keyframe, no changes,
32 scattered changed blocks and a dense update with and without Zstd.

Times are CPU microseconds per operation. The KiB/s column estimates one
peer at 60 updates per second, including a 40-byte Marshal Stream header per
fragment. It excludes transport headers, inputs, loss and retransmission.
For example, without Zstd the sparse case uses 577 payload bytes in one packet,
or 36.2 KiB/s. A raw keyframe uses 32,769 bytes in 29 packets, or 1,988 KiB/s
if repeated every tick. Measure your own frame data before sizing a link.

Run `make coverage` with GCC and gcov for line and branch counts from the
C89 UDP and Zstd suite. Annotated files are in `build/coverage/`. This run
excludes the C99 Marshal adapter and the UI.
