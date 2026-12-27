// Starts a server of its own for a test: the build that stops at the first memory error or
// undefined behaviour. Set ARCHI_URL to test a running one instead.
import { spawn } from "node:child_process";
import { existsSync, mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { fileURLToPath } from "node:url";

const root = fileURLToPath(new URL("..", import.meta.url));

export async function startServer(settings = {}) {
  if (process.env.ARCHI_URL) return { url: process.env.ARCHI_URL, stop: async () => {} };
  const program = root + (process.env.ARCHI_SERVER ?? "build/archi-server-checked");
  if (!existsSync(program)) throw new Error(program + " is missing: run make test");
  const folder = settings.DATA_DIR ?? mkdtempSync(tmpdir() + "/archi-test-"), port = 20000 + Math.floor(Math.random() * 30000);
  const child = spawn(program, { cwd: root, env: { ...process.env, PORT: port, DATA_DIR: folder, TRUST_PROXY: "1", ...settings }, stdio: ["ignore", "pipe", "pipe"] });
  let errors = "", ended = null;
  child.stderr.on("data", (text) => (errors += text));
  const exited = new Promise((resolve) => child.on("exit", (code, signal) => resolve((ended = signal ?? code))));
  await new Promise((resolve) => { child.stdout.once("data", resolve); exited.then(resolve); });
  if (ended !== null) throw new Error("the server did not start: " + errors);
  return {
    url: `http://127.0.0.1:${port}`, folder, pid: child.pid,
    alive: () => ended === null,
    // Ends it like systemd does, and fails if it had anything to complain about.
    async stop({ keep = false } = {}) {
      child.kill("SIGTERM");
      const code = await exited;
      if (!keep) rmSync(folder, { recursive: true, force: true });
      if (code !== 0 || errors.includes("ERROR") || errors.includes("runtime error")) throw new Error(`the server ended with ${code}: ${errors.slice(0, 4000)}`);
      return errors;
    },
  };
}

let address = 1;
// Every new model comes "from" another address, so tests don't run into the limit per address.
export const createOn = (url) => fetch(url + "/api/models", { method: "POST", headers: { "x-forwarded-for": "10.0.0." + address++ } }).then((r) => r.json());
