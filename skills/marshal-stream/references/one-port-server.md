# One port for browsers and desktops: `marshal_server.h` and `marshal_client.h`

Use these when players join from a web page, or when browsers and desktop programs share a world.
They move packets; an `MsSession` on each side decides what the packets mean. For a LAN game with
desktop players only, `MARSHAL_STREAM_USE_UDP` is simpler.

| | Works on | Build |
| :--- | :--- | :--- |
| `marshal_server.h` | Linux (epoll), IPv4 | C89 or C++, `-D_POSIX_C_SOURCE=200809L` or a gnu dialect |
| `marshal_client.h`, desktop | POSIX, UDP | the same |
| `marshal_client.h`, browser | Emscripten, WebSocket | `emcc -std=gnu99 ... -lwebsocket.js` |

Both need `marshal_stream.h` beside them. In one file of each program define
`MARSHAL_STREAM_IMPLEMENTATION` and `MARSHAL_SERVER_IMPLEMENTATION` or
`MARSHAL_CLIENT_IMPLEMENTATION` before the include.

Start from the working pair in `libs/marshal_stream/examples/`: `together.h` (the shared structs),
`together_server.c`, `together_client.c` and `together.html`.

```sh
make together && build/together_server     # then build/together_client 127.0.0.1
make together-web                          # needs emcc; http://localhost:7788
```

## Server

```c
MsServerConfig config;
ms_server_config_init(&config);
config.port        = 7788;
config.schema_id   = GAME_SCHEMA_ID;       /* the same as the session's, or UDP players are ignored */
config.guest_limit = SLOTS - 1u;           /* slot 0 of the session is the host itself */
config.web_dir     = "web";                /* NULL: serve no page */
server = ms_server_open(&config);          /* NULL: errno says why */
```

The loop, always in this order:

1. `ms_server_wait(server, seconds_to_next_tick)` sends what is queued, then sleeps.
2. Call `ms_server_next` until it returns 0. Give each `MS_SERVER_PACKET` to
   `ms_session_packet_receive` with `&e.address`. `e.bytes` is valid only until the next call.
3. If the tick is due: `ms_session_time_advance`, simulate, `ms_session_host_publish`.
4. Drain `ms_session_packet_pop` into `ms_server_send_to`, and report the result with
   `ms_session_send_account`.

Pass monotonic seconds. Do no slow work in the loop: there is one thread for everybody.

| Event | What to do |
| :--- | :--- |
| `MS_SERVER_OPEN`, `MS_SERVER_CLOSE` | Nothing with one shared session, which finds out by itself |
| `MS_SERVER_PACKET` | Give it to the session |
| `MS_SERVER_REQUEST` | A path that is no file, such as `/health`: `ms_server_reply` at once, or it becomes a 404 |

**A private view for each player** (fog of war, large worlds): keep one host session per guest number
with two slots. Create it on `MS_SERVER_OPEN`, free it on `MS_SERVER_CLOSE`, publish that player's
own frame, and send with `ms_server_send(server, guest, ...)`. Every open is followed by exactly one
close, and only then can the number come back.

## Client

```c
MsAddress server = ms_address_opaque_make(1u);         /* there is one server, so any name will do */
ms_session_client_server_set(session, &server);
client = ms_client_open(address, 7788);                /* "" in a browser: where the page came from */

/* each frame */
while ((n = ms_client_receive(client, packet, sizeof packet)) != 0u)       /* MsU8 packet[MS_DATAGRAM] */
    ms_session_packet_receive(session, &server, packet, n, now);
ms_session_time_advance(session, now);
frame = ms_session_client_frame_latest(session);       /* NULL until the first one */

/* each tick */
ms_session_client_input_queue(session, &input);
while (ms_session_packet_pop(session, &to, packet, sizeof packet, &n))
    ms_session_send_account(session, n, ms_client_send(client, packet, n));
```

- The code is the same in both builds. Keep `#if defined(__EMSCRIPTEN__)` to the main loop and input.
- In a browser use `emscripten_set_main_loop`, never a loop that waits.
- Poll `ms_client_state()` for `MS_CLIENT_CLOSED` (browser disconnects; UDP stays open and only the session knows whether anybody answers). Tell the player, then call `ms_client_close()` and open another.
- A page in the background sends nothing, so it is closed after `silence_seconds` (8).
- Other server helpers: `ms_server_port()` returns the bound port (useful when `config.port = 0`), `ms_server_drop()` disconnects a guest, `ms_server_close()` frees the server, and `config.reply_headers` appends extra HTTP headers to responses.

## On the open internet

- Put a TLS proxy (Caddy, nginx, a tunnel) in front of the TCP port. A page loaded over https can
  only connect over wss.
- The proxy must pass the `Host` header on, or set `config.origin = "https://your.site"`. Otherwise
  every WebSocket gets a 403.
- Behind a proxy all players seem to come from one address. Set `config.address_header` (such as
  `"X-Real-IP"`) and close the port to everybody else, with `config.loopback_only = 1` when the proxy
  is on the same machine. Otherwise anyone can write that header.
- UDP is neither encrypted nor authenticated, and senders can be forged. Use `config.udp = 0` unless
  you need desktop players.

## Traps

- Files in `web_dir` are read once, at the start. Restart the server after building the page again.
- A browser build has no Zstd. Leave `MARSHAL_STREAM_USE_ZSTD` out of a server that browsers join,
  or set `cfg.use_zstd = 0` in the session's config.
- `packets_per_second` (120) must be above your input rate, or inputs are dropped.
- `guests_per_address` (12) also counts players behind one home or office connection.
- `ms_server_send` returning 0 is normal. The session makes good what was lost, so do not send again.
- To see who is limited, look at `packets_refused` and `packets_skipped` in `ms_server_stats_get`.
