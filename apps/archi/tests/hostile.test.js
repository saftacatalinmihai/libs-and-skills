// Broken and hostile traffic. The server under test stops at the first memory error, so
// surviving this and still answering is the check.
import test from "node:test";
import assert from "node:assert/strict";
import { connect } from "node:net";
import { randomBytes } from "node:crypto";
import { createOn, startServer } from "./server.js";

const server = await startServer(), port = Number(new URL(server.url).port);
test.after(() => server.stop());
const healthy = async () => assert.deepEqual(await fetch(server.url + "/api/health").then((r) => r.json()), { ok: true });

// Sends pieces, one packet each, and collects what comes back until the server closes or falls silent.
const talk = (pieces, wait = 60) => new Promise((resolve) => {
  const socket = connect(port, "127.0.0.1"), heard = [];
  let timer = 0;
  const done = () => { clearTimeout(timer); socket.destroy(); resolve(Buffer.concat(heard)); };
  socket.on("data", (data) => { heard.push(data); clearTimeout(timer); timer = setTimeout(done, wait); });
  socket.on("error", done);
  socket.on("close", done);
  (async () => { for (const piece of pieces) { if (socket.destroyed) break; socket.write(piece); await new Promise((r) => setTimeout(r, pieces.length > 5 ? 0 : 5)); } timer = setTimeout(done, wait); })();
});

const upgrade = (id) => `GET /api/models/${id}/socket HTTP/1.1\r\nhost: x\r\nupgrade: websocket\r\nconnection: Upgrade\r\nsec-websocket-version: 13\r\nsec-websocket-key: dGhlIHNhbXBsZSBub25jZQ==\r\n\r\n`;
const frame = (opcode, payload, { last = true, mask = randomBytes(4), length = payload.length } = {}) => {
  const data = Buffer.from(payload), head = length < 126 ? [length | 128] : length < 65536 ? [254, length >> 8, length & 255] : [255, 0, 0, 0, 0, (length >>> 24) & 255, (length >> 16) & 255, (length >> 8) & 255, length & 255];
  for (let i = 0; i < data.length; i++) data[i] ^= mask[i & 3];
  return Buffer.concat([Buffer.from([(last ? 128 : 0) | opcode, ...head]), mask, data]);
};
const closeCode = (bytes) => { for (let i = bytes.length - 4; i >= 0; i--) if (bytes[i] === 0x88) return bytes.readUInt16BE(i + 2); return 0; };

test("requests: pieces, pipelines, nonsense", async () => {
  const text = (bytes) => bytes.toString("latin1");
  assert.match(text(await talk([..."GET /api/health HTTP/1.1\r\nhost: x\r\n\r\n"])), /200 OK[^]*\{"ok":true\}/);
  assert.equal(text(await talk(["GET /api/health HTTP/1.1\r\n\r\nHEAD / HTTP/1.1\r\n\r\nGET /nope HTTP/1.1\r\n\r\n"])).match(/HTTP\/1\.1 (\d+)/g).join(), "HTTP/1.1 200,HTTP/1.1 200,HTTP/1.1 404");
  assert.equal(text(await talk(["POST /nope HTTP/1.1\r\ncontent-length: 40\r\n\r\n", "x".repeat(40), "GET /api/health HTTP/1.1\r\nconnection: close\r\n\r\n"])).match(/HTTP\/1\.1 (\d+)/g).join(), "HTTP/1.1 405,HTTP/1.1 200");
  for (const bad of ["\r\n\r\n", "GET\r\n\r\n", "GET / HTTP/2.0\r\n\r\n", "GET / HTTP/1.1\r\n folded: x\r\n\r\n", "POST / HTTP/1.1\r\ntransfer-encoding: chunked\r\n\r\n", "GET / HTTP/1.1\r\ncontent-length: -1\r\n\r\n", "GET / HTTP/1.1\r\nx: " + "y".repeat(17000), "\u0000".repeat(20000)])
    assert.match(text(await talk([bad])), /^HTTP\/1\.1 400/, JSON.stringify(bad.slice(0, 60)));
  for (const path of ["/../server/main.c", "/%2e%2e/etc/passwd", "/js/../../Makefile", "/js", "/.gitignore"]) assert.match(text(await talk([`GET ${path} HTTP/1.1\r\n\r\n`])), /^HTTP\/1\.1 404/, path);
  assert.match(text(await talk(["GET /api/models/AAAAAAAAAAAAAAAA/snapshot HTTP/1.1\r\n\r\n"])), /^HTTP\/1\.1 403/);
  await Promise.all(Array.from({ length: 400 }, () => talk([randomBytes(1 + Math.random() * 600), randomBytes(50)], 20)));
  await healthy();
});

test("an unchanged file is not sent twice", async () => {
  const first = await fetch(server.url + "/js/app.js"), tag = first.headers.get("etag");
  assert.equal(first.headers.get("content-encoding"), "gzip");
  assert.match(await first.text(), /createSync/);
  assert.equal((await fetch(server.url + "/js/app.js", { headers: { "if-none-match": tag } })).status, 304);
  assert.match((await fetch(server.url + "/m/x")).headers.get("content-security-policy"), /default-src 'self'/);
});

test("the page may load Plausible's script and report to it, and nothing else from outside", async () => {
  const page = await fetch(server.url + "/m/x"), policy = page.headers.get("content-security-policy");
  assert.match(policy, /script-src 'self' 'wasm-unsafe-eval' https:\/\/plausible\.io;/);
  assert.match(policy, /connect-src 'self' https:\/\/plausible\.io;/);
  assert.deepEqual(policy.match(/https?:\/\/[^\s;]+/g), ["https://plausible.io", "https://plausible.io", "https://mihai-safta.dev"]);
  assert.match(await page.text(), /src="\/v\/[0-9a-f]{16}\/js\/stats\.js"/);
});

test("the page names its files by version, so that no cache can hand out old ones", async () => {
  const page = await (await fetch(server.url + "/m/x")).text(), [, script] = page.match(/src="(\/v\/[0-9a-f]{16}\/js\/app\.js)"/);
  assert.doesNotMatch(page, /\/v\/0{16}\//);
  assert.equal(await (await fetch(server.url + script)).text(), await (await fetch(server.url + "/js/app.js")).text());
  for (const path of ["/v/", "/v/0123456789abcdef", "/v/0123456789abcdef/", "/v/0123456789abcdef/nope.js", "/v/x/js/app.js"]) assert.equal((await fetch(server.url + path)).status, 404, path);
});

test("frames: rules of the protocol", async () => {
  const { id, edit, view } = await createOn(server.url), hello = upgrade(id);
  const join = (key = edit) => frame(1, JSON.stringify({ t: "join", key, since: -1 }));
  assert.match((await talk([hello])).toString(), /s3pPLMBiTxaQ9kYGzzhZRbK\+xOo=/);
  const told = await talk([hello, join().subarray(0, 9), join().subarray(9)].slice(0, 1).concat([join()]));
  assert.match(told.toString("latin1"), /"welcome"[^]*"ready"/);
  const whole = Buffer.concat([Buffer.from(hello), join(), frame(9, "ping!"), frame(1, "pi", { last: false }), frame(9, "x"), frame(0, "ng"), frame(8, "")]);
  for (const pieces of [[whole], [...whole].map((byte) => Buffer.from([byte]))]) {
    const answer = (await talk(pieces, 200)).toString("latin1");
    assert.match(answer, /"ready"[^]*\x8a\x05ping![^]*\x8a\x01x[^]*\x81\x04pong[^]*\x88/);
  }
  const expect = async (code, ...frames) => assert.equal(closeCode(await talk([hello, ...frames])), code);
  await expect(1002, Buffer.from([0x81, 0x01, 0x41]));                    // not masked
  await expect(1002, frame(0, "x"));                                      // continues nothing
  await expect(1002, frame(3, "x"));
  await expect(1002, frame(9, "x", { last: false }));
  await expect(1009, join(view), frame(1, "x".repeat(5000)));             // viewers send little
  await expect(1009, join(), frame(1, "", { length: 2 ** 31 }));
  await expect(4000, frame(1, "{"));
  await expect(4000, frame(1, Buffer.from([0xff, 0xfe])));
  await expect(4001, frame(1, '{"t":"log"}'));
  await expect(4003, join("nope"));
  await expect(4000, join(), frame(2, "abc"));
  await expect(4008, join(), Buffer.concat(Array.from({ length: 2300 }, () => frame(1, "ping"))));
  await healthy();
});

test("random messages of every kind", async () => {
  const { id, edit } = await createOn(server.url), hello = upgrade(id);
  const pieces = ['{"t":', '"txn"', '"join"', '"restore"', '"version":', "1e999", "-1", ',"ops":[[', '"add","element"', "]]", "}", '"id":"a"', "[", "[[[[[[", '"\\ud800"', '"\\u00', "null", "\u0000", ",", ":", edit, '"loaded"', '"me","name":', '"log"'];
  const nonsense = () => Array.from({ length: Math.random() * 12 }, () => pieces[Math.floor(Math.random() * pieces.length)]).join("");
  await Promise.all(Array.from({ length: 300 }, async (_, i) => {
    const frames = [Buffer.from(hello)];
    if (i % 3) frames.push(frame(1, JSON.stringify({ t: "join", key: edit, since: i % 7 - 1, name: "x".repeat(i), color: i % 2 ? "#abcdef" : nonsense() })));
    for (let n = 0; n < 6; n++) frames.push(i % 2 ? frame(2, Buffer.concat([Buffer.from([3]), randomBytes(Math.random() * 130)])) : frame(1, i % 5 ? nonsense() : JSON.stringify({ t: ["txn", "restore", "loaded", "me", "log"][n % 5], id: "x" + i, version: n * 1e9 * (Math.random() - 0.5), ops: JSON.parse("[".repeat(i % 60) + "]".repeat(i % 60) || "0") })));
    await talk([Buffer.concat(frames)], 20);
  }));
  await healthy();
});

test("edits survive a restart, and a backup is a whole model", { skip: Boolean(process.env.ARCHI_URL) }, async () => {
  const { spawnSync } = await import("node:child_process"), { rmSync } = await import("node:fs");
  const first = await startServer(), made = await createOn(first.url);
  const say = (base, message) => new Promise((resolve) => {
    const socket = new WebSocket(base.replace("http", "ws") + `/api/models/${made.id}/socket`), heard = [];
    socket.onopen = () => socket.send(JSON.stringify({ t: "join", key: made.edit, since: -1 }));
    socket.onclose = (event) => { heard.push(event.code); resolve(heard); };
    socket.onmessage = ({ data }) => { heard.push(data); if (data.includes('"ready"')) message ? socket.send(message) : socket.close(1000); if (data.includes('"ack"')) resolve(heard); };
  });
  await say(first.url, '{"t":"txn","id":"one","ops":[["add","element","e",{"type":"Goal","name":"Kept"}]]}');
  const copy = first.folder + "-copy", run = () => spawnSync("build/archi-server-checked", ["backup", first.folder, copy], { encoding: "utf8", cwd: new URL("..", import.meta.url) }).stdout;
  assert.match(run(), /^1 of 1 models copied/);
  await first.stop({ keep: true });
  for (const folder of [first.folder, copy]) {
    const next = await startServer({ DATA_DIR: folder });
    assert.match((await say(next.url)).join(), /"name":"Kept"/);
    await next.stop();
  }
  rmSync(copy, { recursive: true, force: true });
});
