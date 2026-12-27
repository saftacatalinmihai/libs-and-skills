# Tollmere

An original grid puzzle MMO about bells, in C and [raylib](https://www.raylib.com), for the browser.
You push bells into their cradles. A bell that cannot be pushed rings instead, and its voice
does the work: reeds bow and rise, other bells answer, and lily pads glide off with whoever stands on them.

![The mere and its belfry](media/title.jpg)
![A duet with another keeper's echo](media/duet.jpg)
![An isle with glass bells, reeds and lilies](media/isle.jpg)

This is a demo: 12 isles in four groves, one shared overworld, solo and online play. It belongs to the
same genre as Jonathan Blow's games and takes no name, character, level, art or music from them.
All models, textures, bells and music are made by the code. The two fonts are under the OFL (see `fonts/`).

## Playing

| | Keyboard | Touch |
| :--- | :--- | :--- |
| Walk, push | arrows or WASD | drag |
| Enter an isle, ring your handbell, wait | Space | buttons |
| Undo, again, leave | Z, R, Esc | buttons |
| Change places with the echo | C | button |
| Look at and tune the picture | right click, or Tab | |

`?solo` plays without a server, `?light` draws less for slow machines, `?tide=3` joins a friend's tide.

## Why it is an MMO

Puzzles and crowds fight each other: strangers push the wrong stone, block the door, or wait.
So the rule of the design is that **another player can only ever help you**.

- **A puzzle is private, and small enough to prove.** The rules are deterministic, so a solution is a short
  string of moves. Your browser plays without waiting for the network, and the server replays the string to check it.
- **Duets use echoes.** Some isles need two keepers. The second one is an *echo*, the recorded moves of
  a real player. Every accepted solution of a duet leaves its own moves behind as a new echo, so each echo is known to have
  a partner that works. Nobody waits in a lobby, and the author is thanked when their echo helps. More players make a deeper pool.
- **The crowd is a tide.** The overworld exists in many copies, each with up to 128 keepers. You see them walk, enter
  isles and ring. They never block you.
- **What everyone shares only grows.** Bridges to new groves rise from all wakings together. Sums and unions can be
  merged in any order, which is what lets the world be split over many machines.
- **The chorus** is the live part: half the keepers of a tide (one to eight) ring together on different stones
  and the whole mere wakes for a minute.
- There is no chat. Names are made up by the game, and there is nothing to moderate.

## How many players

| | Status |
| :--- | :--- |
| 1,000 on one process | measured: own step back in 54 ms (median), 105 ms (99%) |
| 5,000 on one process | measured: 67 ms and 129 ms |
| **10,000 on one process** | **measured: 80 ms and 153 ms, 189 bytes per second down for each keeper, 76 MB** |
| 18,000 on one process | measured: too many. 474 ms and 1,383 ms, though nobody was dropped |
| 1,000,000 | **designed for, not built and not tested** |

The measurements are 12 seconds each of real WebSockets over loopback, two thirds of the keepers walking, with server
and load generator on the same four-core machine (`make build/crowd`). No real network was in between, and
the load did not include checking solutions.

A million at once would be about 7,800 tides on about 100 cores, and roughly 1.5 Gbit/s down. Tides know nothing of
each other, so they can be spread over processes. What is missing for it:

1. a front door that sends each connection to a tide with room (the address already carries the tide);
2. a ledger that adds up wakings and gathers echoes from all processes, where today each server has its own;
3. accounts in a shared store, where today they are in the memory and journal of one server;
4. a load test over a real network, from many machines.

## Building

```sh
make web-deps    # once: the pinned Emscripten and raylib, about 1.7 GB, into vendor/
make online      # the browser build and the server
./build/tollmere-server --journal build/tollmere.journal
# open http://127.0.0.1:8788/ in two windows (use a private window for a second keeper)
```

`make alone` writes `build/Tollmere.html`, the whole solo game in one file. `make` builds the desktop version.

## Putting it online

It works as [Delve](https://github.com/saftacatalinmihai/delve) does: one C process on loopback serves
both the page and the WebSockets, and a Cloudflare Tunnel gives it a name and TLS.

```sh
./build/tollmere-server --journal /var/lib/tollmere/journal --origin https://tollmere.example.com --trust-cf-ip
cloudflared tunnel --url http://127.0.0.1:8788      # or a hostname in an existing tunnel's config
```

`--origin` must be the exact public address, or browsers are refused. Use `--trust-cf-ip` only behind Cloudflare.
`/healthz` tells how many keepers are in. `--bridge-step` is how many wakings by everyone raise a bridge: 3 suits a
few friends, a crowd wants thousands.

## Tests

```sh
make test              # rules, all 12 isles solved, the shared world, 600,000 hostile messages (ASan, UBSan)
node tests/online.js   # two real browsers: meet, solve, restart the server, come back    (needs Playwright)
node tests/alone.js    # plays all 12 isles of the one-file build with key presses        (needs Playwright)
make build/crowd && ./build/crowd 8788 1000 12   # port, keepers, seconds; start the server with --tides and --max-per-ip to match
```

## Where things are

| | |
| :--- | :--- |
| `src/rules.h`, `src/levels.h` | the puzzle and its isles, shared by client, server and tests |
| `src/mere.h` | the shared world without sockets: tides, accounts, echoes, chorus |
| `src/wire.h` | the protocol, on the range coder of [`marshal_stream.h`](../../libs/marshal_stream) |
| `server/server.c` | HTTP, WebSockets and the journal |
| `src/game.c`, `render.h`, `shaders.h`, `shapes.h`, `place.h`, `sound.h` | the client |
| `src/look.h` | light, camera and colour as a live config, tuned with [`marshal_raylib_ui.h`](../../libs/marshal_raylib_ui) |
| `tools/forge.c`, `tools/world.py` | finds isles by search, and draws the overworld |

`WIRE_SCHEMA` in `src/wire.h` must change with any change to the rules, isles, map or protocol.
