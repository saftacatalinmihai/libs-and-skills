// public/js/stats.js with a pretend browser around it: what it loads and what it reports.
import assert from "node:assert/strict";
import { test } from "node:test";

let run = 0;
async function visit(address) {
  const url = new URL(address), loaded = [];
  globalThis.window = globalThis;
  globalThis.location = url;
  globalThis.document = { createElement: () => ({ dataset: {} }), head: { append: (script) => loaded.push(script) } };
  delete globalThis.plausible;
  await import(`../public/js/stats.js?visit=${run++}`);
  return { loaded, reported: (globalThis.plausible?.q ?? []).map((call) => [...call]) };
}

test("a copy of the editor on another address asks nothing of Plausible", async () => {
  for (const address of ["http://localhost:8788/", "https://models.example.org/m/AAAAAAAAAAAAAAAA#key/view", "https://mihai-safta.dev/"]) {
    assert.deepEqual(await visit(address), { loaded: [], reported: [] }, address);
  }
});

test("the public site reports every model as the same page, without its id or key", async () => {
  const start = await visit("https://archi.mihai-safta.dev/?ref=blog");
  assert.equal(start.loaded.length, 1);
  assert.equal(start.loaded[0].src, "https://plausible.io/js/script.manual.js");
  assert.equal(start.loaded[0].dataset.domain, "mihai-safta.dev");
  assert.deepEqual(start.reported, [["pageview", { u: "https://archi.mihai-safta.dev/?ref=blog" }]]);

  const model = await visit("https://archi.mihai-safta.dev/m/IZVmHWsiPXR9jcfr#VhT5RZM3oDswYSvklnc8gWoE/i16hv16c0re4lyf5i");
  assert.deepEqual(model.reported, [["pageview", { u: "https://archi.mihai-safta.dev/m/" }]]);
});
