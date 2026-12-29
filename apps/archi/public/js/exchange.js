// Files in and out: this editor's JSON, The Open Group exchange XML, Archi's .archimate, CSV.
//
// The published exchange format covers ArchiMate 3.x. Version 4's generic types are written
// as the closest 3.x type and exact ArchiMate 4 types, specializations and multiplicities ride
// along as properties so other tools can still open it; JSON preserves all fields (including
// icon notation, line widths and showLabel).
import { CONCEPTS, RELATIONS, VIEWPOINTS, multiplicityOk } from "./metamodel.js";
import { cleanRecord, compactOps, modelToOps, newId } from "./model.js";
import { escapeXml as x, parseXml } from "./xml.js";

const TYPE_3 = "ArchiMate 3 type";              // property kept on imported elements
const TYPE_4 = "ArchiMate 4 type";              // properties written to exchange files
const SPECIAL = "Specialization", MULTI_SOURCE = "Source multiplicity", MULTI_TARGET = "Target multiplicity";
const RESERVED = new Set([TYPE_4, SPECIAL, MULTI_SOURCE, MULTI_TARGET]);

// 3.x type -> [4 type, specialization]
const UPGRADE = new Map([
  ["BusinessRole", ["Role"]], ["ImplementationEvent", ["Event"]],
  ["Constraint", ["Requirement", "Constraint"]], ["Contract", ["BusinessObject", "Contract"]],
  ["Representation", ["DataObject", "Representation"]], ["Gap", ["Assessment", "Gap"]],
  ["AndJunction", ["AndJunction"]], ["OrJunction", ["OrJunction"]],
]);
for (const layer of ["Business", "Application", "Technology"]) {
  for (const kind of ["Collaboration", "Service", "Process", "Function", "Event"]) UPGRADE.set(layer + kind, [kind]);
  UPGRADE.set(layer + "Interaction", ["Process", layer + " Interaction"]);
}
const upgrade = (type) => UPGRADE.get(type) ?? (CONCEPTS.has(type) ? [type] : null);

const childOf = (node, name) => node.children.find((child) => child.name === name);
const childrenOf = (node, name) => node.children.filter((child) => child.name === name);
const textOf = (node, name) => childOf(node, name)?.text.trim() ?? "";
const num = (value, fallback = 0) => { const n = Number(value); return value !== undefined && value !== "" && Number.isFinite(n) ? n : fallback; };

// Reads any supported file. Returns { name, documentation, ops, skipped } where ops build the model.
export function importFile(text) {
  const source = text.replace(/^\uFEFF/, "");
  if (source.startsWith("PK")) throw new Error("This .archimate file is an archive with images. In Archi, export it to the Open Exchange format and import that.");
  let result;
  if (source.trimStart().startsWith("{")) result = importJson(JSON.parse(source));
  else {
    const root = parseXml(source);
    if (root.name !== "model") throw new Error("This is not an ArchiMate file.");
    result = childOf(root, "folder") ? importArchi(root) : importExchange(root);
  }
  return freshIds(result);
}

// ---- Collecting records, with ids that are valid and new to the target model ----

function collector() {
  const ops = [], skipped = [];
  return {
    ops, skipped,
    add(table, id, record, what) {
      const clean = cleanRecord(table, record);
      if (clean) ops.push(["add", table, id, clean]);
      else skipped.push(what ?? table + " " + id);
    },
  };
}

function freshIds({ name, documentation, ops, skipped }) {
  const map = new Map();
  for (const op of ops) map.set(op[2], newId());
  const at = (id) => (id ? map.get(id) ?? "missing" : "");
  const out = ops.map(([verb, table, id, r]) => {
    const record = { ...r };
    for (const field of ["source", "target", "view", "element", "relation", "parent"]) {
      if (field in record) record[field] = at(record[field]);
    }
    return [verb, table, map.get(id), record];
  });
  return { name, documentation, ops: out, skipped };
}

function importJson(file) {
  if (file.format !== "archi-editor" || !Array.isArray(file.ops)) throw new Error("This JSON file was not made by this editor.");
  const { ops, skipped, add } = collector();
  let info = {};
  for (const op of file.ops) {
    if (!Array.isArray(op)) continue;
    const [verb, table, id, record] = op;
    if (table === "info") info = record ?? {};
    else if (verb === "add" && ["element", "relation", "view", "node", "edge"].includes(table) && typeof id === "string" && record) add(table, id, record);
  }
  return { name: String(info.name ?? ""), documentation: String(info.documentation ?? ""), ops, skipped };
}

// ---- The Open Group exchange format ----

const hex = (c) => (c ? "#" + [c.attrs.r, c.attrs.g, c.attrs.b].map((v) => Math.max(0, Math.min(255, num(v))).toString(16).padStart(2, "0")).join("") : "");

function importExchange(root) {
  const { ops, skipped, add } = collector();
  const definitions = new Map();
  for (const d of childOf(root, "propertyDefinitions")?.children ?? []) definitions.set(d.attrs.identifier, textOf(d, "name") || d.attrs.identifier);
  const propertiesOf = (node) => (childOf(node, "properties")?.children ?? [])
    .map((p) => [definitions.get(p.attrs.propertyDefinitionRef) ?? p.attrs.propertyDefinitionRef ?? "", textOf(p, "value")]);
  const read = (node) => {
    const all = propertiesOf(node);
    const extra = (name) => all.find(([key]) => key === name)?.[1] ?? "";
    return { name: textOf(node, "name"), documentation: textOf(node, "documentation"), properties: all.filter(([key]) => !RESERVED.has(key)), extra };
  };

  for (const node of childOf(root, "elements")?.children ?? []) {
    const type = node.attrs["xsi:type"];
    const { extra, ...record } = read(node);
    const up = upgrade(type);
    if (!up) { skipped.push(`element “${record.name}” of type ${type}`); continue; }
    const exact = extra(TYPE_4);
    if (!exact && up[0] !== type) record.properties.push([TYPE_3, type]);
    add("element", node.attrs.identifier, { ...record, type: CONCEPTS.has(exact) ? exact : up[0], specialization: extra(SPECIAL) || (exact ? "" : up[1] ?? "") });
  }
  const relations = new Set();
  for (const node of childOf(root, "relationships")?.children ?? []) {
    const { extra, ...record } = read(node);
    const a = node.attrs;
    relations.add(a.identifier);
    add("relation", a.identifier, {
      ...record, type: a["xsi:type"], source: a.source, target: a.target, specialization: extra(SPECIAL),
      sourceMultiplicity: multiplicityOk(extra(MULTI_SOURCE)) ? extra(MULTI_SOURCE) : "",
      targetMultiplicity: multiplicityOk(extra(MULTI_TARGET)) ? extra(MULTI_TARGET) : "",
      access: a.accessType ?? "Access", strength: a.modifier ?? "", directed: a.isDirected === "true",
    }, `relationship ${a["xsi:type"]}`);
  }

  const viewpoints = new Map([...VIEWPOINTS].map(([key, { label }]) => [label.toLowerCase(), key]));
  const views = childOf(root, "views");
  for (const view of (views && (childOf(views, "diagrams") ?? views).children) ?? []) {
    if (view.name !== "view") continue;
    const viewId = view.attrs.identifier;
    const { extra, ...record } = read(view);
    add("view", viewId, { ...record, viewpoint: viewpoints.get((view.attrs.viewpoint ?? "").toLowerCase()) ?? "" });
    let z = 0;
    const walk = (node, parent) => {
      const a = node.attrs, kind = a["xsi:type"];
      const style = childOf(node, "style"), font = style && childOf(style, "font");
      add("node", a.identifier, {
        view: viewId, parent, element: a.elementRef ?? "", kind: a.elementRef ? "element" : kind === "Container" ? "group" : "note",
        x: num(a.x), y: num(a.y), w: Math.max(4, num(a.w, 120)), h: Math.max(4, num(a.h, 55)), z: z++, text: textOf(node, "label"),
        fill: style ? hex(childOf(style, "fillColor")) : "", line: style ? hex(childOf(style, "lineColor")) : "",
        ink: font ? hex(childOf(font, "color")) : "", fontSize: Math.min(72, Math.max(6, num(font?.attrs.size, 9) + 3)),
      }, "a figure in view " + record.name);
      for (const child of childrenOf(node, "node")) walk(child, a.identifier);
    };
    for (const node of childrenOf(view, "node")) walk(node, "");
    for (const c of childrenOf(view, "connection")) {
      const style = childOf(c, "style");
      add("edge", c.attrs.identifier, {
        view: viewId, relation: relations.has(c.attrs.relationshipRef) ? c.attrs.relationshipRef : "", source: c.attrs.source, target: c.attrs.target,
        bends: childrenOf(c, "bendpoint").map((b) => [num(b.attrs.x), num(b.attrs.y)]), line: style ? hex(childOf(style, "lineColor")) : "",
      }, "a connection in view " + record.name);
    }
  }
  return { name: textOf(root, "name"), documentation: textOf(root, "documentation"), ops: ordered(ops), skipped };
}

// A connection may end on one that comes later in the file, and a relationship too.
// Put every record after the ones it refers to.
function ordered(ops) {
  const byId = new Map(ops.map((op) => [op[2], op]));
  const out = [], seen = new Set();
  const visit = (op, depth) => {
    if (seen.has(op) || depth > 200) return;
    seen.add(op);
    const r = op[3];
    for (const id of [r.view, r.element, r.parent, r.relation, r.source, r.target]) if (id && byId.has(id)) visit(byId.get(id), depth + 1);
    out.push(op);
  };
  for (const op of ops) visit(op, 0);
  return out;
}

// 3.x needs a layer for Process, Service and the like. Take the one it was imported with, or
// the one its neighbours are in, or business.
function layersOf(model) {
  const layer = new Map(), neighbours = new Map();
  const names = { business: "Business", application: "Application", technology: "Technology", implementation: "Implementation" };
  for (const [id, e] of model.element) {
    const known = names[CONCEPTS.get(e.type).domain];
    if (known) layer.set(id, known);
    neighbours.set(id, []);
  }
  for (const r of model.relation.values()) {
    if (!neighbours.has(r.source) || !neighbours.has(r.target)) continue;
    const near = STRONG.has(r.type) ? 3 : 1;
    neighbours.get(r.source).push([r.target, near]);
    neighbours.get(r.target).push([r.source, near]);
  }
  for (let round = 0; round < 6; round++) {
    const found = [];
    for (const [id, list] of neighbours) {
      if (layer.has(id)) continue;
      const votes = {};
      for (const [other, weight] of list) if (layer.has(other)) votes[layer.get(other)] = (votes[layer.get(other)] ?? 0) + weight;
      const best = Object.entries(votes).sort((p, q) => q[1] - p[1])[0];
      if (best) found.push([id, best[0]]);
    }
    if (found.length === 0) break;
    for (const [id, name] of found) layer.set(id, name);
  }
  return layer;
}
const STRONG = new Set(["Assignment", "Realization", "Composition", "Aggregation"]);

function downgrade(id, element, layer) {
  const kept = element.properties.find(([key]) => key === TYPE_3)?.[1];
  if (kept && upgrade(kept)?.[0] === element.type) return kept;
  if (element.type === "Role") return "BusinessRole";
  if (!["Collaboration", "Service", "Process", "Function", "Event"].includes(element.type)) return element.type;
  const name = layer.get(id) ?? "Business";
  if (name !== "Implementation") return name + element.type;
  return element.type === "Event" ? "ImplementationEvent" : "Business" + element.type;
}

export function exportExchange(model) {
  const info = model.info.get("model");
  const out = [];
  const definitions = new Map();
  const definition = (name) => { if (!definitions.has(name)) definitions.set(name, "pd-" + (definitions.size + 1)); return definitions.get(name); };
  const lang = 'xml:lang="en"';
  const named = (pad, r) => {
    out.push(`${pad}<name ${lang}>${x(r.name)}</name>`);
    if (r.documentation) out.push(`${pad}<documentation ${lang}>${x(r.documentation)}</documentation>`);
  };
  const props = (pad, list) => {
    const real = list.filter(([key, value]) => key && value !== "");
    if (real.length === 0) return;
    out.push(pad + "<properties>");
    for (const [key, value] of real) out.push(`${pad}  <property propertyDefinitionRef="${definition(key)}"><value ${lang}>${x(value)}</value></property>`);
    out.push(pad + "</properties>");
  };
  const rgb = (tag, color) => `<${tag} r="${parseInt(color.slice(1, 3), 16)}" g="${parseInt(color.slice(3, 5), 16)}" b="${parseInt(color.slice(5, 7), 16)}"/>`;
  const ref = (id) => "id-" + x(id);

  out.push('<?xml version="1.0" encoding="UTF-8"?>',
    '<model xmlns="http://www.opengroup.org/xsd/archimate/3.0/" xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" xsi:schemaLocation="http://www.opengroup.org/xsd/archimate/3.0/ http://www.opengroup.org/xsd/archimate/3.1/archimate3_Diagram.xsd" identifier="id-model">');
  named("  ", info);
  if (model.element.size) {
    const layer = layersOf(model);
    out.push("  <elements>");
    for (const [id, e] of model.element) {
      const type = downgrade(id, e, layer);
      out.push(`    <element identifier="${ref(id)}" xsi:type="${type}">`);
      named("      ", e);
      props("      ", [...e.properties, [TYPE_4, type === e.type ? "" : e.type], [SPECIAL, e.specialization]]);
      out.push("    </element>");
    }
    out.push("  </elements>");
  }
  if (model.relation.size) {
    out.push("  <relationships>");
    for (const [id, r] of model.relation) {
      const extra = (r.type === "Access" ? ` accessType="${r.access}"` : "") +
        (r.type === "Influence" && r.strength ? ` modifier="${x(r.strength)}"` : "") +
        (r.type === "Association" && r.directed ? ' isDirected="true"' : "");
      out.push(`    <relationship identifier="${ref(id)}" source="${ref(r.source)}" target="${ref(r.target)}" xsi:type="${r.type}"${extra}>`);
      if (r.name || r.documentation) named("      ", r);
      props("      ", [...r.properties, [SPECIAL, r.specialization], [MULTI_SOURCE, r.sourceMultiplicity], [MULTI_TARGET, r.targetMultiplicity]]);
      out.push("    </relationship>");
    }
    out.push("  </relationships>");
  }
  let views = [];
  if (model.view.size) {
    // Written after the property definitions but built first, since views have properties too.
    const mark = out.length;
    out.push("  <views>", "    <diagrams>");
    const children = new Map(), edges = new Map();
    const group = (map, key, entry) => (map.get(key) ?? map.set(key, []).get(key)).push(entry);
    for (const entry of model.node) group(children, entry[1].parent || entry[1].view, entry);
    for (const entry of model.edge) group(edges, entry[1].view, entry);
    for (const [viewId, v] of model.view) {
      // The format has no negative coordinates: shift the whole view.
      let dx = 0, dy = 0;
      for (const id of model.linked("node", "view", viewId)) { const n = model.node.get(id); dx = Math.max(dx, -n.x); dy = Math.max(dy, -n.y); }
      const px = (n) => Math.max(0, Math.round(n + dx)), py = (n) => Math.max(0, Math.round(n + dy));
      const label = VIEWPOINTS.get(v.viewpoint)?.label;
      out.push(`      <view identifier="${ref(viewId)}" xsi:type="Diagram"${v.viewpoint ? ` viewpoint="${x(label)}"` : ""}>`);
      named("        ", v);
      props("        ", v.properties);
      const walk = (id, n, pad) => {
        const kind = n.kind === "element" ? `xsi:type="Element" elementRef="${ref(n.element)}"` : `xsi:type="${n.kind === "group" ? "Container" : "Label"}"`;
        out.push(`${pad}<node identifier="${ref(id)}" ${kind} x="${px(n.x)}" y="${py(n.y)}" w="${Math.round(n.w)}" h="${Math.round(n.h)}">`);
        if (n.kind !== "element") out.push(`${pad}  <label ${lang}>${x(n.text)}</label>`);
        const style = (n.line ? rgb("lineColor", n.line) : "") + (n.fill ? rgb("fillColor", n.fill) : "") +
          (n.ink || n.fontSize !== 12 ? `<font size="${Math.max(1, n.fontSize - 3)}">${n.ink ? rgb("color", n.ink) : ""}</font>` : "");
        if (style) out.push(`${pad}  <style>${style}</style>`);
        for (const [childId, child] of children.get(id) ?? []) walk(childId, child, pad + "  ");
        out.push(pad + "</node>");
      };
      for (const [id, n] of (children.get(viewId) ?? []).toSorted((p, q) => p[1].z - q[1].z)) walk(id, n, "        ");
      for (const [id, e] of edges.get(viewId) ?? []) {
        out.push(`        <connection identifier="${ref(id)}" ${e.relation ? `xsi:type="Relationship" relationshipRef="${ref(e.relation)}"` : 'xsi:type="Line"'} source="${ref(e.source)}" target="${ref(e.target)}">`);
        if (e.line) out.push(`          <style>${rgb("lineColor", e.line)}</style>`);
        for (const [bx, by] of e.bends) out.push(`          <bendpoint x="${px(bx)}" y="${py(by)}"/>`);
        out.push("        </connection>");
      }
      out.push("      </view>");
    }
    out.push("    </diagrams>", "  </views>");
    views = out.splice(mark); // spreading this into push() would overflow the stack in a large model
  }
  if (definitions.size) {
    out.push("  <propertyDefinitions>");
    for (const [name, id] of definitions) out.push(`    <propertyDefinition identifier="${id}" type="string"><name>${x(name)}</name></propertyDefinition>`);
    out.push("  </propertyDefinitions>");
  }
  return out.concat(views, "</model>\n").join("\n");
}

// ---- Archi's own format ----

function importArchi(root) {
  const { ops, skipped, add } = collector();
  const profiles = new Map(childrenOf(root, "profile").map((p) => [p.attrs.id, p.attrs.name ?? ""]));
  const all = [];
  const gather = (folder) => { for (const child of folder.children) child.name === "folder" ? gather(child) : child.name === "element" && all.push(child); };
  for (const folder of childrenOf(root, "folder")) gather(folder);
  const kindOf = (node) => (node.attrs["xsi:type"] ?? "").replace("archimate:", "");
  const read = (node) => ({
    name: node.attrs.name ?? "", documentation: textOf(node, "documentation"),
    properties: childrenOf(node, "property").map((p) => [p.attrs.key ?? "", p.attrs.value ?? ""]),
    specialization: profiles.get((node.attrs.profiles ?? "").split(" ")[0]) ?? "",
  });
  const relations = new Set();
  for (const node of all) {
    const kind = kindOf(node), a = node.attrs;
    if (kind.endsWith("Relationship")) {
      relations.add(a.id);
      add("relation", a.id, {
        ...read(node), type: kind.replace("Relationship", ""), source: a.source, target: a.target,
        access: kind === "AccessRelationship" ? ["Write", "Read", "Access", "ReadWrite"][num(a.accessType)] ?? "Access" : "Access", strength: a.strength ?? "", directed: a.directed === "true",
      });
    } else if (!kind.endsWith("DiagramModel") && kind !== "SketchModel" && kind !== "CanvasModel") {
      const type = kind === "Junction" ? (a.type === "or" ? "OrJunction" : "AndJunction") : kind;
      const up = upgrade(type);
      if (!up) { skipped.push(`element “${a.name ?? ""}” of type ${kind}`); continue; }
      const record = read(node);
      if (up[0] !== type) record.properties.push([TYPE_3, type]);
      add("element", a.id, { ...record, type: up[0], specialization: record.specialization || up[1] || "" });
    }
  }
  for (const view of all) {
    if (kindOf(view) !== "ArchimateDiagramModel") { if (/SketchModel|CanvasModel/.test(kindOf(view))) skipped.push(`${kindOf(view)} “${view.attrs.name}”`); continue; }
    const { specialization, ...record } = read(view);
    add("view", view.attrs.id, { ...record, viewpoint: VIEWPOINTS.has(view.attrs.viewpoint) ? view.attrs.viewpoint : "" });
    const centers = new Map(), connections = [];
    let z = 0;
    const walk = (node, parent, ox, oy) => {
      const a = node.attrs, kind = kindOf(node), b = childOf(node, "bounds")?.attrs ?? {};
      const element = a.archimateElement ?? "";
      const [dw, dh] = kind === "Group" ? [400, 140] : kind === "Note" ? [185, 80] : [120, 55];
      const X = ox + num(b.x), Y = oy + num(b.y), w = num(b.width, -1) > 0 ? num(b.width) : dw, h = num(b.height, -1) > 0 ? num(b.height) : dh;
      if (!["DiagramObject", "Group", "Note"].includes(kind)) { skipped.push(`${kind} in view “${record.name}”`); }
      else {
        centers.set(a.id, [X + w / 2, Y + h / 2]);
        const color = (v) => (/^#[0-9a-f]{6}$/i.test(v ?? "") ? v : "");
        add("node", a.id, {
          view: view.attrs.id, parent, kind: kind === "DiagramObject" ? "element" : kind === "Group" ? "group" : "note", element,
          x: X, y: Y, w: Math.max(4, w), h: Math.max(4, h), z: z++, text: kind === "Group" ? a.name ?? "" : textOf(node, "content"),
          fill: color(a.fillColor), line: color(a.lineColor), ink: color(a.fontColor),
        });
      }
      for (const c of childrenOf(node, "sourceConnection")) {
        connections.push(c);
        const more = (n) => { for (const inner of childrenOf(n, "sourceConnection")) { connections.push(inner); more(inner); } };
        more(c);
      }
      for (const child of childrenOf(node, "child")) walk(child, a.id, X, Y);
    };
    for (const child of childrenOf(view, "child")) walk(child, "", 0, 0);
    for (const c of connections) {
      const a = c.attrs, s = centers.get(a.source), t = centers.get(a.target);
      const bends = childrenOf(c, "bendpoint");
      add("edge", a.id, {
        view: view.attrs.id, relation: relations.has(a.archimateRelationship) ? a.archimateRelationship : "", source: a.source, target: a.target,
        line: /^#[0-9a-f]{6}$/i.test(a.lineColor ?? "") ? a.lineColor : "",
        bends: s && t ? bends.map((b, i) => {
          const f = (i + 1) / (bends.length + 1);
          return [
            Math.round((s[0] + num(b.attrs.startX)) * (1 - f) + (t[0] + num(b.attrs.endX)) * f),
            Math.round((s[1] + num(b.attrs.startY)) * (1 - f) + (t[1] + num(b.attrs.endY)) * f),
          ];
        }) : [],
      });
    }
  }
  return { name: root.attrs.name ?? "", documentation: textOf(root, "purpose"), ops: ordered(ops), skipped };
}

// ---- Simple exports ----

export const exportJson = (model) => JSON.stringify({ format: "archi-editor", version: 1, language: "ArchiMate 4", ops: compactOps(modelToOps(model)) }, null, 1);

const cell = (value) => {
  const text = String(value);
  const safe = /^[=+\-@\t\r]/.test(text) ? "'" + text : text; // spreadsheets run cells that start with = + - @
  return /[",\r\n]/.test(safe) ? '"' + safe.replace(/"/g, '""') + '"' : safe;
};
export function exportCsv(model) {
  const nameOf = (id) => model.element.get(id)?.name ?? model.relation.get(id)?.type ?? "";
  const rows = [["Kind", "Id", "Type", "Name", "Specialization", "Documentation", "Source", "Target", "Properties"]];
  const props = (r) => r.properties.map(([k, v]) => `${k}=${v}`).join("; ");
  for (const [id, e] of model.element) rows.push(["Element", id, CONCEPTS.get(e.type).label, e.name, e.specialization, e.documentation, "", "", props(e)]);
  for (const [id, r] of model.relation) rows.push(["Relationship", id, RELATIONS.get(r.type).label, r.name, r.specialization, r.documentation, nameOf(r.source), nameOf(r.target), props(r)]);
  return "\uFEFF" + rows.map((row) => row.map(cell).join(",")).join("\r\n") + "\r\n";
}
