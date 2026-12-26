// The whole server: static files, the small API, and a WebSocket per visitor.
//
//   node server/main.js        settings: PORT, HOST, DATA_DIR, TRUST_PROXY
//
// It speaks plain HTTP and expects a web server in front of it for TLS. See INSTALL.md.
import { createServer } from "node:http";
import { createReadStream, mkdirSync, readFileSync, readdirSync, statfsSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { brotliCompressSync, gzipSync } from "node:zlib";
import { createHash } from "node:crypto";
import { WebSocketServer } from "ws";
import { MESSAGE_MAX, createModelFile, openRoom, roomExists, sweepUnused } from "./room.js";

const PORT = Number(process.env.PORT ?? 8787);
const HOST = process.env.HOST ?? "127.0.0.1";
const DATA = process.env.DATA_DIR ?? fileURLToPath(new URL("../data", import.meta.url));
const TRUST_PROXY = process.env.TRUST_PROXY === "1"; // believe X-Forwarded-For
const CREATE_PER_MINUTE = 20;                        // new models per address
const DISK_RESERVE = 1e9;                            // stop creating models when less is free

mkdirSync(DATA, { recursive: true, mode: 0o700 });

// ---- Static files, read and compressed once at the start ----

const TYPES = { html: "text/html; charset=utf-8", js: "text/javascript; charset=utf-8", css: "text/css; charset=utf-8", svg: "image/svg+xml", wasm: "application/wasm" };
const HEADERS = {
  "content-security-policy": "default-src 'self'; script-src 'self' 'wasm-unsafe-eval'; style-src 'self' 'unsafe-inline'; img-src 'self' data: blob:; connect-src 'self'; object-src 'none'; base-uri 'none'; form-action 'none'; frame-ancestors 'self' https://mihai-safta.dev",
  "referrer-policy": "no-referrer",
  "x-content-type-options": "nosniff",
};
const files = new Map();
const root = fileURLToPath(new URL("../public", import.meta.url));
for (const name of readdirSync(root, { recursive: true })) {
  const type = TYPES[name.match(/\.(\w+)$/)?.[1]];
  if (!type) continue;
  const body = readFileSync(`${root}/${name}`);
  files.set("/" + name.replaceAll("\\", "/"), { type, body, br: brotliCompressSync(body), gzip: gzipSync(body), etag: `"${createHash("sha256").update(body).digest("base64url").slice(0, 20)}"` });
}

function sendFile(request, response, file) {
  const headers = { ...HEADERS, "content-type": file.type, etag: file.etag, "cache-control": "no-cache", vary: "accept-encoding" };
  if (request.headers["if-none-match"]?.includes(file.etag)) return response.writeHead(304, headers).end();
  const accepts = request.headers["accept-encoding"] ?? "";
  const encoding = /\bbr\b/.test(accepts) ? "br" : /\bgzip\b/.test(accepts) ? "gzip" : "";
  const body = encoding ? file[encoding] : file.body;
  if (encoding) headers["content-encoding"] = encoding;
  response.writeHead(200, { ...headers, "content-length": body.length }).end(request.method === "HEAD" ? undefined : body);
}

function sendJson(response, status, value) {
  response.writeHead(status, { ...HEADERS, "content-type": "application/json", "cache-control": "no-store" }).end(JSON.stringify(value));
}

// ---- Rooms ----

const rooms = new Map();
function room(id) {
  let open = rooms.get(id);
  if (!open && roomExists(DATA, id)) rooms.set(id, (open = openRoom(DATA, id)));
  return open;
}
setInterval(() => { for (const [id, open] of rooms) if (open.tidy()) { rooms.delete(id); open.close(); } }, 30_000);
const sweep = () => { try { sweepUnused(DATA, (id) => rooms.has(id)); } catch (error) { console.error("sweep failed", error); } };
setInterval(sweep, 24 * 3600_000);
sweep();

// ---- Requests ----

const created = new Map(); // address -> how many models this minute
setInterval(() => created.clear(), 60_000);
const addressOf = (request) => (TRUST_PROXY && request.headers["x-forwarded-for"]?.split(",").at(-1).trim()) || request.socket.remoteAddress;

async function handle(request, response) {
  const { pathname } = new URL(request.url, "http://localhost");
  const isRead = request.method === "GET" || request.method === "HEAD";
  if (pathname === "/api/health") return sendJson(response, 200, { ok: true });
  if (pathname === "/api/models") {
    if (request.method !== "POST") return sendJson(response, 405, { error: "Use POST" });
    const address = addressOf(request), count = created.get(address) ?? 0;
    if (count >= CREATE_PER_MINUTE) return sendJson(response, 429, { error: "Too many new models from this address. Wait a minute." });
    const disk = statfsSync(DATA);
    if (disk.bavail * disk.bsize < DISK_RESERVE) return sendJson(response, 507, { error: "The server's disk is almost full, so it is not taking new models." });
    created.set(address, count + 1);
    return sendJson(response, 200, createModelFile(DATA));
  }
  const match = pathname.match(/^\/api\/models\/([\w-]{16})\/snapshot$/);
  if (match && isRead) {
    const open = room(match[1]);
    if (!open?.roleOf(request.headers.authorization?.replace(/^Bearer /, ""))) return sendJson(response, 403, { error: "This link does not open the model" });
    const { path } = await open.freshSnapshot();
    response.writeHead(200, { ...HEADERS, "content-type": "application/x-ndjson", "content-encoding": "gzip", "cache-control": "no-store" });
    return createReadStream(path).on("error", () => response.destroy()).pipe(response);
  }
  if (pathname.startsWith("/api/")) return sendJson(response, 404, { error: "Not found" });
  if (!isRead) return sendJson(response, 405, { error: "Use GET" });
  const file = files.get(pathname) ?? (pathname === "/" || pathname.startsWith("/m/") ? files.get("/index.html") : null);
  if (file) return sendFile(request, response, file);
  response.writeHead(404, { ...HEADERS, "content-type": "text/plain" }).end("Not found\n");
}

const server = createServer((request, response) => {
  handle(request, response).catch((error) => {
    console.error(request.method, request.url, error);
    if (response.headersSent) response.destroy(); else sendJson(response, 500, { error: "Something went wrong on the server" });
  });
});

const sockets = new WebSocketServer({ noServer: true, maxPayload: MESSAGE_MAX, perMessageDeflate: false });
server.on("upgrade", (request, socket, head) => {
  socket.on("error", () => socket.destroy());
  const match = request.url.match(/^\/api\/models\/([\w-]{16})\/socket$/);
  if (!match) return socket.end("HTTP/1.1 404 Not Found\r\nconnection: close\r\n\r\n");
  sockets.handleUpgrade(request, socket, head, (ws) => {
    ws.on("error", () => ws.terminate());
    let open = null;
    try { open = room(match[1]); } catch (error) { console.error("could not open", match[1], error); return ws.close(1011, "could not open the model"); }
    if (open) return open.connect(ws);
    ws.send(JSON.stringify({ t: "denied", reason: "missing" }));
    ws.close(4004, "missing");
  });
});

server.listen(PORT, HOST, () => console.log(`Listening on http://${HOST}:${PORT}, models in ${DATA}`));

for (const signal of ["SIGINT", "SIGTERM"]) process.on(signal, () => {
  for (const open of rooms.values()) open.close();
  server.close();
  setTimeout(() => process.exit(0), 300);
});
