// Plays the one-file build alone, with real key presses. node tests/alone.js [grove 0 to 3] [picture folder]
// Without a grove, all four at once. Each starts with the groves before it awake, walks to its isles and wakes them.
const { chromium } = require('playwright'), path = require('path'), assert = require('assert'), { spawnSync, spawn } = require('child_process');
const { root, state, until, hold, walk, play, args, listen } = require('./hands.js');
const answers = spawnSync(path.join(root, 'build/isles_test'), { encoding: 'utf8' }).stdout.split('\n').slice(0, 12).map(l => l.match(/states  ([nesw.]+)/)[1]);
const one = async (grove, pictures) => {
  const browser = await chromium.launch({ args }), page = await browser.newPage({ viewport: { width: 360, height: 225 } }), errors = []; listen(page, errors);
  const before = (1 << grove * 3) - 1; await page.addInitScript(n => { if (localStorage.getItem('tollmere') === null) localStorage.setItem('tollmere', n); }, before);
  await page.goto('file://' + path.join(root, 'build/Tollmere.html') + '?light'); await page.waitForFunction(() => window.Module && Module._toll_state); await until(page, 'start', s => s.joined && s.solo && s.fade === 0);
  assert.equal((await state(page)).solved, before); await page.keyboard.press('x');
  for (let isle = grove * 3; isle < grove * 3 + 3; isle++) {
    await walk(page, String.fromCharCode(65 + isle), grove); await hold(page, 'Space', s => s.scene === 1, 'enter'); await until(page, 'enter', s => s.fade < 0.3 && s.isle === isle);
    await play(page, answers[isle]); await until(page, 'answer', s => s.won && s.answered && s.solved >> isle & 1); if (pictures) await page.screenshot({ path: path.join(pictures, 'isle' + (isle + 1) + '.png') });
    await until(page, 'back', s => s.won); await new Promise(r => setTimeout(r, 1500)); await hold(page, 'Enter', s => s.scene === 0, 'leave'); await until(page, 'mere', s => s.fade < 0.3);
  }
  await page.reload(); await page.waitForFunction(() => window.Module && Module._toll_state); const s = await until(page, 'again', t => t.joined); assert.equal(s.solved, (1 << grove * 3 + 3) - 1);
  assert.deepEqual(errors, []); await browser.close(); console.log('grove ' + grove + ': three isles woken, and still awake after a reload');
};
if (process.argv[2]) one(+process.argv[2], process.argv[3]).catch(e => { console.error(e); process.exit(1); });
else Promise.all([0, 1, 2, 3].map(g => new Promise(done => spawn(process.execPath, [__filename, String(g)], { stdio: 'inherit' }).on('exit', done)))).then(codes => process.exit(codes.some(c => c) ? 1 : 0));
