// What a person can do to the model, as functions that build operations. Nothing here
// touches the screen; everything goes through app.commit(), so it all syncs and undoes.
import { CONCEPTS, STRUCTURAL, isJunction } from "./metamodel.js";
import { newId } from "./model.js";
import { permitted } from "./relations.js";
import { buildScene, sceneBounds } from "./scene.js";

export const GRID = 10;
export const snap = (v) => Math.round(v / GRID) * GRID;

export const blankElement = (type, name = "") => ({ type, name, documentation: "", specialization: "", properties: [] });
export const blankRelation = (type, source, target) => ({
  type, source, target, name: "", documentation: "", specialization: "", properties: [],
  sourceMultiplicity: "", targetMultiplicity: "", access: type === "Access" ? "Write" : "Access", strength: "", directed: false,
});
const blankNode = (view, kind) => ({ view, kind, element: "", parent: "", x: 0, y: 0, w: 140, h: 60, z: 0, text: "", fill: "", line: "", ink: "", fontSize: 12, figure: "box" });
export const blankEdge = (view, relation, source, target) => ({ view, relation, source, target, bends: [], line: "", width: 1, showLabel: true });

export const viewNodes = (model, viewId) => [...model.node].filter(([, n]) => n.view === viewId);
const topZ = (model, viewId) => viewNodes(model, viewId).reduce((z, [, n]) => Math.max(z, n.z), 0) + 1;

export function defaultSize(type) {
  if (isJunction(type)) return [16, 16];
  if (type === "Grouping" || type === "group") return [320, 200];
  if (type === "note") return [180, 80];
  return [140, 60];
}

// Lines for relationships that already exist in the model between shown elements.
export function missingEdges(model, viewId, nodeOps = []) {
  const shown = new Map(); // element -> node
  for (const [id, n] of viewNodes(model, viewId)) if (n.element && !shown.has(n.element)) shown.set(n.element, id);
  const added = new Set();
  for (const [, , id, n] of nodeOps) if (n?.element) { shown.set(n.element, id); added.add(n.element); }
  const drawn = new Map();
  for (const [id, e] of model.edge) if (e.view === viewId && e.relation) drawn.set(e.relation, id);
  const ops = [];
  let again = true;
  while (again) { // a relationship to a relationship appears once its target has
    again = false;
    for (const [id, r] of model.relation) {
      if (drawn.has(id)) continue;
      const source = shown.get(r.source) ?? drawn.get(r.source), target = shown.get(r.target) ?? drawn.get(r.target);
      if (!source || !target || (nodeOps.length && !added.has(r.source) && !added.has(r.target) && !drawn.has(r.target) && !drawn.has(r.source))) continue;
      const edge = newId();
      drawn.set(id, edge);
      ops.push(["add", "edge", edge, blankEdge(viewId, id, source, target)]);
      again = true;
    }
  }
  return ops;
}

// kind: an element type, "note" or "group". element: show this existing element instead.
export function placeFigure(app, kind, x, y, { parent = "", element = "", centered = true } = {}) {
  const { model } = app.sync;
  const figure = kind === "note" || kind === "group";
  const type = element ? model.element.get(element).type : kind;
  const [w, h] = defaultSize(type);
  const node = newId(), ops = [];
  let ref = element;
  if (!figure && !element) { ref = newId(); ops.push(["add", "element", ref, blankElement(type, isJunction(type) ? "" : uniqueName(model, CONCEPTS.get(type).label))]); }
  const at = (v, size) => (isJunction(type) ? Math.round(centered ? v - size / 2 : v) : snap(centered ? v - size / 2 : v));
  const nodeOp = ["add", "node", node, { ...blankNode(app.viewId, figure ? kind : "element"), element: figure ? "" : ref, parent, x: at(x, w), y: at(y, h), w, h, z: topZ(model, app.viewId), text: kind === "group" ? "Group" : "" }];
  ops.push(nodeOp);
  if (element) ops.push(...missingEdges(model, app.viewId, [nodeOp]));
  app.commit("Add " + (figure ? kind : CONCEPTS.get(type).label), ops);
  app.select([node]);
  return node;
}

function uniqueName(model, base) {
  const names = new Set([...model.element.values()].map((e) => e.name));
  if (!names.has(base)) return base;
  for (let n = 2; ; n++) if (!names.has(`${base} ${n}`)) return `${base} ${n}`;
}

// The element or relationship a figure stands for: { id, type } for permitted().
export function conceptOf(model, figureId) {
  const node = model.node.get(figureId);
  if (node) return node.element ? { id: node.element, type: model.element.get(node.element).type } : null;
  const edge = model.edge.get(figureId);
  return edge?.relation ? { id: edge.relation, type: "Relationship" } : null;
}

export function connect(app, relationType, source, target) {
  const { model } = app.sync;
  const a = conceptOf(model, source), b = conceptOf(model, target), edge = newId();
  if (!relationType || !a || !b) app.commit("Connect note", [["add", "edge", edge, blankEdge(app.viewId, "", source, target)]]);
  else {
    // Reuse the relationship if the model has it and this view does not show it yet.
    const drawn = new Set([...model.edge.values()].filter((e) => e.view === app.viewId).map((e) => e.relation));
    const existing = [...model.relation].find(([id, r]) => r.type === relationType && r.source === a.id && r.target === b.id && !drawn.has(id));
    const relation = existing ? existing[0] : newId();
    const ops = existing ? [] : [["add", "relation", relation, blankRelation(relationType, a.id, b.id)]];
    app.commit("Add " + relationType.toLowerCase(), [...ops, ["add", "edge", edge, blankEdge(app.viewId, relation, source, target)]]);
  }
  app.select([edge]);
  return edge;
}

export function reconnect(app, edgeId, end, figure) {
  const { model } = app.sync;
  const edge = model.edge.get(edgeId);
  const next = { ...edge, [end]: figure };
  if (next.source === next.target) return "A connection needs two different ends.";
  const ops = [["set", "edge", edgeId, { [end]: figure, bends: [] }]];
  if (edge.relation) {
    const a = conceptOf(model, next.source), b = conceptOf(model, next.target);
    const relation = model.relation.get(edge.relation);
    if (!a || !b) return "A relationship needs an element at both ends.";
    if (!permitted(a.type, b.type).includes(relation.type)) return `${relation.type} is not permitted between these elements.`;
    ops.unshift(["set", "relation", edge.relation, { source: a.id, target: b.id }]);
    // Other views would now draw the line between the wrong figures.
    for (const [id, e] of model.edge) if (id !== edgeId && e.relation === edge.relation) ops.push(["del", "edge", id]);
  }
  app.commit("Reconnect", ops);
  return "";
}

export function removeFromView(app) {
  const { model } = app.sync;
  const ids = [...app.selection];
  const elements = ids.map((id) => model.node.get(id)?.element).filter(Boolean);
  const relations = ids.map((id) => model.edge.get(id)?.relation).filter(Boolean);
  const done = app.commit("Remove from view", ids.map((id) => ["del", model.node.has(id) ? "node" : "edge", id]));
  app.select([]);
  return done ? { elements, relations } : null;
}

export function deleteConcepts(app, { elements = [], relations = [] }) {
  app.commit("Delete from model", [...elements.map((id) => ["del", "element", id]), ...relations.map((id) => ["del", "relation", id])]);
}

export function deleteSelectionFromModel(app) {
  const { model } = app.sync;
  const ops = [];
  for (const id of app.selection) {
    const node = model.node.get(id), edge = model.edge.get(id);
    if (node) ops.push(node.element ? ["del", "element", node.element] : ["del", "node", id]);
    else if (edge) ops.push(edge.relation ? ["del", "relation", edge.relation] : ["del", "edge", id]);
  }
  app.commit("Delete from model", ops);
  app.select([]);
}

export function withDescendants(model, ids) {
  const out = new Set(ids);
  for (let grew = true; grew;) {
    grew = false;
    for (const [id, n] of model.node) if (n.parent && out.has(n.parent) && !out.has(id)) { out.add(id); grew = true; }
  }
  return out;
}

// ---- Clipboard: records as JSON. Pasting shows the same elements again when the model has
// them, and copies them when it does not (another model). Duplicate always makes new elements.

export function copySelection(app) {
  const { model } = app.sync;
  const ids = withDescendants(model, [...app.selection].filter((id) => model.node.has(id)));
  if (ids.size === 0) return null;
  const nodes = [...ids].map((id) => [id, model.node.get(id)]);
  const edges = [...model.edge].filter(([, e]) => ids.has(e.source) && ids.has(e.target));
  const pick = (table, keys) => [...new Set(keys)].filter((k) => k && model[table].has(k)).map((k) => [k, model[table].get(k)]);
  return { archi: 1, nodes, edges, elements: pick("element", nodes.map(([, n]) => n.element)), relations: pick("relation", edges.map(([, e]) => e.relation)) };
}

export function paste(app, clip, { fresh = false, at = null } = {}) {
  const { model } = app.sync;
  if (!clip || clip.archi !== 1 || !Array.isArray(clip.nodes) || clip.nodes.length === 0) return;
  const map = new Map(), ops = [];
  const remap = (id) => map.get(id) ?? id;
  for (const [id, record] of clip.elements) {
    if (!fresh && model.element.has(id)) continue;
    map.set(id, newId());
    ops.push(["add", "element", map.get(id), record]);
  }
  for (const [id, r] of clip.relations) {
    if (!fresh && model.relation.has(id)) continue;
    map.set(id, newId());
    ops.push(["add", "relation", map.get(id), { ...r, source: remap(r.source), target: remap(r.target) }]);
  }
  const left = Math.min(...clip.nodes.map(([, n]) => n.x)), top = Math.min(...clip.nodes.map(([, n]) => n.y));
  const dx = at ? snap(at[0]) - left : 20, dy = at ? snap(at[1]) - top : 20;
  for (const [id] of clip.nodes) map.set(id, newId());
  const copied = new Set(clip.nodes.map(([id]) => id));
  const z = topZ(model, app.viewId);
  const depth = (n) => { let d = 0; for (let p = n.parent; copied.has(p); p = clip.nodes.find(([id]) => id === p)[1].parent) d++; return d; };
  const nodes = clip.nodes.toSorted((a, b) => depth(a[1]) - depth(b[1]) || a[1].z - b[1].z);
  nodes.forEach(([id, n], i) => {
    ops.push(["add", "node", map.get(id), { ...n, view: app.viewId, element: remap(n.element), parent: copied.has(n.parent) ? map.get(n.parent) : "", x: n.x + dx, y: n.y + dy, z: z + i }]);
  });
  for (const [, e] of clip.edges) {
    ops.push(["add", "edge", newId(), { ...e, view: app.viewId, relation: remap(e.relation), source: remap(e.source), target: remap(e.target), bends: e.bends.map(([x, y]) => [x + dx, y + dy]) }]);
  }
  app.commit(fresh ? "Duplicate" : "Paste", ops);
  app.select(nodes.filter(([, n]) => !copied.has(n.parent)).map(([id]) => map.get(id)));
}

// ---- Arranging ----

// Moves for figures plus everything inside them. moves: node id -> [dx, dy].
export function moveOps(model, moves) {
  const ops = [], done = new Set();
  for (const [root, [dx, dy]] of moves) {
    for (const id of withDescendants(model, [root])) {
      if (done.has(id) || (id !== root && moves.has(id))) continue;
      done.add(id);
      const n = model.node.get(id);
      if (dx || dy) ops.push(["set", "node", id, { x: n.x + dx, y: n.y + dy }]);
    }
  }
  // Bends travel along when both ends moved by the same amount.
  const shift = new Map(ops.map(([, , id, to]) => [id, [to.x - model.node.get(id).x, to.y - model.node.get(id).y]]));
  for (const [id, e] of model.edge) {
    const a = shift.get(e.source), b = shift.get(e.target);
    if (e.bends.length && a && b && a[0] === b[0] && a[1] === b[1]) ops.push(["set", "edge", id, { bends: e.bends.map(([x, y]) => [x + a[0], y + a[1]]) }]);
  }
  return ops;
}

export function align(app, how) {
  const { model } = app.sync;
  const picked = [...app.selection].filter((id) => model.node.has(id)).map((id) => [id, model.node.get(id)]);
  if (picked.length < 2) return;
  const left = Math.min(...picked.map(([, n]) => n.x)), right = Math.max(...picked.map(([, n]) => n.x + n.w));
  const top = Math.min(...picked.map(([, n]) => n.y)), bottom = Math.max(...picked.map(([, n]) => n.y + n.h));
  const moves = new Map();
  if (how === "across" || how === "down") {
    const [pos, size] = how === "across" ? ["x", "w"] : ["y", "h"];
    const sorted = picked.toSorted((a, b) => a[1][pos] - b[1][pos]);
    const span = how === "across" ? right - left : bottom - top;
    const gap = (span - sorted.reduce((sum, [, n]) => sum + n[size], 0)) / (sorted.length - 1);
    let at = how === "across" ? left : top;
    for (const [id, n] of sorted) { const d = Math.round(at) - n[pos]; moves.set(id, how === "across" ? [d, 0] : [0, d]); at += n[size] + gap; }
  } else if (how === "size") {
    const [, first] = picked[0];
    return app.commit("Match size", picked.map(([id]) => ["set", "node", id, { w: first.w, h: first.h }]));
  } else {
    for (const [id, n] of picked) {
      moves.set(id, {
        left: [left - n.x, 0], right: [right - n.x - n.w, 0], center: [Math.round((left + right) / 2 - n.x - n.w / 2), 0],
        top: [0, top - n.y], bottom: [0, bottom - n.y - n.h], middle: [0, Math.round((top + bottom) / 2 - n.y - n.h / 2)],
      }[how]);
    }
  }
  app.commit(how === "across" || how === "down" ? "Distribute" : "Align", moveOps(model, moves));
}

export function restack(app, toFront) {
  const { model } = app.sync;
  const all = viewNodes(model, app.viewId).map(([, n]) => n.z);
  let z = toFront ? Math.max(0, ...all) + 1 : Math.min(0, ...all) - app.selection.size;
  app.commit(toFront ? "Bring to front" : "Send to back", [...app.selection].filter((id) => model.node.has(id)).map((id) => ["set", "node", id, { z: z++ }]));
}

// Layered layout: motivation and strategy on top, technology at the bottom, and inside each
// band rows follow the relationships. Works on the top-level figures; contents move along.
export function autoLayout(app) {
  const { model } = app.sync;
  const scene = buildScene(model, app.viewId);
  const chosen = [...app.selection].filter((id) => scene.nodes.has(id));
  const tops = [...scene.nodes.values()].filter((n) => (chosen.length > 1 ? app.selection.has(n.id) && !app.selection.has(n.record.parent) : !n.record.parent));
  if (tops.length < 2) return;
  const topOf = new Map();
  const ids = new Set(tops.map((n) => n.id));
  for (const n of scene.nodes.values()) { let up = n; while (up && !ids.has(up.id)) up = scene.nodes.get(up.record.parent); if (up) topOf.set(n.id, up.id); }
  const links = new Map(tops.map((n) => [n.id, { above: new Set(), all: new Set() }]));
  // Which end belongs higher: what is served, realized or influenced sits above what does it.
  const upward = new Set(["Serving", "Realization", "Influence", "Assignment", "Specialization"]);
  for (const edge of scene.edges.values()) {
    const s = topOf.get(edge.record.source), t = topOf.get(edge.record.target);
    if (!s || !t || s === t) continue;
    links.get(s).all.add(t); links.get(t).all.add(s);
    const type = edge.relation?.type;
    if (upward.has(type)) links.get(s).above.add(t);
    else if (type === "Composition" || type === "Aggregation" || type === "Access") links.get(t).above.add(s);
  }
  const level = new Map();
  const levelOf = (id, trail) => {
    if (level.has(id)) return level.get(id);
    if (trail.has(id)) return 0;
    trail.add(id);
    let depth = 0;
    for (const up of links.get(id).above) depth = Math.max(depth, levelOf(up, trail) + 1);
    trail.delete(id);
    level.set(id, depth);
    return depth;
  };
  for (const n of tops) levelOf(n.id, new Set());
  const rows = [];
  for (const n of tops) (rows[level.get(n.id)] ??= []).push(n);
  const order = new Map();
  const used = rows.filter(Boolean).flatMap((row) => { // no row wider than about ten figures
    const out = [];
    for (let i = 0; i < row.length; i += 10) out.push(row.slice(i, i + 10));
    return out;
  });
  used.forEach((row) => row.sort((a, b) => a.x - b.x).forEach((n, i) => order.set(n.id, i - row.length / 2)));
  for (let pass = 0; pass < 12; pass++) {
    for (const row of pass % 2 ? used.toReversed() : used) {
      const weight = new Map(row.map((n) => { const near = [...links.get(n.id).all]; return [n.id, near.length ? near.reduce((sum, id) => sum + order.get(id), 0) / near.length : order.get(n.id)]; }));
      row.sort((a, b) => weight.get(a.id) - weight.get(b.id));
      row.forEach((n, i) => order.set(n.id, i - row.length / 2));
    }
  }
  const box = sceneBounds(scene, ids);
  const width = Math.max(...used.map((row) => row.reduce((sum, n) => sum + n.w + 50, -50)));
  const moves = new Map();
  let y = snap(box.y);
  for (const row of used) {
    let x = box.x + (width - row.reduce((sum, n) => sum + n.w + 50, -50)) / 2;
    const tall = Math.max(...row.map((n) => n.h));
    for (const n of row) { moves.set(n.id, [snap(x) - n.x, snap(y + (tall - n.h) / 2) - n.y]); x += n.w + 50; }
    y += tall + 70;
  }
  const ops = moveOps(model, moves);
  for (const [id, e] of model.edge) if (e.view === app.viewId && e.bends.length) ops.push(["set", "edge", id, { bends: [] }]);
  app.commit("Arrange", ops);
}

// ---- Checking the model against the language ----

export function findProblems(model) {
  const out = [];
  const nameOf = (id) => { const e = model.element.get(id); return e ? e.name || CONCEPTS.get(e.type).label : (model.relation.get(id)?.type ?? "?") + " relationship"; };
  const typeOf = (id) => model.element.get(id)?.type ?? "Relationship";
  const connected = new Set(), atJunction = new Map(), seen = new Map(), structure = new Map();
  for (const [id, r] of model.relation) {
    connected.add(r.source).add(r.target);
    if (!permitted(typeOf(r.source), typeOf(r.target)).includes(r.type)) {
      out.push({ level: "error", table: "relation", id, text: `${r.type} is not permitted from “${nameOf(r.source)}” to “${nameOf(r.target)}”.` });
    }
    for (const end of [r.source, r.target]) if (isJunction(typeOf(end))) atJunction.set(end, (atJunction.get(end) ?? new Set()).add(r.type));
    const key = [r.type, r.source, r.target, r.name, r.specialization].join("|");
    if (seen.has(key)) out.push({ level: "warning", table: "relation", id, text: `Duplicate ${r.type.toLowerCase()} from “${nameOf(r.source)}” to “${nameOf(r.target)}”.` });
    seen.set(key, id);
    if (STRUCTURAL.has(r.type) || r.type === "Specialization") {
      const near = structure.get(r.type + r.source) ?? [];
      near.push(r.target);
      structure.set(r.type + r.source, near);
    }
  }
  for (const [id, types] of atJunction) if (types.size > 1) out.push({ level: "error", table: "element", id, text: `A junction joins different relationship types: ${[...types].join(", ")}.` });
  const names = new Map();
  for (const [id, e] of model.element) {
    if (isJunction(e.type)) continue;
    if (!e.name.trim()) out.push({ level: "warning", table: "element", id, text: `A ${CONCEPTS.get(e.type).label} has no name.` });
    else {
      const key = e.type + "|" + e.name.trim().toLowerCase();
      if (names.has(key)) out.push({ level: "warning", table: "element", id, text: `Two elements of type ${CONCEPTS.get(e.type).label} are named “${e.name}”.` });
      names.set(key, id);
    }
    for (const type of [...STRUCTURAL, "Specialization"]) {
      const visited = new Set(), queue = [...(structure.get(type + id) ?? [])];
      while (queue.length) {
        const at = queue.pop();
        if (at === id) { out.push({ level: "error", table: "element", id, text: `“${nameOf(id)}” is, through a loop, in a ${type.toLowerCase()} with itself.` }); break; }
        if (!visited.has(at)) { visited.add(at); queue.push(...(structure.get(type + at) ?? [])); }
      }
    }
  }
  const shown = new Set([...model.node.values()].map((n) => n.element));
  for (const [id, e] of model.element) {
    if (!connected.has(id) && !shown.has(id)) out.push({ level: "info", table: "element", id, text: `“${nameOf(id)}” is not in any view and has no relationships.` });
  }
  return out;
}
