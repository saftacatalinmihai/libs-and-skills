// Immediate-mode DOM: describe the whole panel from state on every change, and patch()
// makes the page match. Focus, caret and scroll survive because unchanged nodes stay.

export function el(tag, props, ...children) {
  const node = tag === "svg" || tag === "path" || tag === "g" ? document.createElementNS("http://www.w3.org/2000/svg", tag) : document.createElement(tag);
  node.handlers = [];
  for (const [name, value] of Object.entries(props ?? {})) {
    if (value === undefined || value === null || value === false) continue;
    if (name.startsWith("on")) { node[name] = value; node.handlers.push(name); }
    else if (name === "value") { node.value = value; node.wantedValue = value; }
    else if (name === "checked") node.checked = node.wantedChecked = value;
    else node.setAttribute(name, value === true ? "" : value);
  }
  node.append(...children.flat(Infinity).filter((child) => child !== null && child !== undefined && child !== false && child !== ""));
  if (tag === "select" && props?.value !== undefined) node.value = props.value;
  return node;
}

function sync(old, next) {
  if (old.nodeType !== next.nodeType || old.nodeName !== next.nodeName || old.getAttribute?.("data-key") !== next.getAttribute?.("data-key")) { old.replaceWith(next); return; }
  if (old.nodeType === Node.TEXT_NODE) { if (old.data !== next.data) old.data = next.data; return; }
  for (const { name } of [...old.attributes]) if (!next.hasAttribute(name)) old.removeAttribute(name);
  for (const { name, value } of next.attributes) if (old.getAttribute(name) !== value) old.setAttribute(name, value);
  for (const name of old.handlers ?? []) old[name] = null;
  for (const name of next.handlers ?? []) old[name] = next[name];
  old.handlers = next.handlers;
  patchChildren(old, [...next.childNodes]);
  // Someone typing keeps their own text.
  if (next.wantedValue !== undefined && old !== document.activeElement && old.value !== next.wantedValue) old.value = next.wantedValue;
  if (next.wantedValue !== undefined && old.nodeName === "SELECT") old.value = next.wantedValue;
  if (old.type === "checkbox") old.checked = next.wantedChecked === true;
}

function patchChildren(parent, wanted) {
  const current = [...parent.childNodes];
  for (let i = 0; i < wanted.length; i++) {
    if (i < current.length) sync(current[i], wanted[i]);
    else parent.append(wanted[i]);
  }
  for (let i = wanted.length; i < current.length; i++) current[i].remove();
}
export const patch = (parent, ...wanted) => patchChildren(parent, wanted.flat(Infinity).filter(Boolean));

// ---- Pop-ups ----

export function toast(text, action = null) {
  const host = document.getElementById("toasts");
  const node = el("div", { class: "toast", role: "status" }, el("span", null, text),
    action && el("button", { onclick: () => { node.remove(); action.run(); } }, action.label));
  host.append(node);
  while (host.children.length > 3) host.firstChild.remove();
  setTimeout(() => node.remove(), action ? 8000 : 4500);
}

let closeOpenMenu = null;
export const closeMenu = () => closeOpenMenu?.();

// items: { label, hint, icon, run, disabled } | { heading } | null for a divider.
// With `search`, a text box filters the items; search(query, show) may push more via show(items).
export function openMenu(x, y, items, { search = null, onClose = null, title = "", type = true } = {}) {
  closeMenu();
  const before = document.activeElement;
  let query = "", active = 0, shown = [], found = [], searching = null;
  // search(query, show) may call show(items) once or several times, and may return { stop }.
  const look = () => { searching?.stop?.(); found = []; searching = search?.(query, (list) => { found = list; if (box.isConnected) render(); }); };
  // On a phone a menu is a sheet: at the bottom, or above the keyboard if it has a search field.
  const box = el("div", { class: "menu" + (search ? " searchable" : ""), role: "menu" });
  const close = () => {
    closeOpenMenu = null;
    searching?.stop?.();
    box.remove();
    removeEventListener("pointerdown", outside, true);
    onClose?.();
    if (before?.isConnected) before.focus({ preventScroll: true });
  };
  const outside = (event) => { if (!box.contains(event.target)) close(); };
  const choose = (item) => { if (item.disabled) return; const run = item.run; onClose = null; close(); run(); };
  const render = () => {
    const words = query.toLowerCase().split(/\s+/).filter(Boolean);
    const matches = (item) => words.every((word) => (item.label + " " + (item.hint ?? "")).toLowerCase().includes(word));
    let list = (words.length ? items.filter((item) => item?.label && matches(item)) : items).concat(found);
    list = list.slice(0, 200);
    shown = list.filter((item) => item?.label && !item.disabled);
    active = Math.max(0, Math.min(active, shown.length - 1));
    patch(box, title && el("div", { class: "menu-title" }, title),
      search && el("input", { class: "menu-search", placeholder: "Type to search", "aria-label": "Search", oninput: (e) => { query = e.target.value; active = 0; look(); render(); } }),
      el("div", { class: "menu-list" }, list.map((item) => {
        if (!item) return el("hr");
        if (item.heading) return el("div", { class: "menu-heading" }, item.heading);
        const on = shown[active] === item;
        return el("button", { role: "menuitem", class: on ? "on" : "", disabled: item.disabled, onclick: () => choose(item), onpointermove: () => { const i = shown.indexOf(item); if (i !== active) { active = i; render(); } } },
          item.icon ? item.icon() : null, el("span", null, item.label), item.hint && el("small", null, item.hint));
      }), list.length === 0 && el("div", { class: "menu-heading" }, "Nothing found")));
    box.querySelector(".on")?.scrollIntoView({ block: "nearest" });
  };
  box.onkeydown = (event) => {
    if (event.key === "ArrowDown") active++;
    else if (event.key === "ArrowUp") active--;
    else if (event.key === "Enter") { event.preventDefault(); event.stopPropagation(); if (shown[active]) choose(shown[active]); return; }
    else if (event.key === "Escape") { event.stopPropagation(); close(); return; }
    else { event.stopPropagation(); return; }
    event.preventDefault();
    event.stopPropagation();
    render();
  };
  box.tabIndex = -1;
  document.body.append(box);
  look();
  render();
  const { width, height } = box.getBoundingClientRect();
  box.style.left = Math.max(8, Math.min(x, innerWidth - width - 8)) + "px";
  box.style.top = Math.max(8, Math.min(y, innerHeight - height - 8)) + "px";
  ((type && box.querySelector("input")) || box).focus({ preventScroll: true });
  addEventListener("pointerdown", outside, true);
  closeOpenMenu = close;
}

export function openDialog(title, body, { wide = false, onClose = null } = {}) {
  const dialog = el("dialog", { class: wide ? "wide" : "", "aria-label": title, onclose: () => { dialog.remove(); onClose?.(); } },
    el("header", null, el("h2", null, title), el("button", { class: "quiet", "aria-label": "Close", onclick: () => dialog.close() }, "✕")),
    el("div", { class: "dialog-body" }, body));
  dialog.addEventListener("pointerdown", (event) => { if (event.target === dialog) dialog.close(); });
  dialog.addEventListener("keydown", (event) => event.stopPropagation());
  document.body.append(dialog);
  dialog.showModal();
  return dialog;
}

export function download(name, content, type) {
  const url = URL.createObjectURL(content instanceof Blob ? content : new Blob([content], { type }));
  el("a", { href: url, download: name }).click();
  setTimeout(() => URL.revokeObjectURL(url), 10000);
}
