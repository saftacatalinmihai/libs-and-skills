// The side panels: views, palette, model tree, properties, problems and history.
// Each function describes its panel from the current state; patch() applies the difference.
import { ACCESS_TYPES, CONCEPTS, DOMAINS, ELEMENTS, JUNCTIONS, RELATIONS, VIEWPOINTS, isJunction, multiplicityOk } from "./metamodel.js";
import { permitted } from "./relations.js";
import { align, blankEdge, blankRelation, figureOf, missingEdges } from "./commands.js";
import { titleOf } from "./lists.js";
import { newId } from "./model.js";
import { el, openMenu, toast } from "./dom.js";
import { iconSvg } from "./icons.js";

// Lists can have 100,000 rows. Only the ones on screen are in the page, so every row is
// exactly this high. app.css reads it as --row.
const ROW = globalThis.matchMedia?.("(pointer: coarse)").matches ? 42 : 28;
document.documentElement.style.setProperty("--row", ROW + "px");

// count rows, of which make(i) builds one, in a box that scrolls. top: where it is scrolled to.
function rows(count, top, height, make) {
  const first = Math.max(0, Math.min(count - 1, Math.floor(top / ROW) - 4)), last = Math.min(count, first + Math.ceil(height / ROW) + 9);
  return [
    el("div", { "data-key": "above", style: `height:${first * ROW}px` }),
    ...Array.from({ length: Math.max(0, last - first) }, (_, i) => make(first + i)),
    el("div", { "data-key": "below", style: `height:${Math.max(0, count - last) * ROW}px` }),
  ];
}
const scrolls = (app, name) => (event) => { app.ui.scroll[name] = event.target.scrollTop; app.renderLeft(); };

// ---- Text fields that save while typing. One visit to a field is one undo step. ----

let pending = null, visit = 0;
export function flushField() {
  if (!pending) return;
  clearTimeout(pending.timer);
  const { run } = pending;
  pending = null;
  run();
}
function field(app, { value, save, tag = "input", check = null, ...props }) {
  const commit = (node) => {
    if (check && !check(node.value)) { node.classList.add("invalid"); return; }
    node.classList.remove("invalid");
    save(node.value, "field" + visit);
  };
  return el(tag, {
    value, disabled: !app.sync.canEdit(), ...props,
    onfocus: () => { visit++; },
    oninput: (event) => {
      const node = event.target;
      clearTimeout(pending?.timer);
      pending = { run: () => commit(node), timer: setTimeout(flushField, 250) };
    },
    onblur: (event) => { flushField(); if (event.target.classList.contains("invalid")) { event.target.value = value; event.target.classList.remove("invalid"); toast("That value was not valid, so the old one is back."); } },
    onkeydown: (event) => { if (event.key === "Enter" && tag === "input") event.target.blur(); },
  });
}
const row = (label, ...inputs) => el("label", { class: "field" }, el("span", null, label), ...inputs);
const select = (app, value, options, save) => el("select", { value, disabled: !app.sync.canEdit(), onchange: (event) => save(event.target.value) },
  options.map(([key, label]) => el("option", { value: key, selected: key === value }, label)));

// ---- Dragging out of a panel onto the diagram ----
//
// With a finger the same movement could mean scrolling the panel. So a drag starts when the
// finger moves sideways, or has rested for a moment. app.css leaves only up and down to the
// browser (touch-action), and preventScroll() takes that back once a drag has started.
const REST_MS = 260, LIFT_PX = 46; // the figure is held above the finger, to stay visible

export function preventScroll(panel) {
  // Safari decides at the first movement who gets the whole gesture, before a drag has started.
  panel.addEventListener("touchmove", (event) => {
    const { clientX, clientY } = event.touches[0];
    const sideways = pressed && Math.abs(clientX - pressed[0]) > Math.abs(clientY - pressed[1]);
    if ((dragging || sideways) && event.cancelable) event.preventDefault();
  }, { passive: false });
  panel.addEventListener("contextmenu", (event) => { if (dragging) event.preventDefault(); }); // Android's long press
}
let dragging = false, pressed = null; // pressed: where a finger went down on something to drag

function draggable(app, type, label, click) {
  return {
    onpointerdown: (event) => {
      if (event.button !== 0 || !app.sync.canEdit()) return;
      const from = [event.clientX, event.clientY], source = event.currentTarget, finger = event.pointerType !== "mouse", pointer = event.pointerId;
      const lift = finger ? LIFT_PX : 0;
      let ghost = null, rest = 0, last = from;
      const show = () => {
        ghost.style.left = last[0] + "px";
        ghost.style.top = last[1] - lift + "px";
        ghost.hidden = app.canvas.preview(type, last[0], last[1] - lift);
      };
      const start = () => {
        clearTimeout(rest);
        dragging = true;
        document.body.append((ghost = el("div", { class: "ghost" }, label)));
        document.documentElement.classList.add("dragging"); // a drawer makes room for the diagram
        show();
      };
      const move = (e) => {
        if (e.pointerId !== pointer) return;
        last = [e.clientX, e.clientY];
        const dx = Math.abs(last[0] - from[0]), dy = Math.abs(last[1] - from[1]);
        if (!ghost && (finger ? dx > 8 && dx > dy : Math.hypot(dx, dy) > 6)) start();
        if (ghost) show();
      };
      if (finger) { rest = setTimeout(start, REST_MS); pressed = from; }
      const up = (e) => {
        if (e.pointerId !== pointer) return;
        clearTimeout(rest);
        pressed = null;
        removeEventListener("pointermove", move);
        removeEventListener("pointerup", up);
        removeEventListener("pointercancel", up);
        if (!ghost) return;
        ghost.remove();
        dragging = false;
        document.documentElement.classList.remove("dragging");
        app.canvas.preview(null);
        if (Math.hypot(e.clientX - from[0], e.clientY - from[1]) > 6) source.dragged = performance.now(); // or it was a slow tap
        else return;
        if (e.type === "pointerup" && app.canvas.placeAtClient(type, e.clientX, e.clientY - lift, e.altKey) && app.ui.drawer) { app.ui.drawer = ""; app.renderSoon(); }
      };
      addEventListener("pointermove", move);
      addEventListener("pointerup", up);
      addEventListener("pointercancel", up);
    },
    onclick: (event) => { if (!(performance.now() - event.currentTarget.dragged < 400)) click(event); },
  };
}

// ---- Left: views, palette, model ----

export function leftPanel(app) {
  const { model } = app.sync, ui = app.ui, can = app.sync.canEdit();
  const { views } = app.lists;
  const visitors = new Map(); // view -> the first few people who have it open
  for (const p of app.peers.values()) if (p.view && p.peer !== app.sync.peer) { const list = visitors.get(p.view); if (!list) visitors.set(p.view, [p]); else if (list.length < 5) list.push(p); }
  const here = (id) => visitors.get(app.hashOf(id)) ?? [];
  return [
    el("section", { class: "views", "data-key": "views" },
      el("header", null, el("h2", null, "Views"), can && el("button", { class: "quiet", title: "New view", "aria-label": "New view", onclick: () => app.newView() }, iconSvg.ui("plus"))),
      el("div", { class: "list", onscroll: scrolls(app, "views") }, rows(views.length, ui.scroll.views, innerHeight * 0.26, (i) => { const id = views.at(i), v = model.view.get(id); return el("div", { class: "row" + (id === app.viewId ? " on" : ""), "data-key": id },
        el("button", { class: "main", onclick: () => app.openView(id), ondblclick: () => app.focusName(), "aria-current": id === app.viewId ? "page" : null }, iconSvg.ui("view"), el("span", null, v.name || "Untitled view")),
        here(id).map(({ name, color }) => el("i", { class: "dot", style: `background:${color}`, title: name + " is here" })),
        can && el("button", { class: "quiet more", "aria-label": "Actions for " + v.name, onclick: (event) => openMenu(event.clientX, event.clientY, app.viewItems(id)) }, iconSvg.ui("more"))); }),
      views.length === 0 && el("p", { class: "empty" }, "No views yet."))),
    el("nav", { class: "tabs", "data-key": "tabs" }, [["palette", "Elements"], ["model", "Model"]].map(([key, label]) =>
      el("button", { "aria-pressed": String(ui.left === key), onclick: () => { ui.left = key; app.render(); } }, label))),
    ...(ui.left === "palette" ? [palette(app)] : tree(app)),
  ];
}

function palette(app) {
  const { tool } = app, view = app.sync.model.view.get(app.viewId);
  const allowed = VIEWPOINTS.get(view?.viewpoint ?? "")?.types;
  const can = app.sync.canEdit() && view;
  const place = (type, label, icon) => el("button", {
    class: "tile", disabled: !can, title: (CONCEPTS.get(type)?.hint ?? label) + ". Click, then click the diagram, or drag it there.", "data-drag": "",
    "aria-pressed": String(tool.kind === "place" && tool.type === type),
    ...draggable(app, type, label, () => app.setTool(tool.kind === "place" && tool.type === type ? { kind: "select" } : { kind: "place", type })),
  }, icon, el("span", null, label));
  const groups = Object.keys(DOMAINS).map((domain) => {
    const list = [...ELEMENTS, ...JUNCTIONS].filter((e) => e.domain === domain && (!allowed || allowed.includes(e.type) || isJunction(e.type)));
    return list.length > 0 && el("section", { "data-key": domain },
      el("h3", null, el("i", { class: "swatch", style: `background:${DOMAINS[domain].fill}` }), DOMAINS[domain].label),
      el("div", { class: "tiles" }, list.map(({ type, label }) => place(type, label, iconSvg.element(type)))));
  });
  return el("div", { class: "scroll palette", "data-key": "palette" },
    allowed && el("p", { class: "note" }, `Showing elements for the ${VIEWPOINTS.get(view.viewpoint).label} viewpoint. `, el("button", { class: "link", onclick: () => app.commit("Clear viewpoint", [["set", "view", app.viewId, { viewpoint: "" }]]) }, "Show all")),
    groups,
    el("section", { "data-key": "relations" }, el("h3", null, "Relationships"),
      el("div", { class: "tiles" }, [...RELATIONS].map(([type, { label, verb }]) => el("button", {
        class: "tile", disabled: !can, title: `${label}: source ${verb} target. Click, then drag from one figure to another.`,
        "aria-pressed": String(tool.kind === "connect" && tool.relation === type),
        onclick: () => app.setTool(tool.kind === "connect" && tool.relation === type ? { kind: "select" } : { kind: "connect", relation: type }),
      }, iconSvg.relation(type, 24), el("span", null, label))))),
    el("section", { "data-key": "drawing" }, el("h3", null, "Drawing"),
      el("div", { class: "tiles" }, place("note", "Note", iconSvg.ui("note", 18)), place("group", "Group", iconSvg.ui("group", 18)))));
}

function tree(app) {
  const { model } = app.sync, { ui, lists } = app;
  const searching = ui.search.trim() !== "", found = app.found;
  const subject = app.subject();
  const line = (table, id, label, icon, hint) => el("div", { class: "row" + (subject?.id === id ? " on" : ""), "data-key": id },
    el("button", { class: "main", title: hint, "data-drag": table === "element" ? "" : null, ...(table === "element" ? draggable(app, "existing:" + id, label, () => app.focusConcept(table, id)) : { onclick: () => app.focusConcept(table, id) }), ondblclick: () => app.reveal(id) }, icon, el("span", null, label)),
    app.sync.canEdit() && el("button", { class: "quiet more", "aria-label": "Actions for " + label, onclick: (event) => openMenu(event.clientX, event.clientY, app.conceptItems(table, id)) }, iconSvg.ui("more")));
  const row = (key, list, i) => {
    const id = list.at(i);
    if (key === "relations") { const r = model.relation.get(id); return r ? line("relation", id, titleOf(model, id), iconSvg.relation(r.type, 26), r.type) : el("div", { class: "row" }); }
    const e = model.element.get(id);
    return e ? line("element", id, e.name || CONCEPTS.get(e.type).label, iconSvg.element(e.type, 16), CONCEPTS.get(e.type).label + ". Drag onto the diagram to show it there.") : el("div", { class: "row" });
  };
  // The groups as one long list: a heading, then its rows if it is open.
  const groups = [];
  let count = 0;
  for (const key of [...Object.keys(DOMAINS), "relations"]) {
    const list = searching ? found?.[key] : key === "relations" ? lists.relations : lists.elements[key];
    if (!list?.length) continue;
    const open = searching || ui.open.has(key);
    groups.push({ key, list, open, start: count });
    count += 1 + (open ? list.length : 0);
  }
  const make = (i) => {
    const { key, list, open, start } = groups.findLast((g) => g.start <= i);
    if (i > start) return row(key, list, i - start - 1);
    return el("button", { class: "group", "data-key": "group-" + key, "aria-expanded": String(open), onclick: () => { if (searching) return; ui.open.has(key) ? ui.open.delete(key) : ui.open.add(key); app.render(); } },
      el("b", null, open ? "▾" : "▸"), el("span", null, key === "relations" ? "Relationships" : DOMAINS[key].label), el("small", null, list.length.toLocaleString()));
  };
  return [
    el("div", { class: "find", "data-key": "find" }, el("input", { type: "search", placeholder: "Search the model", "aria-label": "Search the model", value: ui.search, oninput: (event) => app.searchModel(event.target.value) })),
    el("div", { class: "scroll tree", "data-key": "tree", onscroll: scrolls(app, "tree") },
      count > 0 && rows(count, ui.scroll.tree, innerHeight, make),
      count === 0 && el("p", { class: "empty" }, searching ? (app.finding ? "Searching…" : "Nothing matches.") : "The model is empty. Add an element from the Elements tab.")),
  ];
}

// ---- Right: properties, problems, history ----

export function rightPanel(app) {
  const ui = app.ui;
  return [
    el("nav", { class: "tabs", "data-key": "tabs" }, [["properties", "Properties"], ["problems", "Check"], ["history", "History"]].map(([key, label]) =>
      el("button", { "aria-pressed": String(ui.right === key), onclick: () => { ui.right = key; if (key === "history") app.sync.requestLog(); app.render(); } }, label))),
    el("div", { class: "scroll", "data-key": ui.right }, ui.right === "properties" ? properties(app) : ui.right === "problems" ? problemList(app) : history(app)),
  ];
}

function properties(app) {
  const { model } = app.sync;
  const figures = [...app.selection];
  if (figures.length > 1) return [arrangeTools(app), appearance(app, figures)];
  const subject = app.subject();
  const out = [];
  if (subject?.table === "element") out.push(elementForm(app, subject.id));
  else if (subject?.table === "relation") out.push(relationForm(app, subject.id));
  if (figures.length === 1) {
    const node = model.node.get(figures[0]);
    if (node && !node.element) out.push(el("section", { "data-key": figures[0] }, el("h2", { class: "kind" }, node.kind === "note" ? "Note" : "Group"),
      row("Text", field(app, { tag: "textarea", rows: 5, id: "name-field", value: node.text, save: (text, merge) => app.commit("Edit text", [["set", "node", figures[0], { text }]], merge) }))));
    out.push(appearance(app, figures));
  }
  if (out.length === 0) out.push(viewForm(app));
  return out;
}

function commonFields(app, table, id, record, { nameLabel = "Name" } = {}) {
  const set = (name, label) => (value, merge) => app.commit(label, [["set", table, id, { [name]: value }]], merge);
  return [
    row(nameLabel, field(app, { id: "name-field", value: record.name, maxlength: 1000, save: set("name", "Rename") })),
    row("Documentation", field(app, { tag: "textarea", rows: 5, value: record.documentation, maxlength: 60000, save: set("documentation", "Edit documentation") })),
  ];
}

function propertyTable(app, table, id, record) {
  const list = record.properties, can = app.sync.canEdit();
  const save = (next, merge) => app.commit("Edit properties", [["set", table, id, { properties: next }]], merge);
  const live = () => app.sync.model[table].get(id)?.properties ?? [];
  const cell = (i, side, label) => field(app, { value: list[i][side], "aria-label": label, placeholder: label, save: (text, merge) => save(live().map((p, k) => (k === i ? (side ? [p[0], text] : [text, p[1]]) : p)), merge) });
  return el("div", { class: "field" }, el("span", null, "Properties"),
    list.map((_, i) => el("div", { class: "pair", "data-key": "p" + i }, cell(i, 0, "Name"), cell(i, 1, "Value"),
      can && el("button", { class: "quiet", "aria-label": "Remove property", onclick: () => save(live().filter((_, k) => k !== i)) }, "✕"))),
    can && el("button", { class: "link", onclick: () => save([...live(), ["", ""]]) }, "Add property"));
}

function elementForm(app, id) {
  const { model } = app.sync, e = model.element.get(id), concept = CONCEPTS.get(e.type);
  const related = [...new Set([...model.linked("relation", "source", id), ...model.linked("relation", "target", id)])].map((rid) => [rid, model.relation.get(rid)]);
  const views = [...new Set([...model.linked("node", "element", id)].map((node) => model.node.get(node).view))];
  const known = new Set();
  for (const o of model.element.values()) if (o.specialization && o.type === e.type && known.size < 200) known.add(o.specialization);
  return el("section", { "data-key": id },
    el("h2", { class: "kind" }, iconSvg.element(e.type, 20), concept.label),
    commonFields(app, "element", id, e),
    row("Type", select(app, e.type, (isJunction(e.type) ? JUNCTIONS : ELEMENTS).map((c) => [c.type, c.label]), (type) => {
      app.commit("Change type", [["set", "element", id, { type }]]);
      const bad = related.filter(([, r]) => { const kind = (end) => model.element.get(end)?.type ?? "Relationship"; return !permitted(r.source === id ? type : kind(r.source), r.target === id ? type : kind(r.target)).includes(r.type); });
      if (bad.length) toast(`${bad.length} relationship${bad.length > 1 ? "s are" : " is"} not permitted for this type.`, { label: "Show", run: () => { app.ui.right = "problems"; app.render(); } });
    })),
    !isJunction(e.type) && row("Specialization", field(app, { value: e.specialization, maxlength: 200, list: "specials", placeholder: "For example Contract or Constraint", save: (specialization, merge) => app.commit("Edit specialization", [["set", "element", id, { specialization }]], merge) }), el("datalist", { id: "specials" }, [...known].map((name) => el("option", { value: name })))),
    propertyTable(app, "element", id, e),
    el("div", { class: "field" }, el("span", null, `Relationships (${related.length})`),
      related.slice(0, 100).map(([rid, r]) => {
        const out = r.source === id, other = out ? r.target : r.source;
        return el("button", { class: "related", "data-key": rid, onclick: () => app.focusConcept("relation", rid) }, iconSvg.relation(r.type, 28), el("span", null, el("small", null, out ? RELATIONS.get(r.type).verb : `from, ${r.type.toLowerCase()}`), " ", titleOf(model, other)));
      }),
      app.sync.canEdit() && el("button", { class: "link", onclick: (event) => addRelation(app, id, event) }, "Add relationship")),
    el("div", { class: "field" }, el("span", null, "Shown in"), views.length === 0 ? el("small", null, "No view") : views.slice(0, 100).map((vid) => el("button", { class: "link", "data-key": vid, onclick: () => app.reveal(id, vid) }, model.view.get(vid).name || "Untitled view")),
      views.length > 100 && el("small", null, `and ${views.length - 100} more views`)));
}

function addRelation(app, id, event) {
  const { model } = app.sync, from = model.element.get(id).type;
  const at = [event.clientX, event.clientY];
  const item = (other) => { const e = model.element.get(other); return { label: e.name || CONCEPTS.get(e.type).label, hint: CONCEPTS.get(e.type).label, icon: () => iconSvg.element(e.type), run: () =>
      openMenu(...at, permitted(from, e.type).map((type) => ({ label: type, hint: RELATIONS.get(type).verb, icon: () => iconSvg.relation(type), run: () => {
        const relation = newId(), record = blankRelation(type, id, other);
        const ops = [["add", "relation", relation, record]];
        // Draw it where both ends are already visible.
        for (const viewId of new Set([...model.linked("node", "element", id)].map((node) => model.node.get(node).view))) {
          const a = figureOf(model, viewId, id), b = figureOf(model, viewId, other);
          if (a && b) ops.push(["add", "edge", newId(), blankEdge(viewId, relation, a, b)]);
        }
        app.commit("Add " + type.toLowerCase(), ops);
      } })), { title: "Relationship" }) }; };
  const search = (query, show) => app.lists.search(query, (groups) => show(Object.values(groups).flatMap((list) => Array.from({ length: Math.min(200, list.length) }, (_, i) => list.at(i)))
    .filter((other) => other !== id && model.element.has(other) && permitted(from, model.element.get(other).type).length > 0).slice(0, 200).map(item)), { limit: 400, only: ["elements"] });
  openMenu(...at, [], { search, title: "Relate to" });
}

function relationForm(app, id) {
  const { model } = app.sync, r = model.relation.get(id);
  const set = (fields, label = "Edit relationship", merge = "") => app.commit(label, [["set", "relation", id, fields]], merge);
  const typeOf = (end) => model.element.get(end)?.type ?? "Relationship";
  const types = permitted(typeOf(r.source), typeOf(r.target)), allowed = types.includes(r.type);
  const end = (key, label) => el("div", { class: "field" }, el("span", null, label), el("button", { class: "related", onclick: () => app.focusConcept(model.element.has(r[key]) ? "element" : "relation", r[key]) },
    model.element.has(r[key]) ? iconSvg.element(typeOf(r[key]), 16) : iconSvg.relation(model.relation.get(r[key]).type, 26), el("span", null, titleOf(model, r[key]))));
  const multiplicity = (key, label) => row(label, field(app, { value: r[key], placeholder: "1, *, 0..1, 1..*", check: multiplicityOk, list: "multiplicities", save: (value, merge) => set({ [key]: value }, "Edit multiplicity", merge) }));
  return el("section", { "data-key": id },
    el("h2", { class: "kind" }, iconSvg.relation(r.type), r.type),
    !allowed && el("p", { class: "note bad" }, "ArchiMate does not permit this relationship between these types."),
    end("source", "From"), end("target", "To"),
    app.sync.canEdit() && el("button", { class: "link", onclick: () => {
      if (!permitted(typeOf(r.target), typeOf(r.source)).includes(r.type)) return toast(`${r.type} is not permitted in the other direction.`);
      app.commit("Reverse", [
        ["set", "relation", id, { source: r.target, target: r.source, sourceMultiplicity: r.targetMultiplicity, targetMultiplicity: r.sourceMultiplicity }],
        ...[...model.linked("edge", "relation", id)].map((eid) => { const e = model.edge.get(eid); return ["set", "edge", eid, { source: e.target, target: e.source, bends: e.bends.toReversed() }]; }),
      ]);
    } }, "Reverse direction"),
    row("Type", select(app, r.type, (allowed ? types : [r.type, ...types]).map((type) => [type, type]), (type) => set({ type }, "Change type"))),
    commonFields(app, "relation", id, r, { nameLabel: "Label" }),
    r.type === "Access" && row("Access", select(app, r.access, ACCESS_TYPES.map((type) => [type, { Access: "Unspecified", ReadWrite: "Read and write" }[type] ?? type]), (access) => set({ access }))),
    r.type === "Influence" && row("Strength", field(app, { value: r.strength, maxlength: 20, placeholder: "+, ++, -, --, 0 to 10", save: (strength, merge) => set({ strength }, "Edit strength", merge) })),
    r.type === "Association" && el("label", { class: "check" }, el("input", { type: "checkbox", checked: r.directed, disabled: !app.sync.canEdit(), onchange: (event) => set({ directed: event.target.checked }) }), "Directed"),
    el("div", { class: "two" }, multiplicity("sourceMultiplicity", "Source multiplicity"), multiplicity("targetMultiplicity", "Target multiplicity")),
    el("datalist", { id: "multiplicities" }, ["1", "*", "0..1", "1..*"].map((value) => el("option", { value }))),
    row("Specialization", field(app, { value: r.specialization, maxlength: 200, save: (specialization, merge) => set({ specialization }, "Edit specialization", merge) })),
    propertyTable(app, "relation", id, r));
}

function viewForm(app) {
  const { model } = app.sync, v = model.view.get(app.viewId), info = model.info.get("model");
  // Counted only where that is quick. In a larger view the button says less.
  const figures = v ? model.linked("node", "view", app.viewId) : [], large = figures.size > 2000;
  const hidden = v && app.sync.canEdit() && !large ? missingEdges(model, app.viewId).length : 0;
  return [
    v && el("section", { "data-key": app.viewId }, el("h2", { class: "kind" }, iconSvg.ui("view", 18), "View"),
      commonFields(app, "view", app.viewId, v),
      row("Viewpoint", select(app, v.viewpoint, [...VIEWPOINTS].map(([key, { label }]) => [key, label]), (viewpoint) => app.commit("Change viewpoint", [["set", "view", app.viewId, { viewpoint }]]))),
      hidden > 0 && el("p", { class: "note" }, `${hidden} relationship${hidden > 1 ? "s" : ""} between these elements ${hidden > 1 ? "are" : "is"} not drawn here. `, el("button", { class: "link", onclick: () => app.commit("Draw relationships", missingEdges(model, app.viewId)) }, "Draw them")),
      large && app.sync.canEdit() && el("button", { class: "link", onclick: () => { if (!app.commit("Draw relationships", missingEdges(model, app.viewId))) toast("Every relationship between these elements is already drawn."); } }, "Draw missing relationships"),
      propertyTable(app, "view", app.viewId, v)),
    el("section", { "data-key": "model-info" }, el("h2", { class: "kind" }, iconSvg.ui("file", 18), "Model"),
      row("Documentation", field(app, { tag: "textarea", rows: 4, value: info.documentation, save: (documentation, merge) => app.commit("Edit model documentation", [["set", "info", "model", { documentation }]], merge) })),
      el("p", { class: "count" }, `${model.element.size.toLocaleString()} elements, ${model.relation.size.toLocaleString()} relationships, ${model.view.size.toLocaleString()} views`)),
  ];
}

function arrangeTools(app) {
  const count = [...app.selection].filter((id) => app.sync.model.node.has(id)).length;
  const button = (how, label, need = 2) => el("button", { disabled: count < need || !app.sync.canEdit(), onclick: () => align(app, how) }, label);
  return el("section", { "data-key": "arrange" }, el("h2", { class: "kind" }, `${app.selection.size} selected`),
    el("div", { class: "field" }, el("span", null, "Align"), el("div", { class: "buttons" }, button("left", "Left"), button("center", "Center"), button("right", "Right"), button("top", "Top"), button("middle", "Middle"), button("bottom", "Bottom"))),
    el("div", { class: "field" }, el("span", null, "Distribute"), el("div", { class: "buttons" }, button("across", "Across", 3), button("down", "Down", 3), button("size", "Same size"))));
}

function appearance(app, figures) {
  const { model } = app.sync, can = app.sync.canEdit();
  const nodes = figures.filter((id) => model.node.has(id)), edges = figures.filter((id) => model.edge.has(id));
  const first = model.node.get(nodes[0]) ?? model.edge.get(edges[0]);
  if (!first) return null;
  const setAll = (table, ids, fields, label = "Change style") => app.commit(label, ids.map((id) => ["set", table, id, fields]));
  const color = (name, label, table, ids, fallback) => el("div", { class: "field color" }, el("span", null, label),
    el("input", { type: "color", "aria-label": label, disabled: !can, value: first[name] || fallback, onchange: (event) => setAll(table, ids, { [name]: event.target.value }) }),
    first[name] && can && el("button", { class: "link", onclick: () => setAll(table, ids, { [name]: "" }) }, "Reset"));
  const concept = first.element && CONCEPTS.get(model.element.get(first.element)?.type);
  if (nodes.length) return el("section", { "data-key": "look" }, el("h2", { class: "kind" }, "Appearance"),
    el("div", { class: "three" }, color("fill", "Fill", "node", nodes, concept ? DOMAINS[concept.domain].fill : "#ffffff"), color("line", "Line", "node", nodes, "#3c4657"), color("ink", "Text", "node", nodes, "#1d2430")),
    el("div", { class: "two" },
      row("Text size", select(app, String(first.fontSize), [...new Set([10, 11, 12, 14, 16, 20, 24, 32, first.fontSize])].sort((a, b) => a - b).map((n) => [String(n), String(n)]), (n) => setAll("node", nodes, { fontSize: Number(n) }))),
      concept && !isJunction(concept.type) && row("Show as", select(app, first.figure, [["box", "Box"], ["icon", "Icon"]], (figure) => setAll("node", nodes, { figure })))));
  return el("section", { "data-key": "look" }, el("h2", { class: "kind" }, "Appearance"),
    el("div", { class: "two" }, color("line", "Line", "edge", edges, "#3c4657"), row("Width", select(app, String(first.width), [1, 2, 3, 4].map((n) => [String(n), String(n)]), (n) => setAll("edge", edges, { width: Number(n) })))),
    el("label", { class: "check" }, el("input", { type: "checkbox", checked: first.showLabel, disabled: !can, onchange: (event) => setAll("edge", edges, { showLabel: event.target.checked }) }), "Show label"),
    can && edges.some((id) => model.edge.get(id).bends.length) && el("button", { class: "link", onclick: () => setAll("edge", edges, { bends: [] }, "Straighten") }, "Remove bends"));
}

function problemList(app) {
  const problems = app.checkedProblems();
  if (!problems) return el("p", { class: "empty" }, "Checking…");
  if (problems.length === 0) return el("p", { class: "empty" }, "No problems found. Every relationship is permitted by ArchiMate 4.");
  const label = { error: "Not valid", warning: "Worth a look", info: "Unused" };
  return ["error", "warning", "info"].map((level) => {
    const list = problems.filter((p) => p.level === level);
    return list.length > 0 && el("section", { "data-key": level }, el("h2", { class: "kind" }, `${label[level]} (${list.length})`),
      list.slice(0, 300).map((p) => el("button", { class: "problem " + level, onclick: () => app.reveal(p.id) || app.focusConcept(p.table, p.id) }, p.text)));
  });
}

function history(app) {
  if (!app.log) return el("p", { class: "empty" }, "Loading…");
  if (app.log.length === 0) return el("p", { class: "empty" }, "No changes yet.");
  // Runs of the same edit by the same person within two minutes are one line.
  const groups = [];
  for (const entry of app.log) {
    const last = groups.at(-1);
    if (last && last.author === entry.author && last.label === entry.label && last.from - entry.at < 120000) { last.from = entry.at; last.count++; last.ok &&= entry.ok; }
    else groups.push({ ...entry, from: entry.at, count: 1 });
  }
  const time = new Intl.DateTimeFormat(undefined, { dateStyle: "medium", timeStyle: "short" });
  return groups.map((g, i) => el("div", { class: "event", "data-key": "v" + g.version }, el("div", null, el("b", null, g.label || "Edit"), g.count > 1 && ` (${g.count} changes)`),
    el("small", null, `${g.author}, ${time.format(g.at)}`),
    i > 0 && app.sync.canEdit() && el("button", { class: "link", onclick: () => app.confirmRestore(g.version, time.format(g.at)) }, "Restore this version")));
}
