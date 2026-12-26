// Checks a running server from outside: page, new model, live connection, and how fast it answers.
// The model it makes stays empty, so the server clears it away by itself.
//   node tools/check-live.mjs https://archi.example.org
const base = (process.argv[2] ?? "http://127.0.0.1:8787").replace(/\/$/, "");
const fail = (text) => { console.error("FAILED: " + text); process.exit(1); };
setTimeout(() => fail("no answer within 20 seconds"), 20_000);

const page = await fetch(base + "/");
if (!page.ok || !page.headers.get("content-security-policy") || !(await page.text()).includes("/js/app.js")) fail(`the page answered ${page.status}, or is not the editor`);
console.log("ok  page");
const wasm = await fetch(base + "/presence.wasm");
if (wasm.headers.get("content-type") !== "application/wasm") fail("presence.wasm has the wrong content type");
console.log("ok  files");
const made = await fetch(base + "/api/models", { method: "POST" });
if (!made.ok) fail(`a new model answered ${made.status}: ${await made.text()}`);
const { id, edit } = await made.json();
console.log("ok  new model");
const snapshot = await fetch(`${base}/api/models/${id}/snapshot`, { headers: { authorization: "Bearer " + edit } });
if (!snapshot.ok || !(await snapshot.text()).startsWith("{")) fail("the snapshot did not arrive. Does the proxy pass the Authorization header on, and leave Content-Encoding alone?");
console.log("ok  snapshot");

const socket = new WebSocket(`${base.replace(/^http/, "ws")}/api/models/${id}/socket`);
socket.onerror = () => fail("the live connection did not open. Does the proxy pass WebSocket upgrades on?");
socket.onclose = (event) => fail(`the live connection closed (${event.code} ${event.reason})`);
socket.onopen = () => socket.send(JSON.stringify({ t: "join", key: edit, since: -1, name: "Check", color: "#336699" }));
const times = [];
let sent = 0;
const ping = () => { sent = performance.now(); socket.send("ping"); };
socket.onmessage = ({ data }) => {
  if (data === "pong") {
    times.push(performance.now() - sent);
    if (times.length < 10) return ping();
    console.log(`ok  live connection, ${times.sort((a, b) => a - b)[5].toFixed(0)} ms there and back`);
    process.exit(0);
  }
  if (typeof data === "string" && JSON.parse(data).t === "ready") ping();
};
