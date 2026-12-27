// Two people in two real browsers. Start `make && ./archi-server` first, then: node tests/browser.cjs
// SHOTS=dir also saves pictures.
const { chromium } = require("playwright");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const BASE = process.env.ARCHI_URL ?? "http://localhost:8788";
const SHOTS = process.env.SHOTS;

(async () => {
  const browser = await chromium.launch();
  const errors = [];
  const open = async (url, size = { width: 1440, height: 860 }, extra = {}) => {
    const context = await browser.newContext({ viewport: size, acceptDownloads: true, ...extra });
    const page = await context.newPage();
    page.setDefaultTimeout(6000);
    page.on("pageerror", (e) => errors.push(e.stack));
    page.on("console", (m) => { if (m.type() === "error") errors.push(m.text()); });
    await page.goto(url);
    return page;
  };
  const shot = (page, name) => SHOTS && page.screenshot({ path: `${SHOTS}/${name}.png` });
  const step = async (name, run) => { try { await run(); console.log("ok   " + name); } catch (error) { console.log("FAIL " + name + "\n     " + error.message.split("\n").slice(0, 6).join("\n     ")); process.exitCode = 1; } };
  const state = (page, fn, arg) => page.evaluate(`(${fn})(archi, ${JSON.stringify(arg) ?? "null"})`);
  // Polls with evaluate(), because the page's security policy blocks waitForFunction().
  const until = async (page, fn, arg) => {
    for (const end = Date.now() + 6000; Date.now() < end; await new Promise((r) => setTimeout(r, 40))) {
      if (await page.evaluate(`typeof archi !== "undefined" && !!(${fn})(archi, ${JSON.stringify(arg) ?? "null"})`).catch(() => false)) return;
    }
    throw new Error("timed out waiting for " + fn);
  };
  // Screen position of the middle of the figure that shows a named element.
  const at = (page, name, fx = 0.5, fy = 0.5) => state(page, (a, [name, fx, fy]) => {
    const [id] = [...a.sync.model.node].find(([, n]) => n.view === a.viewId && (a.sync.model.element.get(n.element)?.name ?? n.text) === name);
    const n = a.sync.model.node.get(id);
    return a.canvas.clientOf([n.x + n.w * fx, n.y + n.h * fy]);
  }, [name, fx, fy]);
  const drag = async (page, from, to, { hold = false, steps = 8 } = {}) => { await page.mouse.move(...from); await page.mouse.down(); await page.mouse.move(...to, { steps }); if (!hold) await page.mouse.up(); };
  const node = (page, name) => state(page, (a, name) => { const n = [...a.sync.model.node.values()].find((n) => n.view === a.viewId && a.sync.model.element.get(n.element)?.name === name); return n && { x: n.x, y: n.y, parent: n.parent }; }, name);

  const ann = await open(BASE);
  await shot(ann, "home");
  await ann.click("text=New model");
  await ann.waitForURL("**/m/**");
  await until(ann, (a) => a.viewId && a.sync.status === "saved");
  const bob = await open(ann.url());
  await until(bob, (a) => a.peers.size === 2);

  await step("drag from the palette, type a name", async () => {
    const tile = await ann.locator(".tile", { hasText: "Business Actor" }).boundingBox();
    await drag(ann, [tile.x + 20, tile.y + 10], [500, 250]);
    await ann.keyboard.type("Customer");
    await ann.keyboard.press("Enter");
    await until(bob, (a) => [...a.sync.model.element.values()].some((e) => e.name === "Customer" && e.type === "BusinessActor"));
  });
  await step("double-click to add by typing", async () => {
    await ann.mouse.dblclick(900, 250);
    await ann.keyboard.type("servi");
    await ann.keyboard.press("Enter");
    await ann.keyboard.type("Support");
    await ann.keyboard.press("Enter");
    await until(ann, (a) => [...a.sync.model.element.values()].some((e) => e.name === "Support" && e.type === "Service"));
  });
  await step("connect with a blue dot, only permitted relationships are offered", async () => {
    await ann.mouse.click(...(await at(ann, "Support")));
    const [x, y] = await at(ann, "Support", 0, 0.5);
    await drag(ann, [x - 20, y], await at(ann, "Customer"));
    const labels = await ann.locator(".menu button span").allTextContents();
    assert.ok(labels.includes("Serving") && !labels.includes("Access") && !labels.includes("Composition"), labels.join());
    await shot(ann, "relation-menu");
    await ann.click(".menu button:has-text('Serving')");
    await until(bob, (a) => [...a.sync.model.relation.values()].some((r) => r.type === "Serving") && a.sync.model.edge.size === 1);
  });
  await step("drop a dot on empty paper to create and relate", async () => {
    await ann.mouse.click(...(await at(ann, "Support")));
    const [x, y] = await at(ann, "Support", 0.5, 1);
    await drag(ann, [x, y + 20], [900, 480]);
    await ann.keyboard.type("process");
    await ann.keyboard.press("Enter");
    await ann.click(".menu button:has-text('Realization') >> nth=0");
    await ann.keyboard.type("Answer calls");
    await ann.keyboard.press("Enter");
    await until(bob, (a) => a.sync.model.edge.size === 2 && [...a.sync.model.element.values()].some((e) => e.name === "Answer calls"));
  });
  await step("Bob sees Ann's pointer and her drag before she lets go", async () => {
    const before = await node(bob, "Customer");
    await drag(ann, await at(ann, "Customer"), [560, 420], { hold: true });
    await until(bob, (a) => a.people.length === 1 && a.people[0].flags & 2);
    await bob.waitForTimeout(300);
    await shot(bob, "live-drag");
    assert.deepEqual(await node(bob, "Customer"), before, "not saved yet");
    await ann.mouse.up();
    await until(bob, (a, x) => [...a.sync.model.node.values()].some((n) => a.sync.model.element.get(n.element)?.name === "Customer" && n.x !== x), before.x);
    assert.deepEqual(await node(bob, "Customer"), await node(ann, "Customer"));
  });
  await step("typing in a field arrives live, and undo takes back the whole visit", async () => {
    await ann.mouse.click(...(await at(ann, "Support")));
    await until(ann, () => document.querySelector("#name-field")?.value === "Support"); // the panel follows on the next frame
    await ann.fill("#name-field", "");
    await ann.type("#name-field", "Phone support", { delay: 30 });
    await until(bob, (a) => [...a.sync.model.element.values()].some((e) => e.name === "Phone support"));
    await ann.keyboard.press("Enter");
    await ann.mouse.click(420, 780);
    await ann.keyboard.press("Control+z");
    await until(bob, (a) => [...a.sync.model.element.values()].some((e) => e.name === "Support"));
  });
  await step("nesting offers a relationship and hides its line", async () => {
    await ann.mouse.click(...(await at(ann, "Answer calls")));
    const [x, y] = await at(ann, "Answer calls", 1, 1);
    await drag(ann, [x, y], [x + 220, y + 130]);
    await ann.keyboard.press("Escape");
    await ann.mouse.dblclick(620, 640);
    await ann.keyboard.type("process");
    await ann.keyboard.press("Enter");
    await ann.keyboard.type("Pick up");
    await ann.keyboard.press("Enter");
    await drag(ann, await at(ann, "Pick up"), await at(ann, "Answer calls", 0.6, 0.6));
    await ann.click(".menu button:has-text('Composition')");
    await until(ann, (a) => [...a.sync.model.relation.values()].some((r) => r.type === "Composition"));
    assert.ok((await node(ann, "Pick up")).parent);
  });
  await step("multiplicity is checked", async () => {
    await ann.locator(".tabs button", { hasText: "Model" }).click();
    await ann.fill(".find input", "serving");
    await ann.locator(".tree .main", { hasText: "Support" }).last().click();
    const box = ann.locator("label.field", { hasText: "Target multiplicity" }).locator("input");
    await box.fill("5..2"); await box.blur();
    assert.equal(await box.inputValue(), "");
    await box.fill("0..*"); await box.blur();
    await until(bob, (a) => [...a.sync.model.relation.values()].some((r) => r.targetMultiplicity === "0..*"));
    await ann.fill(".find input", "");
  });
  await step("edits made offline arrive after reconnecting", async () => {
    await bob.context().setOffline(true);
    await state(bob, (a) => { a.commit("Add", [["add", "element", "offline1", { type: "Goal", name: "Made offline", documentation: "", specialization: "", properties: [] }]]); });
    await bob.context().setOffline(false);
    await until(ann, (a) => a.sync.model.element.has("offline1"));
  });
  await step("a view link is read only", async () => {
    const link = await state(ann, (a) => location.origin + location.pathname + "#" + a.sync.viewKey);
    const eve = await open(link);
    await until(eve, (a) => a.sync.version >= 0 && a.viewId);
    assert.equal(await eve.locator(".status").textContent(), "View only");
    await eve.mouse.dblclick(700, 700);
    assert.equal(await eve.locator(".menu").count(), 0);
    await shot(eve, "view-only");
    await eve.context().close();
  });
  await step("history lists changes and restores", async () => {
    await ann.locator(".tabs button", { hasText: "History" }).click();
    await ann.locator(".event").first().waitFor();
    await shot(ann, "history");
    await ann.locator(".event", { hasText: "Add serving" }).getByText("Restore").click();
    await ann.locator("dialog .primary").click();
    await until(bob, (a) => a.sync.model.edge.size === 1 && !a.sync.model.element.has("offline1"));
  });
  await step("export, then import as a new model", async () => {
    await ann.click(".file");
    const [file] = await Promise.all([ann.waitForEvent("download"), ann.click(".menu button:has-text('exchange file')")]);
    const path = await file.path();
    assert.match(fs.readFileSync(path, "utf8"), /xsi:type="Serving"/);
    const carl = await open(BASE);
    const [chooser] = await Promise.all([carl.waitForEvent("filechooser"), carl.click("text=Import a file")]);
    await chooser.setFiles({ name: "Shop.xml", mimeType: "text/xml", buffer: fs.readFileSync(path) });
    await carl.waitForURL("**/m/**");
    await until(carl, (a) => a.sync.model.element.size === 2 && a.sync.model.edge.size === 1);
    for (const kind of ["Picture", "Vector picture"]) {
      await carl.click(".file");
      const [picture] = await Promise.all([carl.waitForEvent("download"), carl.locator(".menu button", { hasText: kind }).last().click()]);
      assert.ok(fs.statSync(await picture.path()).size > 800);
    }
    await carl.context().close();
  });
  await step("example: arrange, check, follow", async () => {
    const dana = await open(BASE);
    await dana.click("text=Open the example");
    await dana.waitForURL("**/m/**");
    await until(dana, (a) => a.sync.model.view.size === 3);
    await dana.waitForTimeout(300);
    await shot(dana, "example");
    const eli = await open(dana.url());
    await until(eli, (a) => a.peers.size === 2 && a.people !== undefined);
    await dana.mouse.move(700, 400);
    await eli.locator(".face").first().click();
    await dana.locator(".views .main", { hasText: "Why we do it" }).click();
    await dana.mouse.move(720, 420);
    await until(eli, (a) => a.sync.model.view.get(a.viewId).name === "Why we do it");
    await dana.waitForTimeout(400);
    await shot(eli, "following");
    await dana.locator(".tabs button", { hasText: "Check" }).click();
    assert.equal(await dana.locator(".problem").count(), 0);
    await dana.click("button[title='Arrange automatically']");
    await dana.waitForTimeout(400);
    await shot(dana, "arranged");
    await eli.context().close();
    await dana.context().close();
  });
  await step("lines bend, reconnect and reverse; figures copy and duplicate", async () => {
    const page = await open(BASE);
    await page.click("text=Open the example");
    await page.waitForURL("**/m/**");
    await until(page, (a) => a.sync.model.view.size === 3);
    const line = (name) => state(page, (a, name) => { const [id] = [...a.sync.model.edge].find(([, e]) => e.view === a.viewId && a.sync.model.relation.get(e.relation)?.name === name); a.select([id]); return id; }, name);
    const edge = await line("ride cost");
    const [[ax, ay], [bx]] = [await at(page, "Fleet platform", 1, 0.5), await at(page, "Payment gateway", 0, 0.5)];
    await drag(page, [(ax + bx) / 2, ay], [(ax + bx) / 2, ay + 60]);
    await until(page, (a, id) => a.sync.model.edge.get(id).bends.length === 1, edge);
    await page.locator(".link", { hasText: "Reverse direction" }).click();
    await until(page, (a, id) => { const e = a.sync.model.edge.get(id), r = a.sync.model.relation.get(e.relation); return a.sync.model.node.get(e.source).element === r.source && a.sync.model.element.get(r.source).name === "Payment gateway"; }, edge);
    await page.keyboard.press("Control+z");
    await page.keyboard.press("Control+z");
    await until(page, (a, id) => a.sync.model.edge.get(id).bends.length === 0, edge);
    await line("ride cost");
    await drag(page, [bx, ay], await at(page, "Rider app"));
    await until(page, (a, id) => a.sync.model.element.get(a.sync.model.relation.get(a.sync.model.edge.get(id).relation).target).name === "Rider app", edge);
    const count = () => state(page, (a) => [a.sync.model.element.size, a.sync.model.node.size]);
    const [elements, nodes] = await count();
    await page.mouse.click(...(await at(page, "Rent a bike", 0.5, 0.08)));
    await page.keyboard.press("Control+c");
    await page.keyboard.press("Control+v");
    await until(page, (a, n) => a.sync.model.node.size === n + 4, nodes);
    assert.equal((await count())[0], elements, "pasting shows the same elements again");
    await page.keyboard.press("Control+d");
    await until(page, (a, n) => a.sync.model.element.size === n + 4, elements);
    await page.locator(".views .row.on .more").click({ force: true });
    await page.locator(".menu button", { hasText: "Duplicate" }).click();
    await until(page, (a) => a.sync.model.view.size === 4 && a.sync.status === "saved");
    await page.context().close();
  });
  await step("phone size", async () => {
    const phone = await open(ann.url(), { width: 390, height: 780 }, { hasTouch: true, isMobile: true });
    await until(phone, (a) => a.viewId);
    await phone.locator(".only-small").first().tap();
    await phone.waitForTimeout(200);
    await shot(phone, "phone-drawer");
    const share = await phone.locator(".bar > *").last().boundingBox();
    assert.ok(share.x + share.width <= 390, "the whole toolbar fits");
    await phone.locator(".tile", { hasText: "Goal" }).first().tap();
    await phone.touchscreen.tap(200, 600);
    await phone.keyboard.type("From a phone");
    await phone.keyboard.press("Enter");
    await until(ann, (a) => [...a.sync.model.element.values()].some((e) => e.name === "From a phone"));
    await shot(phone, "phone");
    await phone.context().close();
  });
  await step("both models are identical and nothing was logged as an error", async () => {
    await until(ann, (a) => a.sync.status === "saved");
    const dump = (a) => JSON.stringify(["element", "relation", "view", "node", "edge"].map((t) => [...a.sync.model[t]].sort((p, q) => (p[0] < q[0] ? -1 : 1))));
    assert.equal(await state(ann, dump), await state(bob, dump));
    const real = errors.filter((e) => !/ERR_INTERNET_DISCONNECTED/.test(e));
    assert.deepEqual(real, []);
  });
  await browser.close();
})();
