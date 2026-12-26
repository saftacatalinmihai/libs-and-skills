// Keeps a view as pictures of its parts, so that moving around costs the same however much is
// in it. Each frame puts together the tiles on screen; missing or outdated ones are painted a
// few milliseconds at a time. Until a tile is ready, an older or smaller picture stands in.
import { canvasPainter, drawEdge, drawNode, inFront, nodeColors } from "./scene.js";

const TILE = 512;             // device pixels
const SPARE = 24;             // tiles kept beyond the ones on screen
const OVERVIEW = 1024;        // longest side of the small picture of everything
const READABLE = 3.5;         // smallest text drawn, in screen pixels
const LINE = "#3c4657";

const newCanvas = (w, h) => { const canvas = document.createElement("canvas"); canvas.width = w; canvas.height = h; return canvas; };

// Paints an area. The canvas is already set up so that world coordinates work.
// zoom is in screen pixels, for deciding what is worth drawing.
function* paint(context, scene, [x0, y0, x1, y1], zoom, show) {
  const near = zoom >= 0.28, painter = near ? canvasPainter(context) : null;
  const nodes = scene.nodesIn(x0, y0, x1, y1);
  if (near) nodes.sort(inFront);
  else if (nodes.some((n) => n.depth > 0)) nodes.sort((a, b) => a.depth - b.depth);
  yield;
  let count = 0;
  for (const node of nodes) {
    if (!show(node.id)) continue;
    if (near) { drawNode(painter, node, node.record.fontSize * zoom > READABLE); if (++count % 6 === 0) yield; continue; }
    const { fill, line } = nodeColors(node);
    context.globalAlpha = node.container || !node.concept ? 0.6 : 1;
    context.fillStyle = fill;
    context.fillRect(node.x, node.y, node.w, node.h);
    if (zoom > 0.1) { context.setLineDash([]); context.strokeStyle = line; context.lineWidth = 1; context.strokeRect(node.x, node.y, node.w, node.h); }
    if (++count % 100 === 0) yield;
  }
  context.globalAlpha = 1;
  const edges = scene.edgesIn(x0, y0, x1, y1);
  yield;
  if (near) {
    for (const edge of edges) if (show(edge.id)) { const first = !edge.route; drawEdge(painter, edge, zoom > 0.3, [x0, y0, x1, y1]); if (first || ++count % 6 === 0) yield; }
    return;
  }
  // Too small for arrow heads. Below a tenth, lines go straight and get lighter.
  const far = zoom < 0.1;
  context.lineWidth = far ? 0.5 / zoom : 1.2;
  context.globalAlpha = far ? 0.15 : 1;
  context.strokeStyle = LINE;
  context.setLineDash([]); // the canvas may have been used for something else before
  let open = 0;
  context.beginPath();
  for (const edge of edges) {
    if (!show(edge.id) || edge.hidden) continue;
    const a = far && scene.nodes.get(edge.record.source), b = far && scene.nodes.get(edge.record.target);
    if (a && b) { context.moveTo(a.x + a.w / 2, a.y + a.h / 2); context.lineTo(b.x + b.w / 2, b.y + b.h / 2); }
    else { if (!edge.route) yield; trace(context, edge.points, x0, y0, x1, y1); }
    if (++open === (far ? 100 : 20)) { context.stroke(); context.beginPath(); open = 0; yield; }
  }
  context.stroke();
  context.globalAlpha = 1;
}

// Adds the segments of a line that can be seen in an area to the path.
function trace(context, points, x0, y0, x1, y1) {
  let joined = false;
  for (let i = 1; i < points.length; i++) {
    const [ax, ay] = points[i - 1], [bx, by] = points[i];
    if (Math.max(ax, bx) < x0 - 4 || Math.min(ax, bx) > x1 + 4 || Math.max(ay, by) < y0 - 4 || Math.min(ay, by) > y1 + 4) { joined = false; continue; }
    if (!joined) context.moveTo(ax, ay);
    context.lineTo(bx, by);
    joined = true;
  }
}

const grow = (dirty, [x0, y0, x1, y1]) => (dirty ? [Math.min(dirty[0], x0), Math.min(dirty[1], y0), Math.max(dirty[2], x1), Math.max(dirty[3], y1)] : [x0, y0, x1, y1]);
const touches = (a, b) => a[0] < b[2] && a[2] > b[0] && a[1] < b[3] && a[3] > b[1];

// show(id): whether a figure or line belongs in these tiles; changing the answer needs invalidate().
export function createTiles(scene, { show = () => true, overview = true } = {}) {
  let ratio = 1;                      // device pixels per screen pixel
  let now = null, before = null;      // { scale, tiles } for the current zoom and the one before
  let job = null, frame = 0, wanted = [], area = [0, 0, 1, 1];
  let sx = 0, sy = 0, scale = 1;      // the screen's corner and scale, in device pixels
  let small = null, smallDirty = true;  // the overview: { canvas, scale, x, y, w, h }; dirty is true, false or an area
  const spare = [];

  const keyOf = (i, j) => i + "," + j;
  const areaOf = (set, { i, j }) => { const s = TILE / set.scale; return [i * s, j * s, (i + 1) * s, (j + 1) * s]; };
  const release = (canvas) => { if (canvas && spare.length < 12) spare.push(canvas); };
  const drop = (set) => { if (set) for (const tile of set.tiles.values()) release(tile.canvas); };

  // Starts painting a w by h picture whose corner is at (left, top) in scaled world units.
  // Everything goes to a second canvas first, so a half-finished picture never shows. When
  // `old` is given, only `part` of it is repainted, and at the end that part is copied over.
  // (Copying the whole old picture instead makes browsers redraw all of its history.)
  function begin(old, part, w, h, left, top, atScale, zoom, done, undo) {
    const canvas = w === TILE && h === TILE ? spare.pop() ?? newCanvas(w, h) : newCanvas(w, h), context = canvas.getContext("2d");
    const free = () => { if (w === TILE && h === TILE) release(canvas); };
    let area = [left / atScale, top / atScale, (left + w) / atScale, (top + h) / atScale], px = 0, py = 0, pw = w, ph = h;
    if (old) {
      px = Math.max(0, Math.floor(part[0] * atScale - left) - 2); pw = Math.min(w, Math.ceil(part[2] * atScale - left) + 2) - px;
      py = Math.max(0, Math.floor(part[1] * atScale - top) - 2); ph = Math.min(h, Math.ceil(part[3] * atScale - top) + 2) - py;
      area = [(left + px) / atScale, (top + py) / atScale, (left + px + pw) / atScale, (top + py + ph) / atScale];
    }
    context.setTransform(1, 0, 0, 1, 0, 0);
    context.globalAlpha = 1;
    context.clearRect(0, 0, w, h);
    context.setTransform(atScale, 0, 0, atScale, -left, -top);
    return {
      steps: paint(context, scene, area, zoom, show),
      finish() {
        if (!old) return done(canvas);
        if (pw > 0 && ph > 0) {
          const onto = old.getContext("2d");
          onto.setTransform(1, 0, 0, 1, 0, 0);
          onto.globalAlpha = 1;
          onto.clearRect(px, py, pw, ph);
          onto.drawImage(canvas, px, py, pw, ph, px, py, pw, ph);
        }
        free();
        done(old);
      },
      abandon() { free(); undo(); },
    };
  }

  function start(tile, set) {
    const part = tile.dirty;
    tile.dirty = null;
    const job = begin(tile.canvas, part, TILE, TILE, tile.i * TILE, tile.j * TILE, set.scale, set.scale / ratio, (canvas) => { tile.canvas = canvas; }, () => { tile.dirty = areaOf(set, tile); });
    return Object.assign(job, { tile, set });
  }

  function startSmall() {
    const b = scene.bounds(), part = smallDirty;
    smallDirty = false;
    if (!b) { small = null; return null; }
    const pad = 20, x = b.x - pad, y = b.y - pad, w = b.w + 2 * pad, h = b.h + 2 * pad, scale = Math.min(1, OVERVIEW / w, OVERVIEW / h);
    const same = part !== true && small && small.x === x && small.y === y && small.w === w && small.h === h; // else the frame around everything moved
    return begin(same ? small.canvas : null, part, Math.ceil(w * scale), Math.ceil(h * scale), x * scale, y * scale, scale, Math.min(scale, 0.27), (canvas) => { small = { canvas, scale, x, y, w, h }; }, () => { smallDirty = true; });
  }

  // The next thing to paint: outdated tiles on screen, then missing ones from the middle out,
  // then the overview.
  function next() {
    const dirty = wanted.find((tile) => tile.canvas && tile.dirty);
    if (dirty) return start(dirty, now);
    const cx = (area[0] + area[2]) / 2 * now.scale / TILE - 0.5, cy = (area[1] + area[3]) / 2 * now.scale / TILE - 0.5;
    let best = null, nearest = Infinity;
    for (const tile of wanted) if (!tile.canvas) { const d = Math.hypot(tile.i - cx, tile.j - cy); if (d < nearest) { nearest = d; best = tile; } }
    if (best) return start(best, now);
    return overview && smallDirty ? startSmall() : null;
  }

  // Where a tile is on screen. Whole pixels, so that no seams show.
  function spot(set, i, j) {
    const size = (TILE / set.scale) * scale, x = Math.round(i * size - sx), y = Math.round(j * size - sy);
    return [x, y, Math.round((i + 1) * size - sx) - x, Math.round((j + 1) * size - sy) - y];
  }

  // Shows the older tiles there, or the overview if some of those are missing too. Tiles are
  // see-through, so this must stay inside the gap.
  function fillGap(context, x, y, w, h) {
    context.save();
    context.beginPath();
    context.rect(x, y, w, h);
    context.clip();
    const old = [];
    if (before) {
      const size = (TILE / before.scale) * scale;
      for (let i = Math.floor((x + sx) / size); i * size - sx < x + w; i++) for (let j = Math.floor((y + sy) / size); j * size - sy < y + h; j++) old.push([i, j, before.tiles.get(keyOf(i, j))?.canvas]);
    }
    if (old.length && old.every(([, , canvas]) => canvas)) for (const [i, j, canvas] of old) context.drawImage(canvas, ...spot(before, i, j));
    else if (small) context.drawImage(small.canvas, small.x * scale - sx, small.y * scale - sy, small.w * scale, small.h * scale);
    context.restore();
  }

  return {
    // Each frame: look() at the part of the view that is on screen, work() for a while, draw().
    // Sizes are in device pixels. steady: the zoom is not changing right now.
    look({ x, y, zoom }, width, height, pixelRatio, steady) {
      frame++;
      ratio = pixelRatio;
      scale = zoom * ratio;
      if (!now) now = { scale, tiles: new Map() };
      const off = scale / now.scale;
      if (off !== 1 && (steady || off < 0.55 || off > 1.9)) {
        if (job?.set) { job.abandon(); job = null; }
        // Keep whichever older picture has more in it.
        if ([...now.tiles.values()].some((tile) => tile.canvas)) { drop(before); before = now; } else drop(now);
        now = { scale, tiles: new Map() };
      }
      sx = Math.round(x * scale);
      sy = Math.round(y * scale);
      area = [sx / scale, sy / scale, (sx + width) / scale, (sy + height) / scale];
      wanted = [];
      const s = TILE / now.scale;
      for (let i = Math.floor(area[0] / s); i * s < area[2]; i++) for (let j = Math.floor(area[1] / s); j * s < area[3]; j++) {
        const key = keyOf(i, j);
        let tile = now.tiles.get(key);
        if (!tile) now.tiles.set(key, (tile = { i, j, canvas: null, dirty: null, used: 0 }));
        tile.used = frame;
        wanted.push(tile);
      }
      if (now.tiles.size > wanted.length * 2 + SPARE) {
        for (const [key, tile] of [...now.tiles].sort((a, b) => a[1].used - b[1].used).slice(0, now.tiles.size - wanted.length - SPARE)) {
          if (tile.used === frame || job?.tile === tile) continue;
          release(tile.canvas);
          now.tiles.delete(key);
        }
      }
    },
    // Paints until the time is up. Returns true while there is more to do.
    work(end) {
      if (!now) return false;
      if (job?.tile && job.tile.used !== frame) { job.abandon(); job = null; }
      while ((job ??= next())) {
        while (!job.steps.next().done) if (performance.now() > end) return true;
        job.finish();
        job = null;
        if (performance.now() > end) return this.behind();
      }
      drop(before);
      before = null;
      return false;
    },
    draw(context) {
      for (const tile of wanted) {
        const at = spot(now, tile.i, tile.j);
        if (tile.canvas) context.drawImage(tile.canvas, ...at); else fillGap(context, ...at);
      }
    },
    behind: () => job !== null || wanted.some((tile) => !tile.canvas || tile.dirty) || (overview && smallDirty !== false),
    // True once every tile on screen shows the latest state.
    settled: () => !job?.tile && wanted.every((tile) => tile.canvas && !tile.dirty),
    // The same view, built again. What is on screen stays until it is repainted.
    setScene(next) { if (job) { job.abandon(); job = null; } scene = next; },
    // areas: world boxes that changed, or null for everything.
    invalidate(areas) {
      if (areas?.length === 0) return;
      if (!areas) smallDirty = true;
      else if (smallDirty !== true) for (const box of areas) smallDirty = grow(smallDirty, box);
      if (!now) return;
      for (const [key, tile] of now.tiles) {
        const whole = areaOf(now, tile);
        for (const box of areas ?? [whole]) if (touches(box, whole)) tile.dirty = grow(tile.dirty, box);
        if (tile.dirty && tile.used !== frame && job?.tile !== tile) { release(tile.canvas); now.tiles.delete(key); }
      }
      drop(before);
      before = null;
    },
    get overview() { return small; },
    dispose() { job = null; drop(now); drop(before); now = before = small = null; spare.length = 0; },
  };
}
