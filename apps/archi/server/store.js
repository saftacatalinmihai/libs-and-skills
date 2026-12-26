// One model on disk: a SQLite file. Edits run straight against it with the same apply() the
// browser uses, so the server never holds a whole model in memory, however large it is.
import { DatabaseSync } from "node:sqlite";
import { deflateRawSync, inflateRawSync } from "node:zlib";
import { LINKS, TABLES, compactRecord, withDefaults } from "../public/js/model.js";

const CACHED_RECORDS = 4000;
const PACK_FROM = 2000; // characters; shorter log entries are not worth compressing

const KINDS = TABLES.flatMap((table) => LINKS[table].map((field) => table + "." + field));
const pack = (text) => (text.length < PACK_FROM ? text : deflateRawSync(text, { level: 1 }));
const unpack = (stored) => (typeof stored === "string" ? stored : inflateRawSync(stored).toString());

export function createStore(file, keys) {
  const db = new DatabaseSync(file);
  db.exec(`
    PRAGMA journal_mode = WAL;
    BEGIN;
    CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT NOT NULL) WITHOUT ROWID;
    CREATE TABLE record (tbl INTEGER NOT NULL, id TEXT NOT NULL, json TEXT NOT NULL, PRIMARY KEY (tbl, id)) WITHOUT ROWID;
    CREATE TABLE link (target TEXT NOT NULL, kind INTEGER NOT NULL, id TEXT NOT NULL, PRIMARY KEY (target, kind, id)) WITHOUT ROWID;
    CREATE TABLE txn (version INTEGER PRIMARY KEY, id TEXT NOT NULL UNIQUE, author TEXT NOT NULL, at INTEGER NOT NULL,
                      label TEXT NOT NULL, ops BLOB NOT NULL, inverse BLOB NOT NULL);`);
  const put = db.prepare("INSERT INTO meta VALUES (?, ?)");
  for (const [key, value] of Object.entries({ ...keys, records: "1" })) put.run(key, value);
  db.prepare("INSERT INTO record VALUES (?, 'model', '{\"name\":\"Untitled model\"}')").run(TABLES.indexOf("info"));
  db.exec("COMMIT");
  db.close();
}

export function openStore(file) {
  const db = new DatabaseSync(file);
  // NORMAL: a power cut can lose the last moments of edits but never damages the file.
  db.exec("PRAGMA journal_mode = WAL; PRAGMA synchronous = NORMAL; PRAGMA cache_size = -4096; PRAGMA journal_size_limit = 16000000;");
  const sql = Object.fromEntries(Object.entries({
    get: "SELECT json FROM record WHERE tbl = ? AND id = ?",
    save: "INSERT OR REPLACE INTO record VALUES (?, ?, ?)",
    remove: "DELETE FROM record WHERE tbl = ? AND id = ?",
    linked: "SELECT id FROM link WHERE target = ? AND kind = ?",
    link: "INSERT OR IGNORE INTO link VALUES (?, ?, ?)",
    unlink: "DELETE FROM link WHERE target = ? AND kind = ? AND id = ?",
    setCount: "UPDATE meta SET value = ? WHERE key = 'records'",
    log: "INSERT INTO txn VALUES (?, ?, ?, ?, ?, ?, ?)",
    prune: "DELETE FROM txn WHERE version <= ?",
    since: "SELECT version, id, author, ops FROM txn WHERE version > ? ORDER BY version",
    find: "SELECT version FROM txn WHERE id = ?",
    range: "SELECT COALESCE(MIN(version), 0) AS first, COALESCE(MAX(version), 0) AS last FROM txn",
    recent: "SELECT version, author, at, label, length(inverse) > 0 AS ok FROM txn ORDER BY version DESC LIMIT 1000",
    inverses: "SELECT inverse FROM txn WHERE version > ? ORDER BY version DESC",
  }).map(([name, text]) => [name, db.prepare(text)]));

  const cache = new Map(); // "tbl/id" -> record or null
  const read = (tbl, id) => {
    const key = tbl + "/" + id;
    let record = cache.get(key);
    if (record === undefined) {
      const row = sql.get.get(tbl, id);
      cache.set(key, (record = row ? withDefaults(TABLES[tbl], JSON.parse(row.json)) : null));
    }
    return record;
  };

  // What apply() needs: the tables, put() and linked().
  const model = {
    put(table, id, record) {
      const tbl = TABLES.indexOf(table), before = read(tbl, id);
      for (const field of LINKS[table]) {
        const old = before?.[field] ?? "", now = record?.[field] ?? "", kind = KINDS.indexOf(table + "." + field);
        if (old === now) continue;
        if (old) sql.unlink.run(old, kind, id);
        if (now) sql.link.run(now, kind, id);
      }
      if (record) sql.save.run(tbl, id, JSON.stringify(compactRecord(table, record)));
      else sql.remove.run(tbl, id);
      store.records += (record ? 1 : 0) - (before ? 1 : 0);
      cache.set(tbl + "/" + id, record);
    },
    linked: (table, field, to) => sql.linked.all(to, KINDS.indexOf(table + "." + field)).map((row) => row.id),
  };
  TABLES.forEach((table, tbl) => { model[table] = { get: (id) => read(tbl, id) ?? undefined, has: (id) => read(tbl, id) !== null }; });

  const meta = Object.fromEntries(db.prepare("SELECT key, value FROM meta").all().map((row) => [row.key, row.value]));
  const { first, last } = sql.range.get();
  const store = {
    model, version: last, firstLogged: first, records: Number(meta.records), keys: { edit: meta.edit, view: meta.view },

    // Runs `work` as one SQLite transaction. An exception or a text result undoes it.
    transact(work) {
      const records = store.records;
      let problem = "not finished";
      db.exec("BEGIN IMMEDIATE");
      try { problem = work() ?? ""; }
      finally {
        if (problem) { db.exec("ROLLBACK"); store.records = records; cache.clear(); }
        else { sql.setCount.run(String(store.records)); db.exec("COMMIT"); }
        if (cache.size > CACHED_RECORDS) cache.clear();
      }
      return problem;
    },
    log(version, id, author, label, ops, inverse) { sql.log.run(version, id, author, Date.now(), label, pack(ops), pack(inverse)); },
    prune(version) { sql.prune.run(version); store.firstLogged = sql.range.get().first; },
    *since(version) { for (const row of sql.since.iterate(version)) yield { ...row, ops: unpack(row.ops) }; },
    versionOf: (id) => sql.find.get(id)?.version,
    recent: () => sql.recent.all(),
    inverses: (version) => sql.inverses.all(version).map((row) => unpack(row.inverse)),
    close() { db.close(); },
  };
  return store;
}

// Every record as lines of JSON, [table, id, record, id, record, ...], from a separate
// connection, so edits made meanwhile neither wait nor show. The first value is the header.
export function* snapshotLines(file) {
  const db = new DatabaseSync(file, { readOnly: true });
  try {
    db.exec("PRAGMA cache_size = -2048; BEGIN");
    const { version } = db.prepare("SELECT COALESCE(MAX(version), 0) AS version FROM txn").get();
    const records = Number(db.prepare("SELECT value FROM meta WHERE key = 'records'").get().value);
    yield JSON.stringify({ version, records }) + "\n";
    let table = -1, line = "", count = 0;
    for (const { tbl, id, json } of db.prepare("SELECT tbl, id, json FROM record ORDER BY tbl, id").iterate()) {
      if (tbl !== table || count === 400) {
        if (line) yield line + "]\n";
        line = `["${TABLES[(table = tbl)]}"`;
        count = 0;
      }
      line += `,"${id}",${json}`; // ids have no characters that need escaping, see model.js
      count++;
    }
    if (line) yield line + "]\n";
  } finally { db.close(); }
}
