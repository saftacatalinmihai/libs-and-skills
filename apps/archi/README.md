# ArchiMate 4 editor

A shared, real-time editor for ArchiMate 4 models. The server is one small C program with a
SQLite file per model. The browser side is hand-written JavaScript with no
framework and no build step. To install it on a server, see [INSTALL.md](INSTALL.md).

## What it does

- The ArchiMate 4 language: 42 elements in 7 domains, both junctions, all 11 relationships, multiplicity, specializations, 24 example viewpoints.
- One model, many views. Nesting, notes, groups, bends, relationships to relationships, box or icon notation, colours.
- Only permitted relationships are offered. The Check tab lists what breaks the rules.
- Several people at once: live cursors, selections and drags, following someone, offline edits, undo of your own changes only, history with restore.
- Imports ArchiMate exchange XML, Archi's `.archimate` and its own JSON. Exports exchange XML, JSON, CSV, SVG and PNG.
- Works with fingers on phones and tablets as well as with a mouse. Help (the `?` button, or in the File menu on narrow screens) lists the gestures.
- Links to edit and links to view. There are no accounts: whoever has a link has that access.

## Run and test

```sh
sudo apt-get install gcc make libsqlite3-dev zlib1g-dev
make && ./archi-server              # http://localhost:8788, models in data/
make test                           # builds with memory checks, then runs every test (Node 22+)
node tests/browser.cjs              # two people in two browsers (needs the server and Playwright)
node tests/touch.cjs                # one person with fingers, at phone and tablet sizes
node tests/big-model.mjs one 100000 # a large model to try; see the file for other shapes
node tests/frames.cjs <its link>    # frame times while moving, zooming, dragging and searching
make build/crowd && build/crowd -n 1000 -w 1000 -e 20 -p $(pidof archi-server) 8788   # a crowd (start the server with TRUST_PROXY=1)
make bench                          # five crowds against a server of its own, as a table; about two minutes
tools/bench.sh browser              # the same, then a model of 100,000 components in a real browser (Playwright)
make wasm                           # rebuild public/presence.wasm after changing presence/ or marshal_stream.h
```

The server reads `public/` when it starts, so restart it after a change there.
The page names its files by version (`/v/<version>/`), so a reload after an update never gets old ones from a cache.
`public/presence.wasm` is committed so that installing needs only gcc.

## How many people

Measured on a 4-core cloud machine with `tests/crowd.c`. Every visitor is a real connection that
speaks the real protocol. "On the wire" adds 70 bytes for the headers of each packet.
`make bench` repeats four of these rows on your own machine and prints its processor with them.

| Visitors | Doing what | One core | RAM | On the wire | Delay of an edit, median / 99% |
|---|---|---|---|---|---|
| 19,000 | connected, nobody moves | 0% | 24 MB | 0 | |
| 1,000 | all in one view, all moving, 20 edits a second | 13% | 6 MB | 7 MB/s | 17 / 26 ms |
| 8,000 | the same | 21% | 12 MB | 11 MB/s | 130 / 250 ms |
| 8,000 | the same with 400 edits a second | 29% | 13 MB | 56 MB/s | 133 / 250 ms |
| 5,000 | in 500 models, half of them moving, 500 edits a second | 52% | 123 MB | 5 MB/s | 0.4 / 5 ms |
| 15,000 | in 1,000 models, a quarter moving, 1,500 edits a second | 66% | 138 MB | 8 MB/s | 0.6 / 2 ms |
| 45 | in one model, as fast as they can | 75% | 14 MB | 134 MB/s | about 17,000 edits a second is the most |

**What gives way first is the upload, not the program.** Everything one person does goes to all
the others who can see it, so traffic grows with the square of a crowd. On a line of 11.5 MB/s
that is about 8,000 people in one view, or about 22,000 at work in many models; one core is about
full there too. One model takes at most 8,191 people. Idle visitors cost about 5 KB each, most of
it in the kernel. These are numbers for the server alone: the TLS proxy or tunnel in front needs
its own CPU, memory, files and ports, and was not part of the test.

How that is reached:

- **Encode once.** A message for a crowd is built and compressed one time, and all connections send the same bytes from the same memory.
- **Work in turns.** One turn of the event loop reads from everybody who is ready, saves all their edits with one commit, and then writes to each connection once. The busier it is, the more fits in a turn.
- **Slow down gracefully.** Cursors together get a fixed part of the upload. Up to about 300 people in one view move 20 times a second. A larger crowd moves less often, and above about 1,500 people they take turns. Edits always arrive; in a crowd they are bundled for up to 250 ms.
- **Remember nothing twice.** A quiet connection has no buffers. A model is never loaded into memory, whatever its size.

## How many elements

In headless Chromium without a graphics card, 1440 × 860. A "component" is an element with its
relationship, figure and line, so four records.

| Components | Views | On disk | Fill it by import | Open | Browser memory | While working |
|---|---|---|---|---|---|---|
| 100,000 | 1 | 58 MB | 4 s | 2 s | 130 MB | 60 fps, worst 34 ms; let go of 1,300 figures 0.2 s |
| 1,000,000 | 10,000 | 580 MB | 55 s | 14–18 s | 790 MB | 60 fps, opening views 39 fps, longest pause 0.2 s |
| 2,000,000 | 20,000 | 1.2 GB | 110 s | 42 s | 1.5 GB | 60 fps, opening views 28 fps, longest pause 0.5 s |
| 4,000,000 | 40,000 | 2.3 GB | 217 s | 68 s | 3.4 GB | 57–60 fps, opening views 12 fps, longest pause 1.3 s |

The import times are the server's part. The first thing to give way is the memory of the visitor's browser tab, not the server, which
stays at 80 MB of RAM or less in all of these. Chromium stops a tab at about 4 GB, so 4 million is
close to the most for one model. Phones and small laptops reach their limit much sooner. All
models together are limited by the disk: about 580 bytes per component.

## How it works

Two kinds of data, two paths over one WebSocket.

| | Model edits | People |
|---|---|---|
| What | elements, relationships, views, figures | pointer, selection, drag in progress, camera |
| Needs | order, durability, undo | the latest state, quickly |
| Path | JSON transactions, numbered and saved by the room | the range coder of [`marshal_stream.h`](../../libs/marshal_stream), in C on the server and as WebAssembly in the browser |

The server is one file to compile, `server/main.c`, which includes the others:

- `net.c`: connections, what waits to be sent, WebSocket frames. `http.c`: files, the small API, the step to a WebSocket.
- `room.c`: one open model. It checks edits, puts them in one order, saves them and sends them on.
- `crowd.c` and `presence/presence.h`: live cursors. Both ends keep the same list of people, and one message carries only what changed. The browser compiles the same header.
- `model.c` and `json.c`: what an edit may contain. Records stay JSON text from the network to the disk and back, so nothing is converted.
- `store.c`: SQLite, applying edits, undoing them, history, and the compressed snapshot that a large model is loaded from. A second thread writes snapshots.

The browser:

- `public/js/model.js` holds the model as six tables of flat records and one `apply()` that changes them. It returns the inverse operations, and undo, rebase and restore are all built from those. The server has the same function in C; `tests/compare.test.js` sends both long random streams, nonsense included, and compares the results byte by byte.
- `public/js/sync.js` applies edits at once, and when someone else's edit was ordered first, takes the unsaved ones back and replays them on top.
- `public/js/tiles.js` keeps a view as painted tiles, so moving around costs the same however much is in it. Tiles are painted a few milliseconds per frame, and an older or smaller picture stands in until they are ready.
- `public/js/slices.js` runs searches and the model check in short slices, and `lists.js` only builds the rows on screen.
- `public/js/scene.js` turns a view into geometry and draws it to a canvas or to SVG with the same code.
- `public/js/dom.js` describes each panel from state on every change and patches the page.
- `public/js/stats.js` counts visits with Plausible, on archi.mihai-safta.dev only. A copy on another address loads nothing from outside. Every model is reported as the same page, so Plausible gets no id and no key.

## Limits and choices

- **Relationship rules come from an unofficial source.** `tools/import-relations.mjs` builds `relations.js` from the ArchiMate 4 relationship tables of Linked.Archi (CC BY 4.0, Kalin Maldzhanski), an independent encoding of Appendix B.5. They have not been compared with the standard itself.
- **Exchange files are written in the 3.x format,** the newest one found when this was built. Version 4 types become the closest 3.x type, and the exact type, specialization and multiplicity travel as properties. This editor reads them back; other tools show them as properties. Icon notation, line widths and edge label visibility (`showLabel`) are kept only in the JSON export.
- A model holds up to 20,000,000 records and 8 GB, and 8,191 people at once. History keeps the newest 5,000 changes.
  When reconnecting through a snapshot, the editor checks up to 32 unacknowledged edits against that history
  before resending them. It cannot recognize a lost acknowledgement once its edit has aged out of history.
- Undo and redo use the field values from the order in which the room accepted edits. If a field has since
  changed to another value, the editor leaves it alone when undoing a field edit.
- A power cut can lose the last moments of editing on the server. Browsers that are still open send again only what was not confirmed.
- Archi files that contain images are zip archives and are not read. Export those from Archi to the exchange format first.

ArchiMate is a registered trademark of The Open Group. This editor is not affiliated with The Open Group or with the Archi tool.
