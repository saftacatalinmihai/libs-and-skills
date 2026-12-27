// Two keepers in two browsers against a fresh server. node tests/online.js [picture folder]
// They meet, one wakes an isle and the other hears of it, the server restarts, and both come back with what they had.
const { chromium } = require('playwright'), { spawn } = require('child_process'), fs = require('fs'), path = require('path'), assert = require('assert');
const { root, map, state, until, hold, walk, play, args, listen, sleep } = require('./hands.js');
const pictures = process.argv[2], port = 8791, journal = path.join(root, 'build/online-test.journal');
for (const f of [journal, journal + '.prev', journal + '.tmp']) fs.rmSync(f, { force: true });
let server;
const start = () => new Promise(done => { server = spawn(path.join(root, 'build/tollmere-server'), ['--port', port, '--journal', journal, '--bridge-step', '1', '--web', path.join(root, 'build/web')], { stdio: ['ignore', 'pipe', 'inherit'] }); server.stdout.on('data', d => String(d).includes('http://') && done()); });
const stop = () => new Promise(done => { server.on('exit', done); server.kill('SIGTERM'); });
const shot = async (page, name) => { if (pictures) await page.screenshot({ path: path.join(pictures, name + '.png') }); };

(async () => {
  await start();
  const browser = await chromium.launch({ args }), errors = [];
  const open = async () => { const c = await browser.newContext({ viewport: pictures ? { width: 640, height: 400 } : { width: 360, height: 225 } }), p = await c.newPage(); listen(p, errors); await p.goto(`http://127.0.0.1:${port}/?light`); await p.waitForFunction(() => window.Module && Module._toll_state); await until(p, 'join', s => s.joined && s.fade === 0); return p; };
  const [a, b] = await Promise.all([open(), open()]);
  await until(a, 'see each other', s => s.here === 2 && s.keepers === 2); await until(b, 'see each other', s => s.here === 2);
  assert.notEqual((await state(a)).slot, (await state(b)).slot);
  await shot(a, 'title'); await Promise.all([a, b].map(p => p.keyboard.press('x'))); await sleep(900); await shot(a, 'together');
  console.log('two keepers share a tide');
  await walk(a, 'A', 0); await shot(a, 'shrine'); await hold(a, 'Space', s => s.scene === 1, 'enter'); await until(a, 'enter', s => s.fade < 0.3);
  await play(a, 'eee'); await hold(a, 'z', s => s.count === 2, 'undo'); await play(a, 'enes');
  const won = await until(a, 'answer', s => s.won && s.answered && s.woken === 1); assert.equal(won.turns, 6); assert.equal(won.solved, 1);
  await until(b, 'hears of it', s => s.woken === 1); await sleep(2500); await shot(a, 'awake');
  console.log('an isle woke, and everybody knows');
  await stop(); await until(a, 'line lost', s => !s.joined); await start();
  const back = await until(a, 'back', s => s.joined && s.woken === 1, 40000); assert.equal(back.solved, 1); await until(b, 'back', s => s.joined, 40000);
  console.log('the server restarted: same keeper, same isle, same place');
  await a.close(); assert.deepEqual(errors, []);
  await browser.close(); await stop(); console.log('all well');
})().catch(async e => { console.error(e); server && server.kill('SIGKILL'); process.exit(1); });
