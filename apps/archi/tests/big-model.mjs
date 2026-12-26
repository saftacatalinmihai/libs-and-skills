// Makes a large model on a running server and prints its link.
//   node tests/big-model.mjs one 100000     that many elements and lines, all in one view
//   node tests/big-model.mjs many 100000    that many elements and that many views
import { ELEMENTS } from "../public/js/metamodel.js";
import { permitted } from "../public/js/relations.js";
import { createSync } from "../public/js/sync.js";
import { cleanOps } from "../public/js/model.js";

const [kind = "one", count = "100000"] = process.argv.slice(2);
const N = Number(count), BASE = process.env.ARCHI_URL ?? "http://localhost:8787";
let seed = 11;
const random = (n) => (seed = (seed * 1103515245 + 12345) & 0x7fffffff) % n;
const WORDS = "Claim Billing Customer Payment Order Ledger Portal Risk Policy Broker Fleet Station Ticket Archive Gateway Identity Report Contract Supplier Invoice".split(" ");
const ops = [];
const type = Array.from({ length: N }, () => ELEMENTS[random(ELEMENTS.length)]);
for (let i = 0; i < N; i++) ops.push(["add", "element", "e" + i, { type: type[i].type, name: `${WORDS[random(20)]} ${type[i].label.toLowerCase()} ${i}` }]);
const side = Math.ceil(Math.sqrt(N));
const relations = [];
for (let i = 0; i < N; i++) { // mostly between neighbours in the grid, some far away
  const j = random(50) === 0 ? random(N) : random(2) ? i + 1 : i + side;
  if (j >= N || j === i) continue;
  const types = permitted(type[i].type, type[j].type), t = types[random(types.length)];
  relations.push([i, j]);
  ops.push(["add", "relation", "r" + i, { type: t, source: "e" + i, target: "e" + j }]);
}
const box = (i, x, y) => ({ kind: "element", element: "e" + i, x, y, w: 140, h: 60 });
if (kind === "one") {
  ops.push(["add", "view", "v0", { name: "Everything" }]);
  for (let i = 0; i < N; i++) ops.push(["add", "node", "n" + i, { view: "v0", ...box(i, (i % side) * 200, Math.floor(i / side) * 120), z: i }]);
  relations.forEach(([i, j]) => ops.push(["add", "edge", "l" + i, { view: "v0", relation: "r" + i, source: "n" + i, target: "n" + j }]));
} else {
  for (let i = 0; i < N; i++) ops.push(["add", "view", "v" + i, { name: `${WORDS[random(20)]} view ${i}` }]);
  relations.forEach(([i, j]) => ops.push(["add", "node", "a" + i, { view: "v" + i, ...box(i, 0, 0) }], ["add", "node", "b" + i, { view: "v" + i, ...box(j, 300, 100) }],
    ["add", "edge", "l" + i, { view: "v" + i, relation: "r" + i, source: "a" + i, target: "b" + i }]));
}
const clean = [];
for (let i = 0; i < ops.length; i += 500) clean.push(...cleanOps(ops.slice(i, i + 500)));

const { id, edit } = await fetch(BASE + "/api/models", { method: "POST" }).then((r) => r.json());
const from = Date.now();
await new Promise((resolve, reject) => {
  const sync = createSync({
    url: `${BASE.replace("http", "ws")}/api/models/${id}/socket`, key: edit, person: { name: "Loader", color: "#336699" },
    onChange() {}, onPeers() {}, onLog() {}, onPresence() {}, onPresenceReset() {}, onNotice: reject,
    onStatus(status) { if (status !== "saved") return; if (sync.sent) { sync.stop(); resolve(); } else { sync.sent = true; sync.commit("Import", clean); } },
  });
});
console.log(`${ops.length} records in ${((Date.now() - from) / 1000).toFixed(1)} s`);
console.log(`${BASE}/m/${id}#${edit}`);
process.exit(0);
