// The editor under fingers, at phone and tablet sizes. Start `make && ./archi-server` first, then:
// node tests/touch.cjs. SHOTS=dir also saves pictures. This is Chromium pretending to be a phone:
// touches, scrolling and page size are real, but Safari itself is not tested here.
const { chromium, devices } = require("playwright");
const assert = require("node:assert/strict");
const BASE = process.env.ARCHI_URL ?? "http://localhost:8788";
const SHOTS = process.env.SHOTS;
const wait = (ms) => new Promise((r) => setTimeout(r, ms));

async function run(browser, device, small) {
  const errors = [];
  const { defaultBrowserType, ...settings } = devices[device];
  const context = await browser.newContext(settings);
  const page = await context.newPage();
  page.setDefaultTimeout(6000);
  page.on("pageerror", (e) => errors.push(e.stack));
  page.on("console", (m) => { if (m.type() === "error") errors.push(m.text()); });
  const cdp = await context.newCDPSession(page);
  const send = (type, ...points) => cdp.send("Input.dispatchTouchEvent", { type, touchPoints: points.map(([x, y], id) => ({ x, y, id })) });
  const tap = async (p) => { await send("touchStart", p); await wait(30); await send("touchEnd"); await wait(60); };
  const doubleTap = async (p) => { await tap(p); await tap(p); };
  const drag = async (from, to, { hold = 0, drop = true, steps = 10, down = true } = {}) => { // down: false goes on with a finger that is down
    if (down) { await send("touchStart", from); await wait(hold || 20); }
    for (let i = 1; i <= steps; i++) { await send("touchMove", [from[0] + ((to[0] - from[0]) * i) / steps, from[1] + ((to[1] - from[1]) * i) / steps]); await wait(12); }
    if (drop) { await send("touchEnd"); await wait(60); }
  };
  const shot = (name) => SHOTS && page.screenshot({ path: `${SHOTS}/${device.replaceAll(/\W+/g, "-")}-${name}.png` });
  const step = async (name, action) => { try { await action(); console.log(`ok   ${device}: ${name}`); } catch (error) { console.log(`FAIL ${device}: ${name}\n     ` + error.stack.split("\n").slice(0, 7).join("\n     ")); await shot("fail-" + name.slice(0, 20)); process.exitCode = 1; await send("touchCancel").catch(() => {}); } };
  const state = (fn, arg) => page.evaluate(`(${fn})(archi, ${JSON.stringify(arg) ?? "null"})`);
  const until = async (fn, arg) => {
    for (const end = Date.now() + 5000; Date.now() < end; await wait(40)) if (await page.evaluate(`typeof archi !== "undefined" && !!(${fn})(archi, ${JSON.stringify(arg) ?? "null"})`).catch(() => false)) return;
    throw new Error("timed out waiting for " + fn);
  };
  const find = `const [id, n] = [...a.sync.model.node].find(([, n]) => n.view === a.viewId && a.sync.model.element.get(n.element)?.name === name) ?? [];`;
  const at = (name, fx = 0.5, fy = 0.5) => page.evaluate(`((a, name, fx, fy) => { ${find} return a.canvas.clientOf([n.x + n.w * fx, n.y + n.h * fy]); })(archi, ${JSON.stringify(name)}, ${fx}, ${fy})`);
  const node = (name) => page.evaluate(`((a, name) => { ${find} return n && { id, x: n.x, y: n.y, w: n.w, h: n.h }; })(archi, ${JSON.stringify(name)})`);
  const middle = async (locator) => { await locator.scrollIntoViewIfNeeded(); const b = await locator.boundingBox(); return [b.x + b.width / 2, b.y + b.height / 2]; };
  const panel = async (tab) => { if (small && (await state((a) => a.ui.drawer)) !== "left") await page.tap("[aria-label='Elements and model']"); await page.tap(`.left .tabs button:has-text("${tab}")`); };
  const box = await page.goto(BASE).then(() => page.viewportSize()), W = box.width, H = box.height;

  await page.tap("text=New model");
  await until((a) => a.viewId && a.sync.status === "saved");
  await shot("empty");
  const paper = await page.locator(".middle").boundingBox();
  const spot = (fx, fy) => [paper.x + paper.width * fx, paper.y + paper.height * fy];

  await step("drag an element out of the panel sideways", async () => {
    await panel("Elements");
    await wait(80);
    await shot("palette");
    const from = await middle(page.locator(".tile", { hasText: "Business Actor" })), to = spot(0.3, 0.35);
    await drag(from, [to[0] + 40, from[1]], { drop: false }); // sideways first, then to its place
    await drag([to[0] + 40, from[1]], to, { down: false, drop: false });
    await shot("dragging");
    assert.ok(await state(() => document.documentElement.classList.contains("dragging")), "the drag did not start");
    await send("touchEnd");
    await page.keyboard.type("Customer");
    await page.keyboard.press("Enter");
    const [x, y] = await at("Customer");
    assert.ok(Math.abs(x - to[0]) < 12 && Math.abs(y - (to[1] - 46)) < 12, `landed at ${x},${y} instead of just above ${to}`);
    assert.equal(await state((a) => a.ui.drawer), "");
  });
  await step("hold an element, then drag it straight down", async () => {
    await panel("Elements");
    await wait(80);
    const from = await middle(page.locator(".tile", { hasText: /^Service$/  }));
    const scrolled = await state(() => document.querySelector(".palette").scrollTop);
    await drag(from, [from[0], from[1] + 60], { hold: 350, drop: false });
    assert.equal(await state(() => document.querySelector(".palette").scrollTop), scrolled);
    await drag([from[0], from[1] + 60], spot(0.7, 0.6), { down: false });
    await page.keyboard.type("Support");
    await page.keyboard.press("Enter");
    assert.ok(await node("Support"));
  });
  await step("a quick swipe over the elements scrolls them and places nothing", async () => {
    const before = await state((a) => a.sync.model.node.size);
    await panel("Elements");
    await wait(80);
    const from = [(await middle(page.locator(".tile", { hasText: "Stakeholder" })))[0], paper.y + paper.height * 0.8];
    await drag(from, [from[0], from[1] - 220], { steps: 6 });
    await until(() => document.querySelector(".palette").scrollTop > 80);
    assert.equal(await state((a) => a.sync.model.node.size), before);
    assert.equal(await state((a) => a.tool.kind), "select");
    await state(() => { document.querySelector(".palette").scrollTop = 0; });
  });
  await step("tap an element, then tap where it goes", async () => {
    await panel("Elements");
    await page.locator(".tile", { hasText: /^Role$/  }).tap();
    await wait(80);
    await shot("placing");
    await tap(spot(0.3, 0.75));
    await page.keyboard.type("Agent");
    await page.keyboard.press("Enter");
    assert.ok(await node("Agent"));
  });
  await step("tap selects, and shows the actions", async () => {
    await tap(await at("Customer"));
    assert.deepEqual(await state((a) => [...a.selection]), [(await node("Customer")).id]);
    await wait(80);
    await shot("selected");
    assert.ok(await page.locator(".touch-tools [aria-label=Rename]").isVisible());
  });
  await step("drag a selected figure moves it, any other moves the paper", async () => {
    const before = await node("Customer"), from = await at("Customer");
    await drag(from, [from[0] + 40, from[1] + 50]);
    const after = await node("Customer");
    assert.ok(after.x > before.x + 20 && after.y > before.y + 30, JSON.stringify([before, after]));
    const other = await node("Support"), camera = await state((a) => a.canvas.camera.x), start = await at("Support");
    await drag(start, [start[0] - 30, start[1]]);
    assert.deepEqual(await node("Support"), other);
    assert.ok((await state((a) => a.canvas.camera.x)) > camera + 10);
    await drag([start[0] - 30, start[1]], start);
  });
  await step("hold a figure, then drag it at once", async () => {
    await tap(spot(0.9, 0.1));
    const before = await node("Support"), from = await at("Support");
    await drag(from, [from[0] - 20, from[1] + 50], { hold: 520 });
    assert.ok((await node("Support")).y > before.y + 25);
  });
  await step("drag a blue dot to relate two figures", async () => {
    await tap(spot(0.9, 0.1));
    await tap(await at("Customer"));
    const { w, h } = await node("Customer"), zoom = await state((a) => a.canvas.zoom);
    await drag(await at("Customer", 0.5, 1 + 32 / zoom / h), await at("Agent"));
    await wait(500); // Chromium ignores a tap right after a fast swipe, as if it stopped the scrolling
    await shot("relate");
    await page.locator(".menu button").first().tap();
    await until((a) => a.sync.model.edge.size === 1);
    assert.ok(w > 0);
  });
  await step("drag a corner to resize", async () => {
    await tap(await at("Support"));
    const before = await node("Support"), from = await at("Support", 1, 1);
    await drag([from[0] + 9, from[1] + 9], [from[0] + 39, from[1] + 39]); // a finger rarely hits exactly
    assert.ok((await node("Support")).w > before.w + 10);
  });
  await step("double-tap renames", async () => {
    await tap(spot(0.9, 0.1));
    await wait(400);
    await doubleTap(await at("Support"));
    const size = await page.locator(".rename").evaluate((e) => parseFloat(getComputedStyle(e).fontSize));
    assert.ok(size >= 16, "iOS would zoom in on text of " + size);
    await page.keyboard.type("Help desk");
    await page.keyboard.press("Enter");
    assert.ok(await node("Help desk"));
  });
  await step("double-tap empty paper adds", async () => {
    await wait(400);
    await doubleTap(spot(0.75, 0.2));
    await wait(100);
    await shot("quick-add");
    await page.locator(".menu button", { hasText: "Goal" }).first().tap();
    await page.keyboard.type("Grow");
    await page.keyboard.press("Enter");
    assert.ok(await node("Grow"));
  });
  await step("hold and let go opens the menu", async () => {
    const p = await at("Grow");
    await send("touchStart", p);
    await wait(520);
    await send("touchEnd");
    await wait(100);
    await shot("menu");
    await page.locator(".menu button", { hasText: "Remove from view" }).tap();
    await until((a) => ![...a.sync.model.node.values()].some((n) => a.sync.model.element.get(n.element)?.name === "Grow"));
  });
  await step("hold empty paper and drag selects several, which move together", async () => {
    await page.tap("[aria-label='Fit to screen'], .corner button:nth-child(2)").catch(() => {});
    await wait(200);
    const names = ["Customer", "Agent", "Help desk"];
    const corners = await Promise.all(names.flatMap((n) => [at(n, 0, 0), at(n, 1, 1)]));
    const xs = corners.map((c) => c[0]), ys = corners.map((c) => c[1]);
    const a = [Math.max(paper.x + 3, Math.min(...xs) - 20), Math.max(paper.y + 3, Math.min(...ys) - 20)], b = [Math.min(W - 3, Math.max(...xs) + 20), Math.min(H - 3, Math.max(...ys) + 20)];
    await drag(a, b, { hold: 520, drop: false });
    await shot("band");
    await send("touchEnd");
    const ids = await state((app) => [...app.selection].filter((id) => app.sync.model.node.has(id)).length);
    assert.equal(ids, 3);
    const before = await Promise.all(names.map(node)), from = await at("Agent");
    await drag(from, [from[0] + 5, from[1] - 45]);
    const after = await Promise.all(names.map(node));
    for (const i of [0, 1, 2]) assert.ok(after[i].y < before[i].y - 15, names[i] + " stayed");
  });
  await step("pinch zooms, and one finger goes on moving", async () => {
    const [x, y] = spot(0.5, 0.5), zoom = await state((a) => a.canvas.zoom), nodes = await state((a) => JSON.stringify([...a.sync.model.node.values()]));
    await page.evaluate(() => addEventListener("pointerdown", (event) => { window.lastPointer = event.pointerId; }, true));
    await send("touchStart", [x - 40, y]);
    await send("touchStart", [x - 40, y], [x + 40, y]);
    for (let i = 1; i <= 8; i++) { await send("touchMove", [x - 40 - i * 6, y], [x + 40 + i * 6, y]); await wait(12); }
    const bigger = await state((a) => a.canvas.zoom);
    assert.ok(bigger > zoom * 1.5, `${zoom} -> ${bigger}`);
    // The test protocol can only lift all fingers at once, so the page is told that the second one left.
    await page.evaluate(() => archi.canvas.canvas.dispatchEvent(new PointerEvent("pointerup", { pointerId: window.lastPointer, pointerType: "touch", bubbles: true })));
    const camera = await state((a) => a.canvas.camera.y);
    for (let i = 1; i <= 5; i++) { await send("touchMove", [x - 88, y + i * 10]); await wait(12); }
    await send("touchEnd");
    assert.ok((await state((a) => a.canvas.camera.y)) < camera - 5);
    assert.equal(await state((a) => JSON.stringify([...a.sync.model.node.values()])), nodes);
    assert.equal(await page.evaluate(() => visualViewport.scale), 1);
  });
  await step("drag an existing element from the model list", async () => {
    await state((a) => a.canvas.fit());
    await panel("Model");
    await wait(100);
    await shot("model");
    const before = await state((a) => a.sync.model.node.size);
    const from = await middle(page.locator(".tree .main", { hasText: "Grow" }).or(page.locator(".tree .main", { hasText: "Agent" })).first());
    await drag(from, [from[0] + 60, from[1]], { drop: false });
    await drag([from[0] + 60, from[1]], spot(0.5, 0.5), { down: false });
    await until((a, n) => a.sync.model.node.size === n + 1, before);
  });
  await step("properties are one tap away, and a tap outside closes them", async () => {
    await state((a) => a.canvas.fit());
    await tap(await at("Customer"));
    await wait(80);
    if (small) await page.tap(".touch-tools [aria-label=Properties]");
    await page.locator("#name-field").tap();
    await page.locator("#name-field").fill("Client");
    await shot("properties");
    if (small) { await tap([paper.x + 20, paper.y + 200]); assert.equal(await state((a) => a.ui.drawer), ""); }
    else await tap(spot(0.95, 0.05));
    await until((a) => [...a.sync.model.element.values()].some((e) => e.name === "Client"));
  });
  await step("everything in the bar is on the screen and large enough", async () => {
    const bad = await page.evaluate(() => [...document.querySelectorAll(".bar button, .corner button, .touch-tools button")].map((b) => [b.title || b.ariaLabel || b.textContent, b.getBoundingClientRect()]).filter(([, r]) => r.width && (r.left < 0 || r.right > innerWidth || r.height < 34 || r.width < 28)).map(([n, r]) => `${n} ${Math.round(r.left)}-${Math.round(r.right)} x ${Math.round(r.height)}`));
    assert.deepEqual(bad, []);
    assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth));
    await page.locator(".bar .file").tap();
    await wait(80);
    await shot("file-menu");
    await page.touchscreen.tap(W / 2, H * 0.12);
  });
  await step("no errors in the console", async () => assert.deepEqual(errors, []));
  await context.close();
}

(async () => {
  const browser = await chromium.launch();
  if (!process.env.ONLY)   await run(browser, "iPhone 13", true);
  await run(browser, "iPad Mini", true);
  await run(browser, "iPad Pro 11 landscape", false);
  await browser.close();
})();
