// A small XML reader and writer, enough for ArchiMate files. No DTDs, so no entity attacks.

const ENTITIES = { lt: "<", gt: ">", amp: "&", quot: '"', apos: "'" };
const decode = (text) => text.replace(/&(#x[0-9a-fA-F]+|#\d+|\w+);/g, (all, name) => {
  if (name[0] !== "#") return ENTITIES[name] ?? all;
  const code = name[1] === "x" ? parseInt(name.slice(2), 16) : Number(name.slice(1));
  return code > 0 && code <= 0x10ffff ? String.fromCodePoint(code) : "";
});

// Returns the root node: { name, attrs, children, text }. Names keep only their local part.
export function parseXml(source) {
  const root = { name: "", attrs: {}, children: [], text: "" };
  const stack = [root];
  let at = 0;
  const fail = (why) => { throw new Error(`${why} on line ${source.slice(0, at).split("\n").length}`); };
  const local = (name) => name.slice(name.indexOf(":") + 1);
  const skipTo = (end) => { const stop = source.indexOf(end, at); if (stop < 0) fail("Unfinished markup"); at = stop + end.length; };
  while (at < source.length) {
    const open = source.indexOf("<", at);
    const top = stack.at(-1);
    if (open < 0) { if (source.slice(at).trim()) fail("Text after the end"); break; }
    top.text += decode(source.slice(at, open));
    at = open;
    if (source.startsWith("<!--", at)) { skipTo("-->"); continue; }
    if (source.startsWith("<![CDATA[", at)) { const from = at + 9; skipTo("]]>"); top.text += source.slice(from, at - 3); continue; }
    if (source.startsWith("<?", at)) { skipTo("?>"); continue; }
    if (source.startsWith("<!", at)) fail("Document type declarations are not supported");
    if (source[at + 1] === "/") {
      const stop = source.indexOf(">", at);
      if (stop < 0 || stack.length === 1 || local(source.slice(at + 2, stop).trim()) !== top.name) fail("Mismatched closing tag");
      stack.pop();
      at = stop + 1;
      continue;
    }
    const tag = /<([\w:.\-]+)((?:\s+[\w:.\-]+\s*=\s*(?:"[^"]*"|'[^']*'))*)\s*(\/?)>/y;
    tag.lastIndex = at;
    const match = tag.exec(source);
    if (!match) fail("Malformed tag");
    const node = { name: local(match[1]), attrs: {}, children: [], text: "" };
    for (const [, name, double, single] of match[2].matchAll(/([\w:.\-]+)\s*=\s*(?:"([^"]*)"|'([^']*)')/g)) {
      // xsi:type and a plain type attribute are different things in Archi files.
      node.attrs[name === "xsi:type" ? name : local(name)] = decode(double ?? single);
    }
    top.children.push(node);
    if (!match[3]) stack.push(node);
    at = tag.lastIndex;
    if (stack.length > 500) fail("Nesting too deep");
  }
  if (stack.length !== 1 || root.children.length !== 1) fail("Incomplete document");
  return root.children[0];
}

export const escapeXml = (text) => String(text)
  .replace(/[\u0000-\u0008\u000b\u000c\u000e-\u001f\ufffe\uffff]/g, "")
  .replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[c]);
