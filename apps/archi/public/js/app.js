// Start-up, the state of one editor window, and everything that is not drawing or a panel.
import { CONCEPTS } from "./metamodel.js";
import { createModel, newId } from "./model.js";
import { createSync } from "./sync.js";
import { createPresence, hashId } from "./presence.js";
import { createCanvas, inkOn } from "./canvas.js";
import { buildScene, canvasPainter, drawScene, sceneBounds, sceneToSvg } from "./scene.js";
import {
  autoLayout, copySelection, deleteConcepts, deleteSelectionFromModel, figureOf, moveOps, paste, problemSteps, removeFromView, restack,
} from "./commands.js";
import { createLists } from "./lists.js";
import { runSliced } from "./slices.js";
import { exportCsv, exportExchange, exportJson, importFile } from "./exchange.js";
import { flushField, leftPanel, preventScroll, rightPanel } from "./panels.js";
import { download, el, openDialog, openMenu, patch, toast } from "./dom.js";
import { iconSvg } from "./icons.js";
import { sampleOps } from "./sample.js";

const root = document.getElementById("root");
const store = {
  get(key, fallback) { try { return JSON.parse(localStorage.getItem("archi." + key)) ?? fallback; } catch { return fallback; } },
  set(key, value) { try { localStorage.setItem("archi." + key, JSON.stringify(value)); } catch { /* private mode or full: only convenience is lost */ } },
};
const COLORS = ["#2f6fed", "#d6409f", "#e5484d", "#30a46c", "#8e4ec6", "#f76b15", "#0d9bb5", "#b5830d"];
function me() {
  let person = store.get("person", null);
  if (!person?.name || !person.color) store.set("person", (person = { name: "Guest " + (10 + Math.floor(Math.random() * 90)), color: COLORS[Math.floor(Math.random() * COLORS.length)], guest: true }));
  return person;
}
const fileName = (name) => (name.replace(/[^\p{L}\p{N} _-]+/gu, "").trim() || "model").slice(0, 80);

// ---- Home ----

async function createModelWith(ops, name, progress) {
  const response = await fetch("/api/models", { method: "POST" });
  const made = await response.json();
  if (!response.ok) throw new Error(made.error ?? "The server could not create a model.");
  if (ops) {
    await new Promise((resolve, reject) => {
      const done = (error) => { clearTimeout(timer); sync.stop(); error ? reject(error) : resolve(); };
      let timer = 0, total = 0;
      const waitMore = () => { clearTimeout(timer); timer = setTimeout(() => done(new Error("The server did not answer in time.")), 60000); };
      waitMore();
      const sync = createSync({
        onProgress: () => { waitMore(); total = Math.max(total, sync.pending.length); if (total > 20) progress(1 - sync.pending.length / total); },
        url: socketUrl(made.id), key: made.edit, person: me(), onChange() {}, onPeers() {}, onLog() {}, onPresence() {}, onPresenceReset() {},
        onNotice: (text) => done(new Error(text)),
        onStatus: (status) => { if (status === "saved") { if (sync.sent) done(); else { sync.sent = true; progress(0); if (!sync.commit(name, ops)) done(new Error("The file has nothing to import.")); } } },
      });
    });
  }
  return `/m/${made.id}#${made.edit}`;
}
const socketUrl = (id) => `${location.protocol === "https:" ? "wss" : "ws"}://${location.host}/api/models/${id}/socket`;

function home() {
  document.title = "Shared ArchiMate 4 editor";
  let busy = "", percent = "";
  const progress = (part) => { const now = part > 0 ? ` ${Math.floor(part * 100)}%` : ""; if (now !== percent) { percent = now; render(); } };
  const start = async (label, make) => {
    if (busy) return;
    busy = label; render();
    try { const { ops = null, name = "" } = (await make()) ?? {}; location.href = await createModelWith(ops, name, progress); }
    catch (error) { busy = ""; render(); toast(error.message); }
  };
  const importInto = async (file) => {
    const { name, documentation, ops, skipped } = importFile(await file.text());
    if (skipped.length) sessionStorage.setItem("archi.skipped", JSON.stringify(skipped.slice(0, 200)));
    return { ops: [["set", "info", "model", { name: (name || file.name.replace(/\.\w+$/, "")).slice(0, 1000), documentation }], ...ops], name: "Import " + file.name };
  };
  const chooser = el("input", { type: "file", accept: ".xml,.archimate,.json", hidden: true, onchange: (event) => { const file = event.target.files[0]; event.target.value = ""; if (file) start("import", () => importInto(file)); } });
  const sampleModel = createModel();
  const example = sampleOps();
  for (const [verb, table, id, record] of example) if (verb === "add") sampleModel.put(table, id, record);
  const picture = sceneToSvg(buildScene(sampleModel, sampleModel.view.keys().next().value), "Example model");
  const render = () => {
    const recent = store.get("recent", []);
    patch(root, el("main", { class: "home", "data-key": "home", ondragover: (event) => event.preventDefault(), ondrop: (event) => { event.preventDefault(); const file = event.dataTransfer.files[0]; if (file) start("import", () => importInto(file)); } },
      el("header", null, el("img", { src: "/favicon.svg", alt: "", width: 36, height: 36 }), el("span", null, location.hostname)),
      el("h1", null, "Model your architecture together"),
      el("p", { class: "lead" }, "A shared editor for ArchiMate 4. Send someone the link and you are both in the same diagram."),
      el("div", { class: "actions" },
        el("button", { class: "primary", disabled: busy !== "", onclick: () => start("new", async () => null) }, busy === "new" ? "Creating…" : "New model"),
        el("button", { disabled: busy !== "", onclick: () => start("example", async () => ({ ops: sampleOps(), name: "Example model" })) }, busy === "example" ? "Creating…" : "Open the example"),
        el("button", { disabled: busy !== "", onclick: () => chooser.click() }, busy === "import" ? "Importing…" + percent : "Import a file")),
      el("p", { class: "hint" }, "Imports ArchiMate exchange files (.xml), Archi models (.archimate) and this editor's own .json."),
      recent.length > 0 && el("section", { class: "recent" }, el("h2", null, "Recent on this device"), recent.map((r) => el("div", { class: "row", "data-key": r.id },
        el("a", { class: "main", href: `/m/${r.id}#${r.key}` }, iconSvg.ui("file"), el("span", null, r.name || "Untitled model"), el("small", null, new Date(r.at).toLocaleDateString(undefined, { dateStyle: "medium" }))),
        el("button", { class: "quiet", "aria-label": "Forget " + r.name, title: "Remove from this list. The model itself stays.", onclick: () => { store.set("recent", store.get("recent", []).filter((o) => o.id !== r.id)); render(); } }, "✕")))),
      el("figure", { "aria-hidden": "true" }, el("img", { alt: "", src: "data:image/svg+xml;charset=utf-8," + encodeURIComponent(picture) })),
      el("footer", null, "ArchiMate is a registered trademark of The Open Group. This editor is not affiliated with The Open Group or with the Archi tool.")));
  };
  render();
}

// ---- Editor ----

function editor(id, key, wantedView) {
  const status = { connecting: "Connecting…", saving: "Saving…", saved: "Saved", offline: "Offline. Changes are kept and sent when you are back." };
  const app = {
    viewId: "", viewHash: 0, selection: new Set(), tool: { kind: "select" }, people: [], peers: new Map(), revision: 0, log: null, focus: null,
    lists: createLists(), found: null, finding: null, loaded: 0,
    ui: { left: "palette", right: "properties", search: "", open: new Set(["common", "business", "application", "technology"]), scroll: { views: 0, tree: 0 }, drawer: "" },
  };
  app.touch = matchMedia("(pointer: coarse)").matches; // then follows what is really used
  let presence = null, renderWanted = false, logTimer = 0, findTimer = 0, opened = false;

  // ---- State changes ----

  app.hashOf = hashId;
  app.commit = (label, ops, merge = "") => { if (!merge) flushField(); return app.sync.commit(label, ops, merge); };
  app.select = (ids) => { flushField(); app.selection = new Set(ids); app.focus = null; app.renderSoon(); app.canvas.wake(); };
  app.setTool = (tool) => { app.tool = tool; if (tool.kind !== "select") app.ui.drawer = ""; app.renderSoon(); app.canvas.wake(); };
  app.renderSoon = () => { if (!renderWanted) { renderWanted = true; requestAnimationFrame(() => { renderWanted = false; app.render(); }); } };
  app.subject = () => {
    const { model } = app.sync;
    if (app.focus) return app.focus;
    if (app.selection.size !== 1) return null;
    const [figure] = app.selection, node = model.node.get(figure), edge = model.edge.get(figure);
    if (node?.element) return { table: "element", id: node.element };
    if (edge?.relation) return { table: "relation", id: edge.relation };
    return null;
  };
  // On a small screen the panels are drawers: "left", "right" or "" for none. Wide screens show both.
  app.setDrawer = (which) => { if (app.ui.drawer !== which) { app.ui.drawer = which; app.renderSoon(); } };
  app.focusConcept = (table, conceptId) => {
    const { model } = app.sync;
    const figure = figureOf(model, app.viewId, conceptId);
    app.select(figure ? [figure] : []);
    app.focus = { table, id: conceptId };
    app.ui.right = "properties";
    app.ui.drawer = figure ? "" : "right";
    if (figure && !onScreen(figure)) app.canvas.fit(new Set([figure]));
    app.render();
  };
  const onScreen = (figure) => {
    const n = app.sync.model.node.get(figure);
    if (!n) return true;
    const [x, y] = app.canvas.clientOf([n.x, n.y]), r = app.canvas.canvas.getBoundingClientRect();
    return x > r.left && y > r.top && x + 40 < r.right && y + 20 < r.bottom;
  };
  // Open a view that shows this element or relationship. Returns false if none does.
  app.reveal = (conceptId, viewId = "") => {
    const { model } = app.sync;
    const where = viewId || app.viewId, first = (ids) => { for (const id of ids) return id; };
    const figure = figureOf(model, where, conceptId) ?? (viewId ? undefined : first(model.linked("node", "element", conceptId)) ?? first(model.linked("edge", "relation", conceptId)));
    const record = model.node.get(figure) ?? model.edge.get(figure);
    if (!figure) return false;
    app.openView(record.view);
    app.select([figure]);
    if (!onScreen(figure)) app.canvas.fit(new Set([figure]));
    return true;
  };
  app.focusName = () => { app.ui.right = "properties"; app.ui.drawer = "right"; app.render(); const input = document.getElementById("name-field"); input?.focus(); input?.select(); };

  app.openView = (viewId, keepFollowing = false) => {
    if (viewId === app.viewId) return;
    flushField();
    app.viewId = viewId;
    app.viewHash = viewId ? app.hashOf(viewId) : 0;
    app.selection = new Set();
    app.focus = null;
    app.ui.drawer = "";
    app.setTool({ kind: "select" });
    app.canvas.viewChanged();
    if (!keepFollowing && app.canvas.following) app.canvas.follow(app.canvas.following);
    history.replaceState(null, "", `#${key}${viewId ? "/" + viewId : ""}`);
    app.renderSoon();
  };
  app.newView = () => {
    const view = newId(), names = new Set([...app.sync.model.view.values()].map((v) => v.name));
    let name = "New view";
    for (let n = 2; names.has(name); n++) name = "New view " + n;
    app.commit("Add view", [["add", "view", view, { name, documentation: "", viewpoint: "", properties: [] }]]);
    app.openView(view);
    setTimeout(app.focusName, 50);
  };

  // ---- Menus ----

  app.viewItems = (viewId) => {
    const v = app.sync.model.view.get(viewId);
    return [
      { label: "Rename", icon: () => iconSvg.ui("view"), run: () => { app.openView(viewId); app.select([]); app.focusName(); } },
      { label: "Duplicate", icon: () => iconSvg.ui("plus"), run: () => duplicateView(viewId) },
      { label: "Copy link to this view", icon: () => iconSvg.ui("share"), run: () => copyText(`${location.origin}/m/${id}#${key}/${viewId}`, "Link copied.") },
      null,
      { label: "Delete view", hint: "Elements stay in the model", icon: () => iconSvg.ui("trash"), run: () => { app.commit("Delete view", [["del", "view", viewId]]); toast(`“${v.name}” deleted.`, { label: "Undo", run: undo }); } },
    ];
  };
  function duplicateView(viewId) {
    const { model } = app.sync, copy = newId(), map = new Map(), ops = [["add", "view", copy, { ...model.view.get(viewId), name: model.view.get(viewId).name + " copy" }]];
    const visit = (table, figure) => {
      const f = model[table].get(figure);
      if (map.has(figure) || !f || f.view !== viewId) return;
      for (const [t, other] of [["node", f.parent], ["node", f.source], ["edge", f.source], ["node", f.target], ["edge", f.target]]) if (other && model[t].has(other)) visit(t, other);
      map.set(figure, newId());
      const record = { ...f, view: copy };
      for (const name of ["parent", "source", "target"]) if (record[name]) record[name] = map.get(record[name]);
      ops.push(["add", table, map.get(figure), record]);
    };
    for (const n of model.linked("node", "view", viewId)) visit("node", n);
    for (const e of model.linked("edge", "view", viewId)) visit("edge", e);
    app.commit("Duplicate view", ops);
    app.openView(copy);
  }
  app.conceptItems = (table, conceptId) => [
    { label: "Show in a view", icon: () => iconSvg.ui("view"), run: () => { if (!app.reveal(conceptId)) toast("It is not in any view yet. Drag it onto a diagram."); } },
    table === "element" && app.viewId ? { label: "Add to this view", icon: () => iconSvg.ui("plus"), run: () => { app.setDrawer(""); app.canvas.place("existing:" + conceptId, app.canvas.centerWorld()); } } : null,
    { label: "Delete from model", icon: () => iconSvg.ui("trash"), run: () => { deleteConcepts(app, { [table + "s"]: [conceptId] }); toast("Deleted from the model and every view.", { label: "Undo", run: undo }); } },
  ].filter(Boolean);
  app.contextItems = (world) => {
    const can = app.sync.canEdit(), some = app.selection.size > 0, nodes = [...app.selection].some((figure) => app.sync.model.node.has(figure));
    const subject = app.subject();
    return [
      some && subject && { label: "Properties", run: app.focusName },
      nodes && { label: "Copy", hint: keys("C"), run: copy },
      can && { label: "Paste", hint: keys("V"), disabled: !clipNow(), run: () => paste(app, clipNow(), { at: world }) },
      can && nodes && { label: "Duplicate as new elements", hint: keys("D"), run: duplicate },
      can && nodes && null,
      can && nodes && { label: "Bring to front", run: () => restack(app, true) },
      can && nodes && { label: "Send to back", run: () => restack(app, false) },
      can && some && null,
      can && some && { label: "Remove from view", hint: "Delete", run: remove },
      can && some && { label: "Delete from model", hint: "Shift Delete", run: destroy },
      !some && { label: "Select all", hint: keys("A"), run: selectAll },
      !some && can && { label: "Arrange automatically", run: () => arrange() },
      !some && { label: "Fit to screen", hint: "F", run: () => app.canvas.fit() },
      !some && null,
      !some && { label: "Export view as PNG", run: exportPng },
      !some && { label: "Export view as SVG", run: exportSvg },
    ].filter((item) => item !== false && item !== undefined).map((item) => (app.touch && item ? { ...item, hint: "" } : item)); // shortcuts mean nothing to a finger
  };
  const mac = /Mac|iPhone|iPad/.test(navigator.platform);
  const keys = (letter) => (mac ? "⌘" : "Ctrl ") + letter;

  // ---- Actions ----

  const undo = () => { flushField(); const label = app.sync.undo(); if (!label) toast("Nothing to undo."); };
  const redo = () => { const label = app.sync.redo(); if (!label) toast("Nothing to redo."); };
  // Shared with other tabs through storage, which refuses very large selections.
  let clipboard = null;
  const clipNow = () => store.get("clipboard", null) ?? clipboard;
  const copy = () => { const clip = copySelection(app); if (clip) { clipboard = clip; store.set("clipboard", clip); toast("Copied. Paste shows the same elements; in another model it copies them."); } };
  const duplicate = () => paste(app, copySelection(app), { fresh: true });
  const selectAll = () => app.select([...app.sync.model.linked("node", "view", app.viewId), ...app.sync.model.linked("edge", "view", app.viewId)]);
  const arrange = () => { autoLayout(app); app.canvas.fit(); };
  function remove() {
    const gone = removeFromView(app);
    if (!gone) return;
    const { model } = app.sync;
    const unused = (table, field) => (id) => { const ids = model.linked(table, field, id); return (ids.length ?? ids.size) === 0; };
    const left = { elements: gone.elements.filter(unused("node", "element")), relations: gone.relations.filter(unused("edge", "relation")) };
    const count = left.elements.length + left.relations.length;
    if (count) toast(`Removed from this view. ${count === 1 ? "It is" : "They are"} still in the model.`, { label: "Delete from model", run: () => deleteConcepts(app, left) });
  }
  const destroy = () => { deleteSelectionFromModel(app); toast("Deleted from the model and every view.", { label: "Undo", run: undo }); };
  app.confirmRestore = (version, when) => {
    const dialog = openDialog("Restore this version?", [
      el("p", null, `The model goes back to how it was on ${when}, for everyone. Later changes stay in the history, so you can come back.`),
      el("div", { class: "actions" }, el("button", { class: "primary", onclick: () => { app.sync.restore(version); dialog.close(); } }, "Restore"), el("button", { onclick: () => dialog.close() }, "Cancel"))]);
  };
  const copyText = async (text, done) => {
    try { await navigator.clipboard.writeText(text); toast(done); }
    catch { openDialog("Copy this link", el("input", { value: text, readonly: true, onfocus: (event) => event.target.select() })); }
  };

  const modelName = () => fileName(app.sync.model.info.get("model").name);
  const viewName = () => fileName(app.sync.model.view.get(app.viewId)?.name ?? "view");
  const exportSvg = () => download(viewName() + ".svg", sceneToSvg(buildScene(app.sync.model, app.viewId), viewName()), "image/svg+xml");
  function exportPng() {
    const scene = buildScene(app.sync.model, app.viewId), b = sceneBounds(scene);
    if (!b) return toast("This view is empty.");
    const scale = Math.min(2, 12000 / (b.w + 40), 12000 / (b.h + 40)), canvas = el("canvas", { width: Math.ceil((b.w + 40) * scale), height: Math.ceil((b.h + 40) * scale) });
    const context = canvas.getContext("2d");
    context.fillStyle = "#ffffff";
    context.fillRect(0, 0, canvas.width, canvas.height);
    context.setTransform(scale, 0, 0, scale, (20 - b.x) * scale, (20 - b.y) * scale);
    drawScene(canvasPainter(context), scene);
    canvas.toBlob((blob) => (blob ? download(viewName() + ".png", blob) : toast("The picture is too large. Export SVG instead.")));
  }
  const chooser = el("input", { type: "file", accept: ".xml,.archimate,.json", hidden: true, onchange: async (event) => { const file = event.target.files[0]; event.target.value = ""; if (file) importHere(file); } });
  async function importHere(file) {
    if (!app.sync.canEdit()) return toast("This link can only view.");
    try {
      const { ops, skipped } = importFile(await file.text());
      if (ops.length === 0) return toast("The file has nothing to import.");
      app.commit("Import " + file.name, ops);
      const view = ops.find((op) => op[1] === "view");
      if (view) app.openView(view[2]);
      toast(`Imported ${ops.filter((op) => op[1] === "element").length} elements into this model.`, { label: "Undo", run: undo });
      if (skipped.length) showSkipped(skipped);
    } catch (error) { toast(error.message); }
  }
  const showSkipped = (list) => openDialog("Some things were not imported", [el("p", null, "The editor has no equivalent for these:"), el("ul", null, list.slice(0, 200).map((text) => el("li", null, text)))]);

  function fileMenu(event) {
    const r = event.currentTarget.getBoundingClientRect(), { model } = app.sync;
    openMenu(r.left, r.bottom + 4, [
      ...(matchMedia("(max-width: 900px)").matches ? [ // what the narrow bar may have no room for
        { label: "Search", icon: () => iconSvg.ui("search"), run: searchEverything },
        app.sync.canEdit() && { label: "Redo", icon: () => iconSvg.ui("redo"), disabled: app.sync.redoStack.length === 0, run: redo },
        app.sync.canEdit() && { label: "Arrange automatically", icon: () => iconSvg.ui("arrange"), disabled: !app.viewId, run: arrange },
        { label: "Help", icon: () => iconSvg.ui("help"), run: helpDialog }, null] : []).filter((item) => item !== false),
      { label: "All models", icon: () => iconSvg.ui("home"), run: () => { location.href = "/"; } },
      { label: "Import into this model…", icon: () => iconSvg.ui("file"), disabled: !app.sync.canEdit(), run: () => chooser.click() },
      { heading: "Export the model" },
      { label: "ArchiMate exchange file", hint: ".xml", run: () => download(modelName() + ".xml", exportExchange(model), "application/xml") },
      { label: "Editor file", hint: ".json", run: () => download(modelName() + ".json", exportJson(model), "application/json") },
      { label: "Table of elements", hint: ".csv", run: () => download(modelName() + ".csv", exportCsv(model), "text/csv") },
      { heading: "Export this view" },
      { label: "Picture", hint: ".png", disabled: !app.viewId, run: exportPng },
      { label: "Vector picture", hint: ".svg", disabled: !app.viewId, run: exportSvg },
    ]);
  }

  function shareDialog() {
    const link = (secret) => `${location.origin}/m/${id}#${secret}${app.viewId ? "/" + app.viewId : ""}`;
    const line = (title, text, secret) => el("div", { class: "field" }, el("span", null, title), el("small", null, text),
      el("div", { class: "pair" }, el("input", { value: link(secret), readonly: true, "aria-label": title, onfocus: (event) => event.target.select() }), el("button", { onclick: () => copyText(link(secret), "Link copied.") }, "Copy")));
    openDialog("Share this model", [
      app.sync.editKey && line("Link to edit", "Anyone with this link can change the model.", app.sync.editKey),
      line("Link to view", "Anyone with this link can watch live but not change anything.", app.sync.viewKey),
      el("p", { class: "hint" }, "There are no accounts. Whoever has a link has that access, so keep the edit link somewhere safe."),
    ]);
  }

  function personDialog() {
    const person = { ...app.sync.person };
    const save = () => { person.name = person.name.trim() || "Guest"; delete person.guest; store.set("person", person); app.sync.setPerson(person); dialog.close(); };
    const colors = el("div", { class: "swatches" });
    const draw = () => patch(colors, COLORS.map((color) => el("button", { style: `background:${color}`, "aria-label": "Color " + color, "aria-pressed": String(color === person.color), onclick: () => { person.color = color; draw(); } })));
    draw();
    const dialog = openDialog("How others see you", [
      el("label", { class: "field" }, el("span", null, "Name"), el("input", { value: person.name, maxlength: 40, oninput: (event) => { person.name = event.target.value; }, onkeydown: (event) => { if (event.key === "Enter") save(); } })),
      el("div", { class: "field" }, el("span", null, "Color"), colors),
      el("div", { class: "actions" }, el("button", { class: "primary", onclick: save }, "Save"))]);
    dialog.querySelector("input").select();
  }

  const helpDialog = () => openDialog("Help", el("div", { class: "help" }, (app.touch ? [
    ["Add an element", "Drag it out of the elements panel, or double-tap empty paper"], ["Select", "Tap it. For several, hold empty paper and drag a box"],
    ["Move a figure", "Tap it first, then drag. Or hold it and drag"], ["Relate two elements", "Select one and drag a blue dot to the other"],
    ["Add and relate in one go", "Drag a blue dot onto empty paper"], ["Nest", "Drop a figure on another"], ["Bend a line", "Select the line, then drag it. Drag its ends to reconnect"],
    ["Rename", "Double-tap"], ["More actions", "Hold a figure or empty paper, then let go"], ["Move around", "Drag with one finger"], ["Zoom", "Pinch, or + and −"],
    ["Fit to screen", "Tap the percentage"], ["Follow someone", "Tap their picture at the top"],
  ] : [
    ["Add an element", "Drag it from the left, or double-click empty paper and type"], ["Relate two elements", "Select one and drag a blue dot to the other"],
    ["Add and relate in one go", "Drag a blue dot onto empty paper"], ["Nest", "Drop a figure on another. Hold Alt to keep it out"],
    ["Bend a line", "Drag the line. Drag its ends to reconnect"], ["Rename", "Double-click, or Enter"], ["Move around", "Scroll, or hold Space and drag"], ["Zoom", `${keys("scroll")}, or + and −`],
    ["Fit to screen", "F"], ["Ignore snapping", `Hold ${mac ? "⌘" : "Ctrl"} while dragging`], ["Move straight", "Hold Shift while dragging"], ["Nudge", "Arrow keys, Shift for bigger steps"],
    ["Search and commands", keys("K")], ["Undo, redo", `${keys("Z")}, ${mac ? "⇧⌘Z" : "Ctrl Y"}`], ["Copy, paste, duplicate", `${keys("C")}, ${keys("V")}, ${keys("D")}`],
    ["Remove from view", "Delete"], ["Delete from model", "Shift Delete"], ["Follow someone", "Click their picture at the top"],
  ]).map(([what, how]) => el("div", null, el("b", null, what), el("span", null, how)))), { wide: true });

  function searchEverything() {
    const { model } = app.sync;
    const actions = [
      ["New view", app.newView, true], ["Arrange automatically", arrange, true], ["Fit to screen", () => app.canvas.fit()], ["Share", shareDialog], ["Check the model", () => { app.ui.right = "problems"; app.render(); }],
      ["Show history", () => { app.ui.right = "history"; app.sync.requestLog(); app.render(); }], ["Export exchange file", () => download(modelName() + ".xml", exportExchange(model), "application/xml")], ["Export view as PNG", exportPng], ["Help", helpDialog],
    ].filter(([, , edits]) => !edits || app.sync.canEdit()).map(([label, run]) => ({ label, hint: "Command", run }));
    const search = (query, show) => app.lists.search(query, (groups) => {
      const pick = (list, make) => Array.from({ length: list?.length ?? 0 }, (_, i) => make(list.at(i)));
      const { views, ...elements } = groups;
      show([
        ...pick(views, (view) => ({ label: model.view.get(view).name, hint: "View", icon: () => iconSvg.ui("view"), run: () => app.openView(view) })),
        ...Object.values(elements).flatMap((list) => pick(list, (id) => { const e = model.element.get(id); return { label: e.name || CONCEPTS.get(e.type).label, hint: CONCEPTS.get(e.type).label, icon: () => iconSvg.element(e.type), run: () => app.reveal(id) || app.focusConcept("element", id) }; })),
      ]);
    }, { limit: 100, only: query.trim() ? ["views", "elements"] : ["views"] });
    openMenu(innerWidth / 2 - 170, 90, actions, { search, title: "Search views, elements and commands" });
  }

  // Searching the tree. Results arrive while it is still looking.
  app.searchModel = (query) => {
    app.finding?.stop();
    app.finding = null;
    app.ui.search = query;
    app.ui.scroll.tree = 0;
    if (query.trim()) {
      const run = app.lists.search(query, (groups, finished) => { app.found = groups; if (finished && app.finding === run) app.finding = null; app.renderLeft(); }, { only: ["elements", "relations"] });
      app.finding = run;
    } else app.found = null;
    app.renderLeft();
  };

  // The check runs in slices beside everything else. Shows the last result until a new one is in.
  let checked = null, checkedAt = -1, checking = null;
  app.checkedProblems = () => {
    if (checkedAt !== app.revision && !checking) {
      const revision = app.revision;
      checking = runSliced(problemSteps(app.sync.model), (list) => { checking = null; checked = list; checkedAt = revision; app.renderSoon(); });
    }
    return checked;
  };

  // ---- Presence ----

  app.peerInfo = (peer) => app.peers.get(peer) ?? { name: "Guest", color: "#5b6b8c" };
  app.samplePresence = (dt) => {
    if (!presence || app.peers.size < 2) { app.people = []; return false; }
    const { moving, people } = presence.sample(dt); // the ones with this view open
    app.people = people.filter((p) => p.peer !== app.sync.peer);
    return moving;
  };
  // The server decides how often: less when many people move at once.
  setTimeout(function tell() {
    if (!document.hidden && app.sync.version >= 0) presence?.update(app.canvas.presence());
    setTimeout(tell, presence?.interval() ?? 50);
  }, 50);
  createPresence((bytes) => app.sync.sendPresence(bytes), fetch(new URL("../presence.wasm", import.meta.url)).then((r) => r.arrayBuffer())).then((made) => { presence = made; presence.setActive(app.peers.size > 1); },
    () => toast("Live cursors are unavailable in this browser. Editing still works."));

  // ---- Rendering ----

  function toolbar() {
    const { sync } = app, info = sync.model.info.get("model"), can = sync.canEdit();
    const tool = (icon, label, run, props = {}) => el("button", { class: "tool", title: label, "aria-label": label, onclick: run, ...props }, iconSvg.ui(icon));
    const others = [];
    for (const p of app.peers.values()) if (p.peer !== sync.peer && others.push(p) === 6) break;
    const more = app.peers.size - 1 - others.length;
    const self = sync.person;
    const face = (p, props) => el("button", { class: "face", style: `background:${p.color};color:${inkOn(p.color)}`, ...props }, p.name.split(/\s+/).map((w) => [...w][0] ?? "").slice(0, 2).join("").toUpperCase());
    return el("header", { class: "bar" },
      el("button", { class: "tool only-small", "aria-label": "Elements and model", onclick: () => { app.ui.drawer = app.ui.drawer === "left" ? "" : "left"; app.render(); } }, iconSvg.ui("panel")),
      el("button", { class: "file", onclick: fileMenu, "aria-haspopup": "menu" }, el("img", { src: "/favicon.svg", alt: "", width: 20, height: 20 }), "File"),
      el("input", { class: "title", "aria-label": "Model name", value: info.name, disabled: !can, maxlength: 1000,
        onchange: (event) => app.commit("Rename model", [["set", "info", "model", { name: event.target.value.trim() || "Untitled model" }]]), onkeydown: (event) => { if (event.key === "Enter") event.target.blur(); } }),
      el("span", { class: "status " + sync.status, role: "status" }, sync.role === "view" && sync.version >= 0 ? (sync.status === "offline" ? "Offline" : "View only") : status[sync.status]),
      el("span", { class: "space" }),
      can && tool("undo", `Undo (${keys("Z")})`, undo, { disabled: sync.undoStack.length === 0 }), can && tool("redo", "Redo", redo, { disabled: sync.redoStack.length === 0 }),
      can && tool("arrange", "Arrange automatically", arrange, { disabled: !app.viewId }), tool("search", `Search (${keys("K")})`, searchEverything), tool("help", "Help", helpDialog),
      el("span", { class: "faces" }, others.map((p) => face(p, { "data-key": String(p.peer), title: `${p.name}${p.role === "view" ? " (viewing)" : ""}. Click to follow.`, "aria-pressed": String(app.canvas.following === p.peer), onclick: () => app.canvas.follow(p.peer) })),
        more > 0 && el("span", { class: "extra", title: `${app.peers.size.toLocaleString("en")} people are here` }, "+" + more), face(self, { "data-key": "me", title: `${self.name} (you). Click to change your name.`, onclick: personDialog })),
      el("button", { class: "primary", onclick: shareDialog }, "Share"),
      el("button", { class: "tool only-small", "aria-label": "Properties", onclick: () => { app.ui.drawer = app.ui.drawer === "right" ? "" : "right"; app.render(); } }, iconSvg.ui("sliders")));
  }

  const shell = {
    top: el("div", { class: "top" }), left: el("aside", { class: "left", "aria-label": "Views, elements and model" }),
    middle: el("main", { class: "middle" }), right: el("aside", { class: "right", "aria-label": "Properties" }), corner: el("div", { class: "corner" }), hint: el("div", { class: "canvas-hint" }), tools: el("div", { class: "touch-tools", role: "toolbar", "aria-label": "Selection" }),
  };
  const cancelTool = () => app.touch && el("button", { onclick: () => app.setTool({ kind: "select" }) }, "Cancel");
  // What a keyboard and a right click do elsewhere, within reach of a thumb.
  function touchTools() {
    if (!app.touch || app.tool.kind !== "select" || !app.sync.canEdit() || !app.viewId) return [];
    if (app.selection.size === 0) return [el("button", { class: "only-small", onclick: () => { app.ui.left = "palette"; app.setDrawer("left"); } }, iconSvg.ui("plus"), "Add")];
    const nodes = [...app.selection].filter((figure) => app.sync.model.node.has(figure));
    const button = (icon, label, run) => el("button", { "aria-label": label, title: label, onclick: run }, iconSvg.ui(icon));
    return [
      nodes.length === 1 && nodes.length === app.selection.size && button("rename", "Rename", () => app.canvas.startRename(nodes[0])),
      el("button", { class: "only-small", "aria-label": "Properties", title: "Properties", onclick: () => { app.ui.right = "properties"; app.setDrawer("right"); } }, iconSvg.ui("sliders")),
      nodes.length > 0 && button("copy", "Duplicate as new elements", duplicate),
      button("trash", "Remove from view", remove),
      el("button", { "aria-label": "More actions", title: "More actions", onclick: (event) => { const r = event.currentTarget.getBoundingClientRect(); openMenu(r.left, r.top - 330, app.contextItems(null)); } }, iconSvg.ui("more")),
    ].filter(Boolean);
  }
  app.renderLeft = () => patch(shell.left, ...leftPanel(app));
  app.renderZoom = () => patch(shell.corner, el("button", { "aria-label": "Zoom out", onclick: () => app.canvas.zoomAt(1 / 1.25) }, "−"), el("button", { title: "Fit to screen (F)", onclick: () => app.canvas.fit() }, Math.round(app.canvas.zoom * 100) + "%"), el("button", { "aria-label": "Zoom in", onclick: () => app.canvas.zoomAt(1.25) }, "+"));
  app.render = () => {
    const { sync } = app;
    if (sync.version < 0) {
      patch(shell.hint, el("div", { class: "blank" }, el("p", null, app.loaded > 0 ? `Loading the model, ${Math.floor(app.loaded * 100)}%` : "Loading the model…")));
      return patch(shell.top, toolbar());
    }
    document.title = sync.model.info.get("model").name + " · ArchiMate 4 editor";
    root.dataset.drawer = app.ui.drawer;
    patch(shell.top, toolbar());
    app.renderLeft();
    patch(shell.right, ...rightPanel(app));
    const following = app.canvas.following ? app.peerInfo(app.canvas.following) : null;
    app.renderZoom();
    patch(shell.tools, ...touchTools());
    const figures = sync.model.linked("node", "view", app.viewId), empty = app.viewId && (figures.length ?? figures.size) === 0;
    patch(shell.hint, following ? el("div", { class: "pill", style: `background:${following.color};color:${inkOn(following.color)}` }, `Following ${following.name}. Move the diagram to stop.`)
      : app.tool.kind === "place" ? el("div", { class: "pill" }, app.touch ? "Tap where it goes." : "Click where it goes. Esc cancels.", cancelTool())
      : app.tool.kind === "connect" ? el("div", { class: "pill" }, `Drag from one figure to another to add ${app.tool.relation.toLowerCase()}.${app.touch ? "" : " Esc cancels."}`, cancelTool())
      : !app.viewId ? el("div", { class: "blank" }, el("p", null, "This model has no views."), sync.canEdit() && el("button", { class: "primary", onclick: app.newView }, "Add a view"))
      : empty && sync.canEdit() ? el("div", { class: "blank" }, el("p", null, app.touch ? "Double-tap to add the first element, or drag one out of the elements panel." : "Double-click to add the first element, or drag one from the left."))
      : null);
  };

  // ---- Wiring ----

  app.sync = createSync({
    url: socketUrl(id), key, person: me(),
    onChange(changed) {
      app.revision++;
      app.lists.update(app.sync.model, changed);
      if (!app.canvas) return;
      if (!changed || app.viewId) app.canvas.modelChanged(changed);
      const { model } = app.sync;
      const alive = [...app.selection].filter((figure) => model.node.has(figure) || model.edge.has(figure));
      if (alive.length !== app.selection.size) app.selection = new Set(alive);
      if (app.focus && !model[app.focus.table].has(app.focus.id)) app.focus = null;
      if (!opened || (app.viewId && !model.view.has(app.viewId)) || (!app.viewId && model.view.size)) {
        const first = !opened;
        opened = true;
        if (first && model.view.size === 0 && app.sync.canEdit() && model.element.size === 0) {
          const view = newId();
          // A brand-new model starts with a view to draw in.
          queueMicrotask(() => { if (app.sync.model.view.size === 0) { app.sync.commit("Add view", [["add", "view", view, { name: "Main view", documentation: "", viewpoint: "", properties: [] }]]); app.sync.undoStack.length = 0; app.openView(view); app.render(); } });
        } else app.openView(first && model.view.has(wantedView) ? wantedView : (app.lists.views.length ? app.lists.views.at(0) : ""));
        if (first && app.sync.canEdit() === false) app.ui.left = "model";
        remember();
      }
      if (!changed || changed.has("info/model")) remember();
      if (app.ui.search && app.ui.left === "model") { clearTimeout(findTimer); findTimer = setTimeout(() => { const at = app.ui.scroll.tree; app.searchModel(app.ui.search); app.ui.scroll.tree = at; }, 400); }
      if (app.ui.right === "history") { clearTimeout(logTimer); logTimer = setTimeout(() => app.sync.requestLog(), 600); }
      app.renderSoon();
      app.canvas.wake();
    },
    onProgress(part) { if (part >= 0 && app.canvas) { app.loaded = part; app.renderSoon(); } },
    onStatus(next) {
      if (next === "missing" || next === "denied") {
        removeEventListener("beforeunload", warn);
        return patch(root, el("main", { class: "home" }, el("h1", null, next === "missing" ? "This model does not exist" : "This link does not open the model"),
          el("p", { class: "lead" }, next === "missing" ? "The link may be incomplete, or the model was never used and has been removed." : "Part of the link after the # is missing or wrong. Ask for the link again."), el("div", { class: "actions" }, el("a", { class: "button primary", href: "/" }, "Go to the start page"))));
      }
      if (app.canvas) app.renderSoon();
    },
    onPeers(peers) { app.peers = peers; presence?.setActive(peers.size > 1); app.renderSoon(); app.canvas.wake(); },
    onNotice: (text) => toast(text),
    onLog(rows) { app.log = rows; app.renderSoon(); },
    onPresence(bytes) { presence?.receive(bytes); app.canvas.wake(); },
    onPresenceReset() { presence?.reset(); app.people = []; },
  });
  const remember = () => {
    if (!app.sync.editKey && !app.sync.viewKey) return;
    const others = store.get("recent", []).filter((r) => r.id !== id);
    store.set("recent", [{ id, key, name: app.sync.model.info.get("model").name, at: Date.now() }, ...others].slice(0, 30));
  };

  app.canvas = createCanvas(app, shell.middle);
  shell.middle.append(shell.hint, shell.tools, shell.corner);
  preventScroll(shell.left);
  root.replaceChildren(shell.top, shell.left, shell.middle, shell.right);
  root.className = "editor";
  app.render();
  const skipped = sessionStorage.getItem("archi.skipped");
  if (skipped) { sessionStorage.removeItem("archi.skipped"); showSkipped(JSON.parse(skipped)); }

  const warn = (event) => { flushField(); if (app.sync.pending.length) event.preventDefault(); };
  addEventListener("beforeunload", warn);
  shell.middle.addEventListener("dragover", (event) => event.preventDefault());
  shell.middle.addEventListener("drop", (event) => { event.preventDefault(); const file = event.dataTransfer.files[0]; if (file) importHere(file); });

  addEventListener("keydown", (event) => {
    if (document.querySelector("dialog[open]")) return;
    const command = event.ctrlKey || event.metaKey, letter = event.key.toLowerCase(), can = app.sync.canEdit();
    const typing = /^(INPUT|TEXTAREA|SELECT)$/.test(event.target.tagName);
    if (command && letter === "k") { event.preventDefault(); return searchEverything(); }
    if (command && letter === "s") { event.preventDefault(); return toast("Every change is saved as you make it."); }
    if (typing || app.sync.version < 0) return;
    const run = (action) => { event.preventDefault(); action(); };
    if (command) {
      if (letter === "z") return run(event.shiftKey ? redo : undo);
      if (letter === "y") return run(redo);
      if (letter === "a") return run(selectAll);
      if (letter === "c" && app.selection.size) return run(copy);
      if (letter === "x" && app.selection.size && can) return run(() => { copy(); remove(); });
      if (letter === "v" && can && app.viewId) return run(() => paste(app, clipNow(), { at: app.canvas.mouseWorld() }));
      if (letter === "d" && app.selection.size && can) return run(duplicate);
      return;
    }
    const nudge = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[event.key];
    if (nudge && document.activeElement === app.canvas.canvas && app.selection.size && can) {
      const step = event.shiftKey ? 50 : 10, { model } = app.sync;
      const inside = (figure) => { for (let p = model.node.get(figure).parent; p; p = model.node.get(p).parent) if (app.selection.has(p)) return true; return false; };
      return run(() => app.commit("Move", moveOps(model, new Map([...app.selection].filter((figure) => model.node.has(figure) && !inside(figure)).map((figure) => [figure, [nudge[0] * step, nudge[1] * step]]))), "nudge" + [...app.selection].join()));
    }
    if (event.key === "Escape") { app.canvas.cancel(); app.setTool({ kind: "select" }); app.ui.drawer = ""; if (!app.canvas.busy()) app.select([]); return; }
    if (event.target.closest?.("button, a") && (event.key === "Enter" || event.key === " ")) return;
    if ((event.key === "Delete" || event.key === "Backspace") && app.selection.size && can) return run(event.shiftKey ? destroy : remove);
    if ((event.key === "Enter" || event.key === "F2") && app.selection.size === 1 && can) return run(() => { const [figure] = app.selection; app.sync.model.node.has(figure) ? app.canvas.startRename(figure) : app.focusName(); });
    if (letter === "f") return run(() => app.canvas.fit());
    if (event.key === "+" || event.key === "=") return run(() => app.canvas.zoomAt(1.25));
    if (event.key === "-") return run(() => app.canvas.zoomAt(1 / 1.25));
    if (event.key === "?") return run(helpDialog);
  });
  globalThis.archi = app; // state is there to look at from the console
}

const match = location.pathname.match(/^\/m\/([\w-]{16})$/);
const [, secret = "", view = ""] = location.hash.match(/^#([\w-]+)(?:\/([\w.-]+))?$/) ?? [];
if (match) editor(match[1], secret, view);
else home();
addEventListener("hashchange", () => location.reload());
