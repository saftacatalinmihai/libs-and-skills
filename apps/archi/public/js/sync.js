// One person's connection to a shared model.
//
// Edits show at once: commit() applies them locally, queues them and sends them. The room
// puts all edits in one order. When someone else's edit arrives first, the queued ones are
// undone, theirs is applied, and the queued ones are applied again on top.
//
// A large model is loaded as one compressed snapshot over HTTP, in slices short enough that
// the page keeps responding. Edits made since then follow over the WebSocket.
import { apply, compactOps, createModel, splitOps, withDefaults } from "./model.js";
import { nextTurn } from "./slices.js";

const UNDO_MAX = 300;
const PING_MS = 25000;
const IN_FLIGHT = 32;     // edits sent but not yet confirmed; the rest of an import waits here
const SLICE_MS = 8;

// Messages leave default values out; put them back.
const expand = (ops) => ops.map((op) => (op[0] === "add" ? ["add", op[1], op[2], withDefaults(op[1], op[3])] : op));

export function createSync({ url, key, person, onChange, onStatus, onPeers, onNotice, onLog, onPresence, onPresenceReset, onProgress = () => {} }) {
  const sync = {
    model: createModel(), version: -1, status: "connecting", role: "view", peer: 0, viewKey: "", editKey: "",
    undoStack: [], redoStack: [], pending: [], person,
  };
  let socket = null, retry = 0, retryTimer = 0, pingTimer = 0, lastHeard = 0, loading = null, inFlight = 0, stopped = false, counter = 0;
  const people = new Map(); // peer -> who it is
  const written = new WeakMap(); // inverse set -> fields written by this edit
  const session = Array.from(crypto.getRandomValues(new Uint32Array(3)), (n) => n.toString(36)).join("");

  const setStatus = (status) => { if (sync.status !== status) { sync.status = status; onStatus(status); } };
  const send = (message) => { if (socket?.readyState === 1) socket.send(typeof message === "string" ? message : JSON.stringify(message)); };
  const sendPending = () => {
    while (inFlight < IN_FLIGHT && inFlight < sync.pending.length) {
      const txn = sync.pending[inFlight++];
      send({ t: "txn", id: txn.id, label: txn.label, ops: compactOps(txn.ops) });
    }
  };
  const confirmed = () => { sync.pending.shift(); inFlight = Math.max(0, inFlight - 1); };

  async function loadSnapshot(mine) {
    const model = createModel();
    const response = await fetch(url.replace(/^ws/, "http").replace(/socket$/, "snapshot"), { headers: { authorization: "Bearer " + key } });
    if (!response.ok) throw new Error("snapshot " + response.status);
    const reader = response.body.pipeThrough(new TextDecoderStream()).getReader();
    let rest = "", header = null, done = 0, sliceEnd = performance.now() + SLICE_MS;
    for (let chunk; !(chunk = await reader.read()).done;) {
      const lines = (rest + chunk.value).split("\n");
      rest = lines.pop();
      for (const line of lines) {
        const row = JSON.parse(line);
        if (!header) { header = row; continue; }
        const table = row[0];
        for (let i = 1; i < row.length; i += 2) model.put(table, row[i], withDefaults(table, row[i + 1]));
        done += (row.length - 1) / 2;
        if (performance.now() > sliceEnd) {
          onProgress(done / header.records);
          await nextTurn();
          if (mine !== socket) return void reader.cancel();
          sliceEnd = performance.now() + SLICE_MS;
        }
      }
    }
    if (rest || !header || done < header.records) throw new Error("the model arrived incomplete");
    if (mine !== socket) return;
    lastHeard = Date.now();
    loading = model;
    // A reply may have been lost after the room saved our edit. Ask only about
    // the sent prefix, never the (possibly very large) rest of an offline import.
    const pending = sync.pending.slice(0, inFlight).map((txn) => txn.id);
    send({ t: "loaded", version: header.version, pending });
  }

  function rebase(change) {
    const changed = new Set();
    const note = (result) => { for (const entry of result.changed) changed.add(entry); return result; };
    for (const txn of sync.pending.toReversed()) note(apply(sync.model, txn.part.inverse));
    change(note);
    for (const txn of sync.pending) txn.part.inverse = note(apply(sync.model, txn.ops, written)).inverse;
    onChange(changed);
  }

  const afterConfirmed = () => {
    sendPending();
    if (sync.pending.length === 0) setStatus("saved");
    onProgress(-1);
  };

  // Edits in the order of the room. In a crowd they come in bundles, with my own among them.
  function receiveEdits(list) {
    if (loading) { for (const { ops } of list) apply(loading, expand(ops)); return; }
    let from = 0, mine = false;
    const flush = (to) => {
      if (to > from) rebase((note) => { for (const { ops } of list.slice(from, to)) note(apply(sync.model, expand(ops))); });
      from = to + 1;
    };
    list.forEach(({ version, id }, i) => {
      if (version <= sync.version) return flush(i);
      sync.version = version;
      if (sync.pending[0]?.id !== id) return;
      flush(i);
      confirmed();
      mine = true;
    });
    flush(list.length);
    if (mine) afterConfirmed();
  }

  function receive(message) {
    switch (message.t) {
      case "welcome":
        Object.assign(sync, { role: message.role, peer: message.peer, viewKey: message.viewKey, editKey: message.editKey });
        loading = message.fresh ? createModel() : loading;
        if (message.load) { const mine = socket; loading = null; loadSnapshot(mine).catch((error) => { console.warn("loading failed:", error.message); if (mine === socket) mine.close(); }); }
        break;
      case "ready":
        if (loading) {
          sync.model = loading;
          loading = null;
          const committed = new Set(message.committed);
          sync.pending = sync.pending.filter((txn) => !committed.has(txn.id));
          for (const txn of sync.pending) txn.part.inverse = apply(sync.model, txn.ops, written).inverse;
          sync.version = message.version;
          onChange(null);
        }
        retry = 0;
        inFlight = 0;
        sendPending();
        setStatus(sync.pending.length ? "saving" : "saved");
        break;
      case "txns": receiveEdits(message.list); break;
      case "ack":
        // Older rooms omit committed. An acknowledgement at an already loaded
        // version must drop the optimistic copy as well as the queue entry.
        if (sync.pending[0]?.id === message.id && message.version <= sync.version) {
          rebase(confirmed);
          afterConfirmed();
          break;
        }
        sync.version = Math.max(sync.version, message.version);
        if (sync.pending[0]?.id === message.id) confirmed();
        afterConfirmed();
        break;
      case "reject": {
        const bad = sync.pending.findIndex((txn) => txn.id === message.id);
        if (bad >= 0) {
          const txn = sync.pending[bad];
          rebase(() => {
            sync.pending.splice(bad, 1);
            inFlight = Math.max(0, inFlight - 1);
            for (const stack of [sync.undoStack, sync.redoStack]) {
              for (const entry of stack) entry.parts = entry.parts.filter((part) => part !== txn.part);
            }
            sync.undoStack = sync.undoStack.filter((entry) => entry.parts.length);
            sync.redoStack = sync.redoStack.filter((entry) => entry.parts.length);
          });
        }
        sendPending();
        if (sync.pending.length === 0) setStatus("saved");
        onNotice(message.reason);
        break;
      }
      case "peers": // [peer, name, color, role], everyone once and then only who comes, changes or goes
        if (message.all) people.clear();
        for (const peer of message.gone ?? []) people.delete(peer); // first: numbers are used again
        for (const [peer, name, color, role] of message.here ?? []) people.set(peer, { peer, name, color, role, view: people.get(peer)?.view ?? 0 });
        for (const [peer, view] of message.at ?? []) { const one = people.get(peer); if (one) one.view = view; } // hashId() of the view they have open
        onPeers(people);
        break;
      case "log": onLog(message.rows); break;
      case "notice": onNotice(message.text); break;
      case "presence-reset": onPresenceReset(); break;
      case "denied": stopped = true; clearInterval(pingTimer); setStatus(message.reason === "missing" ? "missing" : "denied"); break;
    }
  }

  function connect() {
    clearTimeout(retryTimer);
    if (stopped) return;
    const mine = (socket = new WebSocket(url));
    mine.binaryType = "arraybuffer";
    lastHeard = Date.now();
    loading = null;
    mine.onopen = () => send({ t: "join", key, since: sync.version, ...sync.person });
    mine.onmessage = ({ data }) => {
      if (mine !== socket) return;
      lastHeard = Date.now();
      if (data === "pong") return;
      if (typeof data === "string") receive(JSON.parse(data));
      else onPresence(new Uint8Array(data));
    };
    mine.onclose = () => {
      if (mine !== socket) return;
      socket = null;
      onPresenceReset();
      if (stopped) return;
      setStatus("offline");
      retryTimer = setTimeout(connect, Math.min(15000, 400 * 2 ** retry++) * (0.7 + Math.random() * 0.6));
    };
  }

  function commitOps(label, ops) {
    const parts = [], changed = new Set();
    for (const batch of splitOps(ops)) {
      const result = apply(sync.model, batch, written);
      if (result.changed.size === 0) continue;
      // Share this part with history. Rebase replaces its inverse, even inside
      // a merged undo step. History need not retain the outgoing import data.
      const part = { inverse: result.inverse };
      parts.push(part);
      for (const entry of result.changed) changed.add(entry);
      sync.pending.push({ id: session + "-" + counter++, label, ops: batch, part });
    }
    if (changed.size === 0) return null;
    if (sync.status === "saved" || sync.status === "saving") { sendPending(); setStatus("saving"); }
    return { entry: { label, parts }, changed };
  }

  Object.assign(sync, {
    canEdit: () => sync.role === "edit" && sync.version >= 0,
    // merge: a repeated edit with the same non-empty tag becomes one undo step.
    commit(label, ops, merge = "") {
      if (!sync.canEdit() || ops.length === 0) return false;
      const done = commitOps(label, ops);
      if (!done) return false;
      const last = sync.undoStack.at(-1);
      if (merge && last?.merge === merge) last.parts = last.parts.concat(done.entry.parts);
      else sync.undoStack.push({ ...done.entry, merge });
      if (sync.undoStack.length > UNDO_MAX) sync.undoStack.shift();
      sync.redoStack.length = 0;
      onChange(done.changed);
      return true;
    },
    undo: () => step(sync.undoStack, sync.redoStack, "Undo "),
    redo: () => step(sync.redoStack, sync.undoStack, "Redo "),
    setPerson(next) { sync.person = next; send({ t: "me", ...next }); },
    requestLog() { send({ t: "log" }); },
    restore(version) { send({ t: "restore", version }); },
    sendPresence(bytes) { if (socket?.readyState === 1) socket.send(bytes); },
    stop() { stopped = true; clearInterval(pingTimer); clearTimeout(retryTimer); socket?.close(); },
  });

  // Keep later edits to the same fields. Walk merged steps backwards, so the
  // second keystroke restores the first before we check the first keystroke.
  function historyOps(entry) {
    const ops = [], restored = new Map();
    for (const part of entry.parts.toReversed()) for (const op of part.inverse) {
      const [verb, table, key, body] = op;
      // Avoid building an index of every record when undoing a large import.
      if (verb === "del") { ops.push(op); continue; }
      const id = table + "/" + key;
      if (verb === "add") {
        ops.push(op);
        restored.set(id, body);
        continue;
      }
      const current = restored.has(id) ? restored.get(id) : sync.model[table].get(key);
      if (!current) continue;
      const after = written.get(op), fields = {};
      for (const name in body) {
        if (JSON.stringify(current[name]) === JSON.stringify(after[name])) fields[name] = body[name];
      }
      if (!Object.keys(fields).length) continue;
      ops.push(["set", table, key, fields]);
      restored.set(id, { ...current, ...fields });
    }
    return ops;
  }

  function step(from, to, prefix) {
    const entry = from.pop();
    if (!entry || !sync.canEdit()) return "";
    const label = entry.label.replace(/^(Undo|Redo) /, "");
    const done = commitOps(prefix + label.toLowerCase(), historyOps(entry));
    if (!done) return "";
    to.push({ ...done.entry, label, merge: "" });
    onChange(done.changed);
    return label;
  }

  pingTimer = setInterval(() => {
    if (Date.now() - lastHeard > PING_MS * 2.5) socket?.close(); // a dead connection may never report it
    else send("ping");
  }, PING_MS);
  globalThis.addEventListener?.("online", () => { if (!socket) { retry = 0; connect(); } });
  connect();
  return sync;
}
