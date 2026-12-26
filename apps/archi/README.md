# ArchiMate 4 editor

A shared, real-time editor for ArchiMate 4 models. It runs as one small
Node process with a SQLite file per model. The browser side is hand-written JavaScript with no
framework and no build step. To install it on a server, see [INSTALL.md](INSTALL.md).

## What it does

- The ArchiMate 4 language: 42 elements in 7 domains, both junctions, all 11 relationships, multiplicity, specializations, 24 example viewpoints.
- One model, many views. Nesting, notes, groups, bends, relationships to relationships, box or icon notation, colours.
- Only permitted relationships are offered. The Check tab lists what breaks the rules.
- Several people at once: live cursors, selections and drags, following someone, offline edits, undo of your own changes only, history with restore.
- Imports ArchiMate exchange XML, Archi's `.archimate` and its own JSON. Exports exchange XML, JSON, CSV, SVG and PNG.
- Links to edit and links to view. There are no accounts: whoever has a link has that access.

## Run and test

Needs Node 22.13 or newer.

```sh
npm ci
npm start                           # http://localhost:8787, models in data/
make test                           # model, exchange and room tests (the room test needs the server)
node tests/browser.cjs              # two people in two browsers (needs the server and Playwright)
node tests/big-model.mjs one 100000 # a large model to try; "many" makes 100,000 views instead
node tests/frames.cjs <its link>    # frame times while moving, zooming, dragging and searching
make                                # rebuild public/presence.wasm after changing presence/ or marshal_stream.h
```

The server reads `public/` when it starts, so restart it after a change there.
`public/presence.wasm` is committed so that installing needs no C compiler.

## Speed

Measured with 100,000 elements and 99,697 relationships, in headless Chromium without a graphics
card, 1440 × 860, on a 4-core cloud machine:

| | All in one view | 100,000 views |
|---|---|---|
| Open | 1.6 s, sharp after another 0.8 s | 2.1 s |
| Move, zoom, drag, rename, search, check | 57–60 fps, worst frame 33 ms | 60 fps, worst frame 17 ms |
| Let go of 680 figures | one pause of about 0.1 s | |
| Move all 100,000 at once | two pauses of about 0.6 s | |
| Open 40 views one after another | | 51 fps, worst frame 67 ms |
| Import, export as exchange file | 19 s, 0.7 s | |

The server, with 20 people in that model, all moving and each editing once a second: 3.5% of one
core, 176 MB of RAM. With them connected and still: 0.3%. With nobody there: about 0% and 70–100 MB.

## How it works

Two kinds of data, two paths over one WebSocket.

| | Model edits | Presence |
|---|---|---|
| What | elements, relationships, views, figures | pointer, selection, drag in progress, camera |
| Needs | order, durability, undo | the latest state, quickly |
| Path | JSON transactions, numbered and saved by the room | [`marshal_stream.h`](../../libs/marshal_stream) sessions in WebAssembly at both ends, 20 per second |

- `public/js/model.js` holds the model as five tables of flat records and one `apply()` that changes them. The browser and the server run the same file. `apply()` returns the inverse operations, and undo, rebase and restore are all built from those.
- `public/js/sync.js` applies edits at once, and when someone else's edit was ordered first, takes the unsaved ones back and replays them on top.
- `server/room.js` is the room: it checks, orders, saves and sends edits. It never loads a model into memory: `server/store.js` gives `apply()` tables that read and write SQLite.
- A large model is loaded as one compressed file, made once and brought up to date with the edits since.
- `public/js/tiles.js` keeps a view as painted tiles, so moving around costs the same however much is in it. Tiles are painted a few milliseconds per frame, and an older or smaller picture stands in until they are ready.
- `public/js/slices.js` runs searches and the model check in short slices, and `lists.js` only builds the rows on screen.
- `presence/presence.c` is the presence session. The room fills in who each entry belongs to, so nobody can pose as someone else.
- `public/js/scene.js` turns a view into geometry and draws it to a canvas or to SVG with the same code.
- `public/js/dom.js` describes each panel from state on every change and patches the page.

## Limits and choices

- **Relationship rules come from an unofficial source.** `tools/import-relations.mjs` builds `relations.js` from the ArchiMate 4 relationship tables of Linked.Archi (CC BY 4.0, Kalin Maldzhanski), an independent encoding of Appendix B.5. They have not been compared with the standard itself.
- **Exchange files are written in the 3.x format,** the newest one found when this was built. Version 4 types become the closest 3.x type, and the exact type, specialization and multiplicity travel as properties. This editor reads them back; other tools show them as properties. Icon notation and line widths are kept only in the JSON export.
- A model holds up to 2,000,000 records, and 100 people at once. History keeps the newest 5,000 changes.
- A power cut can lose the last moments of editing on the server. Browsers that are still open send again only what was not confirmed.
- Archi files that contain images are zip archives and are not read. Export those from Archi to the exchange format first.

ArchiMate is a registered trademark of The Open Group. This editor is not affiliated with The Open Group or with the Archi tool.
