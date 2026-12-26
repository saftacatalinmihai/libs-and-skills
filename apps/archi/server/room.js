// A Room is one open model: it checks everyone's edits, puts them in one order, saves them
// and sends them on. Rooms open on the first visit and close a minute after the last one.
//
// Access: a model has two random keys. Whoever holds the edit key can edit; the view key can
// only read. Keys live after the # of a link, so they never appear in request logs.
import { randomBytes, randomInt, timingSafeEqual } from "node:crypto";
import { createWriteStream, existsSync, readFileSync, readdirSync, renameSync, rmSync, statSync } from "node:fs";
import { once } from "node:events";
import { createGzip } from "node:zlib";
import { LIMITS, apply, cleanOps, compactOps, splitOps } from "../public/js/model.js";
import { createStore, openStore, snapshotLines } from "./store.js";

export const MESSAGE_MAX = 2_000_000;   // bytes in one WebSocket message
const LOG_KEEP = 5000;                  // transactions kept for history and reconnects
const REPLAY_MAX = 500;                 // a client further behind loads a snapshot instead
const SOCKETS_MAX = 100;                // per model
const MODEL_BYTES_MAX = 4e9;
const SLOW_BYTES = 32e6;                // unsent bytes after which a stuck client is dropped
const QUIET_MS = 90_000;                // clients ping every 25 s
const TICK_MS = 50;                     // presence rate, PRESENCE_HZ in presence.c
const PRESENCE_IDLE_MS = 15_000;        // no presence for this long stops the ticking

const presenceModule = new WebAssembly.Module(readFileSync(new URL("../public/presence.wasm", import.meta.url)));

export const randomText = (bytes) => randomBytes(bytes).toString("base64url");
const sameKey = (given, key) => {
  const a = Buffer.from(typeof given === "string" ? given : ""), b = Buffer.from(key);
  return a.length === b.length && timingSafeEqual(a, b);
};
const person = (message) => ({
  name: (typeof message.name === "string" ? message.name.trim().slice(0, 40) : "") || "Guest",
  color: typeof message.color === "string" && /^#[0-9a-f]{6}$/i.test(message.color) ? message.color : "#5b6b8c",
});

// ---- Files: <id>.db with SQLite's -wal and -shm beside it, and <id>.<version>.snapshot.gz ----

export const modelFile = (folder, id) => `${folder}/${id}.db`;

export function createModelFile(folder) {
  const id = randomText(12), keys = { edit: randomText(18), view: randomText(18) };
  createStore(modelFile(folder, id), keys);
  return { id, ...keys };
}

// Models nobody ever edited are removed after two days.
export function sweepUnused(folder, isOpen) {
  for (const name of readdirSync(folder)) {
    const id = name.endsWith(".db") ? name.slice(0, -3) : "", file = `${folder}/${name}`;
    if (!id || isOpen(id)) continue;
    const { size, mtimeMs } = statSync(file);
    if (size > 100_000 || Date.now() - mtimeMs < 48 * 3600_000) continue;
    const store = openStore(file), unused = store.version === 0;
    store.close();
    if (unused) for (const own of readdirSync(folder)) if (own.startsWith(id + ".")) rmSync(`${folder}/${own}`, { force: true });
  }
}

export function openRoom(folder, id) {
  const file = modelFile(folder, id);
  const store = openStore(file);
  const people = new Map();       // socket -> { peer, name, color, role, ready }
  const heard = new Map();        // socket -> { at, budget }
  let presence = null, packetView = null, timer = null, lastPresence = 0, lastForced = 0;
  let snapshot = null, snapshotWork = null, emptySince = Date.now();

  const send = (socket, message) => sendText(socket, JSON.stringify(message));
  const sendText = (socket, text) => {
    if (socket.readyState !== 1) return;
    if (socket.bufferedAmount > SLOW_BYTES) return socket.terminate();
    socket.send(text);
  };
  const joined = () => [...people].filter(([, me]) => me.ready);
  const roleOf = (key) => (sameKey(key, store.keys.edit) ? "edit" : sameKey(key, store.keys.view) ? "view" : null);

  // ---- Edits ----

  // Apply, number, save and announce one transaction. Returns an error text, or "".
  function commit(txn, author, label, ops, sender) {
    const version = store.version + 1, opsText = JSON.stringify(compactOps(ops));
    let problem;
    try {
      problem = store.transact(() => {
        const { inverse } = apply(store.model, ops);
        if (store.records > LIMITS.records) return "This model has reached its size limit.";
        store.log(version, txn, author, label, opsText, JSON.stringify(compactOps(inverse)));
      });
    } catch (error) {
      console.error("commit failed", id, error);
      problem = "The change could not be saved.";
    }
    if (problem) return problem;
    store.version = version;
    store.firstLogged ||= version;
    if (version % 100 === 0) store.prune(version - LOG_KEEP);
    const text = `{"t":"txn","version":${version},"id":${JSON.stringify(txn)},"ops":${opsText}}`;
    for (const [socket] of joined()) socket === sender ? send(socket, { t: "ack", id: txn, version }) : sendText(socket, text);
    return "";
  }

  function receiveTxn(socket, me, message) {
    const txn = typeof message.id === "string" && /^[\w-]{1,80}$/.test(message.id) ? message.id : null;
    if (!txn) return socket.close(4000, "bad transaction");
    const seen = store.versionOf(txn);
    if (seen) return send(socket, { t: "ack", id: txn, version: seen }); // resent after a reconnect
    const ops = cleanOps(message.ops);
    const reason = !ops ? "The change was not valid."
      : tooLarge() ? "This model has reached its size limit."
      : commit(txn, me.name, typeof message.label === "string" ? message.label.slice(0, 120) : "", ops, socket);
    if (reason) send(socket, { t: "reject", id: txn, reason });
  }
  // Looked at now and then: the file grows slowly compared to the limit.
  const tooLarge = () => store.version % 64 === 0 && statSync(file).size > MODEL_BYTES_MAX;

  // Go back to an earlier version by applying the inverses as new edits. Nothing is lost:
  // the restore is itself in the history.
  function restore(socket, me, version) {
    if (!Number.isInteger(version) || version < 0 || version >= store.version) return;
    const inverses = store.inverses(version);
    if (inverses.length !== store.version - version) return send(socket, { t: "notice", text: "That version is too old to restore." });
    const ops = inverses.flatMap((text) => JSON.parse(text));
    for (const part of splitOps(ops)) {
      const reason = commit("restore-" + randomText(9), me.name, "Restored version " + version, cleanOps(part) ?? [], null);
      if (reason) return send(socket, { t: "notice", text: reason });
    }
    send(socket, { t: "notice", text: "Version " + version + " restored." });
  }

  // ---- Joining ----
  //
  // join -> welcome { load }. When load is true the client fetches the snapshot over HTTP and
  // answers with "loaded" and its version. Then come the edits since, and "ready".

  function join(socket, message) {
    const role = roleOf(message.key);
    if (!role) { send(socket, { t: "denied", reason: "key" }); return socket.close(4003, "wrong key"); }
    people.set(socket, { peer: randomInt(1, 2 ** 32), role, ...person(message), ready: false });
    catchUp(socket, message.since);
  }

  function catchUp(socket, since) {
    const me = people.get(socket);
    const fresh = since === -1 && store.version <= REPLAY_MAX && store.firstLogged <= 1; // small and new: the log is the model
    const from = fresh ? 0 : Number.isInteger(since) ? since : -1;
    const load = from < 0 || from > store.version || store.version - from > REPLAY_MAX || (from < store.version && from < store.firstLogged - 1);
    send(socket, { t: "welcome", peer: me.peer, role: me.role, load, fresh, viewKey: store.keys.view, editKey: me.role === "edit" ? store.keys.edit : "" });
    if (load) return;
    for (const { version, id: txn, ops } of store.since(from)) sendText(socket, `{"t":"txn","version":${version},"id":${JSON.stringify(txn)},"ops":${ops}}`);
    me.ready = true;
    send(socket, { t: "ready", version: store.version });
    announcePeers();
  }

  // A compressed copy of the whole model, made once and then served as a plain file.
  function freshSnapshot() {
    snapshot ??= readdirSync(folder).filter((name) => name.startsWith(id + ".") && name.endsWith(".snapshot.gz"))
      .map((name) => ({ path: `${folder}/${name}`, version: Number(name.split(".")[1]) })).sort((a, b) => b.version - a.version)[0] ?? null;
    const usable = snapshot && snapshot.version <= store.version && store.version - snapshot.version <= REPLAY_MAX && snapshot.version >= store.firstLogged - 1;
    if (usable) return Promise.resolve(snapshot);
    return (snapshotWork ??= writeSnapshot().finally(() => { snapshotWork = null; }));
  }

  async function writeSnapshot() {
    const partial = `${folder}/${id}.partial`, gzip = createGzip({ level: 5 }), out = createWriteStream(partial);
    gzip.pipe(out);
    let version = -1;
    for (const line of snapshotLines(file)) {
      if (version < 0) ({ version } = JSON.parse(line));
      // Waiting for the compressor also gives everyone else a turn.
      if (!gzip.write(line)) await once(gzip, "drain");
    }
    gzip.end();
    await once(out, "finish");
    const path = `${folder}/${id}.${version}.snapshot.gz`, old = snapshot;
    renameSync(partial, path);
    if (old && old.path !== path) rmSync(old.path, { force: true });
    return (snapshot = { path, version });
  }

  // ---- Sockets ----

  function receive(socket, data, isBinary) {
    const now = Date.now(), state = heard.get(socket);
    // About 400 messages a second, with room for bursts such as an import.
    state.budget = Math.min(2000, state.budget + (now - state.at) * 0.4) - 1;
    state.at = now;
    if (state.budget <= 0) return socket.close(4008, "too many messages");
    const me = people.get(socket);
    if (isBinary) { if (me?.ready) presenceReceive(me.peer, data); return; }
    const text = data.toString();
    if (text === "ping") return sendText(socket, "pong");
    let message = null;
    try { message = JSON.parse(text); } catch { /* handled below */ }
    if (message === null || typeof message !== "object") return socket.close(4000, "bad message");
    if (message.t === "join") return me ? undefined : join(socket, message);
    if (!me) return socket.close(4001, "join first");
    if (message.t === "loaded") return me.ready ? undefined : catchUp(socket, message.version);
    if (!me.ready) return;
    if (message.t === "me") { Object.assign(me, person(message)); return announcePeers(); }
    if (message.t === "log") return send(socket, { t: "log", rows: store.recent() });
    if (me.role !== "edit") return send(socket, { t: "reject", id: message.id, reason: "This link can only view." });
    if (message.t === "txn") return receiveTxn(socket, me, message);
    if (message.t === "restore") return restore(socket, me, message.version);
  }

  function leave(socket) {
    const me = people.get(socket);
    people.delete(socket);
    heard.delete(socket);
    if (heard.size === 0) emptySince = Date.now();
    if (!me) return;
    presence?.host_drop(me.peer);
    announcePeers();
  }

  function announcePeers() {
    const all = joined(), text = JSON.stringify({ t: "peers", peers: all.map(([, { peer, name, color, role }]) => ({ peer, name, color, role })) });
    for (const [socket] of all) sendText(socket, text);
  }

  // ---- Presence: marshal_stream.h, see presence/presence.c ----

  function presenceReceive(peer, bytes) {
    if (!presence) {
      presence = new WebAssembly.Instance(presenceModule, {}).exports;
      if (!presence.host_init(randomInt(2 ** 32), randomInt(2 ** 32))) throw new Error("presence session did not start");
      packetView = new Uint8Array(presence.memory.buffer, presence.packet_buffer(), presence.packet_capacity());
    }
    if (bytes.length > packetView.length) return;
    packetView.set(bytes);
    lastPresence = Date.now();
    presence.host_receive(peer, bytes.length, lastPresence / 1000);
    presenceSend();
    timer ??= setInterval(presenceTick, TICK_MS);
  }

  function presenceTick() {
    const now = Date.now();
    if (now - lastPresence > PRESENCE_IDLE_MS || people.size === 0) { clearInterval(timer); timer = null; return; }
    // Once a second publish even without changes, which keeps acknowledgements recent.
    const force = now - lastForced > 1000;
    if (force) lastForced = now;
    if (presence.host_tick(now / 1000, force ? 1 : 0)) presenceSend();
  }

  function presenceSend() {
    const byPeer = new Map(joined().map(([socket, me]) => [me.peer, socket]));
    for (let length; (length = presence.packet_pop()) > 0;) {
      const socket = byPeer.get(presence.packet_to() >>> 0);
      // A client that is behind gets the next state instead of a queue of old ones.
      if (socket?.readyState === 1 && socket.bufferedAmount < 200_000) socket.send(packetView.slice(0, length));
    }
  }

  return {
    roleOf, freshSnapshot,
    connect(socket) {
      if (heard.size >= SOCKETS_MAX) return socket.close(4005, "This model is full");
      heard.set(socket, { at: Date.now(), budget: 2000 });
      socket.on("message", (data, isBinary) => receive(socket, data, isBinary));
      socket.on("close", () => leave(socket));
      socket.on("error", () => socket.terminate());
    },
    // Called every half minute. Returns true once nobody has been here for a minute.
    tidy() {
      for (const [socket, { at }] of heard) if (Date.now() - at > QUIET_MS) socket.terminate();
      return heard.size === 0 && !snapshotWork && Date.now() - emptySince > 60_000;
    },
    close() {
      clearInterval(timer);
      for (const socket of heard.keys()) socket.close(1012, "restarting");
      store.close();
    },
  };
}

export const roomExists = (folder, id) => existsSync(modelFile(folder, id));
