---
name: marshal-stream
description: >-
  Add fast, hot-reload-safe C multiplayer networking, delta snapshot replication,
  client-side prediction, entity interpolation, and adaptive range coding using
  the single-header Dependable C library marshal_stream.h. Use when building LAN
  co-op or authoritative client/server games in C or C-style C++, designing
  pointer-free wire frames and input commands, wiring client prediction replay
  and unreliable-UDP edge-event latching, syncing Marshal config tunables across
  peers, serving a web page plus browser and desktop players from one port with
  marshal_server.h and marshal_client.h, or fuzz-testing a game network protocol
  without socket mocks.
---

# Marshal Stream Single-Header Multiplayer Skill

Build simple, fast, hot-reload-safe multiplayer in C with **`marshal_stream.h`** — an stb-style, Dependable C89/C++ single-header library extracted from Delve's multiplayer stack. With no optional flags defined, it depends **only on the C standard library**.

## Get the Library

The headers are in `libs/marshal_stream/` of https://github.com/saftacatalinmihai/libs-and-skills.
If the project does not have them, copy `marshal_stream.h` in and note the commit. Add `marshal_server.h`
and `marshal_client.h` for browser players, and `vendor/marshal/` only for the Marshal options.

---

## Core Design Principles

1. **Replicate flat, pointer-free wire frames — never raw Marshal handles.** Pack only gameplay data every peer is allowed to see into a contiguous C struct with initialized padding. Validate every received frame before copying into live game state or locally owned Marshal allocations.
2. **Layered granularity with no holes.** Pick the lowest layer that fits:
   - **Layer 0** (`MsRangeCoder`, `ms_varint_*`): symmetric adaptive arithmetic coder for custom high-density protocols.
   - **Layer 1** (`MsCodec`, `ms_frame_encode/decode`): pure 16-byte block delta codec + optional Zstd.
   - **Layer 2** (`MsSession`): transport-agnostic replication state machine — caller owns memory, entropy, and packet I/O (pull model, zero sockets, zero `malloc`).
   - **Layer 3** (`MsEdgeStamp`, `MsInputRing`, `MsSlotTable`, `MsInterpClock`, `MsRateMeter`): pure-data helpers for prediction replay, edge-event reliability, slot reuse, and smoothing.
   - **Layer 4** (`MARSHAL_STREAM_USE_UDP`, `MARSHAL_STREAM_USE_MARSHAL`, `MARSHAL_STREAM_USE_RAYLIB_UI`): opt-in adapters for nonblocking IPv4 UDP (`MsStream`), Marshal schema hashing/config sync, and the `NETWORK` radial UI pod.
3. **Caller owns memory, entropy, and I/O.** Query `ms_session_memory_size(&cfg)` once up front and pass one flat buffer to `ms_session_init()`. Drive packet ingress via `ms_session_packet_receive()` and egress by draining `ms_session_packet_pop()` — works identically over UDP, WebRTC/WebSockets, loopback, deterministic packet-drop tests, and fuzzers.
4. **Hot-reload safe by construction.** `MsSession` stores zero function pointers and zero string pointers into reloadable modules. Put `#define MARSHAL_STREAM_IMPLEMENTATION` in the **host executable** (linked with `-rdynamic` on Linux), keep the stream handle in host-owned `AppState`, and check `ms_session_is_compatible()` / `ms_compatible()` after every reload.
5. **Authoritative host, predictive client, latched edge events.** Host simulates all players at a fixed tick (e.g. 60 Hz) and publishes one frame per tick; peers sharing an acknowledged baseline share a single delta encode. Clients immediately predict local movement, record inputs in `MsInputRing`, replay unacknowledged inputs after confirmed snapshots arrive, and stamp one-shot edges (jump, dash, chat) with `MsEdgeStamp` so dropped UDP packets never lose a button press.

---

## Step-by-Step Workflow

### 1. Define Fixed Wire Structs (`WireFrame` & `WireInput`)

Keep all wire structs pointer-free, explicitly padded, and bounds-checked at compile time:

```c
#define GAME_SCHEMA_ID 0x47414d01u

typedef struct WireInput {
    MsU32 sequence;
    MsU32 jump_sequence;   /* MsEdgeStamp: repeated until next press */
    MsS32 move_x;          /* -255..255 */
    MsU8  jump_held;
    MsU8  reserved[3];
} WireInput;

typedef struct WirePlayer {
    MsF32 x, y, vx, vy;
    MsU32 entity_id;
    MsU32 processed_sequence;
} WirePlayer;

typedef struct WireFrame {
    MsU32      tick;
    WirePlayer players[16];
} WireFrame;

typedef char check_input_fits[sizeof(WireInput) <= MS_INPUT_MAX ? 1 : -1];
typedef char check_frame_fits[sizeof(WireFrame) <= MS_FRAME_MAX ? 1 : -1];
```

Always clear/initialize padding bytes before publishing (`memset(&frame, 0, sizeof frame)` once or explicit field-by-field init including `reserved[]`) so 16-byte block deltas stay tight and MSan/Valgrind stay clean.

### 2. Include `marshal_stream.h` in One Translation Unit

In **exactly one** `.c` file (the host binary if hot-reloading):

```c
#define MARSHAL_STREAM_IMPLEMENTATION
/* Opt-in features (omit all for pure libc C89): */
#define MARSHAL_STREAM_USE_ZSTD       /* link -lzstd */
#define MARSHAL_STREAM_USE_UDP        /* nonblocking IPv4 UDP wrapper */
/* #define MARSHAL_STREAM_USE_MARSHAL    -- Marshal schema hash & config sync */
/* #define MARSHAL_STREAM_USE_RAYLIB_UI  -- NETWORK MarshalUiContextGroup */
#include "marshal_stream.h"
```

Include `"marshal_stream.h"` with the **same `MARSHAL_STREAM_USE_*` flags** (and without `MARSHAL_STREAM_IMPLEMENTATION`) in every other translation unit.

### 3. Pick Your Transport Layer

#### Option A: Fast LAN UDP (`MARSHAL_STREAM_USE_UDP`)

```c
/* Host: NULL address listens on 0.0.0.0:port (or 127.0.0.1 with -DMS_LOOPBACK_HOST). */
MsStream *stream = ms_open(is_host ? NULL : server_ip, port,
                           GAME_SCHEMA_ID, sizeof(WireFrame), sizeof(WireInput), max_slots);

/* Every tick (monotonic seconds): */
ms_poll(stream, now);
if (is_host) {
    for (slot = 1u; slot < max_slots; slot++) {
        MsU32 conn_id = ms_input(stream, slot, &cmd);
        MsU32 entity_id = 0u;
        MsSlotEvent ev = ms_slot_table_sync(&slots, slot, conn_id, &entity_id);
        /* handle MS_SLOT_JOINED / REPLACED / LEFT, validate cmd, simulate */
    }
    ms_publish(stream, &frame);
} else {
    ms_send(stream, &local_cmd);
    const WireFrame *latest = (const WireFrame *)ms_latest(stream);
    if (latest != NULL && wire_frame_valid(latest)) { /* apply + replay */ }
}
```

#### Option B: Transport-Agnostic / Custom I/O / Zero-Socket Tests (Layer 2)

```c
MsSessionConfig cfg;
ms_session_config_init(&cfg);
cfg.role        = MS_ROLE_HOST;   /* or MS_ROLE_CLIENT */
cfg.schema_id   = GAME_SCHEMA_ID;
cfg.frame_size  = (MsU32)sizeof(WireFrame);
cfg.input_size  = (MsU32)sizeof(WireInput);
cfg.slot_count  = 16u;
cfg.random_seed = host_entropy_u64();

MsU64 need = ms_session_memory_size(&cfg);
MsSession *session = ms_session_init(arena_push(arena, need), need, &cfg);

/* Per tick: receive -> time advance -> host publish / client input -> pop & send */
while (transport_recv(&from, pkt, sizeof pkt, &len))
    ms_session_packet_receive(session, &from, pkt, len, now);
ms_session_time_advance(session, now);
/* ... simulate ... */
ms_session_host_publish(session, &frame);
while (ms_session_packet_pop(session, &to, pkt, sizeof pkt, &len))
    ms_session_send_account(session, len, transport_send(&to, pkt, len));
```

#### Option C: One Port for Browsers and Desktops (`marshal_server.h` + `marshal_client.h`)

For a dedicated Linux server that browsers can join. It serves the page over HTTP and carries
the same Layer 2 packets over WebSocket and UDP, so nothing above it knows the difference:

```c
ms_server_wait(server, due - now_seconds());
while (ms_server_next(server, now, &e))
    if (e.kind == MS_SERVER_PACKET) ms_session_packet_receive(session, &e.address, e.bytes, e.length, now);
/* ... tick, publish ... */
while (ms_session_packet_pop(session, &to, pkt, sizeof pkt, &len))
    ms_session_send_account(session, len, ms_server_send_to(server, &to, pkt, len));
```

Read [references/one-port-server.md](./references/one-port-server.md) first: it has the setup, the client's
half, private views per player and what a public server needs. Start from
`libs/marshal_stream/examples/together_server.c` and `together_client.c`. Do not write another WebSocket or HTTP server,
and do not add `#if`s for the network to the client.

### 4. Wire Prediction, Edge Latching & Smoothing (Layer 3)

- **Client input send:** latch edges with `ms_edge_stamp_trigger(&jump_stamp)`, stamp each tick via `cmd.jump_sequence = ms_edge_stamp_commit(&jump_stamp, next_seq)`, push `cmd` into `MsInputRing` (`ms_input_ring_push`), send it, and run local `player_move()` immediately.
- **Host edge check:** fire one-shot actions iff `ms_edge_stamp_is_fresh(cmd.jump_sequence, guest->processed, cmd.sequence)`, then update `guest->processed = cmd.sequence`.
- **Client reconciliation:** when a new validated `WireFrame` arrives, overwrite local player state from `latest->players[slot]`, reset `ms_interp_clock_reset(&interp)`, and replay unacknowledged local inputs:
  ```c
  MsU32 first, end, seq;
  if (ms_input_ring_replay_range(&ring, self->processed_sequence, &first, &end)) {
      for (seq = first; seq < end; seq++) {
          const WireInput *cmd = (const WireInput *)ms_input_ring_get(&ring, seq);
          player_move_local(game, cmd, fixed_dt);
      }
  }
  ```
- **Remote smoothing:** advance `blend = ms_interp_clock_advance(&interp, dt)` and interpolate other players with `ms_interp_f32(prev_x, curr_x, blend, snap_distance)`.

### 5. Optional Marshal Schema & Config Integration (Layer 4B/C)

Enable `#define MARSHAL_STREAM_USE_MARSHAL` (and optionally `MARSHAL_STREAM_USE_RAYLIB_UI`):
- Derive `schema_id` automatically with `ms_marshal_schema_hash("MyFrame", fields, count, sizeof(MyFrame))` so struct edits never silently collide on the wire.
- Verify Marshal save/runtime structs against tightly packed C structs (no alignment padding) with `ms_marshal_struct_verify()` (uses `marshal_struct_get` + `marshal_struct_members`, avoiding Marshal's `lookup_by_name(..., NULL, ...)` aliasing bug).
- Sync whitelisted physics/rules tunables (`REAL32`, `INT32`, `UINT32`, `BOOLEAN`) from host's `MarshalHandleHeader *` to guest's via `ms_marshal_config_pack()` / `ms_marshal_config_unpack()`.
- Add `ms_marshal_ui_ensure_network_members(config)` and `ms_marshal_ui_network_group()` to expose live `NETWORK` controls in `marshal_raylib_ui.h`.

### 6. Save Files (`marshal_save.h`)

To keep a world or players between runs, use the `marshal-save` skill
([skills/marshal-save](../marshal-save/SKILL.md)). Save your own state and not a `MsSession`: sessions
begin anew when the server does. The field tables can be the ones given to `ms_marshal_schema_hash`.

---

## Validation Checklist

1. **Strict Dependable C89 & C++ check (zero warnings):**
   ```sh
   gcc -std=c89 -pedantic -Wall -Wextra -Wsign-compare -Wsign-conversion -Werror -Ilibs/marshal_stream -fsyntax-only my_net.c
   g++ -Wall -Wextra -Werror -Ilibs/marshal_stream -x c++ -fsyntax-only my_net.c
   ```
2. **Deterministic Layer 2 integration test (no sockets needed):** drop keyframe fragments, reorder packets, and drop more than `MS_HISTORY` (32) consecutive ticks to prove automatic keyframe resync, slot-full rejection, timeout/rejoin, and bit-exact frame convergence.
3. **Fuzz untrusted input under ASan + UBSan:** feed mutated packets (including valid magic/schema/session headers) into `ms_session_packet_receive()` and `ms_frame_decode()`, confirming zero crashes and intact confirmed baselines.
4. **Measure on target player count:** record host tick p50/p95/max and aggregate upload Mbps before raising `slot_count` (broadcast traffic grows roughly quadratically with players).

---

## When NOT to Use `marshal_stream.h`

- **Untrusted public Internet over raw UDP:** the UDP protocol has no encryption, authentication, congestion control, or NAT traversal. Use on a trusted LAN, or behind a hardened WebSocket/TLS gateway (`-DMS_LOOPBACK_HOST`), or use `marshal_server.h` with `config.udp = 0` behind a TLS proxy.
- **Massive crowds (500–1,000+ players):** full-state snapshots grow as O(N^2). For huge player counts, keep **Layer 0** (`MsRangeCoder` + `MsRangeModel`) and build a game-specific predictive delta codec on top of deterministic movement.

## Additional References

- [One Port for Browsers and Desktops](./references/one-port-server.md)
- [API Reference, Wire Contract & Gotchas](./references/api-and-gotchas.md)
- [Minimal C89 Standalone Example](./examples/minimal_multiplayer.c)
