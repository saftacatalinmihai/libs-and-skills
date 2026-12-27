// How smooth is a large model? Opens a link made by big-model.mjs and measures the time between
// frames while using it.   node tests/frames.cjs <link>
// Without a GPU, as on a build server, the numbers are worse than on a desk.
const { chromium } = require("playwright");
const link = process.argv[2], SHOTS = process.env.SHOTS;

(async () => {
  const browser = await chromium.launch({ args: ["--enable-precise-memory-info"] });
  const page = await browser.newPage({ viewport: { width: 1440, height: 860 } });
  page.on("pageerror", (e) => { console.log("ERROR " + e.stack); process.exitCode = 1; });
  const ask = (fn, arg) => page.evaluate(`(${fn})(archi, ${JSON.stringify(arg) ?? "null"})`);
  const until = async (fn, limit = 180000) => { for (const end = Date.now() + limit; Date.now() < end; await page.waitForTimeout(50)) if (await page.evaluate(`typeof archi !== "undefined" && !!(${fn})(archi)`)) return; throw new Error("waited too long for " + fn); };
  const from = Date.now();
  await page.goto(link);
  await until((a) => a.sync.version >= 0 && a.viewId);
  const loaded = Date.now();
  await until((a) => a.canvas.painted());
  console.log(`open ${((loaded - from) / 1000).toFixed(1)} s, first view complete after ${((Date.now() - loaded) / 1000).toFixed(1)} s more, ${await page.evaluate("Math.round(performance.memory.usedJSHeapSize / 1e6)")} MB of JavaScript memory`);
  const large = await ask((a) => a.sync.model.linked("node", "view", a.viewId).size > 1000);

  await page.evaluate(`{
    let last = 0; globalThis.gaps = [];
    const tick = (now) => { if (last) gaps.push(now - last); last = now; requestAnimationFrame(tick); };
    requestAnimationFrame(tick);
    globalThis.long = []; new PerformanceObserver((list) => { for (const e of list.getEntries()) long.push(Math.round(e.duration)); }).observe({ entryTypes: ["longtask"] });
  }`);
  const measure = async (name, run) => {
    await page.waitForTimeout(150);
    await page.evaluate("gaps.length = long.length = 0");
    await run();
    await page.waitForTimeout(50);
    const { gaps, long } = await page.evaluate("({ gaps: [...gaps], long: [...long] })");
    const sorted = [...gaps].sort((a, b) => a - b), at = (f) => sorted[Math.min(sorted.length - 1, Math.floor(sorted.length * f))].toFixed(0);
    console.log(`${name.padEnd(46)} ${String(Math.round(1000 * gaps.length / gaps.reduce((s, g) => s + g, 0))).padStart(3)} fps, median ${at(0.5)} ms, 95% ${at(0.95)} ms, worst ${at(1)} ms${long.length ? ", blocked for " + long.join(" ") + " ms" : ""}`);
  };
  const shot = (name) => SHOTS && page.screenshot({ path: `${SHOTS}/${name}.png` });
  const wheel = async (dx, dy, times, ctrl = false) => { if (ctrl) await page.keyboard.down("Control"); for (let i = 0; i < times; i++) { await page.mouse.wheel(dx, dy); await page.waitForTimeout(12); } if (ctrl) await page.keyboard.up("Control"); };
  const zoomTo = (zoom) => ask((a, z) => { a.canvas.zoomAt(z / a.canvas.zoom); }, zoom);
  const done = () => until((a) => a.canvas.painted());
  await page.mouse.move(700, 430);

  if (large) {
    await shot("big-all");
    const middle = async (zoom) => { await page.waitForTimeout(300); await ask((a) => a.canvas.fit()); await zoomTo(zoom); };
    const there = async (dx, dy) => { await wheel(dx, dy, 50); await wheel(-dx, -dy, 50); };
    const visible = async () => { const n = await ask((a) => { const r = a.canvas.canvas.getBoundingClientRect(), [x, y] = a.canvas.toWorld(0, 0), [x1, y1] = a.canvas.toWorld(r.width, r.height); return a.canvas.currentScene().nodesIn(x, y, x1, y1).length; }); console.log(`  ${n} figures on screen`); if (!n) process.exitCode = 1; };
    await measure("everything on screen: move around", () => there(20, 12));
    await visible();
    await page.waitForTimeout(300); await ask((a) => a.canvas.fit()); await done();
    await measure("zoom in from everything to 100%", () => wheel(0, -55, 90, true));
    await shot("big-zooming");
    await middle(1); await done(); await shot("big-100");
    await measure("100%: move around fast", () => there(130, 70));
    await visible();
    await middle(0.4); await done(); await shot("big-40");
    await measure("40%: move around fast", () => there(130, 70));
    await visible();
    await middle(0.15);
    await measure("15%, straight after opening: move around", () => there(130, 70));
    await visible(); await shot("big-15");
    await measure("zoom out to everything", () => wheel(0, 55, 75, true));
    await page.waitForTimeout(300); await ask((a) => a.canvas.fit()); await done(); await zoomTo(1); await done();
    const spot = await ask((a) => { const r = a.canvas.canvas.getBoundingClientRect(), [x, y] = a.canvas.toWorld(r.width / 2, r.height / 2), n = a.canvas.currentScene().nodesIn(x - 400, y - 250, x + 400, y + 250)[0]; return a.canvas.clientOf([n.x + 40, n.y + 40]); });
    await measure("drag one figure", async () => { await page.mouse.move(...spot); await page.mouse.down(); for (let i = 0; i < 60; i++) { await page.mouse.move(spot[0] + i * 3, spot[1] + i); await page.waitForTimeout(12); } await page.mouse.up(); });
    await measure("rename while everyone sees it", async () => { await page.click("#name-field"); await page.keyboard.type(" renamed live", { delay: 60 }); });
    await ask((a) => { a.select([]); a.canvas.fit(); }); await zoomTo(0.12); await done();
    const gap = await ask((a) => { const r = a.canvas.canvas.getBoundingClientRect(), s = a.canvas.currentScene(); for (let x = 60; x < 200; x += 3) for (let y = 60; y < 200; y += 3) { const [wx, wy] = a.canvas.toWorld(x, y), d = 60; if (!s.nodesIn(wx, wy, wx, wy).length && !s.edgesIn(wx - d, wy - d, wx + d, wy + d).some((e) => e.x1 - e.x0 < 1000)) return [r.left + x, r.top + y]; } return [r.left + 60, r.top + 60]; });
    await measure("drag a selection box over thousands", async () => { await page.mouse.move(...gap); await page.mouse.down(); for (let i = 0; i < 50; i++) { await page.mouse.move(gap[0] + i * 14, gap[1] + i * 12); await page.waitForTimeout(12); } await page.mouse.up(); });
    if (await ask((a) => a.selection.size) < 1000) await ask((a) => { const [x, y] = a.canvas.toWorld(200, 100), [x1, y1] = a.canvas.toWorld(900, 700); a.select(a.canvas.currentScene().nodesIn(x, y, x1, y1).map((n) => n.id)); });
    console.log("  selected " + await ask((a) => a.selection.size));
    const inside = await ask((a) => { const id = [...a.selection].find((id) => { const n = a.sync.model.node.get(id); if (!n) return false; const [x, y] = a.canvas.clientOf([n.x, n.y]); return x > 500 && y > 300; }), n = a.sync.model.node.get(id); return a.canvas.clientOf([n.x + n.w / 2, n.y + n.h / 2]); });
    await measure("drag all of them", async () => { await page.mouse.move(...inside); await page.mouse.down(); for (let i = 0; i < 60; i++) { await page.mouse.move(inside[0] + i * 2, inside[1] + i); await page.waitForTimeout(12); } });
    await shot("big-drag");
    await measure("let go", async () => { await page.mouse.up(); await page.waitForTimeout(800); });
    await page.keyboard.press("Escape");
  } else {
    await measure("scroll the list of views", async () => { await page.mouse.move(120, 150); await wheel(0, 900, 60); });
    await shot("many-views");
    await measure("open 40 views one after another", async () => { for (let i = 0; i < 40; i++) { await ask((a, i) => a.openView(a.lists.views.at((i * 2003) % a.lists.views.length)), i); await page.waitForTimeout(20); } });
  }
  await page.locator(".tabs button", { hasText: "Model" }).click();
  await measure("scroll the list of elements", async () => { await page.mouse.move(120, 600); await wheel(0, 2400, 60); });
  await measure("search the model", async () => { await page.click(".find input"); await page.keyboard.type("ledger 77", { delay: 90 }); await page.waitForTimeout(500); });
  await shot("big-search");
  await page.fill(".find input", "");
  await measure("search everything (Ctrl K)", async () => { await page.keyboard.press("Control+k"); await page.keyboard.type("zzz view 99", { delay: 80 }); await page.waitForTimeout(400); });
  await page.keyboard.press("Escape");
  await measure("check the whole model", async () => { await page.locator(".tabs button", { hasText: "Check" }).click(); await until((a) => a.checkedProblems()); });
  await browser.close();
})();
