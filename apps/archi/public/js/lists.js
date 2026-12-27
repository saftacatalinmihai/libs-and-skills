// Sorted lists of everything in the model, kept in order as edits arrive, and searching them
// without holding up the page.
import { CONCEPTS, DOMAINS } from "./metamodel.js";
import { runSliced } from "./slices.js";

// Names compare without case or accents, and "Server 9" comes before "Server 10".
export const sortKey = (name) => name.normalize("NFD").replace(/\p{M}/gu, "").toLowerCase().replace(/\d+/g, (digits) => digits.padStart(12, "0"));

function sortedList() {
  let rows = [];               // { id, key }
  const byId = new Map();
  const before = (a, b) => a.key < b.key || (a.key === b.key && a.id < b.id);
  const placeOf = (row) => { let low = 0, high = rows.length; while (low < high) { const mid = (low + high) >> 1; if (before(rows[mid], row)) low = mid + 1; else high = mid; } return low; };
  return {
    fill(entries) {
      rows = Array.from(entries, ([id, name]) => ({ id, key: sortKey(name) })).sort((a, b) => (before(a, b) ? -1 : 1));
      byId.clear();
      for (const row of rows) byId.set(row.id, row);
    },
    remove(id) { const row = byId.get(id); if (row) { rows.splice(placeOf(row), 1); byId.delete(id); } },
    add(id, name) { const row = { id, key: sortKey(name) }; rows.splice(placeOf(row), 0, row); byId.set(id, row); },
    get length() { return rows.length; },
    at: (i) => rows[i].id,
    indexOf: (id) => (byId.has(id) ? placeOf(byId.get(id)) : -1),
  };
}

const plainList = (ids) => ({ length: ids.length, at: (i) => ids[i], indexOf: (id) => ids.indexOf(id) });

export const titleOf = (model, id, depth = 0) => {
  const e = model.element.get(id);
  if (e) return e.name || CONCEPTS.get(e.type).label;
  const r = model.relation.get(id);
  return r && depth < 5 ? `${titleOf(model, r.source, depth + 1)} → ${titleOf(model, r.target, depth + 1)}` : "?";
};

export function createLists() {
  const views = sortedList(), elements = Object.fromEntries(Object.keys(DOMAINS).map((domain) => [domain, sortedList()]));
  const domainNow = new Map(); // element id -> the list it is in
  let relations = plainList([]), model = null;
  const domainOf = (e) => CONCEPTS.get(e.type).domain;
  const nameOf = (e) => e.name || CONCEPTS.get(e.type).label;

  return {
    views, elements,
    get relations() { return relations; },
    // changed: "table/id" entries, or null to start again.
    update(next, changed) {
      const all = !changed || model !== next || changed.size > 5000;
      model = next;
      if (all) {
        views.fill([...model.view].map(([id, v]) => [id, v.name]));
        const groups = Object.fromEntries(Object.keys(DOMAINS).map((domain) => [domain, []]));
        domainNow.clear();
        for (const [id, e] of model.element) { const domain = domainOf(e); groups[domain].push([id, nameOf(e)]); domainNow.set(id, domain); }
        for (const domain in groups) elements[domain].fill(groups[domain]);
        relations = plainList([...model.relation.keys()]);
        return;
      }
      let relationsMoved = false;
      for (const entry of changed) {
        const slash = entry.indexOf("/"), table = entry.slice(0, slash), id = entry.slice(slash + 1);
        if (table === "view") { views.remove(id); const v = model.view.get(id); if (v) views.add(id, v.name); }
        else if (table === "element") {
          elements[domainNow.get(id)]?.remove(id);
          const e = model.element.get(id);
          if (e) { elements[domainOf(e)].add(id, nameOf(e)); domainNow.set(id, domainOf(e)); } else domainNow.delete(id);
        } else if (table === "relation") relationsMoved = true;
      }
      if (relationsMoved && relations.length !== model.relation.size) relations = plainList([...model.relation.keys()]);
    },
    // Finds what matches every word. show(groups, finished) is called as results come in;
    // groups has a list for each domain, plus "views" and "relations". Returns { stop }.
    search(query, show, { limit = Infinity, only = null } = {}) {
      const words = query.toLowerCase().split(/\s+/).filter(Boolean), found = {};
      const match = (text) => { const low = text.toLowerCase(); return words.every((word) => low.includes(word)); };
      let shownAt = performance.now(), count = 0;
      const result = () => Object.fromEntries(Object.entries(found).map(([key, ids]) => [key, plainList(ids)]));
      function* scan(key, list, textOf) {
        found[key] = [];
        for (let i = 0; i < list.length && count < limit; i++) {
          const id = list.at(i), text = textOf(id);
          if (text !== null && match(text)) { found[key].push(id); count++; }
          if (i % 200 === 199) {
            if (performance.now() - shownAt > 120) { shownAt = performance.now(); show(result(), false); }
            yield;
          }
        }
      }
      function* steps() {
        if (!only || only.includes("views")) yield* scan("views", views, (id) => model.view.get(id)?.name ?? null);
        if (!only || only.includes("elements")) for (const domain in elements) yield* scan(domain, elements[domain], (id) => { const e = model.element.get(id); return e ? `${e.name} ${CONCEPTS.get(e.type).label} ${e.specialization}` : null; });
        if (!only || only.includes("relations")) yield* scan("relations", relations, (id) => { const r = model.relation.get(id); return r ? `${r.type} ${r.name} ${titleOf(model, id)}` : null; });
      }
      return runSliced(steps(), () => show(result(), true));
    },
  };
}
