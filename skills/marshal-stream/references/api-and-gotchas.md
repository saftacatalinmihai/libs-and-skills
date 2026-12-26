# `marshal_stream.h` API Reference & Gotchas

## 1. Feature Flags & Dependencies

Define these **before** `#include "marshal_stream.h"` in the single translation unit that defines `MARSHAL_STREAM_IMPLEMENTATION`:

| Macro | Effect | Extra dependency |
| :--- | :--- | :--- |
| *(none)* | Layers 0, 1 (RAW + 16-byte BLOCKS), 2 (`MsSession`), 3 (session helpers) | **libc only** (strict C89 / C++) |
| `MARSHAL_STREAM_USE_ZSTD` | Enables Zstd level-1 keyframes (`MS_WIRE_ZSTD_FRAME`) & dense block deltas (`MS_WIRE_ZSTD_BLOCKS`) | `-lzstd` (`<zstd.h>`) |
| `MARSHAL_STREAM_USE_UDP` | Enables nonblocking IPv4 UDP wrapper (`MsStream`, `ms_open`..`ms_close`) | POSIX sockets (`_POSIX_C_SOURCE=200809L` in C89) or Winsock2 |
| `MS_LOOPBACK_HOST` | Binds UDP host to `127.0.0.1` instead of `0.0.0.0` (gateway builds) | none |
| `MARSHAL_STREAM_USE_MARSHAL` | Enables schema hash, safe struct verify, pointer bind, and root config sync | Marshal (`marshal.h` + Marshal `.c` objects, C99+) |
| `MARSHAL_STREAM_USE_RAYLIB_UI` | Implies `USE_MARSHAL`; adds `NETWORK` `MarshalUiContextGroup` + ensure helper | `marshal_raylib_ui.h` + raylib |
| `MS_API static` | Marks all library functions `static` for private single-TU embedding | none |

---

## 2. Public API Summary

### Constants & Base Types

- Base types: `MsU8`, `MsU16`, `MsU32`, `MsU64`, `MsS32`, `MsF32` (compile-time size-checked; zero collision with `U32`/`uint32`/`uint32_t`).
- Limits: `MS_SLOTS = 384`, `MS_INPUT_MAX = 128`, `MS_FRAME_MAX = 1 MiB`, `MS_DATAGRAM = 1200`, `MS_HISTORY = 32`, `MS_BLOCK_SIZE = 16`, `MS_BLOCK_LIMIT = 32768`, `MS_HEADER_BYTES = 40`.
- Enums: `MsWireEncoding` (`MS_WIRE_RAW`, `MS_WIRE_ZSTD_FRAME`, `MS_WIRE_BLOCKS`, `MS_WIRE_ZSTD_BLOCKS`), `MsRole` (`MS_ROLE_HOST`, `MS_ROLE_CLIENT`), `MsPacketKind` (`MS_PKT_HELLO`..`MS_PKT_GOODBYE`), `MsSlotEvent` (`MS_SLOT_VACANT`, `MS_SLOT_JOINED`, `MS_SLOT_ACTIVE`, `MS_SLOT_LEFT`, `MS_SLOT_REPLACED`), `MsAddressFamily`.

### Layer 0 — Symmetric Binary Adaptive Range Coder

- `ms_range_models_reset(MsRangeModel *models, MsU32 count)` — initializes dual-rate (`fast`/`slow`) models to 50/50 (`32768`).
- `ms_range_encode_begin(coder, dst, dst_capacity)` / `ms_range_encode_end(coder)` (drops trailing zeros; returns encoded length).
- `ms_range_decode_begin(coder, src, src_length)`.
- Symmetric read/write primitives (one code path encodes and decodes):
  - `ms_range_bit(coder, model, bit)`
  - `ms_range_raw(coder, value, bit_count)` (up to 16 incompressible bits)
  - `ms_range_symbol(coder, models, value, bit_count)` (`models` has `1 << bit_count` entries)
  - `ms_range_u32(coder, number_model, value)` / `ms_range_s32(coder, number_model, sign_model, value)`
- Bounds-checked LEB128 varints: `ms_varint_write(dst, dst_end, value)` / `ms_varint_read(&src_ptr, src_end, &value_out)`.

### Layer 1 — Pure Delta Frame Codec

- `ms_codec_init(&codec, scratch, scratch_cap, enable_encoder, enable_decoder)` / `ms_codec_destroy(&codec)` — pass a caller-owned `MS_BLOCK_LIMIT` (32 KiB) scratch buffer to avoid stack pressure.
- `ms_frame_encode(&codec, dst, dst_capacity, frame, baseline, frame_size)` — pass `baseline == NULL` for a self-contained keyframe; returns encoded bytes or `0`. Supply `dst_capacity >= frame_size + 1`.
- `ms_frame_decode(&codec, dst, frame_size, baseline, src, src_length)` — decode into a separate scratch buffer and discard `dst` on return `0`.
- Convenience one-shot wrappers: `ms_encode(...)` / `ms_decode(...)`.

### Layer 2 — Transport-Agnostic Replication State Machine (`MsSession`)

- Addresses: `ms_address_init`, `ms_address_ipv4_make`, `ms_address_opaque_make`, `ms_address_equal`.
- Lifecycle & sizing:
  - `ms_session_config_init(&cfg)` — explicitly sets defaults (`slot_count = 32`, `history_count = 32`, `datagram_max = 1200`, `input_timeout_seconds = 0.25f`, `peer_timeout_seconds = 4.0f`).
  - `ms_session_memory_size(&cfg)` — exact flat byte size for `(role, frame_size, input_size, slot_count, history_count)`. Returns zero for invalid settings. Input must fit in one packet (`input_size <= datagram_max - MS_HEADER_BYTES`).
  - `ms_session_init(memory, memory_size, &cfg)` / `ms_session_destroy(session)` (only frees optional Zstd contexts; never frees `memory`).
  - `ms_session_is_compatible(session, schema_id, frame_size, input_size)` — call after `dlopen` hot reload.
  - `ms_session_client_server_set(session, &server_addr)`.
- Tick loop (pull-based, zero callbacks):
  - `ms_session_packet_receive(session, &from, bytes, length, now)`
  - `ms_session_time_advance(session, now)` — expires silent peers (host) or resets & rejoins (client).
  - Host: `ms_session_host_input_get(session, slot, input_out)` -> returns connection ID (`0` if vacant; zeroes `input_out` after `input_timeout_seconds`), then `ms_session_host_publish(session, frame)`.
  - Client: `ms_session_client_input_queue(session, input)` (also paces `HELLO` every 0.25s while connecting), `ms_session_client_disconnect_queue(session)`, `ms_session_client_frame_latest(session)` (valid until next `packet_receive` / `time_advance`).
  - Egress: loop `while (ms_session_packet_pop(session, &to, pkt, sizeof pkt, &len))`, send, and call `ms_session_send_account(session, len, ok)`.
  - Telemetry: `ms_session_stats_get(session)`.

### Layer 3 — Pure-Data Session Helpers

- `MsEdgeStamp`: `ms_edge_stamp_init`, `ms_edge_stamp_trigger`, `ms_edge_stamp_commit`, `ms_edge_stamp_is_fresh`.
- `MsInputRing`: `ms_input_ring_init`, `ms_input_ring_reset`, `ms_input_ring_push`, `ms_input_ring_get`, `ms_input_ring_replay_range`.
- `MsSlotTable`: `ms_slot_table_init`, `ms_slot_table_sync` -> returns `MsSlotEvent` + assigns unique monotonic `entity_id`.
- `MsInterpClock`: `ms_interp_clock_init`, `ms_interp_clock_reset`, `ms_interp_clock_advance`, `ms_interp_f32`.
- `MsRateMeter`: `ms_rate_meter_init`, `ms_rate_meter_update`.

### Layer 4 — Optional UDP, Marshal & Raylib UI Adapters

- **UDP (`MARSHAL_STREAM_USE_UDP`):** `ms_open`, `ms_compatible`, `ms_port`, `ms_poll`, `ms_input`, `ms_publish`, `ms_send`, `ms_latest`, `ms_stats`, `ms_close`, `ms_stream_session_get`.
- **Marshal (`MARSHAL_STREAM_USE_MARSHAL`):** `ms_marshal_schema_hash`, `ms_marshal_struct_verify`, `ms_marshal_pointer_set`, `ms_marshal_config_pack`, `ms_marshal_config_unpack`.
- **Raylib UI (`MARSHAL_STREAM_USE_RAYLIB_UI`):** `ms_marshal_ui_ensure_network_members`, `ms_marshal_ui_network_group`.

---

## 3. Critical Gotchas

1. **Never send raw `MarshalHandleHeader` buffers over the network.** They expose local-only state (RNG seeds, fog-of-war, recovery markers) and pass untrusted bytes into Marshal's handle parser. Always replicate fixed C structs, validate every index/range/float on receive, and copy into locally created Marshal allocations.
2. **LP64 C89 ABI mismatch in Marshal's `dependable_c.h`:** On 64-bit Linux, vendored `dependable_c.h` falls back to `typedef unsigned long uint32;` (8 bytes) when compiled with `-std=c89`, whereas Marshal `.o` files built in C99+ use 4-byte `uint32_t`. `marshal_stream.h` catches this at compile time (`ms_check_marshal_uint32`) whenever `MARSHAL_STREAM_USE_MARSHAL` is enabled. Compile Marshal-enabled translation units with `-std=c99` or later (pure `marshal_stream.h` without Marshal compiles cleanly under strict `-std=c89 -pedantic`).
3. **Initialize struct padding bytes.** Uninitialized padding inside `WireFrame` produces spurious diffs in 16-byte block deltas and flags MemorySanitizer/Valgrind. Use explicit `reserved[]` fields and initialize every byte of the outgoing frame buffer.
4. **Never mutate `ms_latest()` / `ms_session_client_frame_latest()` in place.** It points directly into the client's confirmed history ring used as the baseline for future deltas. Copy out to your game's working state before running local prediction.
5. **Keep `MARSHAL_STREAM_IMPLEMENTATION` in the host binary when hot-reloading.** Export symbols (`-rdynamic` on Linux) so reloadable `libgame.so` resolves `ms_*` from the host and `AppState.stream` survives `dlclose`/`dlopen`. Check `ms_compatible()` at the top of `app_frame()`.
6. **Zstd compatibility between peers:** If the host compiles with `MARSHAL_STREAM_USE_ZSTD` (`cfg.use_zstd = 1`) and a client compiles without it, the client will cleanly reject `MS_WIRE_ZSTD_FRAME` and `MS_WIRE_ZSTD_BLOCKS` packets (`ms_frame_decode` returns `0`). Set `cfg.use_zstd = 0` on the host when interoperating with Zstd-free clients (such as bare Wasm builds).
7. **Monotonic time only:** Always pass monotonic seconds (`clock_gettime(CLOCK_MONOTONIC)`, `GetTime()`, `QueryPerformanceCounter`) to `ms_poll` / `ms_session_time_advance`. Wall-clock jumps break peer timeouts and `HELLO` pacing.
8. **Cross-architecture prediction determinism:** If x86-64 hosts and WebAssembly clients run shared movement prediction, compile movement code with `-ffp-contract=off` and stick to `+`, `-`, `*`, `/`, `sqrtf`, `floorf`, `ceilf`, `fabsf` (no `-ffast-math`, `sinf`, or `expf`).
9. **Use `-DMS_LOOPBACK_HOST` for gateway builds:** Ensures an unauthenticated LAN host socket binds `127.0.0.1` instead of `0.0.0.0`.
10. **Host publish + pop ordering:** Always drain `ms_session_packet_pop()` after `ms_session_host_publish()` and before the next tick's `ms_session_host_publish()` (a new publish resets the lazy broadcast cursor to the newest tick).
