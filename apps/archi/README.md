# ArchiMate 4 editor

A shared, real-time editor for ArchiMate 4 models. It runs on one Cloudflare Worker with a
Durable Object per model. The browser side is hand-written JavaScript with no framework and
no build step.

## What it does

- The ArchiMate 4 language: 42 elements in 7 domains, both junctions, all 11 relationships, multiplicity, specializations, 24 example viewpoints.
- One model, many views. Nesting, notes, groups, bends, relationships to relationships, box or icon notation, colours.
- Only permitted relationships are offered. The Check tab lists what breaks the rules.
- Several people at once: live cursors, selections and drags, following someone, offline edits, undo of your own changes only, history with restore.
- Imports ArchiMate exchange XML, Archi's `.archimate` and its own JSON. Exports exchange XML, JSON, CSV, SVG and PNG.
- Links to edit and links to view. There are no accounts: whoever has a link has that access.

## Run, test, deploy

```sh
npm install
npx wrangler dev                    # http://localhost:8787
make test                           # model, exchange and room tests (the room test needs wrangler dev)
node tests/browser.cjs              # two people in two browsers (needs wrangler dev and Playwright)
make                                # rebuild public/presence.wasm after changing presence/ or marshal_stream.h
npx wrangler deploy                 # to the domain in wrangler.jsonc
```

`public/presence.wasm` is committed so that deploying needs no C compiler.

## How it works

Two kinds of data, two paths over one WebSocket.

| | Model edits | Presence |
|---|---|---|
| What | elements, relationships, views, figures | pointer, selection, drag in progress, camera |
| Needs | order, durability, undo | the latest state, quickly |
| Path | JSON transactions, numbered and saved by the room | [`marshal_stream.h`](../../libs/marshal_stream) sessions in WebAssembly at both ends, 20 per second |

- `public/js/model.js` holds the model as five tables of flat records and one `apply()` that changes them. The browser and the server run the same file. `apply()` returns the inverse operations, and undo, rebase and restore are all built from those.
- `public/js/sync.js` applies edits at once, and when someone else's edit was ordered first, takes the unsaved ones back and replays them on top.
- `server/worker.js` is the room: it checks, orders, saves (SQLite) and sends edits.
- `presence/presence.c` is the presence session. The room fills in who each entry belongs to, so nobody can pose as someone else.
- `public/js/scene.js` turns a view into geometry and draws it to a canvas or to SVG with the same code.
- `public/js/dom.js` describes each panel from state on every change and patches the page.

## Limits and choices

- **Relationship rules are derived, not copied.** `tools/derive-relations.mjs` builds `relations.js` from the ArchiMate 3.2 table in [Archi](https://github.com/archimatetool/archi) (MIT, Copyright Phillip Beauvoir and Jean-Baptiste Sarrodie), merging the element types that version 4 merged and adding the published version 4 changes. It has not been compared with Appendix B of the standard.
- **Exchange files are written in the 3.x format,** the newest one found when this was built. Version 4 types become the closest 3.x type, and the exact type, specialization and multiplicity travel as properties. This editor reads them back; other tools show them as properties. Icon notation and line widths are kept only in the JSON export.
- A model holds up to 40,000 records. History keeps the newest 5,000 changes.
- Archi files that contain images are zip archives and are not read. Export those from Archi to the exchange format first.

ArchiMate is a registered trademark of The Open Group. This editor is not affiliated with The Open Group or with the Archi tool.
