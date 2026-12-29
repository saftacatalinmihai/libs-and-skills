# libs-and-skills

Reusable single-header C libraries and portable AI agent skills in the Handmade / Dependable C / Marshal tradition.

## Quick install (skills)

Every library comes with a skill that teaches an AI agent to use it. Install all of them (or pick specific ones) with the [skills CLI](https://github.com/vercel-labs/skills):

```sh
npx skills add saftacatalinmihai/libs-and-skills -g
```

Without Node, clone the repo and copy or symlink any folder under `skills/` into `~/.claude/skills/`, `~/.codex/skills/`, `~/.config/opencode/skills/`, or `~/.agents/skills/`:

```sh
git clone --depth 1 https://github.com/saftacatalinmihai/libs-and-skills
mkdir -p ~/.claude/skills
ln -s "$PWD"/libs-and-skills/skills/* ~/.claude/skills/
```

## What's inside

### Single-header C libraries (`libs/`)

| Library | Description | Default deps |
| :--- | :--- | :--- |
| [libs/marshal_stream/marshal_stream.h](libs/marshal_stream/marshal_stream.h) | Dependable C89/C++ multiplayer replication library: symmetric adaptive range coder, 16-byte block delta codec, transport-agnostic caller-owned `MsSession` state machine, prediction/interpolation/slot helpers, plus opt-in UDP, Zstd, Marshal schema/config sync, and `marshal_raylib_ui.h` hooks. | **libc only** (`-lzstd`, POSIX/Winsock, Marshal, raylib all opt-in via `#define`) |
| [libs/marshal_stream/marshal_server.h](libs/marshal_stream/marshal_server.h) and [marshal_client.h](libs/marshal_stream/marshal_client.h) | One port that serves the web page, browser players (WebSocket) and desktop players (UDP), and the matching client for both. | `marshal_stream.h`, Linux for the server |
| [libs/marshal_stream/marshal_save.h](libs/marshal_stream/marshal_save.h) | Save files that survive crashes, damage and new versions of your structs. Usable without the networking. | Marshal, POSIX files |
| [libs/marshal_raylib_ui/marshal_raylib_ui.h](libs/marshal_raylib_ui/marshal_raylib_ui.h) | Seduce-inspired single-header radial UI for live Marshal reflection over raylib, with `dlopen` hot-reload support ([marshal_hot_api.h](libs/marshal_raylib_ui/marshal_hot_api.h) and host/app starters). | Marshal + raylib |
| [libs/light_models](libs/light_models/README.md) | Turns heavy sculpted or AI-generated models (GLB) into light game models with levels of detail, baked pictures, colour masks and bones, all in one packed file. A Python tool makes the pack; the single-header C89/C++ reader [light_models.h](libs/light_models/light_models.h) opens it. | **libc only** for the reader (Python packages for the tool) |
| [libs/tiny_synth/tiny_synth.h](libs/tiny_synth/tiny_synth.h) | Sound effects and music made from code, with no audio files: bells, plucks, noise, a small echoing room and a sample-exact music clock. Fills a buffer for any audio output. See its [README](libs/tiny_synth/README.md). | **libc only** |

### Agent skills (`skills/`)

| Skill | Focus |
| :--- | :--- |
| [skills/handmade-style](skills/handmade-style/SKILL.md) | Simple, direct, data-oriented, performance-aware coding style (Handmade, Muratori, Fleury, Steenberg's Dependable C, DOD, Bret Victor, grug). Includes compile-tested C patterns and C++/Zig/Odin/Rust notes. |
| [skills/light-models](skills/light-models/SKILL.md) | Light game models from heavy or AI-generated GLB files with `light_models.py` and `light_models.h`: choosing triangle counts, placing joints by looking at a ruler, colour masks, checking the result, and loading, drawing and posing it from C. |
| [skills/marshal-raylib-ui](skills/marshal-raylib-ui/SKILL.md) | Live, hot-reloadable C apps and visualizers backed by Marshal schemas, Seduce-style radial controls, and Bret Victor direct manipulation. |
| [skills/marshal-stream](skills/marshal-stream/SKILL.md) | Single-header C multiplayer with `marshal_stream.h`: pointer-free wire frames, pull-based transport-agnostic `MsSession`, `MsInputRing` prediction replay, `MsEdgeStamp` edge latching, Marshal config sync, and ASan/UBSan packet fuzzing. Covers `marshal_server.h` and `marshal_client.h` too. |
| [skills/marshal-save](skills/marshal-save/SKILL.md) | Save files with `marshal_save.h`: field tables, defaults, changing a saved struct, and what to do with a damaged file. |
| [skills/tiny-synth](skills/tiny-synth/SKILL.md) | Sound effects and music with `tiny_synth.h`: recipes per kind of sound, buses, audio streams, the music clock, and measuring a result that an agent cannot hear. |

### Apps (`apps/`)

- [apps/archi](apps/archi/README.md) — a shared, real-time ArchiMate 4 editor for a small server of your own. The server is C with SQLite; live cursors run on `marshal_stream.h`, on the server and as WebAssembly in the browser.

### Vendored runtime (`vendor/`)

- [vendor/marshal/](vendor/marshal/README.md) — Eskil Steenberg's Marshal C sources (including Delve's 4 bugfixes) so Marshal tests compile standalone.

## Build & test

Needs `gcc`, `g++`, `make`, and `libzstd` headers:

```sh
make test        # skills-check, synth-test, models-read-test, skill examples, stream C89/C++/Marshal, save, and server C89/C++ (ASan+UBSan)
make skills-check # every library has a skill, frontmatter/links/API names match, and minimal_app.c stays synced
make models-read-test # strict C89/C++ light_models.h reader test and load_model example
make models-test # shrink models and compare them (pip install -r libs/light_models/requirements.txt)
make together    # the one-port server example with a terminal client
make together-web # the same with a browser page, and run it (requires emcc)
make -C apps/archi test # ArchiMate 4 editor server and browser logic tests (Node 22+, sqlite3, zlib)
make coverage    # GCC and gcov for stream_test.c, annotated output in build/coverage/
make synth-demo  # write a tour of tiny_synth.h to build/tiny_synth.wav
make bench       # codec timings and estimated bandwidth with and without Zstd
make ui-check    # optional syntax checks with raylib headers
make run-ui      # build and launch the Linux demo with raylib 5.5
make hot         # rebuild the running demo's module (also F6)
```

See [stream sizing and benchmark methodology](libs/marshal_stream/README.md)
and [Linux UI setup](libs/marshal_raylib_ui/README.md). Drag the ring, press
**Tab** to see all controls, or [watch the short demo](libs/marshal_raylib_ui/media/demo.mp4).

[![Marshal UI controls around a live ring simulation](libs/marshal_raylib_ui/media/controls.png)](libs/marshal_raylib_ui/README.md)

## Compatibility

Pin a commit until the first release. See the [versioning and compatibility policy](COMPATIBILITY.md)
for release tags, wire compatibility and when to rebuild the host.

## Layout

```
libs-and-skills/
├── apps/
│   └── archi/
│       ├── server/, presence/, public/, deploy/, tools/, tests/
│       └── README.md, INSTALL.md, Makefile
├── libs/
│   ├── marshal_stream/
│   │   ├── marshal_stream.h
│   │   ├── marshal_server.h, marshal_client.h, marshal_save.h
│   │   ├── examples/together.{h,html}, together_{server.c,client.c}
│   │   ├── README.md
│   │   └── tests/{stream_test.c,server_test.c,save_test.c,stream_bench.c}
│   ├── light_models/
│   │   ├── light_models.py
│   │   ├── light_models.h
│   │   ├── requirements.txt
│   │   ├── README.md
│   │   ├── examples/viewer.c
│   │   └── tests/{light_models_test.c,light_models_test.py,small.pack}
│   ├── marshal_raylib_ui/
│   │   ├── marshal_raylib_ui.h
│   │   ├── marshal_hot_api.h
│   │   ├── README.md
│   │   ├── examples/{marshal_hot_host.c,minimal_app.c}
│   │   └── tests/reload.sh
│   └── tiny_synth/
│       ├── tiny_synth.h
│       ├── README.md
│       ├── examples/{sounds.h,render_wav.c,play_raylib.c}
│       └── tests/synth_test.c
├── skills/
│   ├── handmade-style/
│   │   ├── SKILL.md
│   │   └── references/
│   ├── light-models/
│   │   ├── SKILL.md
│   │   ├── references/settings-and-api.md
│   │   └── examples/load_model.c
│   ├── marshal-raylib-ui/
│   │   ├── SKILL.md
│   │   ├── references/api-and-gotchas.md
│   │   └── examples/minimal_app.c
│   ├── marshal-stream/
│   │   ├── SKILL.md
│   │   ├── references/{api-and-gotchas.md,one-port-server.md}
│   │   └── examples/minimal_multiplayer.c
│   ├── marshal-save/
│   │   ├── SKILL.md
│   │   └── examples/minimal_save.c
│   └── tiny-synth/
│       ├── SKILL.md
│       └── examples/minimal_wav.c
├── tools/
│   └── check-skills.sh
├── vendor/
│   └── marshal/
├── COMPATIBILITY.md
├── Makefile
├── LICENSE
└── README.md
```

## License

MIT for `libs/`, `skills/`, `apps/`, and `tools/` (see [LICENSE](LICENSE)). Vendored `vendor/marshal/` retains Eskil Steenberg Hald's upstream license (see [vendor/marshal/README.md](vendor/marshal/README.md)). `apps/archi/public/js/relations.js` is derived from Linked.Archi's ArchiMate 4 relationship tables (CC BY 4.0, Kalin Maldzhanski).
