// Runs the real client code against a room on a real server.
import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { createSync } from "../public/js/sync.js";
import { createPresence, FLAG, hashId } from "../public/js/presence.js";
import { createOn, startServer } from "./server.js";

const server = await startServer(), BASE = server.url;
test.after(() => server.stop());
const wasm = readFileSync(new URL("../public/presence.wasm", import.meta.url));
const until = async (what, check) => {
  for (const end = Date.now() + 6000; Date.now() < end;) { if (check()) return; await new Promise((r) => setTimeout(r, 15)); }
  assert.fail("timed out: " + what);
};
const open = (id, key, name) => {
  const client = { peers: new Map(), notices: [], log: null, presence: null };
  client.sync = createSync({
    url: BASE.replace("http", "ws") + `/api/models/${id}/socket`, key, person: { name, color: "#336699" },
    onChange() {}, onStatus() {}, onNotice: (text) => client.notices.push(text), onLog: (rows) => (client.log = rows),
    onPeers: (peers) => { client.peers = peers; client.presence?.setActive(peers.size > 1); },
    onPresence: (bytes) => client.presence?.receive(bytes), onPresenceReset: () => client.presence?.reset(),
  });
  return client;
};
const dump = ({ sync }) => JSON.stringify(["info", "element", "relation", "view", "node"].map((t) => [...sync.model[t]].sort((a, b) => (a[0] < b[0] ? -1 : 1))));
const settled = (...clients) => until("everything saved", () => clients.every((c) => c.sync.status === "saved" && c.sync.version === clients[0].sync.version));

test("room", async (t) => {
  const { id, edit, view } = await createOn(BASE);
  const ann = open(id, edit, "Ann"), bob = open(id, edit, "Bob"), eve = open(id, view, "Eve");
  t.after(() => [ann, bob, eve].forEach((c) => c.sync.stop()));
  await until("all joined", () => ann.peers.size === 3 && eve.sync.version >= 0);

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
    // Bob opens another view: they stop seeing each other, but the list of views knows where he is.
    ann.presence.update(state(x));
    bob.presence.update({ ...state(-1), view: "v2" });
    await until("Bob is gone from Ann's view", () => ann.presence.sample(0.015).people.every((p) => p.peer !== bob.sync.peer) && ann.peers.get(bob.sync.peer).view === hashId("v2"));
    bob.presence.update(state(-1));
    await until("and back", () => ann.presence.sample(0.015).people.some((p) => p.peer === bob.sync.peer) && bob.presence.sample(0.015).people.some((p) => p.peer === ann.sync.peer));
    // Only people who follow someone are told what is on that person's screen.
    const moved = { ...state(x), cameraX: 700, cameraW: 555 };
    ann.presence.update(moved);
    bob.presence.update({ ...state(-1), follow: ann.sync.peer });
    await until("Bob has Ann's screen", () => bob.presence.sample(0.015).people.some((p) => p.peer === ann.sync.peer && p.cameraX === 700 && p.cameraW === 555));
    ann.sync.stop();
    await until("Ann's pointer goes away when she leaves", () => {
      bob.presence.update(state(-1));
      return !bob.presence.sample(0.015).people.some((p) => p.peer === ann.sync.peer) && !bob.peers.has(ann.sync.peer);
    });
  });
});

test("merged undo uses rebased values and keeps later changes to the same field", async (t) => {
  const { id, edit } = await createOn(BASE);
  const ann = open(id, edit, "Ann"), bob = open(id, edit, "Bob");
  t.after(() => { ann.sync.stop(); bob.sync.stop(); });
  await settled(ann, bob);
  const fields = (values) => [["set", "info", "model", values]];
  const info = () => ann.sync.model.info.get("model");
  // Hold Ann's typing so Bob's rename arrives before both of her edits.
  const send = WebSocket.prototype.send, held = [];
  const delay = t.mock.method(WebSocket.prototype, "send", function (data) {
    if (typeof data === "string" && data.includes('"label":"Typing"')) held.push(() => send.call(this, data));
    else send.call(this, data);
  });
  ann.sync.commit("Typing", fields({ name: "A" }), "name");
  ann.sync.commit("Typing", fields({ name: "Ann" }), "name");
  bob.sync.commit("Rename", fields({ name: "Bob" }));
  await until("Ann rebased", () => ann.sync.version === 1);
  delay.mock.restore();
  for (const deliver of held) deliver();
  await settled(ann, bob);
  assert.equal(info().name, "Ann");
  ann.sync.undo();
  await settled(ann, bob);
  assert.equal(info().name, "Bob");
  ann.sync.redo();
  await settled(ann, bob);
  assert.equal(info().name, "Ann");

  ann.sync.commit("Edit", fields({ name: "New", documentation: "Draft" }));
  await settled(ann, bob);
  bob.sync.commit("Rename", fields({ name: "Final" }));
  await settled(ann, bob);
  ann.sync.undo();
  await settled(ann, bob);
  assert.deepEqual(info(), { name: "Final", documentation: "" });
  assert.equal(dump(ann), dump(bob));
});

test("snapshot reconnect keeps offline edits and skips a committed edit whose ack was lost", async (t) => {
  const { id, edit } = await createOn(BASE);
  const send = WebSocket.prototype.send;
  let first, loaded, sent = 0;
  t.mock.method(WebSocket.prototype, "send", function (data) {
    if (typeof data === "string" && data.startsWith("{")) {
      const m = JSON.parse(data);
      if (m.t === "join" && m.name === "Ann") first ??= this;
      if (m.t === "loaded") loaded = m;
      if (m.label === "Lost ack") sent++;
    }
    send.call(this, data);
  });
  const ann = open(id, edit, "Ann"), bob = open(id, edit, "Bob");
  t.after(() => { ann.sync.stop(); bob.sync.stop(); });
  await settled(ann, bob);
  first.onmessage = () => {}; // the room saves Ann's edit, but she hears nothing
  const rename = (name) => [["set", "info", "model", { name }]];
  ann.sync.commit("Lost ack", rename("Ann"));
  const pendingId = ann.sync.pending[0].id;
  await until("Bob sees Ann's edit", () => bob.sync.version === 1);
  for (let i = 0; i < 501; i++) bob.sync.commit("Rename", rename("Bob " + i));
  await until("past the replay limit", () => bob.sync.version === 502);
  first.close();
  await until("Ann offline", () => ann.sync.status === "offline");
  ann.sync.commit("Offline", [["set", "info", "model", { documentation: "Keep me" }]]);
  await settled(ann, bob);
  assert.deepEqual(loaded.pending, [pendingId]);
  assert.equal(sent, 1);
  assert.equal(ann.sync.version, 503);
  assert.deepEqual(ann.sync.model.info.get("model"), { name: "Bob 500", documentation: "Keep me" });
  assert.equal(dump(ann), dump(bob));
});

test("a crowd that edits the same things ends up with the same model", async () => {
  const { id, edit } = await createOn(BASE), crowd = Array.from({ length: 70 }, (_, i) => open(id, edit, "Person " + i));
  await until("everyone in", () => crowd.every((c) => c.peers.size === 70));
  for (let i = 0; i < 6; i++) {
    crowd.forEach((c, n) => {
      c.sync.commit("Add", [["add", "element", `e${n % 9}`, { type: "Goal", name: "", documentation: "", specialization: "", properties: [] }]]);
      c.sync.commit("Rename", [["set", "element", `e${(n * i) % 9}`, { name: `${n} ${i}` }]]);
      if (n % 23 === i) c.sync.commit("Delete", [["del", "element", `e${n % 9}`]]);
      if (n % 11 === i) c.sync.undo();
    });
    await new Promise((r) => setTimeout(r, 7));
  }
  await settled(...crowd);
  for (const c of crowd) { assert.equal(dump(c), dump(crowd[0])); assert.equal(c.notices.length, 0); }
  crowd.forEach((c) => c.sync.stop());
});
