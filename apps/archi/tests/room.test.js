// Runs the real client code against a room. Start `node server/main.js` first, or set ARCHI_URL.
import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { createSync } from "../public/js/sync.js";
import { createPresence, FLAG, hashId } from "../public/js/presence.js";

const BASE = process.env.ARCHI_URL ?? "http://localhost:8787";
const up = await fetch(BASE + "/api/health").then((r) => r.ok, () => false);
const wasm = readFileSync(new URL("../public/presence.wasm", import.meta.url));
const until = async (what, check) => {
  for (const end = Date.now() + 6000; Date.now() < end;) { if (check()) return; await new Promise((r) => setTimeout(r, 15)); }
  assert.fail("timed out: " + what);
};
const open = (id, key, name) => {
  const client = { peers: [], notices: [], log: null, presence: null };
  client.sync = createSync({
    url: BASE.replace("http", "ws") + `/api/models/${id}/socket`, key, person: { name, color: "#336699" },
    onChange() {}, onStatus() {}, onNotice: (text) => client.notices.push(text), onLog: (rows) => (client.log = rows),
    onPeers: (peers) => { client.peers = peers; client.presence?.setActive(peers.length > 1); },
    onPresence: (bytes) => client.presence?.receive(bytes), onPresenceReset: () => client.presence?.reset(),
  });
  return client;
};
const create = () => fetch(BASE + "/api/models", { method: "POST" }).then((r) => r.json());
const dump = ({ sync }) => JSON.stringify(["info", "element", "relation", "view", "node"].map((t) => [...sync.model[t]].sort((a, b) => (a[0] < b[0] ? -1 : 1))));
const settled = (...clients) => until("everything saved", () => clients.every((c) => c.sync.status === "saved" && c.sync.version === clients[0].sync.version));

test("room", { skip: up ? false : "no server at " + BASE }, async (t) => {
  const { id, edit, view } = await create();
  const ann = open(id, edit, "Ann"), bob = open(id, edit, "Bob"), eve = open(id, view, "Eve");
  t.after(() => [ann, bob, eve].forEach((c) => c.sync.stop()));
  await until("all joined", () => ann.peers.length === 3 && eve.sync.version >= 0);

  await t.test("edits reach everyone and simultaneous edits converge", async () => {
    ann.sync.commit("Add", [["add", "element", "e1", { type: "Goal", name: "Grow", documentation: "", specialization: "", properties: [] }]]);
    await settled(ann, bob, eve);
    for (let i = 0; i < 40; i++) {
      ann.sync.commit("Rename", [["set", "element", "e1", { name: "ann " + i }]]);
      bob.sync.commit("Rename", [["set", "element", "e1", { name: "bob " + i }]]);
    }
    await settled(ann, bob, eve);
    assert.equal(dump(ann), dump(bob));
    assert.equal(dump(ann), dump(eve));
    assert.equal(ann.sync.version, 81);
  });

  await t.test("undo only takes back my own change", async () => {
    ann.sync.commit("Add", [["add", "element", "mine", { type: "Role", name: "", documentation: "", specialization: "", properties: [] }]]);
    bob.sync.commit("Add", [["add", "element", "theirs", { type: "Role", name: "", documentation: "", specialization: "", properties: [] }]]);
    await settled(ann, bob);
    ann.sync.undo();
    await settled(ann, bob);
    assert.ok(!bob.sync.model.element.has("mine") && bob.sync.model.element.has("theirs"));
    ann.sync.redo();
    await settled(ann, bob);
    assert.ok(bob.sync.model.element.has("mine"));
  });

  await t.test("a view link cannot edit, even by speaking the protocol directly", async () => {
    assert.equal(eve.sync.commit("Hack", [["del", "element", "e1"]]), false);
    assert.equal(eve.sync.editKey, "");
    const raw = new WebSocket(BASE.replace("http", "ws") + `/api/models/${id}/socket`);
    const heard = [];
    raw.onmessage = (e) => heard.push(e.data);
    await new Promise((r) => (raw.onopen = r));
    raw.send(JSON.stringify({ t: "join", key: view, name: "x", color: "#000000", since: -1 }));
    raw.send(JSON.stringify({ t: "txn", id: "x1", label: "", ops: [["del", "element", "e1"]] }));
    raw.send(JSON.stringify({ t: "restore", version: 0 }));
    await until("rejected", () => heard.filter((m) => String(m).includes('"reject"')).length === 2);
    assert.ok(!heard.some((m) => String(m).includes(edit)), "the edit key never reaches a viewer");
    raw.close();
    assert.ok(ann.sync.model.element.has("e1"));
  });

  await t.test("wrong key and unknown model are refused", async () => {
    const bad = open(id, "nope", "Mallory"), missing = open("AAAAAAAAAAAAAAAA", edit, "Mallory");
    await until("refused", () => bad.sync.status === "denied" && missing.sync.status === "missing");
  });

  await t.test("a late joiner and a restore see the same model", async () => {
    ann.sync.requestLog();
    await until("history", () => ann.log);
    assert.equal(ann.log[0].version, ann.sync.version);
    ann.sync.restore(1);
    await until("restored", () => bob.sync.model.element.size === 1 && bob.sync.model.element.get("e1").name === "Grow");
    const late = open(id, view, "Late");
    await settled(late, bob);
    assert.equal(dump(late), dump(bob));
    late.sync.stop();
  });

  await t.test("cursors travel through marshal_stream both ways", async () => {
    for (const c of [ann, bob]) {
      c.presence = await createPresence((bytes) => c.sync.sendPresence(bytes), wasm);
      c.presence.setActive(true);
    }
    const state = (x) => ({ view: "v1", flags: FLAG.POINTER, selection: ["n1"], x, y: 5, cameraW: 100 });
    let x = 0, seen = null;
    await until("Bob sees Ann's pointer", () => {
      x += 3;
      ann.presence.update(state(x));
      bob.presence.update(state(-1));
      seen = bob.presence.sample(0.015).people.find((p) => p.peer === ann.sync.peer);
      return seen && seen.x > 100;
    });
    assert.equal(seen.view, hashId("v1"));
    assert.deepEqual(seen.selection, [hashId("n1")]);
    ann.sync.stop();
    await until("Ann's pointer goes away when she leaves", () => {
      bob.presence.update(state(-1));
      return !bob.presence.sample(0.015).people.some((p) => p.peer === ann.sync.peer);
    });
  });
});
