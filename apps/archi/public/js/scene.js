// Turns a view into geometry and draws it. No state and no DOM: the same code paints the
// screen, the minimap, PNG and SVG exports. A painter has path(), text(), push() and pop().
import { CONCEPTS, DOMAINS, RELATIONS, STRUCTURAL, isJunction } from "./metamodel.js";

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
// fewest other figures, then the shortest. blockers: the boxes a line should not run through.
function autoRoute(a, b, shift, blockers) {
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
    for (let i = 1; i < route.length; i++) {
      const [px, py] = route[i - 1], [qx, qy] = route[i];
      const x0 = Math.min(px, qx), x1 = Math.max(px, qx), y0 = Math.min(py, qy), y1 = Math.max(py, qy);
      for (const n of blockers) if (n !== a && n !== b && x0 < n.x + n.w - 1 && x1 > n.x + 1 && y0 < n.y + n.h - 1 && y1 > n.y + 1) count++;
    }
    return count;
  };
  if (routes.length && crossings(routes[0]) === 0) return routes[0];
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
  return best;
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

// Everything needed to draw and hit-test one view. `moved` holds unsaved positions of
// figures being dragged: id -> { x, y, w, h }. While dragging, lines between figures that
// stay put keep their route from `before`, the previous scene.
export function buildScene(model, viewId, moved = new Map(), before = null) {
  const nodes = new Map(), children = new Map(), edges = new Map();
  const list = [];
  for (const [id, record] of model.node) if (record.view === viewId) list.push([id, record]);
  list.sort((a, b) => a[1].z - b[1].z || (a[0] < b[0] ? -1 : 1));
  for (const entry of list) {
    const parent = entry[1].parent;
    if (!children.has(parent)) children.set(parent, []);
    children.get(parent).push(entry);
  }
  const place = (parent) => {
    for (const [id, record] of children.get(parent) ?? []) {
      const element = record.kind === "element" ? model.element.get(record.element) : null;
      const at = moved.get(id) ?? record;
      nodes.set(id, {
        id, record, element, concept: element ? CONCEPTS.get(element.type) : null, x: at.x, y: at.y, w: at.w, h: at.h,
        round: element ? isJunction(element.type) : false, container: (children.get(id)?.length ?? 0) > 0,
      });
      place(id);
    }
  };
  place("");

  const inside = (id, ancestor) => { for (let n = nodes.get(id); n; n = nodes.get(n.record.parent)) if (n.id === ancestor) return true; return false; };
  const solid = [...nodes.values()].filter((n) => !n.container && n.record.kind !== "group" && n.concept?.type !== "Grouping");
  const pairs = new Map(), raw = new Map();
  for (const [id, record] of model.edge) {
    if (record.view !== viewId) continue;
    raw.set(id, record);
    const key = [record.source, record.target].sort().join();
    if (!pairs.has(key)) pairs.set(key, []);
    pairs.get(key).push(id);
  }
  const route = (id, depth) => {
    if (edges.has(id)) return edges.get(id);
    const record = raw.get(id);
    if (!record || depth > 8) return null;
    const relation = record.relation ? model.relation.get(record.relation) : null;
    const end = (ref) => {
      if (nodes.has(ref)) return nodes.get(ref);
      const other = route(ref, depth + 1);
      if (!other) return null;
      const [x, y] = pointAlong(other.points, 0.5);
      return { x, y, w: 0, h: 0, round: true };
    };
    const a = end(record.source), b = end(record.target);
    if (!a || !b) return null;
    const old = before?.edges.get(id);
    if (old && old.record === record && old.relation === relation && !moved.has(record.source) && !moved.has(record.target) && nodes.has(record.source) && nodes.has(record.target)) {
      edges.set(id, old);
      return old;
    }
    // Nesting already shows a structural relationship, so its line would be noise.
    const nested = relation && STRUCTURAL.has(relation.type) && (inside(record.target, record.source) || inside(record.source, record.target));
    const together = pairs.get([record.source, record.target].sort().join());
    const flip = record.source > record.target ? -1 : 1;
    const shift = (together.indexOf(id) - (together.length - 1) / 2) * 14 * (together.length > 1 ? flip : 1);
    let points = record.bends.length === 0 && a.w > 0 && b.w > 0 ? autoRoute(a, b, shift, solid) : null;
    if (!points) {
      const centre = (box) => [box.x + box.w / 2, box.y + box.h / 2];
      points = [exitPoint(a, record.bends[0] ?? centre(b)), ...record.bends, exitPoint(b, record.bends.at(-1) ?? centre(a))];
    }
    points = points.filter((p, i) => i === 0 || Math.hypot(p[0] - points[i - 1][0], p[1] - points[i - 1][1]) > 0.5);
    if (points.length === 1) points.push([points[0][0] + 1, points[0][1]]);
    const edge = { id, record, relation, points, hidden: nested };
    edges.set(id, edge);
    return edge;
  };
  for (const id of raw.keys()) route(id, 0);
  return { nodes, edges };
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

export function drawEdge(painter, edge, detail = true, paper = "#ffffff") {
  if (edge.hidden) return;
  const { points, relation, record } = edge;
  const color = record.line || EDGE;
  const style = relation ? relationStyle(relation) : { start: "", end: "", dash: [2, 3] };
  painter.path(polyline(points), { stroke: color, width: 1.2 * record.width, dash: detail ? style.dash : null });
  if (!detail) return;
  if (style.start) head(painter, style.start, points[0], points[1], color, paper);
  if (style.end) head(painter, style.end, points.at(-1), points.at(-2), color, paper);
  if (!relation) return;
  const label = [relation.specialization && `«${relation.specialization}»`, relation.name, relation.type === "Influence" && relation.strength].filter(Boolean).join(" ");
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

export function drawScene(painter, scene, visible = () => true) {
  for (const node of scene.nodes.values()) if (visible(node)) drawNode(painter, node);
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
  for (const node of scene.nodes.values()) {
    if (x >= node.x && x <= node.x + node.w && y >= node.y && y <= node.y + node.h && !skip?.has(node.id)) found = node; // later is on top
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
  for (const edge of scene.edges.values()) {
    if (edge.hidden) continue;
    for (let i = 1; i < edge.points.length; i++) {
      const d = segmentDistance(x, y, edge.points[i - 1], edge.points[i]);
      if (d < distance) { best = { edge, segment: i - 1 }; distance = d; }
    }
  }
  return best;
}
