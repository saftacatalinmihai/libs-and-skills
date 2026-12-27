// Turns a view into geometry and draws it. No state and no DOM: the same code paints the
// screen, the minimap, PNG and SVG exports. A painter has path(), text(), push() and pop().
//
// A view may hold 100,000 figures, so a scene is built once, then update() changes only what
// an edit touched, and a line gets its route when it is first looked at.
import { CONCEPTS, DOMAINS, STRUCTURAL, isJunction } from "./metamodel.js";
import { createBoxes } from "./boxes.js";
import { hashId } from "./presence.js";

export const FONT = 'system-ui, -apple-system, "Segoe UI", Roboto, "Helvetica Neue", Arial, sans-serif';
export const INK = "#1d2430";
const EDGE = "#3c4657";

// ---- Icons on a 16 x 16 grid: [path, mode]. "p" fills with the element colour, "k" with ink. ----

export const circlePath = (x, y, rx, ry = rx) => `M${x - rx} ${y}A${rx} ${ry} 0 1 1 ${x + rx} ${y}A${rx} ${ry} 0 1 1 ${x - rx} ${y}Z`;
function gear(cx, cy, r, teeth) {
  let d = "";
  for (let i = 0; i < teeth * 4; i++) {
    const angle = ((i + 0.5) / (teeth * 4)) * Math.PI * 2, radius = i % 4 < 2 ? r : r * 0.72;
    d += `${i ? "L" : "M"}${(cx + Math.cos(angle) * radius).toFixed(2)} ${(cy + Math.sin(angle) * radius).toFixed(2)}`;
  }
  return d + "Z" + circlePath(cx, cy, r * 0.32);
}
const spokes = Array.from({ length: 8 }, (_, i) => {
  const c = Math.cos((i * Math.PI) / 4), s = Math.sin((i * Math.PI) / 4);
  return `M${(8 - c * 7).toFixed(2)} ${(8 - s * 7).toFixed(2)}L${(8 + c * 7).toFixed(2)} ${(8 + s * 7).toFixed(2)}`;
}).slice(0, 4).join("");

export const ICONS = {
  cylinder: [["M3.5 4H12.5A2 4 0 0 1 12.5 12H3.5A2 4 0 0 1 3.5 4Z", "p"], ["M12.5 4A2 4 0 0 0 12.5 12"]],
  driver: [[circlePath(8, 8, 5), "p"], [spokes], [circlePath(8, 8, 1.3), "k"]],
  lens: [[circlePath(9.8, 6.2, 4.7), "p"], ["M1.5 14.5L6.4 9.6"]],
  goal: [[circlePath(8, 8, 6.5), "p"], [circlePath(8, 8, 4)], [circlePath(8, 8, 1.5), "k"]],
  outcome: [[circlePath(7, 9, 5.8), "p"], [circlePath(7, 9, 3.2)], ["M7 9L13.6 2.4M11.4 2.2V4.6H13.8"], [circlePath(7, 9, 1), "k"]],
  principle: [["M3 2.2Q8 1.2 13 2.2Q14 8 13 13.8Q8 14.8 3 13.8Q2 8 3 2.2Z", "p"], ["M8 4.2V9"], [circlePath(8, 11.6, 0.8), "k"]],
  requirement: [["M5 4H15L11 12H1Z", "p"]],
  cloud: [["M4.6 12.2A3 3 0 0 1 3.4 6.6A3.4 3.4 0 0 1 8.6 4A3 3 0 0 1 13.2 6.6A2.9 2.9 0 0 1 12.2 12.2Z", "p"]],
  ellipse: [[circlePath(8, 8, 7, 4.5), "p"]],
  resource: [["M2 4H12.4Q13.4 4 13.4 5V11Q13.4 12 12.4 12H2Q1 12 1 11V5Q1 4 2 4Z", "p"], ["M13.4 6.4H15V9.6H13.4M4 6V10M6.6 6V10M9.2 6V10"]],
  steps: [["M1.5 14.5V10.2H5.8V5.9H10.2V1.5H14.5V14.5Z", "p"], ["M5.8 14.5V10.2H14.5M10.2 14.5V5.9H14.5"]],
  chevron: [["M1 4H11L15 8L11 12H1L5 8Z", "p"]],
  course: [[circlePath(10.6, 5.4, 4.6), "p"], [circlePath(10.6, 5.4, 2.7)], [circlePath(10.6, 5.4, 1), "k"], ["M1.5 14.5Q2 10.6 6.2 9.8M3.6 8.6L6.4 9.7L5 12.4"]],
  collaboration: [[circlePath(5.6, 8, 4.4), "p"], [circlePath(10.4, 8, 4.4), "p"], [circlePath(5.6, 8, 4.4)]],
  path: [["M4.2 4L1 8L4.2 12M11.8 4L15 8L11.8 12M1.2 8H4M6.4 8H9.6M12 8H14.8"]],
  pill: [["M5 4H11A4 4 0 0 1 11 12H5A4 4 0 0 1 5 4Z", "p"]],
  arrow: [["M1 6H9V3L15 8L9 13V10H1Z", "p"]],
  function: [["M3 14V5.6L8 2L13 5.6V14L8 10.4Z", "p"]],
  event: [["M1 4H11A4 4 0 0 1 11 12H1L4.4 8Z", "p"]],
  grouping: [["M1.5 5V2H9V5M1.5 5H14.5V14H1.5Z", "d"]],
  pin: [["M8 15Q3.2 9 3.2 5.8A4.8 4.8 0 0 1 12.8 5.8Q12.8 9 8 15Z", "p"], [circlePath(8, 5.8, 1.6)]],
  actor: [[circlePath(8, 3.6, 2.4), "p"], ["M8 6V10.4M4 7.6H12M8 10.4L4.6 15M8 10.4L11.4 15"]],
  interface: [["M1 8H7"], [circlePath(11, 8, 4), "p"]],
  object: [["M1.5 3H14.5V13H1.5Z", "p"], ["M1.5 6H14.5"]],
  product: [["M1.5 3H14.5V13H1.5Z", "p"], ["M1.5 6H8V3"]],
  component: [["M4 2H14.5V14H4Z", "p"], ["M1.5 4.2H6.5V6.8H1.5Z", "p"], ["M1.5 9.2H6.5V11.8H1.5Z", "p"]],
  box: [["M1.5 5L4.5 2H14.5V11L11.5 14H1.5Z", "p"], ["M1.5 5H11.5V14M11.5 5L14.5 2"]],
  device: [["M2.6 2.5H13.4Q14 2.5 14 3.1V10.4Q14 11 13.4 11H2.6Q2 11 2 10.4V3.1Q2 2.5 2.6 2.5Z", "p"], ["M4 11L1.4 14H14.6L12 11Z", "p"]],
  software: [[circlePath(10.2, 5.8, 4.4), "p"], [circlePath(7, 9, 5.6), "p"]],
  network: [["M5.4 4.5H13L10.6 11.5H3Z"], [circlePath(5.4, 4.5, 1.7), "k"], [circlePath(13, 4.5, 1.7), "k"], [circlePath(3, 11.5, 1.7), "k"], [circlePath(10.6, 11.5, 1.7), "k"]],
  gears: [[gear(6, 10.2, 5, 8), "p"], [gear(12, 4, 3.4, 7), "p"]],
  factory: [["M1.5 14V2H3.8V9.6L7.6 7V9.6L11.2 7V9.6L14.5 7V14Z", "p"]],
  distribution: [["M3.6 5.8H12.4M3.6 10.2H12.4M4.6 3L1 8L4.6 13M11.4 3L15 8L11.4 13"]],
  document: [["M3 1.5H10L13 4.5V14.5H3Z", "p"], ["M10 1.5V4.5H13"]],
  hexagon: [["M1 8L4.6 2H11.4L15 8L11.4 14H4.6Z", "p"], ["M3.6 7.6L6 3.6M10 3.6L12.4 7.6M5.8 12.2H10.2"]],
  loop: [["M8.4 12.8A5 5 0 1 1 13 7.8V10.6M10.4 8.6L13 11.2L15.4 8.6"], ["M8.4 12.8H4"]],
  wave: [["M1.5 3H14.5V12Q11.2 9.6 8 12T1.5 12Z", "p"]],
  plateau: [["M4.5 4H15M2.75 8H13.25M1 12H11.5", "b"]],
  and: [[circlePath(8, 8, 4.5), "k"]],
  or: [[circlePath(8, 8, 4.5), "p"]],
};

export function drawIcon(painter, name, x, y, size, fill, stroke = INK) {
  painter.push(x, y, size / 16);
  for (const [d, mode] of ICONS[name]) {
    painter.path(d, { fill: mode === "p" ? fill : mode === "k" ? stroke : "", stroke, width: mode === "b" ? 2 : 1.1, dash: mode === "d" ? [2, 1.5] : null });
  }
  painter.pop();
}

// ---- Painters ----

const paths = new Map();
function path2d(d) {
  let path = paths.get(d);
  if (!path) {
    if (paths.size > 4000) paths.clear();
    paths.set(d, (path = new Path2D(d)));
  }
  return path;
}

export function canvasPainter(context) {
  context.lineJoin = "round";
  context.lineCap = "round";
  return {
    path(d, { fill = "", stroke = "", width = 1, dash = null, alpha = 1 }) {
      const path = path2d(d);
      context.globalAlpha = alpha;
      if (fill) { context.fillStyle = fill; context.fill(path); }
      if (stroke) { context.strokeStyle = stroke; context.lineWidth = width; context.setLineDash(dash ?? []); context.stroke(path); }
      context.globalAlpha = 1;
    },
    text(text, x, y, { size = 12, color = INK, align = "center", weight = 400, halo = "" } = {}) {
      context.font = `${weight} ${size}px ${FONT}`;
      context.textAlign = align;
      context.textBaseline = "alphabetic";
      if (halo) { context.strokeStyle = halo; context.lineWidth = 4; context.setLineDash([]); context.strokeText(text, x, y); }
      context.fillStyle = color;
      context.fillText(text, x, y);
    },
    push(x, y, scale = 1) { context.save(); context.translate(x, y); context.scale(scale, scale); },
    pop() { context.restore(); },
  };
}

const escape = (text) => text.replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[c]);
export function svgPainter() {
  const out = [];
  return {
    out,
    path(d, { fill = "", stroke = "", width = 1, dash = null, alpha = 1 }) {
      out.push(`<path d="${d}" fill="${fill || "none"}"${stroke ? ` stroke="${stroke}" stroke-width="${width}"` : ""}${dash ? ` stroke-dasharray="${dash.join(" ")}"` : ""}${alpha < 1 ? ` opacity="${alpha}"` : ""}/>`);
    },
    text(text, x, y, { size = 12, color = INK, align = "center", weight = 400, halo = "" } = {}) {
      const anchor = align === "center" ? "middle" : align === "right" ? "end" : "start";
      out.push(`<text x="${x}" y="${y}" font-size="${size}" fill="${color}" text-anchor="${anchor}"${weight !== 400 ? ` font-weight="${weight}"` : ""}${halo ? ` stroke="${halo}" stroke-width="4" paint-order="stroke"` : ""}>${escape(text)}</text>`);
    },
    push(x, y, scale = 1) { out.push(`<g transform="translate(${x} ${y})${scale !== 1 ? ` scale(${scale})` : ""}">`); },
    pop() { out.push("</g>"); },
  };
}

// ---- Text ----

let measurer = null;
const widths = new Map();
export function textWidth(text, size, weight = 400) {
  const key = weight + "|" + size + "|" + text;
  let width = widths.get(key);
  if (width === undefined) {
    measurer ??= document.createElement("canvas").getContext("2d");
    measurer.font = `${weight} ${size}px ${FONT}`;
    if (widths.size > 20000) widths.clear();
    widths.set(key, (width = measurer.measureText(text).width));
  }
  return width;
}

export function wrapText(text, maxWidth, size, weight = 400, maxLines = 100) {
  const lines = [];
  for (const paragraph of text.split("\n")) {
    let line = "";
    for (let word of paragraph.split(/\s+/)) {
      const joined = line ? line + " " + word : word;
      if (textWidth(joined, size, weight) <= maxWidth) { line = joined; continue; }
      if (line) lines.push(line);
      while (word.length > 1 && textWidth(word, size, weight) > maxWidth) {
        let n = word.length - 1;
        while (n > 1 && textWidth(word.slice(0, n), size, weight) > maxWidth) n--;
        lines.push(word.slice(0, n));
        word = word.slice(n);
      }
      line = word;
    }
    lines.push(line);
    if (lines.length > maxLines) break;
  }
  if (lines.length > maxLines) { lines.length = maxLines; lines[maxLines - 1] = lines[maxLines - 1].replace(/.?$/, "…"); }
  return lines;
}

// ---- Geometry ----

const inset = 9;
function boxPath(shape, x, y, w, h) {
  const r = Math.min(inset, w / 2, h / 2);
  if (shape === "round") return `M${x + r} ${y}H${x + w - r}Q${x + w} ${y} ${x + w} ${y + r}V${y + h - r}Q${x + w} ${y + h} ${x + w - r} ${y + h}H${x + r}Q${x} ${y + h} ${x} ${y + h - r}V${y + r}Q${x} ${y} ${x + r} ${y}Z`;
  if (shape === "cut") return `M${x + r} ${y}H${x + w - r}L${x + w} ${y + r}V${y + h - r}L${x + w - r} ${y + h}H${x + r}L${x} ${y + h - r}V${y + r}Z`;
  return `M${x} ${y}H${x + w}V${y + h}H${x}Z`;
}

// Where the line from the middle of a box towards a point leaves the box.
function exitPoint(box, [px, py]) {
  const cx = box.x + box.w / 2, cy = box.y + box.h / 2, dx = px - cx, dy = py - cy;
  if (dx === 0 && dy === 0) return [cx, cy];
  if (box.round) {
    const length = Math.hypot(dx, dy), r = box.w / 2;
    return [cx + (dx / length) * r, cy + (dy / length) * r];
  }
  // Leave straight up, down or sideways when the point is level with the box.
  if (px > box.x + 4 && px < box.x + box.w - 4 && (py < box.y || py > box.y + box.h)) return [px, py < box.y ? box.y : box.y + box.h];
  if (py > box.y + 4 && py < box.y + box.h - 4 && (px < box.x || px > box.x + box.w)) return [px < box.x ? box.x : box.x + box.w, py];
  const scale = Math.min(box.w / 2 / Math.abs(dx || 1e-9), box.h / 2 / Math.abs(dy || 1e-9));
  return [cx + dx * scale, cy + dy * scale];
}

// A route without bends. Tries a handful of simple shapes and keeps the one that crosses the
// fewest other figures, then the shortest. crossed(x0, y0, x1, y1) counts the figures there.
// Returns { points, clear }: clear means the first choice crossed nothing.
const MANY = 60; // counting further would not change the choice much
function autoRoute(a, b, shift, crossed) {
  const left = Math.max(a.x, b.x), right = Math.min(a.x + a.w, b.x + b.w);
  const top = Math.max(a.y, b.y), bottom = Math.min(a.y + a.h, b.y + b.h);
  const clamp = (v, low, high) => Math.max(low, Math.min(high, v));
  if (right - left > 2 && bottom - top > 2) return null; // overlapping boxes
  const acx = clamp(a.x + a.w / 2 + shift, a.x + 2, a.x + a.w - 2), acy = clamp(a.y + a.h / 2 + shift, a.y + 2, a.y + a.h - 2);
  const bcx = clamp(b.x + b.w / 2 + shift, b.x + 2, b.x + b.w - 2), bcy = clamp(b.y + b.h / 2 + shift, b.y + 2, b.y + b.h - 2);
  const routes = [];
  if (right - left > 2) {
    const x = clamp((left + right) / 2 + shift, left + 1, right - 1);
    routes.push(a.y < b.y ? [[x, a.y + a.h], [x, b.y]] : [[x, a.y], [x, b.y + b.h]]);
  } else if (bottom - top > 2) {
    const y = clamp((top + bottom) / 2 + shift, top + 1, bottom - 1);
    routes.push(a.x < b.x ? [[a.x + a.w, y], [b.x, y]] : [[a.x, y], [b.x + b.w, y]]);
  }
  const toRight = a.x + a.w <= b.x, toLeft = b.x + b.w <= a.x, down = a.y + a.h <= b.y, up = b.y + b.h <= a.y;
  if (toRight || toLeft) { // a step in the gap between them: middle first, then near either end
    const x1 = toRight ? a.x + a.w : a.x, x2 = toRight ? b.x : b.x + b.w;
    for (const f of [0.5, 0.15, 0.85]) { const x = x1 + (x2 - x1) * f + shift; if (Math.abs(acy - bcy) > 2) routes.push([[x1, acy], [x, acy], [x, bcy], [x2, bcy]]); }
  }
  if (down || up) {
    const y1 = down ? a.y + a.h : a.y, y2 = down ? b.y : b.y + b.h;
    for (const f of [0.5, 0.15, 0.85]) { const y = y1 + (y2 - y1) * f + shift; if (Math.abs(acx - bcx) > 2) routes.push([[acx, y1], [acx, y], [bcx, y], [bcx, y2]]); }
  }
  if ((toRight || toLeft) && (down || up)) { // one corner
    routes.push([[toRight ? a.x + a.w : a.x, acy], [bcx, acy], [bcx, down ? b.y : b.y + b.h]], [[acx, down ? a.y + a.h : a.y], [acx, bcy], [toRight ? b.x : b.x + b.w, bcy]]);
  }
  const crossings = (route) => {
    let count = 0;
    for (let i = 1; i < route.length && count < MANY; i++) {
      const [px, py] = route[i - 1], [qx, qy] = route[i];
      count += crossed(Math.min(px, qx), Math.min(py, qy), Math.max(px, qx), Math.max(py, qy), MANY - count);
    }
    return count;
  };
  if (routes.length && crossings(routes[0]) === 0) return { points: routes[0], clear: true };
  // Ways around: out of the same side of both boxes.
  const under = Math.max(a.y + a.h, b.y + b.h) + 22 + shift, over = Math.min(a.y, b.y) - 22 + shift;
  const beside = Math.max(a.x + a.w, b.x + b.w) + 22 + shift, before = Math.min(a.x, b.x) - 22 + shift;
  routes.push([[acx, a.y + a.h], [acx, under], [bcx, under], [bcx, b.y + b.h]], [[acx, a.y], [acx, over], [bcx, over], [bcx, b.y]],
    [[a.x + a.w, acy], [beside, acy], [beside, bcy], [b.x + b.w, bcy]], [[a.x, acy], [before, acy], [before, bcy], [b.x, bcy]]);
  let best = null, lowest = Infinity;
  for (const route of routes) {
    let cost = crossings(route) * 2000 + route.length * 30;
    for (let i = 1; i < route.length; i++) cost += Math.abs(route[i][0] - route[i - 1][0]) + Math.abs(route[i][1] - route[i - 1][1]);
    if (cost < lowest) { lowest = cost; best = route; }
  }
  return { points: best, clear: false };
}

export function pointAlong(points, fraction) {
  let total = 0;
  for (let i = 1; i < points.length; i++) total += Math.hypot(points[i][0] - points[i - 1][0], points[i][1] - points[i - 1][1]);
  let left = total * fraction;
  for (let i = 1; i < points.length; i++) {
    const [ax, ay] = points[i - 1], [bx, by] = points[i], length = Math.hypot(bx - ax, by - ay);
    if (left <= length && length > 0) return [ax + ((bx - ax) * left) / length, ay + ((by - ay) * left) / length];
    left -= length;
  }
  return points.at(-1);
}

const REACH = 24;        // how far autoRoute may go outside the two boxes it joins
const NODE_EDGE = 3;     // outline and rounding around a figure
const centre = (box) => [box.x + box.w / 2, box.y + box.h / 2];

// Everything needed to draw and hit-test one view.
//   nodes, edges       Maps by id. An edge's `points` and `hidden` are worked out on first use.
//   update(changed)    follow an edit. Returns the areas to redraw, or null for everything.
//   nodesIn, edgesIn   what touches an area, in no particular order
//   lifted(moved)      the same figures and their lines, with some of them somewhere else
export function buildScene(model, viewId) {
  const nodes = new Map(), edges = new Map(), pairs = new Map();
  const nodeBoxes = createBoxes(), edgeBoxes = createBoxes();
  let bounds = null, hashes = null, dirty = [];

  const touch = (item) => { dirty.push([item.x0, item.y0, item.x1, item.y1]); };
  const isContainer = (id) => { const inside = model.linked("node", "parent", id); return (inside.length ?? inside.size) > 0; };
  const solid = (n) => !n.container && n.record.kind !== "group" && n.concept?.type !== "Grouping";
  const pairKey = (record) => (record.source < record.target ? record.source + " " + record.target : record.target + " " + record.source);

  // ---- Figures ----

  function addNode(id, record) {
    const element = record.kind === "element" ? model.element.get(record.element) : null;
    const parent = record.parent ? nodes.get(record.parent) ?? (model.node.has(record.parent) ? addNode(record.parent, model.node.get(record.parent)) : null) : null;
    if (nodes.has(id)) return nodes.get(id);
    const node = {
      id, record, element, concept: element ? CONCEPTS.get(element.type) : null, x: record.x, y: record.y, w: record.w, h: record.h,
      round: element ? isJunction(element.type) : false, container: isContainer(id), parent, depth: parent ? parent.depth + 1 : 0,
      x0: 0, y0: 0, x1: 0, y1: 0, cellSize: 0, cellKey: 0,
    };
    nodes.set(id, node);
    nodeBoxes.add(node, node.x - NODE_EDGE, node.y - NODE_EDGE, node.x + node.w + NODE_EDGE, node.y + node.h + NODE_EDGE);
    return node;
  }

  // ---- Lines ----

  const boxOf = (ref) => {
    const node = nodes.get(ref);
    if (node) return node;
    const edge = edges.get(ref);
    return edge ? { x: edge.x0, y: edge.y0, w: edge.x1 - edge.x0, h: edge.y1 - edge.y0 } : null;
  };

  function placeEdge(edge) {
    const { record, relation } = edge, a = boxOf(record.source), b = boxOf(record.target);
    if (!a || !b) return false;
    // Every route autoRoute can choose stays within this box, so a change elsewhere cannot matter.
    const siblings = pairs.get(pairKey(record)), wide = siblings.length > 1 ? siblings.length * 7 : 0;
    const label = relation ? (relation.name.length + relation.specialization.length) * 3.5 : 0;
    const margin = REACH + wide + Math.max(20, label);
    let x0 = Math.min(a.x, b.x), y0 = Math.min(a.y, b.y), x1 = Math.max(a.x + a.w, b.x + b.w), y1 = Math.max(a.y + a.h, b.y + b.h);
    for (const [x, y] of record.bends) { x0 = Math.min(x0, x); y0 = Math.min(y0, y); x1 = Math.max(x1, x); y1 = Math.max(y1, y); }
    edgeBoxes.add(edge, x0 - margin, y0 - margin, x1 + margin, y1 + margin);
    return true;
  }

  function addEdge(id, record, trail = 0) {
    if (edges.has(id)) return edges.get(id);
    if (trail > 8) return null;
    for (const ref of [record.source, record.target]) if (!nodes.has(ref) && model.edge.has(ref)) addEdge(ref, model.edge.get(ref), trail + 1);
    const edge = new Edge(id, record, record.relation ? model.relation.get(record.relation) ?? null : null);
    const key = pairKey(record), siblings = pairs.get(key);
    if (siblings) { siblings.push(id); siblings.sort(); } else pairs.set(key, [id]);
    edges.set(id, edge);
    if (!placeEdge(edge)) { edges.delete(id); dropFromPair(edge); return null; }
    return edge;
  }
  function dropFromPair(edge) {
    const key = pairKey(edge.record), left = pairs.get(key).filter((id) => id !== edge.id);
    if (left.length) pairs.set(key, left); else pairs.delete(key);
    return left;
  }

  // How many solid figures a level or upright piece of line runs through.
  const crossedBy = (a, b) => (x0, y0, x1, y1, most) => {
    let count = 0;
    nodeBoxes.each(x0, y0, x1, y1, (n) => {
      if (n !== a && n !== b && n.id !== a.id && n.id !== b.id && x0 < n.x + n.w - 1 && x1 > n.x + 1 && y0 < n.y + n.h - 1 && y1 > n.y + 1 && solid(n)) count++;
      return count >= most;
    });
    return count;
  };

  // place(ref) gives the box a line starts from, which during a drag is not the saved one.
  function routeOf(edge, place) {
    const { record } = edge, a = place(record.source), b = place(record.target);
    if (!a || !b) return { points: [[0, 0], [1, 0]], clear: false };
    const together = pairs.get(pairKey(record)), flip = record.source > record.target ? -1 : 1;
    const shift = together && together.length > 1 ? (together.indexOf(edge.id) - (together.length - 1) / 2) * 14 * flip : 0;
    const route = record.bends.length === 0 && a.w > 0 && b.w > 0 ? autoRoute(a, b, shift, crossedBy(a, b)) : null;
    let points = route?.points ?? [exitPoint(a, record.bends[0] ?? centre(b)), ...record.bends, exitPoint(b, record.bends.at(-1) ?? centre(a))];
    points = points.filter((p, i) => i === 0 || Math.hypot(p[0] - points[i - 1][0], p[1] - points[i - 1][1]) > 0.5);
    if (points.length === 1) points.push([points[0][0] + 1, points[0][1]]);
    return { points, clear: route?.clear ?? false };
  }
  const onLine = (points) => { const [x, y] = pointAlong(points, 0.5); return { x, y, w: 0, h: 0, round: true }; };
  const place = (ref) => nodes.get(ref) ?? (edges.has(ref) ? onLine(edges.get(ref).points) : null);
  const isInside = (id, ancestor) => { for (let n = nodes.get(id); n; n = n.parent) if (n.id === ancestor) return true; return false; };

  class Edge {
    constructor(id, record, relation) {
      this.id = id; this.record = record; this.relation = relation;
      this.route = null; this.nested = null;
      this.x0 = 0; this.y0 = 0; this.x1 = 0; this.y1 = 0; this.cellSize = 0; this.cellKey = 0;
    }
    get points() { return (this.route ??= routeOf(this, place)).points; }
    // Nesting already shows a structural relationship, so its line would be noise.
    get hidden() {
      return (this.nested ??= this.relation !== null && STRUCTURAL.has(this.relation.type) &&
        (isInside(this.record.target, this.record.source) || isInside(this.record.source, this.record.target)));
    }
  }

  // ---- Building ----

  for (const id of model.linked("node", "view", viewId)) addNode(id, model.node.get(id));
  for (const id of model.linked("edge", "view", viewId)) addEdge(id, model.edge.get(id));

  // ---- Following edits ----

  // A figure came, went or changed between two boxes: lines that avoided it, or now should, move.
  function reroute(x0, y0, x1, y1, end) {
    const near = [];
    edgeBoxes.each(x0, y0, x1, y1, (edge) => { if (edge.route) near.push(edge); });
    for (const edge of near) {
      const { points, clear } = edge.route;
      if (edge.record.bends.length) continue;
      const hit = points.some(([x, y], i) => i > 0 && Math.min(x, points[i - 1][0]) < x1 && Math.max(x, points[i - 1][0]) > x0 && Math.min(y, points[i - 1][1]) < y1 && Math.max(y, points[i - 1][1]) > y0);
      if (clear && !hit) continue; // took its first choice and still can
      edge.route = null;
      if (performance.now() < end) {
        const now = edge.points;
        if (now.length === points.length && now.every((p, i) => p[0] === points[i][0] && p[1] === points[i][1])) continue;
      }
      touch(edge);
      for (const other of attached(edge.id)) other.route = null;
    }
  }
  const attached = (id, out = new Set(), depth = 0) => {
    for (const field of ["source", "target"]) for (const other of model.linked("edge", field, id)) {
      const edge = edges.get(other);
      if (edge && !out.has(edge)) { out.add(edge); if (depth < 8) attached(other, out, depth + 1); }
    }
    return out;
  };

  function update(changed) {
    if (changed.size > 5000 && changed.size > nodes.size / 10) return null;
    dirty = [];
    const loose = new Set(), boxes = [], containers = new Set();
    const removeEdge = (edge) => {
      if (!edges.has(edge.id)) return;
      touch(edge);
      edgeBoxes.remove(edge);
      edges.delete(edge.id);
      for (const other of dropFromPair(edge)) loose.add(edges.get(other));
    };
    const replaceNode = (id) => {
      const old = nodes.get(id), record = model.node.get(id);
      if (old) {
        touch(old);
        boxes.push([old.x, old.y, old.x + old.w, old.y + old.h]);
        nodeBoxes.remove(old);
        nodes.delete(id);
        containers.add(old.record.parent);
      }
      for (const edge of attached(id)) loose.add(edge);
      if (record?.view !== viewId) return;
      const node = addNode(id, record);
      touch(node);
      boxes.push([node.x, node.y, node.x + node.w, node.y + node.h]);
      containers.add(record.parent);
      hashes?.set(hashId(id), id);
      if (old) { // figures inside hold on to their container
        const adopt = (parent) => { for (const child of model.linked("node", "parent", parent.id)) { const n = nodes.get(child); if (n) { n.parent = parent; n.depth = parent.depth + 1; adopt(n); for (const edge of attached(child)) edge.nested = null; } } };
        adopt(node);
      }
    };
    for (const entry of changed) {
      const slash = entry.indexOf("/"), table = entry.slice(0, slash), id = entry.slice(slash + 1);
      if (table === "node") { if (nodes.has(id) || model.node.get(id)?.view === viewId) replaceNode(id); }
      else if (table === "element") { for (const node of model.linked("node", "element", id)) if (nodes.has(node)) replaceNode(node); }
      else if (table === "relation") { for (const edge of model.linked("edge", "relation", id)) if (edges.has(edge)) loose.add(edges.get(edge)); }
      else if (table === "edge") {
        const old = edges.get(id);
        if (old) { for (const edge of attached(id)) loose.add(edge); removeEdge(old); }
        if (model.edge.get(id)?.view === viewId) loose.add({ id });
      }
    }
    for (const id of containers) {
      const node = nodes.get(id);
      if (node && node.container !== isContainer(id)) { node.container = !node.container; touch(node); boxes.push([node.x, node.y, node.x + node.w, node.y + node.h]); }
    }
    // Lines whose ends, relationship or neighbours changed start again.
    const again = [...loose].filter(Boolean);
    for (const { id } of again) if (edges.has(id)) removeEdge(edges.get(id));
    for (const { id } of again) {
      const record = model.edge.get(id), edge = record && record.view === viewId ? addEdge(id, record) : null;
      if (edge) { touch(edge); hashes?.set(hashId(id), id); for (const other of pairs.get(pairKey(record))) { const sibling = edges.get(other); if (sibling !== edge) { sibling.route = null; touch(sibling); } } }
    }
    const end = performance.now() + 4;
    for (const box of boxes) reroute(...box, end);
    bounds = null;
    return dirty;
  }

  // Figures at other places, with the lines that follow them. bends: new bends for one line.
  function lifted(moved, bends = null) {
    const copies = new Map(), lines = new Map();
    for (const [id, at] of moved) { const n = nodes.get(id); if (n) copies.set(id, { ...n, x: at.x, y: at.y, w: at.w, h: at.h }); }
    const follow = new Set();
    for (const id of copies.keys()) attached(id, follow);
    if (bends && edges.has(bends.id)) { follow.add(edges.get(bends.id)); attached(bends.id, follow); }
    const shift = (id) => { const n = nodes.get(id), copy = copies.get(id); return copy && copy.w === n.w && copy.h === n.h ? [copy.x - n.x, copy.y - n.y] : null; };
    const where = (ref) => copies.get(ref) ?? nodes.get(ref) ?? (edges.has(ref) ? onLine((follow.has(edges.get(ref)) ? lineOf(edges.get(ref)) : edges.get(ref)).points) : null);
    const lineOf = (edge) => {
      let line = lines.get(edge.id);
      if (line) return line;
      const record = bends?.id === edge.id ? { ...edge.record, bends: bends.bends } : edge.record;
      const from = shift(record.source), to = shift(record.target);
      const together = from && to && from[0] === to[0] && from[1] === to[1] && record === edge.record;
      line = { id: edge.id, x0: edge.x0, y0: edge.y0, x1: edge.x1, y1: edge.y1, record, relation: edge.relation, hidden: edge.hidden, points: together ? edge.points.map(([x, y]) => [x + from[0], y + from[1]]) : null };
      lines.set(edge.id, line);
      line.points ??= routeOf(line, where).points;
      return line;
    };
    for (const edge of follow) lineOf(edge);
    return { nodes: [...copies.values()].sort(inFront), edges: [...lines.values()] };
  }

  const collect = (index) => (x0, y0, x1, y1) => { const out = []; index.each(x0, y0, x1, y1, (item) => { out.push(item); }); return out; };
  return {
    nodes, edges, update, lifted, nodesIn: collect(nodeBoxes), edgesIn: collect(edgeBoxes), eachEdge: edgeBoxes.each,
    // Room for everything, without working out any route.
    bounds() {
      if (bounds || nodes.size === 0) return bounds;
      let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity;
      for (const n of nodes.values()) { x0 = Math.min(x0, n.x); y0 = Math.min(y0, n.y); x1 = Math.max(x1, n.x + n.w); y1 = Math.max(y1, n.y + n.h); }
      for (const e of edges.values()) for (const [x, y] of e.record.bends) { x0 = Math.min(x0, x); y0 = Math.min(y0, y); x1 = Math.max(x1, x); y1 = Math.max(y1, y); }
      return (bounds = { x: x0, y: y0, w: x1 - x0, h: y1 - y0 });
    },
    // Presence names figures by a 32-bit hash.
    withHash(hash) {
      if (!hashes) { hashes = new Map(); for (const map of [nodes, edges]) for (const id of map.keys()) hashes.set(hashId(id), id); }
      return hashes.get(hash);
    },
  };
}

// Drawing order: a container before its contents, otherwise by z, then id.
export function inFront(a, b) {
  let p = a, q = b;
  while (p.depth > q.depth) p = p.parent;
  while (q.depth > p.depth) q = q.parent;
  if (p.id === q.id) return a.depth - b.depth;
  while (p.parent !== q.parent && p.parent && q.parent && p.parent.id !== q.parent.id) { p = p.parent; q = q.parent; }
  return p.record.z - q.record.z || (p.id < q.id ? -1 : 1);
}

export function sceneBounds(scene, ids = null) {
  let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity;
  const include = (x, y) => { x0 = Math.min(x0, x); y0 = Math.min(y0, y); x1 = Math.max(x1, x); y1 = Math.max(y1, y); };
  for (const node of scene.nodes.values()) if (!ids || ids.has(node.id)) { include(node.x, node.y); include(node.x + node.w, node.y + node.h); }
  for (const edge of scene.edges.values()) if (!edge.hidden && (!ids || ids.has(edge.id))) for (const [x, y] of edge.points) include(x, y);
  return x0 === Infinity ? null : { x: x0, y: y0, w: x1 - x0, h: y1 - y0 };
}

// ---- Drawing ----

const shade = (hex, factor) => "#" + [1, 3, 5].map((i) => Math.round(parseInt(hex.slice(i, i + 2), 16) * factor).toString(16).padStart(2, "0")).join("");

export function nodeColors(node) {
  const { record, concept } = node;
  const base = concept ? DOMAINS[concept.domain].fill : record.kind === "note" ? "#FFFBE6" : "#F4F6F9";
  const fill = record.fill || (concept?.type === "OrJunction" ? "#ffffff" : base);
  return { fill, line: record.line || (concept?.shape === "junction" ? INK : shade(fill, 0.52)), ink: record.ink || INK };
}

// detail = false leaves out text and icons, for when they would be too small to read.
export function drawNode(painter, node, detail = true) {
  const { record, element, concept, x, y, w, h } = node;
  const { fill, line, ink } = nodeColors(node);
  const size = record.fontSize;
  const lineHeight = Math.round(size * 1.25);
  if (node.round) return painter.path(circlePath(x + w / 2, y + h / 2, w / 2, h / 2), { fill, stroke: line, width: 1.5 });

  if (!detail) return painter.path(boxPath(concept?.shape ?? "square", x, y, w, h), { fill, stroke: line, alpha: node.container || !concept ? 0.6 : 1 });
  if (record.kind === "note") {
    painter.path(`M${x} ${y}H${x + w}V${y + h - 12}L${x + w - 12} ${y + h}H${x}Z`, { fill, stroke: line });
    wrapText(record.text, w - 16, size, 400, Math.max(1, Math.floor((h - 10) / lineHeight)))
      .forEach((text, i) => painter.text(text, x + 8, y + 7 + size + i * lineHeight, { size, color: ink, align: "left" }));
    return;
  }
  const grouping = record.kind === "group" || concept?.type === "Grouping";
  const title = element ? element.name || concept.label : record.text;
  if (grouping) {
    const tab = Math.min(w, Math.max(60, textWidth(title, size, 600) + 24)), top = Math.min(h / 2, lineHeight + 8);
    painter.path(`M${x} ${y + top}H${x + w}V${y + h}H${x}Z`, { fill, alpha: 0.35 });
    painter.path(`M${x} ${y + top}V${y}H${x + tab}V${y + top}`, { fill, alpha: 0.7 });
    painter.path(`M${x} ${y + top}V${y}H${x + tab}V${y + top}M${x} ${y + top}H${x + w}V${y + h}H${x}Z`, { stroke: line, dash: concept ? [6, 4] : null, width: 1.2 });
    painter.text(wrapText(title, w - 16, size, 600, 1)[0], x + 10, y + top / 2 + size * 0.35, { size, color: ink, align: "left", weight: 600 });
    return;
  }
  if (record.figure === "icon") {
    const lines = wrapText(title, w, size, 500, 3);
    const iconSize = Math.max(8, Math.min(w, h - lines.length * lineHeight - 4));
    drawIcon(painter, concept.icon, x + (w - iconSize) / 2, y, iconSize, fill, line);
    lines.forEach((text, i) => painter.text(text, x + w / 2, y + iconSize + 2 + size + i * lineHeight, { size, color: ink, weight: 500 }));
    return;
  }
  painter.path(boxPath(concept.shape, x, y, w, h), { fill, stroke: line, width: 1.2 });
  if (w >= 40 && h >= 24) drawIcon(painter, concept.icon, x + w - 20, y + 5, 14, fill, line);
  const stereotype = element.specialization ? `«${element.specialization}»` : "";
  const room = Math.max(1, Math.floor((h - 8) / lineHeight) - (stereotype ? 1 : 0));
  // Keep clear of the corner icon only when the text would reach it.
  let lines = wrapText(title, w - 16, size, 500, room);
  const tall = (lines.length + (stereotype ? 1 : 0)) * lineHeight;
  if (node.container || (h - tall) / 2 < 18) lines = wrapText(title, w - 44, size, 500, room);
  const total = (lines.length + (stereotype ? 1 : 0)) * lineHeight;
  let baseline = (node.container ? y + 6 : y + (h - total) / 2) + size * 0.98;
  if (stereotype) { painter.text(wrapText(stereotype, w - 44, size - 2, 400, 1)[0], x + w / 2, baseline, { size: size - 2, color: ink }); baseline += lineHeight; }
  for (const text of lines) { painter.text(text, x + w / 2, baseline, { size, color: ink, weight: 500 }); baseline += lineHeight; }
}

// An arrow head at `tip`, pointing away from `from`.
function head(painter, kind, tip, from, color, paper) {
  const angle = Math.atan2(tip[1] - from[1], tip[0] - from[0]), c = Math.cos(angle), s = Math.sin(angle);
  const at = (along, across) => `${(tip[0] - c * along - s * across).toFixed(2)} ${(tip[1] - s * along + c * across).toFixed(2)}`;
  switch (kind) {
    case "diamond": case "diamond-open": return painter.path(`M${at(0, 0)}L${at(8, 5)}L${at(16, 0)}L${at(8, -5)}Z`, { fill: kind === "diamond" ? color : paper, stroke: color, width: 1.2 });
    case "triangle": return painter.path(`M${at(0, 0)}L${at(12, 7)}L${at(12, -7)}Z`, { fill: paper, stroke: color, width: 1.2 });
    case "solid": return painter.path(`M${at(0, 0)}L${at(9, 4.5)}L${at(9, -4.5)}Z`, { fill: color, stroke: color });
    case "open": return painter.path(`M${at(8, 5)}L${at(0, 0)}L${at(8, -5)}`, { stroke: color, width: 1.3 });
    case "half": return painter.path(`M${at(0, 0)}L${at(9, 5)}`, { stroke: color, width: 1.3 });
    case "dot": return painter.path(circlePath(Number((tip[0] - c * 3).toFixed(2)), Number((tip[1] - s * 3).toFixed(2)), 3), { fill: color });
  }
}

export const LINE_STYLE = {
  Composition: { start: "diamond" }, Aggregation: { start: "diamond-open" }, Assignment: { start: "dot", end: "solid" },
  Realization: { end: "triangle", dash: [3, 4] }, Serving: { end: "open" }, Access: { dash: [1.5, 4] },
  Influence: { end: "open", dash: [7, 5] }, Association: {}, Triggering: { end: "solid" }, Flow: { end: "solid", dash: [7, 5] },
  Specialization: { end: "triangle" },
};
export function relationStyle(relation) {
  const style = { start: "", end: "", dash: null, ...LINE_STYLE[relation.type] };
  if (relation.type === "Access") {
    if (relation.access === "Read" || relation.access === "ReadWrite") style.start = "open";
    if (relation.access === "Write" || relation.access === "ReadWrite") style.end = "open";
  }
  if (relation.type === "Association" && relation.directed) style.end = "half";
  return style;
}

export const polyline = (points) => points.map(([x, y], i) => `${i ? "L" : "M"}${+x.toFixed(2)} ${+y.toFixed(2)}`).join("");

// The parts of a line that touch an area. Browsers work through a dashed line dash by dash even
// where it is off the canvas, and in a large view a line can be a hundred screens long.
function partsWithin(points, [x0, y0, x1, y1], period) {
  let d = "", walked = 0, joined = false;
  for (let i = 1; i < points.length; i++) {
    const [ax, ay] = points[i - 1], dx = points[i][0] - ax, dy = points[i][1] - ay, length = Math.hypot(dx, dy);
    let from = 0, to = 1;
    for (const [step, low, high] of [[dx, x0 - ax, x1 - ax], [dy, y0 - ay, y1 - ay]]) {
      if (step === 0) { if (low > 0 || high < 0) to = -1; continue; }
      from = Math.max(from, Math.min(low / step, high / step));
      to = Math.min(to, Math.max(low / step, high / step));
    }
    if (from < to) {
      // Start on a whole dash, so that the pattern is the same in every part.
      if (from > 0) from = Math.max(0, (Math.floor((walked + from * length) / period) * period - walked) / length);
      if (from > 0 || !joined) d += `M${(ax + dx * from).toFixed(2)} ${(ay + dy * from).toFixed(2)}`;
      d += `L${(ax + dx * to).toFixed(2)} ${(ay + dy * to).toFixed(2)}`;
    }
    joined = from < to && to === 1;
    walked += length;
  }
  return d;
}

// area: what will be seen of a long line, to leave the rest out.
export function drawEdge(painter, edge, detail = true, area = null) {
  if (edge.hidden) return;
  const { points, relation, record } = edge, paper = "#ffffff";
  const color = record.line || EDGE;
  const style = relation ? relationStyle(relation) : { start: "", end: "", dash: [2, 3] };
  const label = relation ? [relation.specialization && `«${relation.specialization}»`, relation.name, relation.type === "Influence" && relation.strength].filter(Boolean).join(" ") : "";
  let line = "";
  if (area && (edge.x1 - edge.x0 > 3000 || edge.y1 - edge.y0 > 3000)) {
    const margin = 40 + label.length * 4;
    line = partsWithin(points, [area[0] - margin, area[1] - margin, area[2] + margin, area[3] + margin], style.dash ? style.dash[0] + style.dash[1] : 1);
    if (!line) return;
  } else line = polyline(points);
  painter.path(line, { stroke: color, width: 1.2 * record.width, dash: detail ? style.dash : null });
  if (!detail) return;
  if (style.start) head(painter, style.start, points[0], points[1], color, paper);
  if (style.end) head(painter, style.end, points.at(-1), points.at(-2), color, paper);
  if (!relation) return;
  if (label && record.showLabel) {
    const [x, y] = pointAlong(points, 0.5);
    painter.text(label, x, y - 5, { size: 11, color, halo: paper });
  }
  // Multiplicities sit beside the line, one at each end, on opposite sides when it is short.
  const multiplicity = (text, tip, next, below) => {
    if (!text) return;
    const dx = next[0] - tip[0], dy = next[1] - tip[1], look = { size: 11, color, halo: paper, weight: 600 };
    if (Math.abs(dx) >= Math.abs(dy)) painter.text(text, tip[0] + Math.sign(dx) * 6, tip[1] + (below ? 14 : -6), { ...look, align: dx > 0 ? "left" : "right" });
    else painter.text(text, tip[0] + (below ? -7 : 7), tip[1] + (dy > 0 ? 17 : -9), { ...look, align: below ? "right" : "left" });
  };
  const room = Math.hypot(points[1][0] - points[0][0], points[1][1] - points[0][1]);
  const tight = points.length === 2 && room < 12 + textWidth(relation.sourceMultiplicity + relation.targetMultiplicity, 11, 600) + 10;
  multiplicity(relation.sourceMultiplicity, points[0], points[1], false);
  multiplicity(relation.targetMultiplicity, points.at(-1), points.at(-2), tight);
}

export function drawScene(painter, scene) {
  for (const node of [...scene.nodes.values()].sort(inFront)) drawNode(painter, node);
  for (const edge of scene.edges.values()) drawEdge(painter, edge);
}

export function sceneToSvg(scene, title) {
  const b = sceneBounds(scene) ?? { x: 0, y: 0, w: 100, h: 60 }, pad = 20;
  const painter = svgPainter();
  drawScene(painter, scene);
  const w = Math.ceil(b.w + pad * 2), h = Math.ceil(b.h + pad * 2);
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${h}" viewBox="${Math.floor(b.x - pad)} ${Math.floor(b.y - pad)} ${w} ${h}" font-family='${FONT}' stroke-linejoin="round" stroke-linecap="round"><title>${escape(title)}</title><rect x="${Math.floor(b.x - pad)}" y="${Math.floor(b.y - pad)}" width="${w}" height="${h}" fill="#ffffff"/>${painter.out.join("")}</svg>\n`;
}

// ---- Hit testing ----

export function nodeAt(scene, x, y, skip = null) {
  let found = null;
  for (const node of scene.nodesIn(x, y, x, y)) {
    if (x >= node.x && x <= node.x + node.w && y >= node.y && y <= node.y + node.h && !skip?.has(node.id) && (!found || inFront(node, found) > 0)) found = node;
  }
  return found;
}

export function segmentDistance(x, y, [ax, ay], [bx, by]) {
  const dx = bx - ax, dy = by - ay;
  const t = Math.max(0, Math.min(1, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy || 1)));
  return Math.hypot(x - ax - t * dx, y - ay - t * dy);
}

export function edgeAt(scene, x, y, reach) {
  let best = null, distance = reach;
  for (const edge of scene.edgesIn(x - reach, y - reach, x + reach, y + reach)) {
    if (edge.hidden) continue;
    for (let i = 1; i < edge.points.length; i++) {
      const d = segmentDistance(x, y, edge.points[i - 1], edge.points[i]);
      if (d < distance) { best = { edge, segment: i - 1 }; distance = d; }
    }
  }
  return best;
}
