# libs-and-skills

Reusable single-header C libraries and portable AI agent skills in the Handmade / Dependable C / Marshal tradition.

## Quick install (skills)

Install all three skills (or pick specific ones) with the [skills CLI](https://github.com/vercel-labs/skills):

```sh
npx skills add saftacatalinmihai/libs-and-skills -g
```

Without Node, clone the repo and copy or symlink any folder under `skills/` into `~/.claude/skills/`, `~/.codex/skills/`, `~/.config/opencode/skills/`, or `~/.agents/skills/`:

```sh
git clone --depth 1 https://github.com/saftacatalinmihai/libs-and-skills
ln -s "$PWD/libs-and-skills/skills/handmade-style"    ~/.claude/skills/handmade-style
ln -s "$PWD/libs-and-skills/skills/marshal-raylib-ui" ~/.claude/skills/marshal-raylib-ui
ln -s "$PWD/libs-and-skills/skills/marshal-stream"    ~/.claude/skills/marshal-stream
```

## What's inside

### Single-header C libraries (`libs/`)

| Library | Description | Default deps |
| :--- | :--- | :--- |
| [libs/marshal_stream/marshal_stream.h](libs/marshal_stream/marshal_stream.h) | Dependable C89/C++ multiplayer replication library: symmetric adaptive range coder, 16-byte block delta codec, transport-agnostic caller-owned `MsSession` state machine, prediction/interpolation/slot helpers, plus opt-in UDP, Zstd, Marshal schema/config sync, and `marshal_raylib_ui.h` hooks. | **libc only** (`-lzstd`, POSIX/Winsock, Marshal, raylib all opt-in via `#define`) |
| [libs/marshal_raylib_ui/marshal_raylib_ui.h](libs/marshal_raylib_ui/marshal_raylib_ui.h) | Seduce-inspired single-header radial UI for live Marshal reflection over raylib, with `dlopen` hot-reload support ([marshal_hot_api.h](libs/marshal_raylib_ui/marshal_hot_api.h) and host/app starters). | Marshal + raylib |

### Agent skills (`skills/`)

| Skill | Focus |
| :--- | :--- |
| [skills/handmade-style](skills/handmade-style/SKILL.md) | Simple, direct, data-oriented, performance-aware coding style (Handmade, Muratori, Fleury, Steenberg's Dependable C, DOD, Bret Victor, grug). Includes compile-tested C patterns and C++/Zig/Odin/Rust notes. |
| [skills/marshal-raylib-ui](skills/marshal-raylib-ui/SKILL.md) | Live, hot-reloadable C apps and visualizers backed by Marshal schemas, Seduce-style radial controls, and Bret Victor direct manipulation. |
| [skills/marshal-stream](skills/marshal-stream/SKILL.md) | Single-header C multiplayer with `marshal_stream.h`: pointer-free wire frames, pull-based transport-agnostic `MsSession`, `MsInputRing` prediction replay, `MsEdgeStamp` edge latching, Marshal config sync, and ASan/UBSan packet fuzzing. |

### Vendored runtime (`vendor/`)

- [vendor/marshal/](vendor/marshal/README.md) — Eskil Steenberg's Marshal C sources (including Delve's 4 bugfixes) so Marshal tests compile standalone.

## Build & test

Needs `gcc`, `g++`, `make`, and `libzstd` headers:

```sh
make test       # strict C89 minimal example, C89 full+UDP+fuzz test, C++ test, C99+Marshal test (all ASan+UBSan)
make ui-check   # optional: syntax-check marshal_raylib_ui.h & examples (needs raylib headers)
```

## Layout

```
libs-and-skills/
├── libs/
│   ├── marshal_stream/
│   │   ├── marshal_stream.h
│   │   ├── README.md
│   │   └── tests/stream_test.c
│   └── marshal_raylib_ui/
│       ├── marshal_raylib_ui.h
│       ├── marshal_hot_api.h
│       ├── README.md
│       └── examples/{marshal_hot_host.c,minimal_app.c}
├── skills/
│   ├── handmade-style/
│   ├── marshal-raylib-ui/
│   └── marshal-stream/
│       ├── SKILL.md
│       ├── references/api-and-gotchas.md
│       └── examples/minimal_multiplayer.c
├── vendor/
│   └── marshal/
├── Makefile
├── LICENSE
└── README.md
```

## License

MIT for `libs/` and `skills/` (see [LICENSE](LICENSE)). Vendored `vendor/marshal/` retains Eskil Steenberg's upstream license.
