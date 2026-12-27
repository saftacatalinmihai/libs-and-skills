import test from "node:test";
import assert from "node:assert/strict";
import { apply, cleanOps, compactOps, createModel, modelToOps, splitOps } from "../public/js/model.js";
import { permitted } from "../public/js/relations.js";
import { ELEMENTS, multiplicityOk } from "../public/js/metamodel.js";

const run = (model, raw) => { const ops = cleanOps(raw); assert.ok(ops, "ops are well formed"); return apply(model, ops); };
const snapshot = (model) => JSON.stringify(Object.values(model).map((t) => [...t].sort((a, b) => (a[0] < b[0] ? -1 : 1))));
const base = () => {
  const model = createModel();
  run(model, [
    ["add", "element", "a", { type: "Role", name: "Clerk" }],
    ["add", "element", "b", { type: "Process", name: "Handle claim" }],
    ["add", "relation", "r", { type: "Assignment", source: "a", target: "b" }],
    ["add", "relation", "rr", { type: "Association", source: "a", target: "r" }],
    ["add", "view", "v", { name: "Main" }],
    ["add", "node", "g", { view: "v", kind: "group", x: 0, y: 0, w: 400, h: 300 }],
    ["add", "node", "na", { view: "v", kind: "element", element: "a", parent: "g", x: 10, y: 10, w: 120, h: 55 }],
    ["add", "node", "nb", { view: "v", kind: "element", element: "b", x: 210, y: 10, w: 120, h: 55 }],
    ["add", "edge", "e", { view: "v", relation: "r", source: "na", target: "nb" }],
    ["add", "edge", "ee", { view: "v", relation: "rr", source: "na", target: "e" }],
  ]);
  return model;
};

test("deleting cascades and undo restores everything exactly", () => {
  for (const target of [["element", "a"], ["relation", "r"], ["view", "v"], ["node", "g"], ["edge", "e"]]) {
    const model = base(), before = snapshot(model);
    const { inverse } = run(model, [["del", ...target]]);
    assert.notEqual(snapshot(model), before);
    for (const edge of model.edge.values()) assert.ok(model.node.has(edge.source) && (model.node.has(edge.target) || model.edge.has(edge.target)));
    for (const relation of model.relation.values()) assert.ok(model.element.has(relation.source));
    apply(model, inverse);
    assert.equal(snapshot(model), before, target.join("/"));
  }
});

test("operations on missing or inconsistent records are skipped", () => {
  const model = base(), before = snapshot(model);
  const { changed } = run(model, [
    ["set", "element", "gone", { name: "x" }],
    ["add", "element", "a", { type: "Goal" }],
    ["add", "relation", "r2", { type: "Flow", source: "a", target: "gone" }],
    ["set", "node", "g", { parent: "na" }],
    ["add", "edge", "e2", { view: "v", source: "na", target: "nowhere" }],
  ]);
  assert.equal(changed.size, 0);
  assert.equal(snapshot(model), before);
});

test("hostile input is rejected or cleaned", () => {
  assert.equal(cleanOps("x"), null);
  assert.equal(cleanOps([["add", "nope", "a", {}]]), null);
  assert.equal(cleanOps([["add", "element", "a", { type: "BusinessProcess" }]]), null);
  assert.equal(cleanOps([["add", "element", "../a b", { type: "Goal" }]]), null);
  assert.equal(cleanOps([["del", "info", "model"]]), null);
  assert.equal(cleanOps([["set", "element", "__proto__", { name: "x" }]]), null);
  assert.equal(cleanOps([["add", "node", "n", { view: "v", kind: "note", x: NaN, y: 0, w: 10, h: 10 }]]), null);
  assert.deepEqual(cleanOps([["set", "node", "n", { x: 1e99, y: 5, fill: "red;}", hack: 1 }]]), [["set", "node", "n", { y: 5 }]]);
});

test("two people converge whatever order they edited in", () => {
  // Random operations, applied optimistically by two clients and rebased on the server order.
  let seed = 7;
  const random = (n) => (seed = (seed * 1103515245 + 12345) & 0x7fffffff) % n;
  const ids = ["a", "b", "c", "d"];
  const makeOp = () => {
    const pick = ids[random(4)];
    switch (random(6)) {
      case 0: return ["del", "element", pick];
      case 1: return ["add", "element", pick, { type: "Role", name: "n" + random(9) }];
      case 2: return ["set", "element", pick, { name: "s" + random(99) }];
      case 3: return ["add", "relation", "r" + random(5), { type: "Flow", source: pick, target: ids[random(4)] }];
      case 4: return ["add", "node", "n" + random(5), { view: "v", kind: "element", element: pick, x: random(100), y: 0, w: 50, h: 50, parent: random(2) ? "n" + random(5) : "" }];
      default: return ["set", "node", "n" + random(5), { x: random(100), parent: random(2) ? "n" + random(5) : "" }];
    }
  };
  for (let round = 0; round < 300; round++) {
    const server = createModel(), clients = [createModel(), createModel()];
    for (const m of [server, ...clients]) run(m, [["add", "view", "v", {}]]);
    const pending = clients.map((m) => Array.from({ length: 1 + random(4) }, () => { const ops = cleanOps([makeOp(), makeOp()]); return { ops, inverse: apply(m, ops).inverse }; }));
    const queue = pending.flatMap((list, who) => list.map((txn) => ({ who, txn })));
    queue.sort((x, y) => (x.who === y.who ? 0 : random(2) ? 1 : -1));
    for (const { who, txn } of queue) {
      apply(server, txn.ops);
      clients.forEach((m, i) => {
        for (const p of pending[i].toReversed()) apply(m, p.inverse);
        if (i === who) pending[i].splice(pending[i].indexOf(txn), 1);
        apply(m, txn.ops);
        for (const p of pending[i]) p.inverse = apply(m, p.ops).inverse;
      });
    }
    assert.equal(snapshot(clients[0]), snapshot(server));
    assert.equal(snapshot(clients[1]), snapshot(server));
  }
});

test("a model survives the round trip through compact operations", () => {
  const model = base(), copy = createModel();
  for (const part of splitOps(compactOps(modelToOps(model)))) run(copy, JSON.parse(JSON.stringify(part)));
  assert.equal(snapshot(copy), snapshot(model));
});

test("metamodel: 42 elements and spot checks of the permitted relationships", () => {
  assert.equal(ELEMENTS.length, 42);
  assert.ok(permitted("Role", "Process").includes("Assignment"));
  assert.ok(permitted("ApplicationComponent", "DataObject").includes("Assignment"));
  assert.ok(permitted("Node", "Path").includes("Realization"));
  assert.ok(!permitted("DataObject", "Process").includes("Triggering"));
  for (const { type } of ELEMENTS) {
    assert.ok(permitted(type, type).includes("Specialization"), type);
    for (const other of ELEMENTS) assert.ok(permitted(type, other.type).includes("Association"), type + " " + other.type);
  }
});

test("multiplicity", () => {
  for (const good of ["", "1", "*", "0..1", "1..*", "2..5"]) assert.ok(multiplicityOk(good), good);
  for (const bad of ["x", "5..2", "*..1", "1..", "-1"]) assert.ok(!multiplicityOk(bad), bad);
});
