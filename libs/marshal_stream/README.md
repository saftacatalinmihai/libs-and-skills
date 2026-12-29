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
/* Define feature flags in every TU that uses their declarations: */
/* #define MARSHAL_STREAM_USE_ZSTD       -- Zstd level-1 keyframes & dense deltas (-lzstd) */
/* #define MARSHAL_STREAM_USE_UDP        -- Nonblocking IPv4 UDP wrapper (POSIX / Winsock) */
/* #define MARSHAL_STREAM_USE_MARSHAL    -- C99+: Marshal schema hash, verify & config sync */
/* #define MARSHAL_STREAM_USE_RAYLIB_UI  -- C99+: NETWORK MarshalUiContextGroup helper */
#include "marshal_stream.h"
```

Include `"marshal_stream.h"` anywhere else for declarations only (with the same
feature flags if you call Layer 4 functions there).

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
     (sized to `frame_size`, `input_size`, `slot_count`, `history_count`, `datagram_max`, and `role`).
   - Caller owns entropy (`cfg.random_seed`) and packet I/O via pull-based
     `ms_session_packet_receive()` and `ms_session_packet_pop()`.
   - Zero stored function pointers -> safe across `dlopen` hot reloads, deterministic
     unit testing, packet-loss simulation, and fuzzing.
4. **Layer 3 — Session helpers** (`MsEdgeStamp`, `MsInputRing`, `MsSlotTable`,
   `MsInterpClock`, `MsRateMeter`): pure-data helpers for client-side prediction
   replay, unreliable-UDP edge-event latching, slot-to-entity reuse tracking, and
   remote smoothing.
5. **Layer 4 — Optional adapters**:
   - `MARSHAL_STREAM_USE_UDP`: nonblocking IPv4 UDP wrapper (`ms_open`..`ms_close`).
   - `MARSHAL_STREAM_USE_MARSHAL`: FNV-1a schema hashing, packed-struct layout verify,
     pointer binding, and whitelisted config sync.
   - `MARSHAL_STREAM_USE_RAYLIB_UI`: ready-made `NETWORK` contextual pod for `marshal_raylib_ui.h`.

## Companion headers

Each is a separate header, so `marshal_stream.h` alone still needs only the C library.

| Header | What it adds | Needs |
| :--- | :--- | :--- |
| [marshal_server.h](marshal_server.h) | One port for HTTP static files, WebSockets, and UDP. Events are pulled, one thread, no callbacks. | Linux, `marshal_stream.h` |
| [marshal_client.h](marshal_client.h) | Matching client over UDP (desktop) and WebSocket (browser). | POSIX or Emscripten, `marshal_stream.h` |
| [marshal_save.h](marshal_save.h) | Crash-safe, evolving save files usable without networking. | POSIX files, Marshal (C99+) |

[examples/together_server.c](examples/together_server.c) (`marshal_server.h` + `marshal_save.h`)
and [examples/together_client.c](examples/together_client.c) (`marshal_client.h`) demonstrate all
three together:

```sh
make together && build/together_server      # then build/together_client 127.0.0.1
make together-web                           # needs emcc; open http://localhost:7788 in a few browsers
```

### Server & saves notes

- Behind a TLS proxy (Caddy, nginx, tunnel), set `config.address_header` so `guests_per_address`
  sees the real client IP (only IPv4 loopback `127.0.0.0/8` is exempt).
- On the open internet, use `config.udp = 0` unless you need desktop UDP players (UDP source
  addresses can be forged). Static files are read once at startup with no `%20` decoding or compression.
- `marshal_save.h` matches fields by name (`MS_SAVE_FIELD`), uses native endianness, and splits
  arrays larger than Marshal's **256-byte** member limit into `name`, `name.1`, ... parts.
  Treat `MS_SAVE_UNREADABLE` as an error and never overwrite it automatically.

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
`ms_session_memory_size` and NULL from `ms_session_init` (`random_seed == 0` defaults to `1`).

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

Run `make coverage` with GCC and gcov for line and branch counts from
`tests/stream_test.c` (core + UDP + Zstd). Annotated files are in
`build/coverage/`. This run excludes `marshal_server.h`, `marshal_client.h`,
`marshal_save.h`, the C99 Marshal adapter, and the UI.
