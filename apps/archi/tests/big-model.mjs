// Makes a large model on a running server and prints its link.
//   node tests/big-model.mjs one 100000      that many elements and lines, all in one view
//   node tests/big-model.mjs many 100000     that many elements and that many views
//   node tests/big-model.mjs real 1000000    that many elements, in views of 100
import { ELEMENTS } from "../public/js/metamodel.js";
import { permitted } from "../public/js/relations.js";

const [kind = "one", count = "100000"] = process.argv.slice(2);
const N = Number(count), BASE = process.env.ARCHI_URL ?? "http://localhost:8788";
let seed = 11;
const random = (n) => (seed = (seed * 1103515245 + 12345) & 0x7fffffff) % n;
const WORDS = "Claim Billing Customer Payment Order Ledger Portal Risk Policy Broker Fleet Station Ticket Archive Gateway Identity Report Contract Supplier Invoice".split(" ");

// The operations are made while they are sent, so the size is not limited by memory here.
function* operations() {
  const type = new Uint8Array(N), target = new Int32Array(N).fill(-1);
  for (let i = 0; i < N; i++) { type[i] = random(ELEMENTS.length); yield ["add", "element", "e" + i, { type: ELEMENTS[type[i]].type, name: `${WORDS[random(20)]} ${ELEMENTS[type[i]].label.toLowerCase()} ${i}` }]; }
  const side = Math.ceil(Math.sqrt(N)), block = (i) => Math.floor(i / 100);
  for (let i = 0; i < N; i++) { // mostly between neighbours in the grid, some far away
    const j = random(50) === 0 ? random(N) : random(2) ? i + 1 : i + (kind === "real" ? 10 : side);
    if (j >= N || j === i) continue;
    const types = permitted(ELEMENTS[type[i]].type, ELEMENTS[type[j]].type);
    target[i] = j;
    yield ["add", "relation", "r" + i, { type: types[random(types.length)], source: "e" + i, target: "e" + j }];
  }
  const box = (i, x, y) => ({ kind: "element", element: "e" + i, x, y, w: 140, h: 60 });
  if (kind === "one") {
    yield ["add", "view", "v0", { name: "Everything" }];
    for (let i = 0; i < N; i++) yield ["add", "node", "n" + i, { view: "v0", ...box(i, (i % side) * 200, Math.floor(i / side) * 120), z: i }];
    for (let i = 0; i < N; i++) if (target[i] >= 0) yield ["add", "edge", "l" + i, { view: "v0", relation: "r" + i, source: "n" + i, target: "n" + target[i] }];
  } else if (kind === "many") {
    for (let i = 0; i < N; i++) yield ["add", "view", "v" + i, { name: `${WORDS[random(20)]} view ${i}` }];
    for (let i = 0; i < N; i++) if (target[i] >= 0) {
      yield ["add", "node", "a" + i, { view: "v" + i, ...box(i, 0, 0) }];
      yield ["add", "node", "b" + i, { view: "v" + i, ...box(target[i], 300, 100) }];
      yield ["add", "edge", "l" + i, { view: "v" + i, relation: "r" + i, source: "a" + i, target: "b" + i }];
    }
  } else {
    for (let i = 0; i < N; i += 100) yield ["add", "view", "v" + block(i), { name: `${WORDS[random(20)]} view ${block(i)}` }];
    for (let i = 0; i < N; i++) yield ["add", "node", "n" + i, { view: "v" + block(i), ...box(i, (i % 10) * 200, Math.floor((i % 100) / 10) * 120), z: i }];
    for (let i = 0; i < N; i++) if (target[i] >= 0 && block(target[i]) === block(i)) yield ["add", "edge", "l" + i, { view: "v" + block(i), relation: "r" + i, source: "n" + i, target: "n" + target[i] }];
  }
}

const { id, edit } = await fetch(BASE + "/api/models", { method: "POST" }).then((r) => r.json());
const socket = new WebSocket(`${BASE.replace("http", "ws")}/api/models/${id}/socket`), source = operations(), from = Date.now();
let records = 0, sent = 0, answered = 0, ended = false;
const more = () => {
  while (!ended && sent - answered < 32) {
    const ops = [];
    while (ops.length < 500) { const { value, done } = source.next(); if (done) { ended = true; break; } ops.push(value); }
    if (ops.length) socket.send(JSON.stringify({ t: "txn", id: "big-" + sent++, label: "Import", ops }));
    records += ops.length;
  }
  if (ended && sent === answered) {
    console.log(`${records} records in ${((Date.now() - from) / 1000).toFixed(1)} s`);
    console.log(`${BASE}/m/${id}#${edit}`);
    process.exit(0);
  }
};
socket.onopen = () => socket.send(JSON.stringify({ t: "join", key: edit, since: -1, name: "Loader", color: "#336699" }));
socket.onclose = (event) => { console.error("closed", event.code, event.reason); process.exit(1); };
socket.onmessage = ({ data }) => {
  const message = JSON.parse(data);
  if (message.t === "reject") { console.error(message.reason); process.exit(1); }
  if (message.t === "ack") answered++;
  if (message.t === "ready" || message.t === "ack") more();
};
