// Cloudflare entry point. Static files come from public/. Each model is one Durable Object,
// a Room, which holds the model in memory, orders everyone's edits and saves them in SQLite.
//
// Access: a model has two random keys. Whoever holds the edit key can edit; the view key can
// only read. Keys live after the # of a link, so they never appear in request logs.
import { DurableObject } from "cloudflare:workers";
import presenceModule from "../public/presence.wasm";
import { LIMITS, TABLES, apply, cleanOps, cleanRecord, compactOps, createModel, modelToOps, recordCount, splitOps } from "../public/js/model.js";

const ROW_MAX = 1_800_000;        // SQLite rows here are limited to 2 MB
const LOG_KEEP = 5000;            // transactions kept for history and reconnects
const RESUME_MAX = 500;           // past this a reconnecting client reloads instead
const SOCKETS_MAX = 100;
const DATABASE_MAX = 500_000_000;
const TICK_MS = 50;               // presence rate, PRESENCE_HZ in presence.c
const PRESENCE_IDLE_MS = 15_000;  // stop ticking after this, so a quiet room can sleep
const EMPTY_MODEL_MS = 48 * 3600 * 1000;

const randomText = (bytes) => {
  const raw = crypto.getRandomValues(new Uint8Array(bytes));
  return btoa(String.fromCharCode(...raw)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
};
const bytesOf = (text) => new TextEncoder().encode(text);
const sameKey = (a, b) => {
  const x = bytesOf(a), y = bytesOf(b);
  return x.length === y.length && crypto.subtle.timingSafeEqual(x, y);
};
const json = (value, status = 200) => Response.json(value, { status, headers: { "cache-control": "no-store" } });

export default {
  async fetch(request, env) {
    const { pathname } = new URL(request.url);
    if (pathname === "/api/health") return json({ ok: true });
    if (pathname === "/api/models") {
      if (request.method !== "POST") return json({ error: "Use POST" }, 405);
      const { success } = await env.CREATE_LIMIT.limit({ key: request.headers.get("cf-connecting-ip") ?? "local" });
      if (!success) return json({ error: "Too many new models from this address. Wait a minute." }, 429);
      const id = randomText(12);
      const keys = await env.ROOMS.get(env.ROOMS.idFromName(id)).create();
      return json({ id, ...keys });
    }
    const match = pathname.match(/^\/api\/models\/([\w-]{16})\/socket$/);
    if (match) {
      if (request.headers.get("upgrade") !== "websocket") return json({ error: "Expected a WebSocket" }, 426);
      return env.ROOMS.get(env.ROOMS.idFromName(match[1])).fetch(request);
    }
    if (pathname.startsWith("/api/")) return json({ error: "Not found" }, 404);
    return env.ASSETS.fetch(request);
  },
};

export class Room extends DurableObject {
  constructor(ctx, env) {
    super(ctx, env);
    this.sql = ctx.storage.sql;
    this.model = null;        // loaded on first use
    this.presence = null;     // WebAssembly exports, created with the first presence packet
    this.timer = null;
    this.lastPresence = 0;
    this.budgets = new WeakMap();
    ctx.setWebSocketAutoResponse(new WebSocketRequestResponsePair("ping", "pong"));
    // Waking from hibernation loses the presence session but keeps the sockets.
    for (const socket of ctx.getWebSockets()) this.send(socket, { t: "presence-reset" });
  }

  // ---- Storage ----

  exists() {
    return this.sql.exec("SELECT 1 FROM sqlite_master WHERE name = 'meta'").toArray().length > 0;
  }

  async create() {
    if (this.exists()) throw new Error("model id already in use");
    const keys = { edit: randomText(18), view: randomText(18) };
    this.sql.exec(`
      CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT NOT NULL);
      CREATE TABLE record (tbl TEXT NOT NULL, id TEXT NOT NULL, json TEXT NOT NULL, PRIMARY KEY (tbl, id)) WITHOUT ROWID;
      CREATE TABLE txn (version INTEGER PRIMARY KEY, id TEXT NOT NULL UNIQUE, author TEXT NOT NULL, at INTEGER NOT NULL,
                        label TEXT NOT NULL, ops TEXT NOT NULL, inverse TEXT NOT NULL);`);
    for (const [key, value] of Object.entries(keys)) this.sql.exec("INSERT INTO meta VALUES (?, ?)", key, value);
    await this.ctx.storage.setAlarm(Date.now() + EMPTY_MODEL_MS);
    return keys;
  }

  // A model nobody ever edited is removed again.
  async alarm() {
    if (!this.exists()) return;
    this.load();
    if (this.version === 0 && this.ctx.getWebSockets().length === 0) await this.ctx.storage.deleteAll();
    else if (this.version === 0) await this.ctx.storage.setAlarm(Date.now() + EMPTY_MODEL_MS);
  }

  load() {
    if (this.model) return;
    this.keys = Object.fromEntries(this.sql.exec("SELECT key, value FROM meta").toArray().map((row) => [row.key, row.value]));
    this.version = this.sql.exec("SELECT COALESCE(MAX(version), 0) AS v FROM txn").one().v;
    const model = createModel();
    for (const row of this.sql.exec("SELECT tbl, id, json FROM record")) {
      const record = TABLES.includes(row.tbl) ? cleanRecord(row.tbl, JSON.parse(row.json)) : null;
      if (record) model[row.tbl].set(row.id, record);
    }
    this.model = model;
  }

  // Apply, number, save and announce one transaction. Returns an error text, or "".
  commit(id, author, label, ops, sender) {
    const { inverse, changed } = apply(this.model, ops);
    if (recordCount(this.model) > LIMITS.records || this.sql.databaseSize > DATABASE_MAX) {
      apply(this.model, inverse);
      return "This model has reached its size limit.";
    }
    const version = this.version + 1;
    const opsText = JSON.stringify(ops);
    const inverseText = JSON.stringify(inverse);
    try {
      this.ctx.storage.transactionSync(() => {
        for (const entry of changed) {
          const slash = entry.indexOf("/");
          const table = entry.slice(0, slash), key = entry.slice(slash + 1);
          const record = this.model[table].get(key);
          if (record) {
            const [[, , , compact]] = compactOps([["add", table, key, record]]);
            this.sql.exec("INSERT OR REPLACE INTO record VALUES (?, ?, ?)", table, key, JSON.stringify(compact));
          } else this.sql.exec("DELETE FROM record WHERE tbl = ? AND id = ?", table, key);
        }
        // An inverse too large for a row is stored empty: history cannot go back past it.
        this.sql.exec("INSERT INTO txn VALUES (?, ?, ?, ?, ?, ?, ?)", version, id, author, Date.now(), label, opsText,
          bytesOf(inverseText).length > ROW_MAX ? "" : inverseText);
        if (version % 100 === 0) this.sql.exec("DELETE FROM txn WHERE version <= ?", version - LOG_KEEP);
      });
    } catch (error) {
      console.error("commit failed", error);
      this.model = null;      // memory may be ahead of the disk, so read it back
      this.load();
      return "The change could not be saved.";
    }
    this.version = version;
    const message = `{"t":"txn","version":${version},"id":${JSON.stringify(id)},"author":${JSON.stringify(author)},"ops":${opsText}}`;
    for (const socket of this.joined()) {
      if (socket === sender) this.send(socket, { t: "ack", id, version });
      else this.sendText(socket, message);
    }
    return "";
  }

  // ---- Sockets ----

  async fetch() {
    if (!this.exists()) {
      const pair = new WebSocketPair();
      pair[1].accept();
      pair[1].send(JSON.stringify({ t: "denied", reason: "missing" }));
      pair[1].close(4004, "missing");
      return new Response(null, { status: 101, webSocket: pair[0] });
    }
    if (this.ctx.getWebSockets().length >= SOCKETS_MAX) return json({ error: "This model is full" }, 503);
    const pair = new WebSocketPair();
    this.ctx.acceptWebSocket(pair[1]);
    return new Response(null, { status: 101, webSocket: pair[0] });
  }

  joined() { return this.ctx.getWebSockets().filter((socket) => socket.deserializeAttachment()); }
  send(socket, message) { this.sendText(socket, JSON.stringify(message)); }
  sendText(socket, text) { try { socket.send(text); } catch { /* closing; webSocketClose cleans up */ } }

  // About 100 messages a second with room for bursts such as an import.
  withinBudget(socket) {
    const now = Date.now();
    const budget = this.budgets.get(socket) ?? { left: 600, at: now };
    budget.left = Math.min(600, budget.left + (now - budget.at) * 0.1) - 1;
    budget.at = now;
    this.budgets.set(socket, budget);
    return budget.left > 0;
  }

  webSocketMessage(socket, data) {
    if (!this.withinBudget(socket)) return socket.close(4008, "too many messages");
    const me = socket.deserializeAttachment();
    if (typeof data !== "string") return me ? this.presenceReceive(me.peer, new Uint8Array(data)) : undefined;
    let message = null;
    if (data.length <= ROW_MAX) { try { message = JSON.parse(data); } catch { /* handled below */ } }
    if (message === null || typeof message !== "object") return socket.close(4000, "bad message");
    if (message.t === "join") return this.join(socket, message);
    if (!me) return socket.close(4001, "join first");
    this.load();
    if (message.t === "me") {
      socket.serializeAttachment({ ...me, ...person(message) });
      return this.announcePeers();
    }
    if (message.t === "log") return this.sendLog(socket);
    if (me.role !== "edit") return this.send(socket, { t: "reject", id: message.id, reason: "This link can only view." });
    if (message.t === "txn") return this.receiveTxn(socket, me, message, data);
    if (message.t === "restore") return this.restore(socket, me, message.version);
  }

  join(socket, message) {
    this.load();
    const key = typeof message.key === "string" ? message.key : "";
    const role = sameKey(key, this.keys.edit) ? "edit" : sameKey(key, this.keys.view) ? "view" : null;
    if (!role) {
      this.send(socket, { t: "denied", reason: "key" });
      return socket.close(4003, "wrong key");
    }
    const peer = crypto.getRandomValues(new Uint32Array(1))[0] || 1;
    socket.serializeAttachment({ peer, role, ...person(message) });
    const since = Number.isInteger(message.since) ? message.since : -1;
    const oldest = this.sql.exec("SELECT COALESCE(MIN(version), 0) AS v FROM txn").one().v;
    const resume = since >= 0 && since <= this.version && since >= oldest - 1 && this.version - since <= RESUME_MAX;
    this.send(socket, {
      t: "welcome", peer, role, resume, version: this.version,
      viewKey: this.keys.view, editKey: role === "edit" ? this.keys.edit : "",
    });
    if (resume) {
      for (const row of this.sql.exec("SELECT version, id, author, ops FROM txn WHERE version > ? ORDER BY version", since)) {
        this.send(socket, { t: "txn", version: row.version, id: row.id, author: row.author, ops: JSON.parse(row.ops) });
      }
    } else {
      for (const ops of splitOps(compactOps(modelToOps(this.model)))) this.send(socket, { t: "load", ops });
    }
    this.send(socket, { t: "ready", version: this.version });
    this.announcePeers();
  }

  receiveTxn(socket, me, message, data) {
    const id = typeof message.id === "string" && /^[\w-]{1,80}$/.test(message.id) ? message.id : null;
    if (!id) return socket.close(4000, "bad transaction");
    const seen = this.sql.exec("SELECT version FROM txn WHERE id = ?", id).toArray();
    if (seen.length > 0) return this.send(socket, { t: "ack", id, version: seen[0].version }); // resent after a reconnect
    const ops = bytesOf(data).length <= ROW_MAX ? cleanOps(message.ops) : null;
    if (!ops) return this.send(socket, { t: "reject", id, reason: "The change was not valid." });
    const label = typeof message.label === "string" ? message.label.slice(0, 120) : "";
    const reason = this.commit(id, me.name, label, ops, socket);
    if (reason) this.send(socket, { t: "reject", id, reason });
  }

  sendLog(socket) {
    const rows = this.sql.exec("SELECT version, author, at, label, inverse != '' AS ok FROM txn ORDER BY version DESC LIMIT 1000").toArray();
    this.send(socket, { t: "log", rows });
  }

  // Go back to an earlier version by applying the inverses as new edits. Nothing is lost:
  // the restore is itself in the history.
  restore(socket, me, version) {
    if (!Number.isInteger(version) || version < 0 || version >= this.version) return;
    const rows = this.sql.exec("SELECT inverse FROM txn WHERE version > ? ORDER BY version DESC", version).toArray();
    if (rows.length !== this.version - version || rows.some((row) => row.inverse === "")) {
      return this.send(socket, { t: "notice", text: "That version is too old to restore." });
    }
    const ops = rows.flatMap((row) => JSON.parse(row.inverse));
    for (const part of splitOps(ops)) {
      const reason = this.commit("restore-" + randomText(9), me.name, "Restored version " + version, part, null);
      if (reason) return this.send(socket, { t: "notice", text: reason });
    }
    this.send(socket, { t: "notice", text: "Version " + version + " restored." });
  }

  webSocketClose(socket) { this.leave(socket); }
  webSocketError(socket) { this.leave(socket); }

  leave(socket) {
    const me = socket.deserializeAttachment();
    try { socket.close(); } catch { /* already closed */ }
    if (!me) return;
    socket.serializeAttachment(null);
    if (this.presence) this.presence.host_drop(me.peer);
    this.announcePeers();
  }

  announcePeers() {
    const joined = this.joined();
    const peers = joined.map((socket) => {
      const { peer, name, color, role } = socket.deserializeAttachment();
      return { peer, name, color, role };
    });
    for (const socket of joined) this.send(socket, { t: "peers", peers });
  }

  // ---- Presence: marshal_stream.h, see presence/presence.c ----

  presenceReceive(peer, bytes) {
    if (!this.presence) {
      const wasm = new WebAssembly.Instance(presenceModule, {}).exports;
      const seed = crypto.getRandomValues(new Uint32Array(2));
      if (!wasm.host_init(seed[0], seed[1])) throw new Error("presence session did not start");
      this.presence = wasm;
      this.packetView = new Uint8Array(wasm.memory.buffer, wasm.packet_buffer(), wasm.packet_capacity());
    }
    if (bytes.length > this.packetView.length) return;
    this.packetView.set(bytes);
    this.presence.host_receive(peer, bytes.length, Date.now() / 1000);
    this.presenceSend();
    this.lastPresence = Date.now();
    this.timer ??= setInterval(() => this.presenceTick(), TICK_MS);
  }

  presenceTick() {
    const now = Date.now();
    if (now - this.lastPresence > PRESENCE_IDLE_MS || this.ctx.getWebSockets().length === 0) {
      clearInterval(this.timer);
      this.timer = null;
      return;
    }
    // Once a second publish even without changes, which keeps acknowledgements recent.
    const force = now - (this.lastForced ?? 0) > 1000;
    if (force) this.lastForced = now;
    if (this.presence.host_tick(now / 1000, force ? 1 : 0)) this.presenceSend();
  }

  presenceSend() {
    const byPeer = new Map(this.joined().map((socket) => [socket.deserializeAttachment().peer, socket]));
    for (let length; (length = this.presence.packet_pop()) > 0;) {
      const socket = byPeer.get(this.presence.packet_to() >>> 0);
      if (socket) { try { socket.send(this.packetView.slice(0, length)); } catch { /* closing */ } }
    }
  }
}

function person(message) {
  const name = typeof message.name === "string" ? message.name.trim().slice(0, 40) : "";
  const color = typeof message.color === "string" && /^#[0-9a-f]{6}$/i.test(message.color) ? message.color : "#5b6b8c";
  return { name: name || "Guest", color };
}
