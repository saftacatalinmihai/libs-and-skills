// The model exists twice: in JavaScript for the browser and in C for the server. This sends
// long random streams of operations, valid ones and nonsense, to the server and applies the
// same ones here. After each stream both must hold exactly the same model.
import test from "node:test";
import assert from "node:assert/strict";
import { TABLES, apply, cleanOps, createModel, withDefaults } from "../public/js/model.js";
import { createOn, startServer } from "./server.js";

const server = await startServer();
test.after(() => server.stop());

function randomFrom(seed) {
  const next = () => { seed = (seed + 0x6d2b79f5) | 0; let t = Math.imul(seed ^ (seed >>> 15), 1 | seed); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
  const pick = (list) => list[Math.floor(next() * list.length)];
  return { next, pick, chance: (p) => next() < p, whole: (n) => Math.floor(next() * n) };
}

const TEXTS = ["", "Clerk", "Zażółć gęślą jaźń", "日本語 😀", "\u0000\u0001\u001f\u007f\u2028", "a\"b\\c/d\b\f\n\r\t", "\ud800", "x\udc00y", "x".repeat(1000), "y".repeat(1001), "😀".repeat(500), "😀".repeat(501), "é".repeat(200), "é".repeat(201), "</script>", "__proto__"];
const NUMBERS = [0, -0, 1, -1, 4, 3.999, 12, 72, 72.5, 6, 0.1, 1e6, -1e6, 1000000.5, 1e21, 1e-7, 123456789.125, 1e12, 5e-324, 20000, 20001, 1.7976931348623157e308, 0.1 + 0.2, 100, 200];
const NONSENSE = [null, true, false, 0, "", [], {}, [[]], [[1, 2, 3]], { a: 1 }, "x", -5, [["a", "b"]], [["a", 1]], [[1, 2]], [[1, "2"]], [["k", "v"], ["", ""]]];

// Writes JSON the way other programs might: escapes, spaces, exponents, keys twice.
function write(value, r) {
  const space = () => (r.chance(0.05) ? r.pick([" ", "\n", "\t ", "\r\n"]) : "");
  if (typeof value === "string") {
    let out = '"';
    for (let i = 0; i < value.length; i++) {
      if (r.chance(0.03)) out += "\\u" + value.charCodeAt(i).toString(16).padStart(4, "0")[r.chance(0.5) ? "toUpperCase" : "toString"]();
      else if (value[i] === "/" && r.chance(0.5)) out += "\\/";
      else { const c = String.fromCodePoint(value.codePointAt(i)); out += JSON.stringify(c).slice(1, -1); i += c.length - 1; }
    }
    return out + '"';
  }
  if (typeof value === "number") return Object.is(value, -0) ? "-0" : r.chance(0.2) ? value.toExponential() : r.chance(0.1) && Number.isInteger(value) && Math.abs(value) < 1e9 ? value + ".00" : JSON.stringify(value);
  if (Array.isArray(value)) return "[" + space() + value.map((v) => write(v, r)).join(space() + "," + space()) + space() + "]";
  if (value && typeof value === "object") return "{" + space() + Object.entries(value).map(([k, v]) => write(k, r) + space() + ":" + space() + (r.chance(0.02) ? "null," + write(k, r) + ":" : "") + write(v, r)).join(",") + "}";
  return JSON.stringify(value);
}

function randomOps(r, ids) {
  const id = (table) => (r.chance(0.02) ? r.pick(["", "nobody", "__proto__", "a b", "x".repeat(121), 5]) : table + r.whole(ids));
  const text = () => r.pick(TEXTS), number = () => r.pick(NUMBERS), either = (a, b) => (r.chance(0.8) ? a : b);
  const spoil = (record) => { if (r.chance(0.04)) record[r.pick(Object.keys(record))] = r.pick(NONSENSE); if (r.chance(0.05)) record.unknown = 1; return record; };
  const figure = () => id(r.chance(0.8) ? "node" : "edge");
  const properties = () => Array.from({ length: r.whole(3) }, () => [text(), text()]);
  const make = {
    info: () => ({ name: text(), documentation: text() }),
    element: () => ({ type: r.pick(["Goal", "Role", "Process", "Grouping", "Wrong"]), name: text(), documentation: text(), specialization: text(), properties: properties() }),
    relation: () => ({ type: r.pick(["Association", "Flow", "Access", "Serving"]), source: id(either("element", "relation")), target: id(either("element", "relation")), name: text(), access: r.pick(["Access", "Read", "ReadWrite", "no"]), strength: r.pick(["", "+", "x".repeat(21)]), directed: r.chance(0.5), sourceMultiplicity: r.pick(["", "1", "0..*", "1..", "3..2", "*"]), targetMultiplicity: r.pick(["", "1..1", "01", "a"]) }),
    view: () => ({ name: text(), viewpoint: r.pick(["", "Layered", "nope"]), properties: properties() }),
    node: () => ({ view: id("view"), kind: r.pick(["element", "note", "group"]), element: id("element"), parent: r.chance(0.5) ? "" : id("node"), x: number(), y: number(), w: r.pick([4, 100, 20000, 3]), h: r.pick([4, 100, 20000, 20001]), z: number(), text: text(), fill: r.pick(["", "#aAbBcC", "#abc", "red"]), fontSize: number(), figure: r.pick(["box", "icon", "ball"]) }),
    edge: () => ({ view: id("view"), relation: r.chance(0.4) ? "" : id("relation"), source: figure(), target: figure(), bends: Array.from({ length: r.whole(4) }, () => [number(), number()]), width: r.pick([1, 2, 6, 7]), showLabel: r.chance(0.7), line: r.pick(["", "#001122"]) }),
  };
  return Array.from({ length: 1 + r.whole(12) }, () => {
    const table = r.chance(0.002) ? "nothing" : r.pick(TABLES), verb = r.chance(0.002) ? "put" : r.chance(0.1) ? "del" : r.chance(0.5) ? "add" : "set";
    const key = table === "info" ? "model" : id(table), body = (make[table] ?? make.view)();
    if (table === "info" && verb !== "set" && r.chance(0.9)) return ["set", "info", "model", body];
    if (verb === "del") return ["del", table, key];
    if (verb === "set") for (const name of Object.keys(body)) if (r.chance(0.6)) delete body[name];
    // Most records must be possible, or nothing would ever build up.
    if (table === "node" && r.chance(0.8)) Object.assign(body, { x: 10.5, y: 20, w: 100, h: 50 });
    return [verb, table, key, Object.keys(body).length ? spoil(body) : body];
  });
}

// Says where two models differ, instead of printing both.
function same(actual, expected, what) {
  if (actual === expected) return;
  let at = 0;
  while (actual[at] === expected[at]) at++;
  assert.fail(`${what}: ...${JSON.stringify(actual.slice(Math.max(0, at - 150), at + 80))} should be ...${JSON.stringify(expected.slice(Math.max(0, at - 150), at + 80))}`);
}
const dump = (model) => JSON.stringify(TABLES.map((t) => [...model[t]].sort((a, b) => (a[0] < b[0] ? -1 : 1))));

export async function fetchModel(url, { id, edit }) {
  const response = await fetch(`${url}/api/models/${id}/snapshot`, { headers: { authorization: "Bearer " + edit } });
  assert.equal(response.status, 200);
  const [header, ...lines] = (await response.text()).trim().split("\n").map((line) => JSON.parse(line)), model = createModel();
  let count = 0;
  for (const [table, ...row] of lines) for (let i = 0; i < row.length; i += 2, count++) model.put(table, row[i], withDefaults(table, row[i + 1]));
  assert.equal(header.records, count, "the record count is right");
  return { model, version: header.version };
}

for (const [seed, ids, rounds] of [[1, 6, 700], [2, 25, 700], [3, 120, 700], [4, 3, 700]]) test(`random edits, seed ${seed}`, async () => {
  const r = randomFrom(seed), made = await createOn(server.url), model = createModel(), states = [dump(model)];
  const socket = new WebSocket(server.url.replace("http", "ws") + `/api/models/${made.id}/socket`), waiting = [];
  let wake = null, closed = null;
  socket.onmessage = ({ data }) => { waiting.push(JSON.parse(data)); wake?.(); };
  socket.onclose = (event) => { closed = event; wake?.(); };
  const answer = async (...kinds) => {
    for (;;) {
      while (waiting.length) { const message = waiting.shift(); if (kinds.includes(message.t)) return message; }
      if (closed) throw new Error("closed: " + closed.code + " " + closed.reason);
      await new Promise((resolve) => (wake = resolve));
    }
  };
  await new Promise((resolve) => (socket.onopen = resolve));
  socket.send(JSON.stringify({ t: "join", key: made.edit, since: -1, name: "Test", color: "#112233" }));
  await answer("ready");
  let accepted = 0;
  for (let i = 0; i < rounds; i++) {
    const raw = write(randomOps(r, ids), r), ops = cleanOps(JSON.parse(raw));
    socket.send(`{"t":"txn","id":"t${i}","label":"x","ops":${raw}}`);
    const got = await answer("ack", "reject");
    assert.equal(got.t, ops ? "ack" : "reject", `edit ${i} is judged alike: ${raw.slice(0, 2000)}`);
    if (!ops) continue;
    apply(model, ops);
    states.push(dump(model));
    accepted++;
    assert.equal(got.version, accepted);
  }
  const theirs = await fetchModel(server.url, made);
  same(dump(theirs.model), dump(model), "both sides hold the same model");
  // Going back applies every inverse the server kept, so it proves those too.
  for (const version of [accepted - 100, Math.floor(accepted / 2), 0]) {
    socket.send(JSON.stringify({ t: "restore", version }));
    const notice = await answer("notice");
    assert.match(notice.text, /restored/);
    // The snapshot from before is still in use, with the edits since; a new visitor gets both.
    const since = await fetchModel(server.url, made);
    const visitor = new WebSocket(server.url.replace("http", "ws") + `/api/models/${made.id}/socket`);
    await new Promise((resolve, reject) => {
      visitor.onerror = reject;
      visitor.onopen = () => visitor.send(JSON.stringify({ t: "join", key: made.view, since: since.version }));
      visitor.onmessage = ({ data }) => {
        const message = JSON.parse(data);
        if (message.t === "txns") for (const { ops } of message.list) apply(since.model, ops.map((op) => (op[0] === "add" ? ["add", op[1], op[2], withDefaults(op[1], op[3])] : op)));
        if (message.t === "ready") resolve();
      };
    });
    visitor.close();
    same(dump(since.model), states[version], "version " + version + " is back exactly");
  }
  socket.close();
});
