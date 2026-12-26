// Copies every model that changed since the last run, while the server keeps running.
//   node tools/backup.mjs <data folder> <backup folder>
import { DatabaseSync } from "node:sqlite";
import { existsSync, mkdirSync, readdirSync, renameSync, rmSync, statSync, utimesSync } from "node:fs";

const [from, to] = process.argv.slice(2);
if (!from || !to) { console.error("Usage: node tools/backup.mjs <data folder> <backup folder>"); process.exit(2); }
mkdirSync(to, { recursive: true, mode: 0o700 });

const changedAt = (path) => Math.max(...[path, path + "-wal"].filter(existsSync).map((file) => statSync(file).mtimeMs));
let copied = 0, failed = 0;
const models = readdirSync(from).filter((name) => name.endsWith(".db"));
for (const name of models) {
  const source = `${from}/${name}`, target = `${to}/${name}`, partial = target + ".partial";
  try {
    const changed = changedAt(source);
    if (existsSync(target) && statSync(target).mtimeMs >= Math.floor(changed)) continue;
    rmSync(partial, { force: true });
    const db = new DatabaseSync(source);
    try { db.exec("PRAGMA busy_timeout = 5000"); db.prepare("VACUUM INTO ?").run(partial); } finally { db.close(); }
    renameSync(partial, target);
    utimesSync(target, new Date(), new Date(Math.ceil(changed))); // remembers which state this is
    copied++;
  } catch (error) { failed++; console.error(name, error.message); }
}
console.log(`${copied} of ${models.length} models copied, ${models.length - copied - failed} unchanged, ${failed} failed`);
process.exit(failed ? 1 : 0);
