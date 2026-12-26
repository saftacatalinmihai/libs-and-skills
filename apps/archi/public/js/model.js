// The model: five tables of flat records, and the one function that changes them.
// This file runs unchanged in the browser and in the room on the server. Both apply the
// same operations in the same order, so both end up with the same model.
//
// Operations:
//   ["add", table, id, record]   create. Does nothing if the id exists.
//   ["set", table, id, fields]   merge fields. Does nothing if the record is gone.
//   ["del", table, id]           delete, with everything that depends on it.
//
// A transaction is a list of operations. apply() returns the inverse list, which is what
// undo, optimistic rebase and history restore are all made of.
import { ACCESS_TYPES, CONCEPTS, RELATIONS, VIEWPOINTS, multiplicityOk } from "./metamodel.js";

export const TABLES = ["info", "element", "relation", "view", "node", "edge"];
export const LIMITS = { records: 40000, ops: 400, bytes: 900000 };

export function createModel() {
  const model = {};
  for (const table of TABLES) model[table] = new Map();
  model.info.set("model", { name: "Untitled model", documentation: "" });
  return model;
}

let idCounter = 0;
const idSeed = () => crypto.getRandomValues(new Uint32Array(2)).reduce((text, n) => text + n.toString(36).padStart(7, "0"), "");
let idPrefix = "";
export function newId() {
  idPrefix ||= idSeed();
  return "i" + idPrefix + (idCounter++).toString(36);
}

// ---- Field checks. Every value from a file or the network goes through these. ----

const text = (max) => (v) => typeof v === "string" && v.length <= max;
const number = (low, high) => (v) => typeof v === "number" && v >= low && v <= high;
const oneOf = (values) => (v) => values.includes(v);
const flag = (v) => v === true || v === false;
const id = (v) => typeof v === "string" && /^[\w.\-]{1,120}$/.test(v) && v !== "__proto__";
const idOrEmpty = (v) => v === "" || id(v);
const color = (v) => v === "" || (typeof v === "string" && /^#[0-9a-fA-F]{6}$/.test(v));
const properties = (v) => Array.isArray(v) && v.length <= 200 &&
  v.every((p) => Array.isArray(p) && p.length === 2 && text(400)(p[0]) && text(8000)(p[1]));
const points = (v) => Array.isArray(v) && v.length <= 60 &&
  v.every((p) => Array.isArray(p) && p.length === 2 && coordinate(p[0]) && coordinate(p[1]));
const coordinate = number(-1e6, 1e6);
const size = number(4, 20000);
const NAME = text(1000), LONG = text(60000);

// field: [check, default]. A field without a default is required.
const FIELDS = {
  info: { name: [NAME, ""], documentation: [LONG, ""] },
  element: {
    type: [(v) => CONCEPTS.has(v)], name: [NAME, ""], documentation: [LONG, ""],
    specialization: [text(200), ""], properties: [properties, []],
  },
  relation: {
    type: [(v) => RELATIONS.has(v)], source: [id], target: [id],
    name: [NAME, ""], documentation: [LONG, ""], specialization: [text(200), ""], properties: [properties, []],
    sourceMultiplicity: [(v) => typeof v === "string" && multiplicityOk(v), ""],
    targetMultiplicity: [(v) => typeof v === "string" && multiplicityOk(v), ""],
    access: [oneOf(ACCESS_TYPES), "Access"], strength: [text(20), ""], directed: [flag, false],
  },
  view: { name: [NAME, ""], documentation: [LONG, ""], viewpoint: [(v) => VIEWPOINTS.has(v), ""], properties: [properties, []] },
  // An element node shows `element`. A note or group node has its own text.
  node: {
    view: [id], kind: [oneOf(["element", "note", "group"])], element: [idOrEmpty, ""], parent: [idOrEmpty, ""],
    x: [coordinate], y: [coordinate], w: [size], h: [size], z: [number(-1e12, 1e12), 0],
    text: [LONG, ""], fill: [color, ""], line: [color, ""], ink: [color, ""],
    fontSize: [number(6, 72), 12], figure: [oneOf(["box", "icon"]), "box"],
  },
  // An edge shows `relation`, or is a plain note connector when relation is "".
  // source and target are nodes, or edges for a relationship to a relationship.
  edge: {
    view: [id], relation: [idOrEmpty, ""], source: [id], target: [id], bends: [points, []],
    line: [color, ""], width: [number(1, 6), 1], showLabel: [flag, true],
  },
};
const isDefault = (value, fallback) => value === fallback || (Array.isArray(value) && value.length === 0 && Array.isArray(fallback));

// Keep the known, valid fields. Returns null if a required one is missing or wrong.
export function cleanRecord(table, raw) {
  const out = {};
  for (const [name, [check, fallback]] of Object.entries(FIELDS[table])) {
    const value = Object.hasOwn(raw, name) ? raw[name] : undefined;
    if (value !== undefined && check(value)) out[name] = value;
    else if (fallback !== undefined) out[name] = fallback;
    else return null;
  }
  return out;
}

function cleanFields(table, raw) {
  const out = {};
  for (const [name, [check]] of Object.entries(FIELDS[table])) {
    if (Object.hasOwn(raw, name) && check(raw[name])) out[name] = raw[name];
  }
  return out;
}

// Check the shape of a transaction from outside. Returns clean operations, or null.
export function cleanOps(raw) {
  if (!Array.isArray(raw) || raw.length === 0 || raw.length > LIMITS.ops) return null;
  const ops = [];
  for (const op of raw) {
    if (!Array.isArray(op) || !TABLES.includes(op[1]) || !id(op[2])) return null;
    const [verb, table, key, body] = op;
    if (table === "info" && (verb !== "set" || key !== "model")) return null;
    if (verb === "del") { ops.push(["del", table, key]); continue; }
    if (body === null || typeof body !== "object" || Array.isArray(body)) return null;
    const clean = verb === "add" ? cleanRecord(table, body) : verb === "set" ? cleanFields(table, body) : null;
    if (!clean) return null;
    ops.push([verb, table, key, clean]);
  }
  return ops;
}

// ---- Applying ----

const isConcept = (model, key) => model.element.has(key) || model.relation.has(key);
const isFigure = (model, key, view) => (model.node.get(key) ?? model.edge.get(key))?.view === view;

// Would the record leave the model consistent? If not, the operation is skipped, on every
// machine alike. This is how "you deleted it while I was connecting to it" resolves.
function consistent(model, table, key, r) {
  if (table === "relation") return r.source !== key && r.target !== key && isConcept(model, r.source) && isConcept(model, r.target);
  if (table === "node") {
    if (!model.view.has(r.view)) return false;
    if (r.kind === "element" && !model.element.has(r.element)) return false;
    for (let up = r.parent, depth = 0; up !== ""; depth++) {
      const parent = model.node.get(up);
      if (!parent || parent.view !== r.view || up === key || depth > 100) return false;
      up = parent.parent;
    }
    return true;
  }
  if (table === "edge") {
    return model.view.has(r.view) && (r.relation === "" || model.relation.has(r.relation)) &&
      r.source !== key && r.target !== key && isFigure(model, r.source, r.view) && isFigure(model, r.target, r.view);
  }
  return true;
}

// Everything that cannot exist without this record.
function dependents(model, table, key) {
  const out = [];
  const collect = (other, test) => { for (const [k, r] of model[other]) if (test(r)) out.push([other, k]); };
  if (table === "element" || table === "relation") collect("relation", (r) => r.source === key || r.target === key);
  if (table === "element") collect("node", (r) => r.element === key);
  if (table === "relation") collect("edge", (r) => r.relation === key);
  if (table === "view") { collect("edge", (r) => r.view === key); collect("node", (r) => r.view === key); }
  if (table === "node") collect("node", (r) => r.parent === key);
  if (table === "node" || table === "edge") collect("edge", (r) => r.source === key || r.target === key);
  return out;
}

// Apply operations in place. Returns { inverse, changed }: the operations that undo exactly
// what happened, and the records touched, as "table/id" strings.
export function apply(model, ops) {
  const inverse = [];
  const changed = new Set();
  const remove = (table, key) => {
    if (!model[table].has(key)) return;
    for (const [t, k] of dependents(model, table, key)) remove(t, k);
    inverse.push(["add", table, key, model[table].get(key)]);
    model[table].delete(key);
    changed.add(table + "/" + key);
  };
  for (const [verb, table, key, body] of ops) {
    const records = model[table];
    const before = records.get(key);
    if (verb === "del") { if (table !== "info") remove(table, key); continue; }
    if (verb === "add") {
      if (before || !consistent(model, table, key, body)) continue;
      records.set(key, body);
      inverse.push(["del", table, key]);
    } else {
      if (!before) continue;
      const after = { ...before, ...body };
      if (!consistent(model, table, key, after)) continue;
      const old = {};
      let differs = false;
      for (const name in body) {
        if (JSON.stringify(before[name]) !== JSON.stringify(body[name])) { old[name] = before[name]; differs = true; }
      }
      if (!differs) continue;
      records.set(key, after);
      inverse.push(["set", table, key, old]);
    }
    changed.add(table + "/" + key);
  }
  inverse.reverse();
  return { inverse, changed };
}

// ---- Whole models as plain JSON, in an order that can be added back record by record ----

function inDependencyOrder(records, needs) {
  const out = [];
  const state = new Set();
  const visit = (key) => {
    if (state.has(key) || !records.has(key)) return;
    state.add(key);
    for (const need of needs(records.get(key))) visit(need);
    out.push(key);
  };
  for (const key of records.keys()) visit(key);
  return out;
}

export function modelToOps(model) {
  const ops = [["set", "info", "model", model.info.get("model")]];
  const add = (table, keys) => { for (const key of keys) ops.push(["add", table, key, model[table].get(key)]); };
  add("element", model.element.keys());
  add("relation", inDependencyOrder(model.relation, (r) => [r.source, r.target]));
  add("view", model.view.keys());
  add("node", inDependencyOrder(model.node, (r) => (r.parent ? [r.parent] : [])));
  add("edge", inDependencyOrder(model.edge, (r) => [r.source, r.target]));
  return ops;
}

// Drop default values: smaller files, messages and rows. cleanRecord() puts them back.
export function compactOps(ops) {
  return ops.map((op) => {
    if (op[0] !== "add") return op;
    const fields = FIELDS[op[1]];
    return [op[0], op[1], op[2], Object.fromEntries(Object.entries(op[3]).filter(([k, v]) => !isDefault(v, fields[k][1])))];
  });
}

// Split a long list so each part fits one message.
export function splitOps(ops) {
  const parts = [];
  let part = [], bytes = 0;
  for (const op of ops) {
    const length = JSON.stringify(op).length * 3; // worst case UTF-8
    if (part.length > 0 && (part.length >= LIMITS.ops || bytes + length > LIMITS.bytes)) { parts.push(part); part = []; bytes = 0; }
    part.push(op);
    bytes += length;
  }
  if (part.length > 0) parts.push(part);
  return parts;
}

export const recordCount = (model) => TABLES.reduce((sum, table) => sum + model[table].size, 0);
