// Finds its way about Tollmere in a browser page, with real key presses. Used by online.js and alone.js.
const fs = require('fs'), path = require('path'), root = path.join(__dirname, '..');
const source = fs.readFileSync(path.join(root, 'src/world_map.h'), 'utf8'), rows = [...source.matchAll(/^\s+"([^"]+)"/gm)].map(m => m[1]), W = rows[0].length, map = rows.join('');
const state = page => page.evaluate(() => JSON.parse(Module.ccall('toll_state', 'string', [], [])));
async function until(page, what, test, ms = 30000) { const end = Date.now() + ms; let s; do { s = await state(page); if (test(s)) return s; await sleep(60); } while (Date.now() < end); throw new Error(what + ': ' + JSON.stringify(s)); }
function route(from, to, bridges) {
  const before = new Map([[from, null]]), queue = [from];
  for (const c of queue) { if (c === to) break; for (const [d, key] of [[-W, 'ArrowUp'], [1, 'ArrowRight'], [W, 'ArrowDown'], [-1, 'ArrowLeft']]) { const n = c + d, t = map[n]; if (t && !'~#r!'.includes(t) && !('123'.includes(t) && +t > bridges) && !before.has(n)) { before.set(n, [c, key]); queue.push(n); } } }
  const keys = []; for (let c = to; before.get(c); c = before.get(c)[0]) keys.unshift(before.get(c)[1]); return keys;
}
// Without a GPU there are only a few frames a second, so every key waits until the game has seen it.
async function hold(page, key, test, what) { await page.keyboard.press(key); return until(page, what || key, test, 12000); }
async function walk(page, letter, bridges) {
  const to = map.indexOf(letter);
  for (let tries = 0; tries < 80; tries++) {
    const { cell } = await state(page); if (cell === to) return;
    await hold(page, route(cell, to, bridges)[0], s => s.cell !== cell);
  }
  throw new Error('never reached ' + letter);
}
const keys = { n: 'ArrowUp', e: 'ArrowRight', s: 'ArrowDown', w: 'ArrowLeft', '.': 'Space' };
async function play(page, moves) { for (const m of moves) { const { count } = await state(page); await hold(page, keys[m], s => s.count > count || s.won, 'move ' + m); } }
const args = ['--enable-unsafe-swiftshader', '--autoplay-policy=no-user-gesture-required'];
const listen = (page, errors) => { page.on('pageerror', e => errors.push(String(e))); page.on('console', m => { if (/error|shader/i.test(m.text()) && !/WebSocket|ERR_|favicon/.test(m.text())) errors.push(m.text()); }); };
const sleep = ms => new Promise(r => setTimeout(r, ms));
module.exports = { root, map, state, until, hold, walk, play, args, listen, sleep };
