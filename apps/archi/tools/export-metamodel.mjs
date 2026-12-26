// Writes the names the server has to know from public/js/metamodel.js to server/metamodel.h.
//   node tools/export-metamodel.mjs           write it
//   node tools/export-metamodel.mjs --check   fail if it is out of date
import { readFileSync, writeFileSync } from "node:fs";
import { ACCESS_TYPES, CONCEPTS, RELATIONS, VIEWPOINTS } from "../public/js/metamodel.js";

const file = new URL("../server/metamodel.h", import.meta.url);
const list = (name, values) => `static const char *const ${name}[] = {\n${[...values].map((value) => `    ${JSON.stringify(value)},\n`).join("")}    NULL\n};\n`;
const text = "/* Written by tools/export-metamodel.mjs from public/js/metamodel.js. */\n" +
  list("CONCEPT_NAMES", CONCEPTS.keys()) + list("RELATION_NAMES", RELATIONS.keys()) +
  list("VIEWPOINT_NAMES", VIEWPOINTS.keys()) + list("ACCESS_NAMES", ACCESS_TYPES);
if (process.argv.includes("--check")) {
  if (readFileSync(file, "utf8") !== text) { console.error("server/metamodel.h is out of date: run node tools/export-metamodel.mjs"); process.exit(1); }
} else writeFileSync(file, text);
