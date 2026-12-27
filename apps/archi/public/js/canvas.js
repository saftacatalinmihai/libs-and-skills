// The diagram: draws the open view and turns pointer and keyboard input into commands.
//
// The view itself comes from tiles.js as pictures. On top of it, each frame draws what moves
// or belongs to one person: figures being dragged, selections, handles and pointers.
import { CONCEPTS, JUNCTIONS, ELEMENTS, DOMAINS, RELATIONS, isJunction } from "./metamodel.js";
import { permitted } from "./relations.js";
import {
  FONT, buildScene, canvasPainter, circlePath, drawEdge, drawNode, edgeAt, nodeAt, pointAlong, polyline, sceneBounds, textWidth,
} from "./scene.js";
import { createTiles } from "./tiles.js";
import { GRID, conceptOf, connect, defaultSize, moveOps, placeFigure, reconnect, snap, withDescendants } from "./commands.js";
import { closeMenu, el, openMenu, toast } from "./dom.js";
import { FLAG, hashId } from "./presence.js";
import { iconSvg } from "./icons.js";

const ACCENT = "#2f6fed";
const SNAP_PX = 6;
const WORK_MS = 7;          // painting tiles per frame; with drawing it leaves room at 60 frames a second
const LIVE_MAX = 250;       // figures dragged one by one; more than that move as tiles
const OUTLINE_MAX = 1500;   // selections drawn figure by figure; larger ones get one frame
const NAMES_MAX = 40;      // pointers on screen that still show whose they are

export function createCanvas(app, host) {
  const canvas = el("canvas", { tabindex: "0", "aria-label": "Diagram. Use the model tree for a list of its contents." });
  const minimap = el("canvas", { class: "minimap", "aria-hidden": "true" });
  host.append(canvas, minimap);
  const context = canvas.getContext("2d");
  const camera = { x: 0, y: 0, zoom: 1 };       // world point at the top left, and scale
  const cameras = new Map();                    // view id -> camera, so views reopen as left
  const pointers = new Map();                   // active touches
  let size = { w: 1, h: 1 }, scene = null, tiles = null, shownView = "";
  let lift = null;                              // what is shown away from its saved place, see liftNow()
  let zoomedAt = 0, rush = true;                // when the zoom last changed; rush: paint a new view at once
  let action = null;                            // the gesture in progress
  let touch = app.touch;                        // the last pointer was a finger: larger targets, other gestures
  let holdTimer = 0, lastTap = null, preview = null;
  let hover = null, mouse = [0, 0], inside = false, spaceDown = false, guides = [], frameWanted = false, lastFrame = 0;
  let following = 0;                            // peer id whose screen we mirror

  const toWorld = (px, py) => [camera.x + px / camera.zoom, camera.y + py / camera.zoom];
  const local = (event) => { const r = canvas.getBoundingClientRect(); return [event.clientX - r.left, event.clientY - r.top]; };
  const clientOf = ([x, y]) => { const r = canvas.getBoundingClientRect(); return [r.left + (x - camera.x) * camera.zoom, r.top + (y - camera.y) * camera.zoom]; };
  const editable = () => app.sync.canEdit() && app.viewId !== "";

  // ---- Scene: built when a view opens, then follows each edit ----

  function currentScene() {
    if (!scene) {
      scene = buildScene(app.sync.model, app.viewId);
      if (tiles) { tiles.setScene(scene); tiles.invalidate(null); }
      else { tiles = createTiles(scene, { show: shown }); rush = true; }
    }
    return scene;
  }

  function modelChanged(changed) {
    if (!scene) return;
    const areas = changed ? scene.update(changed) : null;
    if (areas) tiles?.invalidate(areas); else scene = null;
  }

  // Whether the tiles show a figure or line, or it is drawn on top for now.
  function shown(id) {
    if (!lift || lift.landing) return true;
    if (lift.hidden.has(id)) return false;
    const line = lift.tiles ? scene.edges.get(id)?.record : null;
    return !line || !(lift.hidden.has(line.source) || lift.hidden.has(line.target));
  }

  // Figures away from their saved place: my drag, other people's drags, a line being bent.
  // They leave the tiles and are drawn on top. After the drop they stay on top until the
  // tiles have caught up, so nothing blinks.
  function liftNow() {
    const moved = new Map(action?.moved ?? []);
    let bends = action?.kind === "bend" && action.live ? { id: action.id, bends: action.bends } : null;
    if (action?.kind !== "move" || !action.many) for (const person of app.people) {
      if (!(person.flags & (FLAG.DRAG | FLAG.RESIZE)) || person.view !== app.viewHash) continue;
      const first = scene.withHash(person.selection[0]), n = first && app.sync.model.node.get(first);
      if (!n || moved.has(first)) continue;
      if (person.flags & FLAG.RESIZE) { moved.set(first, { x: person.dragX, y: person.dragY, w: Math.max(4, person.dragW), h: Math.max(4, person.dragH) }); continue; }
      const dx = person.dragX - n.x, dy = person.dragY - n.y;
      for (const id of withDescendants(app.sync.model, person.selection.map((hash) => scene.withHash(hash)).filter((id) => app.sync.model.node.has(id)))) {
        const m = app.sync.model.node.get(id);
        if (!moved.has(id)) moved.set(id, { x: m.x + dx, y: m.y + dy, w: m.w, h: m.h });
      }
    }
    if (moved.size === 0 && !bends) {
      if (lift && !lift.landing) { lift.landing = true; showAgain(lift.hidden); }
      else if (lift && tiles.settled()) endLift();
      return;
    }
    if (action?.many) { // too much to redraw each frame: a second set of tiles that slides along
      if (lift?.hidden !== action.all) {
        endLift();
        const group = action.all, inGroup = (id) => { const line = scene.edges.get(id)?.record; return group.has(id) || (line !== undefined && group.has(line.source) && group.has(line.target)); };
        lift = { hidden: group, tiles: createTiles(scene, { show: inGroup, overview: false }) };
        tiles.invalidate(null);
      }
      lift.by = action.by;
      return;
    }
    const parts = scene.lifted(moved, bends), hidden = new Set([...parts.nodes, ...parts.edges].map((part) => part.id));
    const before = lift && !lift.landing ? lift.hidden : new Set(), changed = new Set([...hidden].filter((id) => !before.has(id)));
    for (const id of before) if (!hidden.has(id)) changed.add(id);
    if (lift?.tiles) endLift();
    lift = { parts, hidden };
    showAgain(changed);
  }
  // Repaint where these are saved, because whether the tiles show them has changed.
  function showAgain(ids) {
    if (ids.size === 0) return;
    if (ids.size > 2000) return tiles.invalidate(null);
    tiles.invalidate([...ids].map((id) => scene.nodes.get(id) ?? scene.edges.get(id)).filter(Boolean).map((item) => [item.x0, item.y0, item.x1, item.y1]));
  }
  function endLift() { lift?.tiles?.dispose(); lift = null; }

  // ---- Drawing ----

  const wake = () => { if (!frameWanted) { frameWanted = true; requestAnimationFrame(frame); } };

  function frame(now) {
    frameWanted = false;
    const dt = Math.min(0.1, (now - lastFrame) / 1000), start = performance.now();
    lastFrame = now;
    if (app.samplePresence(dt)) wake();
    if (following) follow();
    draw(start);
  }

  function draw(start = performance.now()) {
    const ratio = devicePixelRatio || 1;
    if (canvas.width !== Math.round(size.w * ratio) || canvas.height !== Math.round(size.h * ratio)) {
      canvas.width = Math.round(size.w * ratio);
      canvas.height = Math.round(size.h * ratio);
    }
    context.setTransform(1, 0, 0, 1, 0, 0);
    context.fillStyle = "#ffffff";
    context.fillRect(0, 0, canvas.width, canvas.height);
    if (!app.viewId || app.sync.version < 0) return;
    const s = currentScene();
    liftNow();
    drawGrid(ratio);
    const steady = performance.now() - zoomedAt > 140, end = start + (rush ? 40 : WORK_MS);
    tiles.look(camera, canvas.width, canvas.height, ratio, steady);
    tiles.work(end);
    tiles.draw(context);
    if (lift?.tiles) {
      lift.tiles.look({ x: camera.x - lift.by[0], y: camera.y - lift.by[1], zoom: camera.zoom }, canvas.width, canvas.height, ratio, steady && !lift.landing);
      if (!lift.landing) lift.tiles.work(end);
      lift.tiles.draw(context);
    }
    // The same rounding as the tiles, so what is drawn on top sits exactly.
    const scale = camera.zoom * ratio;
    context.setTransform(scale, 0, 0, scale, -Math.round(camera.x * scale), -Math.round(camera.y * scale));
    const painter = canvasPainter(context);
    if (lift?.parts) {
      for (const node of lift.parts.nodes) drawNode(painter, node, node.record.fontSize * camera.zoom > 3.5);
      for (const edge of lift.parts.edges) drawEdge(painter, edge, camera.zoom > 0.3, [camera.x, camera.y, camera.x + size.w / camera.zoom, camera.y + size.h / camera.zoom]);
    }
    drawOverlay(painter, s);
    drawMinimap();
    rush = false;
    if (!steady || tiles.behind() || lift?.landing || lift?.tiles?.behind()) wake();
  }

  let dots = null, dotsFor = 0;
  function drawGrid(ratio) {
    if (camera.zoom < 0.5) return;
    const step = GRID * 2 * camera.zoom * ratio;
    if (dotsFor !== step) { // one dot, repeated by the browser
      dotsFor = step;
      const cell = document.createElement("canvas"), side = Math.max(4, Math.round(step));
      cell.width = cell.height = side;
      const c = cell.getContext("2d");
      c.fillStyle = "#d5dbe4";
      c.fillRect(0, 0, 1.4 * ratio, 1.4 * ratio);
      dots = { pattern: context.createPattern(cell, "repeat"), side };
    }
    const scale = camera.zoom * ratio, half = 0.7 * ratio;
    const x = -((camera.x * scale) % step) - half, y = -((camera.y * scale) % step) - half;
    dots.pattern.setTransform(new DOMMatrix([step / dots.side, 0, 0, step / dots.side, x, y]));
    context.fillStyle = dots.pattern;
    context.fillRect(0, 0, canvas.width, canvas.height);
  }

  const rect = (x, y, w, h) => `M${x} ${y}H${x + w}V${y + h}H${x}Z`;

  function drawOverlay(painter, s) {
    const px = 1 / camera.zoom;
    const x1 = camera.x + size.w / camera.zoom, y1 = camera.y + size.h / camera.zoom;
    const liftedNodes = new Map((lift?.parts?.nodes ?? []).map((n) => [n.id, n])), liftedEdges = new Map((lift?.parts?.edges ?? []).map((e) => [e.id, e]));
    const nodeNow = (id) => liftedNodes.get(id) ?? s.nodes.get(id), edgeNow = (id) => liftedEdges.get(id) ?? s.edges.get(id);
    const outline = (id, color, width) => {
      const node = nodeNow(id), edge = edgeNow(id), saved = s.nodes.get(id) ?? s.edges.get(id);
      if (saved && !lift && (saved.x0 > x1 || saved.y0 > y1 || saved.x1 < camera.x || saved.y1 < camera.y)) return;
      if (node) painter.path(rect(node.x - 3 * px, node.y - 3 * px, node.w + 6 * px, node.h + 6 * px), { stroke: color, width: width * px });
      else if (edge && !edge.hidden) painter.path(polyline(edge.points), { stroke: color, width: (width + 2.5) * px, alpha: 0.45 });
    };
    // Other people's selections, then mine on top.
    for (const person of app.people) {
      if (person.view !== app.viewHash) continue;
      const { color } = app.peerInfo(person.peer);
      for (const hash of person.selection) { const id = s.withHash(hash); if (id) outline(id, color, 1.5); }
    }
    if (app.selection.size <= OUTLINE_MAX) for (const id of app.selection) outline(id, ACCENT, 1.5);
    else {
      const b = selectionBounds(s), [dx, dy] = lift?.tiles ? lift.by : [0, 0];
      if (b) painter.path(rect(b.x + dx, b.y + dy, b.w, b.h), { fill: ACCENT, stroke: ACCENT, width: 2 * px, alpha: 0.12 });
    }
    if (hover && !action && !app.selection.has(hover)) outline(hover, ACCENT + "88", 1);
    if (action?.into) { const n = nodeNow(action.into); if (n) painter.path(rect(n.x, n.y, n.w, n.h), { fill: ACCENT, stroke: ACCENT, width: 2 * px, alpha: 0.18 }); }
    for (const [x0, y0, x2, y2] of guides) painter.path(`M${x0} ${y0}L${x2} ${y2}`, { stroke: "#e5484d", width: px });
    if (editable() && !action) {
      const big = touch ? 1.7 : 1; // for a finger
      const one = singleNode();
      if (one && nodeNow(one)) {
        const n = nodeNow(one);
        if (!n.round) for (const [i, [hx, hy]] of handles(n).entries()) if (!touch || i % 2 === 0) painter.path(rect(hx - 4 * px * big, hy - 4 * px * big, 8 * px * big, 8 * px * big), { fill: "#ffffff", stroke: ACCENT, width: 1.2 * px });
      }
      const from = connectorNode(s);
      if (from) for (const [cx, cy] of connectors(from)) {
        painter.path(circlePath(cx, cy, 7 * px * big), { fill: ACCENT, stroke: "#ffffff", width: 1.5 * px });
        painter.path(`M${cx - 3 * px} ${cy}H${cx + 3 * px}M${cx} ${cy - 3 * px}V${cy + 3 * px}`, { stroke: "#ffffff", width: 1.5 * px });
      }
      const edge = singleEdge() && s.edges.get(singleEdge());
      if (edge && !edge.hidden) {
        for (const [bx, by] of edge.record.bends) painter.path(rect(bx - 4 * px * big, by - 4 * px * big, 8 * px * big, 8 * px * big), { fill: "#ffffff", stroke: ACCENT, width: 1.2 * px });
        for (const [ex, ey] of [edge.points[0], edge.points.at(-1)]) painter.path(circlePath(ex, ey, 5 * px * big), { fill: "#ffffff", stroke: ACCENT, width: 1.5 * px });
      }
    }
    if (action?.kind === "connect" || action?.kind === "reconnect") {
      const over = action.over && s.nodes.get(action.over);
      if (over) painter.path(rect(over.x, over.y, over.w, over.h), { stroke: ACCENT, width: 2.5 * px });
      painter.path(`M${action.from[0]} ${action.from[1]}L${action.at[0]} ${action.at[1]}`, { stroke: ACCENT, width: 1.6 * px, dash: [5 * px, 4 * px] });
    }
    if (action?.kind === "band") {
      const [x0, y0] = action.start, [xb, yb] = action.at;
      const d = rect(Math.min(x0, xb), Math.min(y0, yb), Math.abs(xb - x0), Math.abs(yb - y0));
      painter.path(d, { fill: ACCENT, alpha: 0.08 });
      painter.path(d, { stroke: ACCENT, width: px });
    }
    if (action?.held && !action.live) painter.path(circlePath(...action.start, 26 * px), { fill: ACCENT, stroke: ACCENT, width: 2 * px, alpha: 0.18 });
    if (preview || (app.tool.kind === "place" && inside && !touch)) {
      const type = preview?.type ?? app.tool.type, [x, y] = toWorld(...(preview?.at ?? mouse));
      const [w, h] = defaultSize(type.startsWith("existing:") ? app.sync.model.element.get(type.slice(9))?.type ?? "" : type);
      const into = nodeAt(s, x, y);
      if (into && canContain(into)) painter.path(rect(into.x, into.y, into.w, into.h), { fill: ACCENT, stroke: ACCENT, width: 2 * px, alpha: 0.18 });
      painter.path(rect(snap(x - w / 2), snap(y - h / 2), w, h), { fill: ACCENT, stroke: ACCENT, width: px, alpha: 0.15 });
    }
    // In a crowd only pointers on screen are drawn, and names only while they can be told apart.
    const near = app.people.filter((p) => p.view === app.viewHash && ((p.flags & FLAG.CONNECT) || (p.x > camera.x - 200 * px && p.x < x1 + 20 * px && p.y > camera.y - 40 * px && p.y < y1 + 20 * px)));
    for (const person of near) drawPerson(painter, s, person, px, near.length <= NAMES_MAX);
  }

  let boundsFor = null, boundsAt = -1, boundsNow = null;
  function selectionBounds(s) {
    if (boundsFor !== app.selection || boundsAt !== app.revision) { boundsFor = app.selection; boundsAt = app.revision; boundsNow = figureBounds(s, app.selection); }
    return boundsNow;
  }

  function drawPerson(painter, s, person, px, named) {
    const { name, color } = app.peerInfo(person.peer);
    if (person.flags & FLAG.CONNECT) {
      const from = s.nodes.get(s.withHash(person.selection[0]));
      if (from) painter.path(`M${from.x + from.w / 2} ${from.y + from.h / 2}L${person.x} ${person.y}`, { stroke: color, width: 1.5 * px, dash: [5 * px, 4 * px] });
    }
    if (!(person.flags & FLAG.POINTER)) return;
    painter.push(person.x, person.y, px);
    painter.path("M0 0L4.6 16L8 9.6L15 8Z", { fill: color, stroke: "#ffffff", width: 1.4 });
    if (!named) return painter.pop();
    const width = textWidth(name, 12, 600) + 14;
    painter.path(`M18 14H${10 + width}Q${14 + width} 14 ${14 + width} 18V30Q${14 + width} 34 ${10 + width} 34H18Q14 34 14 30V18Q14 14 18 14Z`, { fill: color });
    painter.text(name, 14 + width / 2, 28, { size: 12, color: inkOn(color), weight: 600 });
    painter.pop();
  }

  let minimapKey = "";
  function drawMinimap() {
    const small = tiles.overview, bounds = scene.bounds();
    const screen = { x: camera.x, y: camera.y, w: size.w / camera.zoom, h: size.h / camera.zoom };
    const all = bounds && bounds.x >= screen.x && bounds.y >= screen.y && bounds.x + bounds.w <= screen.x + screen.w && bounds.y + bounds.h <= screen.y + screen.h;
    const hide = !bounds || !small || all || size.w < 500;
    if (minimap.hidden !== hide) minimap.hidden = hide;
    if (hide) return;
    const key = [camera.x, camera.y, camera.zoom, size.w, size.h, small.canvas.width].join();
    if (key === minimapKey && minimap.shows === small) return;
    minimapKey = key;
    minimap.shows = small;
    const x0 = Math.min(bounds.x, screen.x), y0 = Math.min(bounds.y, screen.y);
    const w = Math.max(bounds.x + bounds.w, screen.x + screen.w) - x0, h = Math.max(bounds.y + bounds.h, screen.y + screen.h) - y0;
    const scale = Math.min(168 / w, 112 / h), ratio = devicePixelRatio || 1;
    if (minimap.width !== 180 * ratio) { minimap.width = 180 * ratio; minimap.height = 124 * ratio; }
    const c = minimap.getContext("2d");
    c.setTransform(1, 0, 0, 1, 0, 0);
    c.clearRect(0, 0, minimap.width, minimap.height);
    c.setTransform(ratio * scale, 0, 0, ratio * scale, ratio * (90 - ((x0 + w / 2) * scale)), ratio * (62 - (y0 + h / 2) * scale));
    c.drawImage(small.canvas, small.x, small.y, small.w, small.h);
    c.strokeStyle = ACCENT; c.lineWidth = 1.5 / scale;
    c.strokeRect(screen.x, screen.y, screen.w, screen.h);
    minimap.world = (px, py) => [(px - 90) / scale + x0 + w / 2, (py - 62) / scale + y0 + h / 2];
  }
  const jumpTo = (event) => {
    if (!event.buttons || !minimap.world) return;
    const r = minimap.getBoundingClientRect(), [x, y] = minimap.world(event.clientX - r.left, event.clientY - r.top);
    stopFollowing();
    camera.x = x - size.w / camera.zoom / 2; camera.y = y - size.h / camera.zoom / 2;
    wake();
  };
  minimap.onpointerdown = (event) => { minimap.setPointerCapture(event.pointerId); jumpTo(event); };
  minimap.onpointermove = jumpTo;

  // ---- What is under the pointer ----

  const singleNode = () => (app.selection.size === 1 && app.sync.model.node.has([...app.selection][0]) ? [...app.selection][0] : null);
  const singleEdge = () => (app.selection.size === 1 && app.sync.model.edge.has([...app.selection][0]) ? [...app.selection][0] : null);
  const handles = (n) => [[n.x, n.y], [n.x + n.w / 2, n.y], [n.x + n.w, n.y], [n.x + n.w, n.y + n.h / 2], [n.x + n.w, n.y + n.h], [n.x + n.w / 2, n.y + n.h], [n.x, n.y + n.h], [n.x, n.y + n.h / 2]];
  const CURSORS = ["nwse-resize", "ns-resize", "nesw-resize", "ew-resize", "nwse-resize", "ns-resize", "nesw-resize", "ew-resize"];
  const connectors = (n) => { const d = (touch ? 32 : 20) / camera.zoom; return [[n.x + n.w + d, n.y + n.h / 2], [n.x + n.w / 2, n.y + n.h + d], [n.x - d, n.y + n.h / 2], [n.x + n.w / 2, n.y - d]]; };
  const connectorNode = (s) => (app.tool.kind === "select" && singleNode() ? s.nodes.get(singleNode()) : null);

  function hit(px, py) {
    const s = currentScene(), [x, y] = toWorld(px, py), near = (p, r) => Math.hypot(p[0] - x, p[1] - y) * camera.zoom <= r;
    if (editable()) {
      const from = connectorNode(s);
      if (from) {
        if (connectors(from).some((p) => near(p, touch ? 20 : 10))) return { kind: "connector", id: from.id };
        // A finger gets the corners only, and the middle of a small figure stays free to drag it.
        const reach = touch ? Math.min(18, Math.max(8, (Math.min(from.w, from.h) * camera.zoom) / 3)) : 7;
        if (!from.round) { const i = handles(from).findIndex((p, i) => (!touch || i % 2 === 0) && near(p, reach)); if (i >= 0) return { kind: "handle", id: from.id, index: i }; }
      }
      const edge = singleEdge() && s.edges.get(singleEdge());
      if (edge && !edge.hidden) {
        const reach = touch ? 18 : 8;
        if (near(edge.points[0], reach)) return { kind: "end", id: edge.id, end: "source" };
        if (near(edge.points.at(-1), reach)) return { kind: "end", id: edge.id, end: "target" };
        const i = edge.record.bends.findIndex((p) => near(p, reach));
        if (i >= 0) return { kind: "bend", id: edge.id, index: i };
      }
    }
    const node = nodeAt(s, x, y), edge = edgeAt(s, x, y, (touch ? 14 : 6) / camera.zoom);
    // Lines are drawn over containers, so they win there; plain figures win over lines.
    if (edge && (!node || node.container || node.record.kind === "group" || node.concept?.type === "Grouping")) return { kind: "edge", id: edge.edge.id, segment: edge.segment };
    if (node) return { kind: "node", id: node.id };
    return { kind: "empty" };
  }

  // ---- Pointer gestures ----

  function usePointer(event) {
    const now = event.pointerType === "touch";
    if (now === touch) return;
    touch = app.touch = now;
    app.renderSoon();
  }

  // A finger has no buttons, no hovering and no Shift key, so it works like this:
  //   drag                 moves the paper, or a figure or line that is already selected
  //   tap, double-tap      selects; renames, or adds on empty paper
  //   hold, then drag      picks a figure up at once, or draws a selection box on empty paper
  //   hold, then let go    opens the menu
  const HOLD_MS = 420, TAP_MS = 350;

  // The selected figure at or around this one.
  function selectedAround(id) {
    for (let at = id; at; at = app.sync.model.node.get(at)?.parent) if (app.selection.has(at)) return at;
    return null;
  }

  function touchStart(at, world) {
    const target = hit(...at), grabbed = target.kind === "node" ? selectedAround(target.id) : null;
    clearTimeout(holdTimer);
    if (app.tool.kind === "select") holdTimer = setTimeout(() => holdStart(target, world), HOLD_MS);
    if (["connector", "handle", "end", "bend"].includes(target.kind)) return false; // as with a mouse
    if (app.tool.kind === "connect" && target.kind !== "empty") return false;
    if (app.tool.kind === "select" && editable()) {
      if (grabbed) { action = { kind: "move", start: world, id: grabbed, tap: target, live: false, single: true, moved: null }; return true; }
      if (target.kind === "edge" && app.selection.has(target.id)) { action = { kind: "bend", id: target.id, tap: target, segment: target.segment, bends: null, start: world, live: false }; return true; }
    }
    stopFollowing();
    action = { kind: "pan", start: at, camera: { ...camera }, tap: target };
    return true;
  }

  function holdStart(target, world) {
    if (!action?.tap || action.live) return;
    navigator.vibrate?.(8);
    if (target.kind === "empty") {
      app.select([]);
      action = { kind: "band", start: world, at: world, base: [], held: true };
    } else {
      if (action.kind === "pan") app.select([target.id]);
      const id = target.kind === "node" && editable() ? (selectedAround(target.id) ?? target.id) : null;
      action = { kind: id ? "move" : "rest", start: world, id, live: false, held: true, moved: null };
    }
    wake();
  }

  function tapped(target, at, event) {
    const twice = lastTap && event.timeStamp - lastTap.time < TAP_MS && Math.hypot(at[0] - lastTap.at[0], at[1] - lastTap.at[1]) < 28;
    lastTap = twice ? null : { time: event.timeStamp, at };
    if (app.tool.kind === "place" && editable()) {
      const { type } = app.tool;
      lastTap = null;
      app.setTool({ kind: "select" });
      onLift = () => place(type, toWorld(...at));
      return;
    }
    if (twice) { onLift = () => doubleClick(at, event); return; }
    app.select(target.id ? [target.id] : []);
  }

  // Otherwise the browser follows up with mouse events, which would take the focus from a new name field.
  // What may open the keyboard waits for this event, because iOS allows it here.
  let onLift = null;
  canvas.addEventListener("touchstart", (event) => { if (event.cancelable) event.preventDefault(); }, { passive: false }); // no magnifier or selection in Safari
  canvas.addEventListener("touchend", (event) => { if (event.cancelable) event.preventDefault(); const run = onLift; onLift = null; run?.(); }, { passive: false });

  canvas.onpointerdown = (event) => {
    closeMenu();
    usePointer(event);
    app.setDrawer("");
    canvas.focus({ preventScroll: true });
    canvas.setPointerCapture(event.pointerId);
    const at = local(event);
    mouse = at;
    pointers.set(event.pointerId, at);
    if (pointers.size > 2) return;
    if (pointers.size === 2) { cancel(); action = pinchStart(); return; }
    if (!app.viewId) return;
    const world = toWorld(...at);
    if (touch && touchStart(at, world)) return;
    if (event.button === 1 || spaceDown) {
      stopFollowing();
      action = { kind: "pan", start: at, camera: { ...camera }, tap: null };
      return;
    }
    if (event.button !== 0) return;
    const target = hit(...at);
    if (app.tool.kind === "place" && editable()) {
      const { type } = app.tool;
      app.setTool({ kind: "select" });
      place(type, world, event.altKey);
      return;
    }
    if (app.tool.kind === "connect" && editable()) {
      if (target.kind === "node" || target.kind === "edge") action = startConnect(target.id, world, app.tool.relation);
      return;
    }
    if (target.kind === "connector") { action = startConnect(target.id, world, null); return; }
    if (target.kind === "handle") { const n = scene.nodes.get(target.id); action = { kind: "resize", id: target.id, index: target.index, start: world, box: { x: n.x, y: n.y, w: n.w, h: n.h }, moved: new Map() }; return; }
    if (target.kind === "end") {
      const edge = scene.edges.get(target.id);
      action = { kind: "reconnect", id: target.id, end: target.end, from: target.end === "source" ? edge.points.at(-1) : edge.points[0], at: world, over: null };
      return;
    }
    if (target.kind === "bend") { action = { kind: "bend", id: target.id, bends: scene.edges.get(target.id).record.bends.map((p) => [...p]), index: target.index, start: world, live: false }; return; }
    if (target.kind === "node" || target.kind === "edge") {
      const add = event.shiftKey || event.ctrlKey || event.metaKey;
      const wasSelected = app.selection.has(target.id);
      if (add) app.select(wasSelected ? [...app.selection].filter((id) => id !== target.id) : [...app.selection, target.id]);
      else if (!wasSelected) app.select([target.id]);
      if (target.kind === "node" && editable()) action = { kind: "move", start: world, id: target.id, live: false, single: !add && wasSelected, moved: null };
      if (target.kind === "edge" && editable() && !add) {
        action = { kind: "bend", id: target.id, segment: target.segment, bends: null, start: world, live: false };
      }
      return;
    }
    if (!event.shiftKey) app.select([]);
    action = { kind: "band", start: world, at: world, base: event.shiftKey ? [...app.selection] : [] };
  };

  canvas.onpointermove = (event) => {
    if (!pointers.size) usePointer(event);
    const at = local(event);
    mouse = at;
    inside = true;
    if (pointers.has(event.pointerId)) pointers.set(event.pointerId, at);
    const world = toWorld(...at), scale = camera.zoom;
    wake();
    if (!action) {
      if (touch) { hover = null; return; }
      const target = app.viewId ? hit(...at) : { kind: "empty" };
      hover = target.kind === "node" || target.kind === "edge" ? target.id : null;
      canvas.style.cursor = spaceDown ? "grab" : app.tool.kind !== "select" ? "crosshair" : !editable() ? "default" :
        target.kind === "handle" ? CURSORS[target.index] : target.kind === "node" ? "move" : target.kind === "empty" ? "default" : "pointer";
      return;
    }
    const far = action.start && Math.hypot(world[0] - action.start[0], world[1] - action.start[1]) * scale > (touch ? 8 : 4);
    switch (action.kind) {
      case "pan":
        // A finger is never quite still: until it has clearly moved this is a tap.
        if (action.tap && Math.hypot(at[0] - action.start[0], at[1] - action.start[1]) <= 8) break;
        action.tap = null;
        camera.x = action.camera.x - (at[0] - action.start[0]) / scale;
        camera.y = action.camera.y - (at[1] - action.start[1]) / scale;
        break;
      case "pinch": pinchMove(); break;
      case "band": {
        if (action.held && !far) break;
        action.held = false;
        action.at = world;
        const x0 = Math.min(action.start[0], world[0]), x1 = Math.max(action.start[0], world[0]), y0 = Math.min(action.start[1], world[1]), y1 = Math.max(action.start[1], world[1]);
        const s = currentScene();
        const picked = s.nodesIn(x0, y0, x1, y1).filter((n) => n.x >= x0 && n.x + n.w <= x1 && n.y >= y0 && n.y + n.h <= y1).map((n) => n.id);
        // With very many figures, lines join in when both ends do, which needs no routes.
        const inside = picked.length > OUTLINE_MAX ? new Set(picked) : null;
        const lines = s.edgesIn(x0, y0, x1, y1).filter((e) => (inside ? inside.has(e.record.source) && inside.has(e.record.target) : !e.hidden && e.points.every(([x, y]) => x >= x0 && x <= x1 && y >= y0 && y <= y1))).map((e) => e.id);
        app.select([...new Set([...action.base, ...picked, ...lines])]);
        break;
      }
      case "move": if (action.live || far) dragMove(world, event); break;
      case "resize": dragResize(world, event); break;
      case "bend": if (action.live || far) dragBend(world); break;
      case "connect": case "reconnect": {
        action.at = world;
        const target = hit(...at);
        action.over = (target.kind === "node" || target.kind === "edge") && target.id !== action.source && target.id !== action.id ? target.id : null;
        break;
      }
    }
  };

  canvas.onpointerup = (event) => {
    pointers.delete(event.pointerId);
    clearTimeout(holdTimer);
    const done = action;
    if (done?.kind === "pinch") {
      // One finger may stay to move on.
      const [left] = pointers.values();
      action = pointers.size > 1 ? done : left ? { kind: "pan", start: left, camera: { ...camera }, tap: null } : null;
      return;
    }
    action = null;
    guides = [];
    wake();
    if (!done) return;
    const { model } = app.sync;
    if (done.held && !done.live) return openContext(event);
    if (done.tap && !done.live) return tapped(done.tap, local(event), event);
    if (done.kind === "pan" || done.kind === "rest") return;
    if (done.kind === "move") {
      if (!done.live) { if (done.single && app.selection.size > 1) app.select([done.id]); return; }
      finishMove(done);
    }
    if (done.kind === "resize" && done.moved.size) {
      const to = done.moved.get(done.id);
      app.commit("Resize", [["set", "node", done.id, to]]);
    }
    if (done.kind === "bend" && done.live) app.commit("Bend line", [["set", "edge", done.id, { bends: tidyBends(done) }]]);
    if (done.kind === "connect") finishConnect(done, event);
    if (done.kind === "reconnect" && done.over && model.edge.has(done.id)) {
      const problem = reconnect(app, done.id, done.end, done.over);
      if (problem) toast(problem);
    }
  };
  canvas.onpointercancel = (event) => { pointers.delete(event.pointerId); cancel(); };
  canvas.onpointerleave = () => { inside = false; hover = null; wake(); };

  function cancel() { clearTimeout(holdTimer); action = null; guides = []; wake(); }

  function pinchStart() {
    const [a, b] = [...pointers.values()];
    stopFollowing();
    return { kind: "pinch", distance: Math.hypot(a[0] - b[0], a[1] - b[1]) || 1, world: toWorld((a[0] + b[0]) / 2, (a[1] + b[1]) / 2), zoom: camera.zoom };
  }
  function pinchMove() {
    if (pointers.size < 2) return;
    const [a, b] = [...pointers.values()], mx = (a[0] + b[0]) / 2, my = (a[1] + b[1]) / 2;
    camera.zoom = clampZoom((action.zoom * Math.hypot(a[0] - b[0], a[1] - b[1])) / action.distance);
    camera.x = action.world[0] - mx / camera.zoom;
    camera.y = action.world[1] - my / camera.zoom;
    zoomedAt = performance.now();
    app.renderZoom();
  }

  function dragMove(world, event) {
    const { model } = app.sync;
    if (!action.live) {
      action.live = true;
      action.roots = [...app.selection].filter((id) => model.node.has(id));
      const chosen = new Set(action.roots);
      action.roots = action.roots.filter((id) => { for (let p = model.node.get(id).parent; p; p = model.node.get(p).parent) if (chosen.has(p)) return false; return true; });
      action.all = withDescendants(model, action.roots);
      action.many = action.all.size > LIVE_MAX;
      action.lead = action.roots.includes(action.id) ? action.id : action.roots[0];
    }
    const lead = model.node.get(action.lead);
    if (!lead) return cancel(); // someone deleted it
    let x = lead.x + world[0] - action.start[0], y = lead.y + world[1] - action.start[1];
    guides = [];
    if (event.shiftKey) { if (Math.abs(world[0] - action.start[0]) > Math.abs(world[1] - action.start[1])) y = lead.y; else x = lead.x; }
    const aligned = event.ctrlKey || event.metaKey ? null : alignTo(lead, x, y);
    if (aligned) [x, y] = aligned; else { x = Math.round(x); y = Math.round(y); }
    const dx = x - lead.x, dy = y - lead.y;
    action.moved = new Map();
    if (!action.many) for (const id of action.all) { const n = model.node.get(id); if (n) action.moved.set(id, { x: n.x + dx, y: n.y + dy, w: n.w, h: n.h }); }
    action.by = [dx, dy];
    // The container under the pointer takes the figures in. Alt keeps them where they were.
    const under = event.altKey ? null : nodeAt(currentScene(), world[0], world[1], action.all);
    action.parent = event.altKey ? null : under && canContain(under) ? under.id : "";
    action.into = action.parent && action.parent !== lead.parent ? action.parent : null;
  }

  const canContain = (node) => !node.round && node.record.kind !== "note" && node.record.figure !== "icon";

  // Snap to edges and centres of nearby figures, otherwise to the grid.
  function alignTo(lead, x, y) {
    const reach = SNAP_PX / camera.zoom, s = currentScene();
    const others = s.nodesIn(x - 900, y - 700, x + 900, y + 700).filter((n) => !action.all.has(n.id) && n.id !== lead.parent);
    if (others.length > 600) others.length = 0; // zoomed far out: too many to aim at
    const best = (from, length, spot) => {
      let found = null, distance = reach;
      for (const n of others) for (const target of spot(n)) for (const offset of [0, length / 2, length]) {
        const d = Math.abs(from + offset - target);
        if (d < distance) { distance = d; found = { at: target - offset, line: target, node: n }; }
      }
      return found;
    };
    const vertical = best(x, lead.w, (n) => [n.x, n.x + n.w / 2, n.x + n.w]), horizontal = best(y, lead.h, (n) => [n.y, n.y + n.h / 2, n.y + n.h]);
    const nx = vertical ? Math.round(vertical.at) : snap(x), ny = horizontal ? Math.round(horizontal.at) : snap(y);
    if (vertical) guides.push([vertical.line, Math.min(ny, vertical.node.y), vertical.line, Math.max(ny + lead.h, vertical.node.y + vertical.node.h)]);
    if (horizontal) guides.push([Math.min(nx, horizontal.node.x), horizontal.line, Math.max(nx + lead.w, horizontal.node.x + horizontal.node.w), horizontal.line]);
    return [nx, ny];
  }

  function finishMove(done) {
    const { model } = app.sync;
    const roots = done.roots.filter((id) => model.node.has(id));
    const ops = moveOps(model, new Map(roots.map((id) => [id, done.by])));
    const nested = [];
    if (done.parent !== null) for (const id of roots) {
      if (model.node.get(id).parent === done.parent) continue;
      ops.push(["set", "node", id, { parent: done.parent }]);
      if (done.parent) nested.push(id);
    }
    app.commit("Move", ops);
    if (nested.length === 1) offerNesting(done.parent, nested[0]);
  }

  // Putting one element inside another usually means a structural relationship. Offer it.
  function offerNesting(parent, child) {
    const { model } = app.sync;
    const a = conceptOf(model, parent), b = conceptOf(model, child);
    if (!a || !b || a.type === "Relationship") return;
    const joined = (from, to) => [...model.linked("relation", "source", from)].some((id) => model.relation.get(id).target === to);
    if (joined(a.id, b.id) || joined(b.id, a.id)) return;
    const types = ["Composition", "Aggregation", "Assignment", "Realization"].filter((type) => permitted(a.type, b.type).includes(type));
    if (types.length === 0) return;
    const n = model.node.get(child);
    const [x, y] = clientOf([n.x + n.w, n.y + n.h]);
    const keep = [...app.selection];
    openMenu(x + 6, y + 6, [
      ...types.map((type) => ({ label: type, hint: RELATIONS.get(type).verb, icon: () => iconSvg.relation(type), run: () => { connect(app, type, parent, child); app.select(keep); } })),
      null, { label: "No relationship", run() {} },
    ], { title: "Relate container and content" });
  }

  function dragResize(world, event) {
    const { box, index } = action, dx = world[0] - action.start[0], dy = world[1] - action.start[1];
    let { x, y } = box, x2 = box.x + box.w, y2 = box.y + box.h;
    const round = event.ctrlKey || event.metaKey ? Math.round : snap;
    if ([0, 6, 7].includes(index)) x = Math.min(round(x + dx), x2 - 20);
    if ([2, 3, 4].includes(index)) x2 = Math.max(round(x2 + dx), x + 20);
    if ([0, 1, 2].includes(index)) y = Math.min(round(y + dy), y2 - 20);
    if ([4, 5, 6].includes(index)) y2 = Math.max(round(y2 + dy), y + 20);
    action.moved = new Map([[action.id, { x, y, w: x2 - x, h: y2 - y }]]);
  }

  function dragBend(world) {
    const record = app.sync.model.edge.get(action.id);
    if (!record) return cancel();
    if (!action.live) {
      action.live = true;
      if (!action.bends) { // dragging a segment makes a bend in it
        const edge = scene.edges.get(action.id), corners = record.bends.length ? record.bends : edge.points.slice(1, -1);
        action.bends = corners.map((p) => [...p]);
        action.index = action.segment;
        action.bends.splice(action.index, 0, [...world]);
      }
    }
    action.bends[action.index] = [snap(world[0]), snap(world[1])];
  }

  // Drop bends that lie on the straight line between their neighbours.
  function tidyBends({ id, bends }) {
    const [edge] = currentScene().lifted(new Map(), { id, bends }).edges.filter((e) => e.id === id);
    const all = [edge.points[0], ...bends, edge.points.at(-1)];
    return bends.filter((p, i) => {
      const [a, b] = [all[i], all[i + 2]], length = Math.hypot(b[0] - a[0], b[1] - a[1]) || 1;
      return Math.abs((b[0] - a[0]) * (a[1] - p[1]) - (a[0] - p[0]) * (b[1] - a[1])) / length > 4;
    }).map(([x, y]) => [Math.round(x), Math.round(y)]);
  }

  // ---- Connecting ----

  function startConnect(source, world, relation) {
    const node = scene.nodes.get(source), edge = scene.edges.get(source);
    const from = node ? [node.x + node.w / 2, node.y + node.h / 2] : pointAlong(edge.points, 0.5);
    app.select([source]);
    return { kind: "connect", source, relation, from, at: world, over: null };
  }

  function finishConnect(done, event) {
    const { model } = app.sync;
    if (!model.node.has(done.source) && !model.edge.has(done.source)) return;
    const a = conceptOf(model, done.source);
    if (done.over) {
      const b = conceptOf(model, done.over);
      if (!a || !b) return void connect(app, "", done.source, done.over);
      if (a.id === b.id) return toast("Both figures show the same element.");
      chooseRelation(done.source, done.over, a, b, done.relation, event);
      return;
    }
    if (Math.hypot(done.at[0] - done.from[0], done.at[1] - done.from[1]) * camera.zoom < 30 || !a) return;
    // Dropped on empty paper: make the element at the other end too.
    const [x, y] = done.at;
    const parent = nodeAt(currentScene(), x, y);
    const items = [];
    for (const domain of Object.keys(DOMAINS)) {
      const types = [...ELEMENTS, ...JUNCTIONS].filter((e) => e.domain === domain && permitted(a.type, e.type).some((type) => (done.relation ? type === done.relation : type !== "Association")));
      if (types.length) items.push({ heading: DOMAINS[domain].label });
      for (const { type, label, hint } of types) {
        items.push({ label, hint, icon: () => iconSvg.element(type), run: () => {
          const node = placeFigure(app, type, x, y, { parent: parent && canContain(parent) ? parent.id : "" });
          chooseRelation(done.source, node, a, conceptOf(model, node), done.relation, event, () => startRename(node));
        } });
      }
    }
    if (items.length) openMenu(event.clientX, event.clientY, items, { search() {}, title: "New element" });
  }

  function chooseRelation(source, target, a, b, wanted, event, after = () => {}) {
    const types = permitted(a.type, b.type);
    const make = (type) => { connect(app, type, source, target); after(); };
    if (wanted) {
      if (types.includes(wanted)) return make(wanted);
      toast(`${wanted} is not permitted here. ArchiMate permits: ${types.join(", ") || "nothing"}.`);
      return;
    }
    const back = permitted(b.type, a.type).filter((type) => !types.includes(type) && type !== "Association");
    const item = (type, from, to) => ({ label: RELATIONS.get(type).label, hint: from === source ? RELATIONS.get(type).verb : "reversed", icon: () => iconSvg.relation(type), run: () => { connect(app, type, from, to); after(); } });
    if (types.length + back.length === 0) return toast("ArchiMate permits no relationship between these two.");
    if (types.length + back.length === 1 && types.length) return make(types[0]);
    const items = types.map((type) => item(type, source, target));
    if (back.length) items.push(null, ...back.map((type) => item(type, target, source)));
    openMenu(event.clientX, event.clientY, items, { title: "Relationship" });
  }

  // ---- Placing and naming ----

  function place(type, [x, y], keepOut = false) {
    const parent = keepOut ? null : nodeAt(currentScene(), x, y);
    const element = type.startsWith("existing:") ? type.slice(9) : "";
    const kind = element ? app.sync.model.element.get(element)?.type : type;
    if (!kind) return;
    const into = parent && canContain(parent) ? parent.id : "";
    const node = placeFigure(app, kind, x, y, { element, parent: into });
    if (!element && !isJunction(kind)) startRename(node);
    else if (into && !isJunction(kind)) offerNesting(into, node);
  }

  let editor = null;
  function startRename(id) {
    const { model } = app.sync;
    const record = model.node.get(id);
    if (!record || !editable()) return;
    const node = currentScene().nodes.get(id);
    if (!node || node.round) return;
    const text = record.kind === "element" ? model.element.get(record.element).name : record.text;
    const multi = record.kind === "note";
    finishRename?.(true);
    editor = el("textarea", { class: "rename", "aria-label": "Name", rows: 1, spellcheck: "false" });
    editor.value = text;
    const layout = () => {
      const [x, y] = [(node.x - camera.x) * camera.zoom, (node.y - camera.y) * camera.zoom];
      Object.assign(editor.style, { left: x + "px", top: y + "px", width: Math.max(touch ? 160 : 80, node.w * camera.zoom) + "px", height: Math.max(26, (record.kind === "group" ? 26 : node.h) * camera.zoom) + "px", fontSize: Math.max(touch ? 16 : 0, record.fontSize * camera.zoom) + "px", // iOS zooms the page for less than 16
        fontFamily: FONT, textAlign: multi ? "left" : "center" });
    };
    layout();
    host.append(editor);
    editor.focus({ preventScroll: true });
    editor.select();
    const box = editor;
    // The keyboard of a phone comes up over the diagram: move the figure out from under it.
    const makeRoom = () => {
      const below = box.getBoundingClientRect().bottom + 16 - (visualViewport.offsetTop + visualViewport.height);
      if (closed || below <= 0) return;
      camera.y += below / camera.zoom;
      layout();
      wake();
    };
    globalThis.visualViewport?.addEventListener("resize", makeRoom);
    let closed = false;
    finishRename = (save) => {
      if (closed) return;
      closed = true;
      globalThis.visualViewport?.removeEventListener("resize", makeRoom);
      if (touch) scrollTo(0, 0); // iOS leaves the page shifted
      const value = multi ? box.value : box.value.replace(/\s+/g, " ").trim();
      box.remove();
      editor = null;
      finishRename = null;
      const now = app.sync.model.node.get(id);
      if (save && now && value !== text) app.commit("Rename", [now.kind === "element" ? ["set", "element", now.element, { name: value.slice(0, 1000) }] : ["set", "node", id, { text: value.slice(0, 60000) }]]);
      wake();
    };
    box.onblur = () => finishRename?.(true);
    box.onkeydown = (event) => {
      event.stopPropagation();
      if (event.key === "Escape" || (event.key === "Enter" && (!multi || event.ctrlKey || event.metaKey) && !event.shiftKey)) {
        event.preventDefault();
        finishRename?.(event.key !== "Escape");
        canvas.focus();
      }
    };
  }
  let finishRename = null;

  canvas.ondblclick = (event) => { if (!touch) doubleClick(local(event), event); };
  function doubleClick(at, event) {
    const target = hit(...at);
    if (target.kind === "node") startRename(target.id);
    else if (target.kind === "edge") app.focusName();
    else if (target.kind === "empty" && editable()) quickAdd(at, event);
  }

  function quickAdd(at, event) {
    const { model } = app.sync, world = toWorld(...at);
    const items = [...ELEMENTS, ...JUNCTIONS].map(({ type, label, domain }) => ({ label, hint: DOMAINS[domain].label, icon: () => iconSvg.element(type), run: () => place(type, world) }));
    items.push({ label: "Note", hint: "Text", icon: () => iconSvg.ui("note"), run: () => place("note", world) }, { label: "Group", hint: "Visual group", icon: () => iconSvg.ui("group"), run: () => place("group", world) });
    const search = (query, show) => query.trim() ? app.lists.search(query, (groups) => {
      const found = Object.values(groups).flatMap((list) => Array.from({ length: list.length }, (_, i) => list.at(i))).filter((id) => model.element.has(id)).slice(0, 30)
        .map((id) => { const e = model.element.get(id); return { label: e.name || CONCEPTS.get(e.type).label, hint: "In model: " + CONCEPTS.get(e.type).label, icon: () => iconSvg.element(e.type), run: () => place("existing:" + id, world) }; });
      show(found.length ? [{ heading: "Already in the model" }, ...found] : []);
    }, { limit: 30, only: ["elements"] }) : null;
    openMenu(event.clientX, event.clientY, items, { search, title: "Add to view", type: !touch }); // no keyboard over the list before it is wanted
  }

  canvas.oncontextmenu = (event) => {
    event.preventDefault();
    if (!touch) openContext(event); // a finger gets it from openContext() when it lets go
  };
  function openContext(event) {
    const at = local(event), target = hit(...at);
    if (target.id && !app.selection.has(target.id)) app.select([target.id]);
    if (target.kind === "empty") app.select([]);
    wake();
    const items = app.contextItems(target.kind === "empty" ? toWorld(...at) : null);
    if (target.kind === "empty" && editable()) items.unshift({ label: "Add element…", icon: () => iconSvg.ui("plus"), run: () => quickAdd(at, event) }, null);
    openMenu(event.clientX, event.clientY, items);
  }

  // ---- Camera ----

  // Far enough out to see all of a view, however large.
  const clampZoom = (zoom) => {
    const b = app.viewId ? currentScene().bounds() : null;
    return Math.max(b ? Math.min(0.08, (size.w * 0.8) / b.w, (size.h * 0.8) / b.h) : 0.08, Math.min(4, zoom));
  };
  function zoomAt(factor, px = size.w / 2, py = size.h / 2) {
    const [x, y] = toWorld(px, py);
    stopFollowing();
    camera.zoom = clampZoom(camera.zoom * factor);
    camera.x = x - px / camera.zoom;
    camera.y = y - py / camera.zoom;
    zoomedAt = performance.now();
    finishRename?.(true);
    app.renderZoom();
    wake();
  }
  canvas.addEventListener("wheel", (event) => {
    event.preventDefault();
    const unit = event.deltaMode === 1 ? 16 : 1, at = local(event);
    if (event.ctrlKey || event.metaKey) return zoomAt(Math.exp(-Math.max(-60, Math.min(60, event.deltaY * unit)) * 0.008), ...at);
    stopFollowing();
    finishRename?.(true);
    camera.x += ((event.shiftKey && !event.deltaX ? event.deltaY : event.deltaX) * unit) / camera.zoom;
    camera.y += ((event.shiftKey && !event.deltaX ? 0 : event.deltaY) * unit) / camera.zoom;
    wake();
  }, { passive: false });

  function fit(ids = null) {
    const bounds = app.viewId && (ids ? figureBounds(currentScene(), ids) : currentScene().bounds());
    if (!bounds) Object.assign(camera, { x: -size.w / 2 + 200, y: -size.h / 2 + 120, zoom: 1 });
    else {
      camera.zoom = clampZoom(Math.min(ids ? camera.zoom : 1.25, (size.w - 90) / Math.max(1, bounds.w), (size.h - 110) / Math.max(1, bounds.h)));
      camera.x = bounds.x + bounds.w / 2 - size.w / camera.zoom / 2;
      camera.y = bounds.y + bounds.h / 2 - size.h / camera.zoom / 2;
    }
    zoomedAt = 0;
    app.renderSoon();
    wake();
  }
  function figureBounds(s, ids) {
    return sceneBounds({ nodes: new Map([...ids].filter((id) => s.nodes.has(id)).map((id) => [id, s.nodes.get(id)])), edges: new Map(ids.size > OUTLINE_MAX ? [] : [...ids].filter((id) => s.edges.has(id)).map((id) => [id, s.edges.get(id)])) });
  }

  function follow() {
    const elsewhere = app.peerInfo(following).view;
    if (elsewhere && elsewhere !== app.viewHash) {
      for (const id of app.sync.model.view.keys()) if (hashId(id) === elsewhere) { app.openView(id, true); break; }
      return;
    }
    const person = app.people.find((p) => p.peer === following);
    if (!person) return;
    if (person.cameraW > 1) {
      const zoom = clampZoom(size.w / person.cameraW);
      if (Math.abs(zoom / camera.zoom - 1) > 0.001) { camera.zoom = zoom; zoomedAt = performance.now(); }
      camera.x = person.cameraX - size.w / camera.zoom / 2;
      camera.y = person.cameraY - size.h / camera.zoom / 2;
    }
  }
  function stopFollowing() { if (following) { following = 0; app.renderSoon(); } }

  new ResizeObserver(() => { size = { w: host.clientWidth, h: host.clientHeight }; canvas.style.width = size.w + "px"; canvas.style.height = size.h + "px"; if (app.canvas) draw(); wake(); }).observe(host);
  size = { w: host.clientWidth || 800, h: host.clientHeight || 600 };

  addEventListener("keydown", (event) => { if (event.code === "Space" && document.activeElement === canvas) { spaceDown = true; canvas.style.cursor = "grab"; event.preventDefault(); } });
  addEventListener("keyup", (event) => { if (event.code === "Space") { spaceDown = false; canvas.style.cursor = "default"; } });
  addEventListener("blur", () => { spaceDown = false; });

  return {
    canvas, wake, fit, zoomAt, startRename, place, camera, toWorld, clientOf,
    modelChanged, currentScene,
    painted: () => tiles !== null && tiles.settled() && !tiles.behind() && lift === null && !frameWanted, // for tests
    get zoom() { return camera.zoom; },
    get following() { return following; },
    follow(peer) { following = following === peer ? 0 : peer; wake(); app.renderSoon(); },
    busy: () => action !== null,
    cancel() { if (action) cancel(); },
    mouseWorld: () => (inside ? toWorld(...mouse) : null),
    // Shows where a figure from a panel would go. Returns false if that is outside the diagram.
    preview(type, clientX, clientY) {
      const r = canvas.getBoundingClientRect();
      const over = type !== null && document.elementFromPoint(clientX, clientY) === canvas;
      preview = over ? { type, at: [clientX - r.left, clientY - r.top] } : null;
      wake();
      return over;
    },
    placeAtClient(type, clientX, clientY, keepOut) {
      const r = canvas.getBoundingClientRect();
      if (clientX < r.left || clientX > r.right || clientY < r.top || clientY > r.bottom) return false;
      place(type, toWorld(clientX - r.left, clientY - r.top), keepOut);
      return true;
    },
    centerWorld: () => toWorld(size.w / 2, size.h / 2),
    viewChanged() {
      scene = null;
      tiles?.dispose();
      tiles = null;
      endLift();
      if (shownView) cameras.set(shownView, { ...camera });
      shownView = app.viewId;
      cancel();
      hover = null;
      if (cameras.has(shownView)) Object.assign(camera, cameras.get(shownView));
      else fit();
    },
    // What to tell the others about me.
    presence() {
      const [x, y] = toWorld(...mouse);
      let flags = inside ? FLAG.POINTER : 0;
      let selection = [];
      for (const id of app.selection) { if (selection.length === 8) break; selection.push(id); }
      const drag = { dragX: 0, dragY: 0, dragW: 0, dragH: 0 };
      if (action?.kind === "move" && action.live && action.moved) {
        flags |= FLAG.DRAG;
        selection = [action.lead, ...action.roots.slice(0, 8).filter((id) => id !== action.lead)];
        const at = app.sync.model.node.get(action.lead);
        if (at && action.by) { drag.dragX = at.x + action.by[0]; drag.dragY = at.y + action.by[1]; }
      } else if (action?.kind === "resize" && action.moved.size) {
        flags |= FLAG.RESIZE;
        selection = [action.id];
        const at = action.moved.get(action.id);
        Object.assign(drag, { dragX: at.x, dragY: at.y, dragW: at.w, dragH: at.h });
      } else if (action?.kind === "connect") { flags |= FLAG.CONNECT; selection = [action.source]; }
      return { view: app.viewId, follow: following, flags, selection, x, y, ...drag, cameraX: camera.x + size.w / camera.zoom / 2, cameraY: camera.y + size.h / camera.zoom / 2, cameraW: size.w / camera.zoom };
    },
  };
}

export function inkOn(color) {
  const [r, g, b] = [1, 3, 5].map((i) => parseInt(color.slice(i, i + 2), 16));
  return r * 0.299 + g * 0.587 + b * 0.114 > 150 ? "#1d2430" : "#ffffff";
}
