// One person's connection to a shared model.
//
// Edits show at once: commit() applies them locally, queues them and sends them. The room
// puts all edits in one order. When someone else's edit arrives first, the queued ones are
// undone, theirs is applied, and the queued ones are applied again on top.
import { apply, cleanRecord, compactOps, createModel, splitOps } from "./model.js";

const UNDO_MAX = 300;
const PING_MS = 25000;

// Messages leave default values out; put them back.
const expand = (ops) => ops.map((op) => (op[0] === "add" ? ["add", op[1], op[2], cleanRecord(op[1], op[3])] : op));

export function createSync({ url, key, person, onChange, onStatus, onPeers, onNotice, onLog, onPresence, onPresenceReset }) {
  const sync = {
    model: createModel(), version: -1, status: "connecting", role: "view", peer: 0, viewKey: "", editKey: "",
    undoStack: [], redoStack: [], pending: [], person,
  };
  let socket = null, retry = 0, retryTimer = 0, pingTimer = 0, lastHeard = 0, loading = null, stopped = false, counter = 0;
  const session = Array.from(crypto.getRandomValues(new Uint32Array(3)), (n) => n.toString(36)).join("");

  const setStatus = (status) => { if (sync.status !== status) { sync.status = status; onStatus(status); } };
  const send = (message) => { if (socket?.readyState === 1) socket.send(typeof message === "string" ? message : JSON.stringify(message)); };
  const sendTxn = (txn) => send({ t: "txn", id: txn.id, label: txn.label, ops: compactOps(txn.ops) });

  function rebase(change) {
    const changed = new Set();
    const note = (result) => { for (const entry of result.changed) changed.add(entry); return result; };
    for (const txn of sync.pending.toReversed()) note(apply(sync.model, txn.inverse));
    change(note);
    for (const txn of sync.pending) txn.inverse = note(apply(sync.model, txn.ops)).inverse;
    onChange(changed);
  }

  function receive(message) {
    switch (message.t) {
      case "welcome":
        Object.assign(sync, { role: message.role, peer: message.peer, viewKey: message.viewKey, editKey: message.editKey });
        loading = message.resume ? null : createModel();
        break;
      case "load":
        apply(loading, expand(message.ops));
        break;
      case "ready":
        if (loading) {
          sync.model = loading;
          loading = null;
          for (const txn of sync.pending) txn.inverse = apply(sync.model, txn.ops).inverse;
          sync.version = message.version;
          onChange(null);
        }
        retry = 0;
        for (const txn of sync.pending) sendTxn(txn);
        setStatus(sync.pending.length ? "saving" : "saved");
        break;
      case "txn":
        if (message.version <= sync.version) break;
        sync.version = message.version;
        if (sync.pending[0]?.id === message.id) { sync.pending.shift(); break; } // mine, sent before a disconnect
        rebase((note) => note(apply(sync.model, expand(message.ops))));
        break;
      case "ack":
        sync.version = Math.max(sync.version, message.version);
        if (sync.pending[0]?.id === message.id) sync.pending.shift();
        if (sync.pending.length === 0) setStatus("saved");
        break;
      case "reject": {
        const bad = sync.pending.findIndex((txn) => txn.id === message.id);
        if (bad >= 0) {
          const txn = sync.pending[bad];
          for (const p of sync.pending.toReversed()) apply(sync.model, p.inverse);
          sync.pending.splice(bad, 1);
          for (const p of sync.pending) p.inverse = apply(sync.model, p.ops).inverse;
          sync.undoStack = sync.undoStack.filter((entry) => !entry.ids.includes(txn.id));
          onChange(null);
        }
        if (sync.pending.length === 0) setStatus("saved");
        onNotice(message.reason);
        break;
      }
      case "peers": onPeers(message.peers); break;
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
    const inverses = [], ids = [], changed = new Set();
    for (const part of splitOps(ops)) {
      const result = apply(sync.model, part);
      if (result.changed.size === 0) continue;
      const txn = { id: session + "-" + counter++, label, ops: part, inverse: result.inverse };
      inverses.unshift(...result.inverse);
      ids.push(txn.id);
      for (const entry of result.changed) changed.add(entry);
      sync.pending.push(txn);
      if (sync.status === "saved" || sync.status === "saving") { sendTxn(txn); setStatus("saving"); }
    }
    if (changed.size === 0) return null;
    return { entry: { label, ops: inverses, ids }, changed };
  }

  Object.assign(sync, {
    canEdit: () => sync.role === "edit" && sync.version >= 0,
    // merge: a repeated edit with the same non-empty tag becomes one undo step.
    commit(label, ops, merge = "") {
      if (!sync.canEdit() || ops.length === 0) return false;
      const done = commitOps(label, ops);
      if (!done) return false;
      const last = sync.undoStack.at(-1);
      if (merge && last?.merge === merge) { last.ops = [...done.entry.ops, ...last.ops]; last.ids.push(...done.entry.ids); }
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

  function step(from, to, prefix) {
    const entry = from.pop();
    if (!entry || !sync.canEdit()) return "";
    const label = entry.label.replace(/^(Undo|Redo) /, "");
    const done = commitOps(prefix + label.toLowerCase(), entry.ops);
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
