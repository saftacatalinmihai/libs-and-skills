import test from "node:test";
import assert from "node:assert/strict";
import { apply, createModel } from "../public/js/model.js";
import { exportCsv, exportExchange, exportJson, importFile } from "../public/js/exchange.js";
import { parseXml } from "../public/js/xml.js";

const build = (file) => { const model = createModel(); const { changed } = apply(model, file.ops); assert.equal(changed.size, file.ops.length); return model; };
// Compare models whose ids differ: replace ids by a readable path.
const shape = (model) => {
  const names = new Map();
  for (const [id, e] of model.element) names.set(id, e.type + ":" + e.name);
  for (const [id, r] of model.relation) names.set(id, `${r.type}(${names.get(r.source)}>${names.get(r.target)})`);
  for (const [id, v] of model.view) names.set(id, "view " + v.name);
  for (const [id, n] of model.node) names.set(id, `node ${n.kind} ${names.get(n.element) ?? n.text}`);
  for (const [id, e] of model.edge) names.set(id, "edge " + names.get(e.relation));
  const fix = (r) => Object.fromEntries(Object.entries(r).map(([k, v]) => [k, names.get(v) ?? v]));
  return ["element", "relation", "view", "node", "edge"].map((t) => [...model[t].values()].map((r) => JSON.stringify(fix(r))).sort());
};

const archi = `<?xml version="1.0" encoding="UTF-8"?>
<archimate:model xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" xmlns:archimate="http://www.archimatetool.com/archimate" name="Demo &amp; co" id="m" version="5.0.0">
  <profile name="Robot" id="p1" conceptType="BusinessActor"/>
  <folder name="Business" id="f1" type="business">
    <folder name="Sub" id="f2">
      <element xsi:type="archimate:BusinessActor" name="Clerk" id="a" profiles="p1"><documentation>Line 1
Line 2</documentation><property key="cost" value="5"/></element>
    </folder>
    <element xsi:type="archimate:BusinessProcess" name="Handle" id="b"/>
    <element xsi:type="archimate:ApplicationInteraction" name="Sync" id="i"/>
    <element xsi:type="archimate:Junction" id="j" type="or"/>
    <element xsi:type="archimate:Constraint" name="GDPR" id="c"/>
  </folder>
  <folder name="Relations" id="f3" type="relations">
    <element xsi:type="archimate:AssignmentRelationship" id="r" source="a" target="b"/>
    <element xsi:type="archimate:AssociationRelationship" id="r2" source="c" target="r" directed="true"/>
  </folder>
  <folder name="Views" id="f4" type="diagrams">
    <element xsi:type="archimate:ArchimateDiagramModel" name="V" id="v" viewpoint="layered">
      <child xsi:type="archimate:Group" name="Box" id="g"><bounds x="100" y="50" width="300" height="200"/>
        <child xsi:type="archimate:DiagramObject" id="na" archimateElement="a"><bounds x="10" y="20" width="-1" height="-1"/>
          <sourceConnection xsi:type="archimate:Connection" id="e" source="na" target="nb" archimateRelationship="r"><bendpoint startX="0" startY="100" endX="0" endY="100"/></sourceConnection>
        </child>
      </child>
      <child xsi:type="archimate:DiagramObject" id="nb" archimateElement="b"><bounds x="500" y="70" width="120" height="55"/></child>
      <child xsi:type="archimate:DiagramObject" id="nc" archimateElement="c"><bounds x="500" y="300" width="120" height="55"/>
        <sourceConnection xsi:type="archimate:Connection" id="e2" source="nc" target="e" archimateRelationship="r2"/></child>
      <child xsi:type="archimate:Note" id="nn"><bounds x="0" y="400" width="185" height="80"/><content>Hello</content></child>
    </element>
  </folder>
</archimate:model>`;

test("Archi files: types are upgraded, coordinates become absolute", () => {
  const file = importFile(archi);
  assert.equal(file.name, "Demo & co");
  assert.deepEqual(file.skipped, []);
  const model = build(file);
  const by = (name) => [...model.element.values()].find((e) => e.name === name);
  assert.deepEqual([by("Clerk").specialization, by("Clerk").documentation, by("Clerk").properties], ["Robot", "Line 1\nLine 2", [["cost", "5"]]]);
  assert.equal(by("Handle").type, "Process");
  assert.deepEqual([by("Sync").type, by("Sync").specialization], ["Process", "Application Interaction"]);
  assert.deepEqual([by("GDPR").type, by("GDPR").specialization], ["Requirement", "Constraint"]);
  assert.ok([...model.element.values()].some((e) => e.type === "OrJunction"));
  const clerk = [...model.node.values()].find((n) => model.element.get(n.element)?.name === "Clerk");
  assert.deepEqual([clerk.x, clerk.y, clerk.w, clerk.h], [110, 70, 120, 55]);
  const bend = [...model.edge.values()].find((e) => e.bends.length).bends[0];
  assert.deepEqual(bend, [365, 198]);
});

test("exchange XML and JSON round trips keep everything, including version 4 details", () => {
  const model = build(importFile(archi));
  for (const [id, r] of model.relation) if (r.type === "Assignment") model.relation.set(id, { ...r, sourceMultiplicity: "1", targetMultiplicity: "0..*" });
  for (const [id, e] of model.element) if (e.name === "Clerk") model.element.set(id, { ...e, name: `<Clerk> & "co" ü` });
  assert.deepEqual(shape(build(importFile(exportJson(model)))), shape(model));
  const xml = exportExchange(model);
  assert.match(xml, /xsi:type="ApplicationInteraction"/);
  assert.match(xml, /xsi:type="Constraint"/);
  assert.deepEqual(shape(build(importFile(xml))), shape(model));
});

test("a process beside an application component exports as an application process", () => {
  const model = createModel();
  const blank = { documentation: "", specialization: "", properties: [] };
  apply(model, [
    ["add", "element", "c", { type: "ApplicationComponent", name: "CRM", ...blank }],
    ["add", "element", "p", { type: "Process", name: "Match", ...blank }],
    ["add", "relation", "r", { type: "Assignment", source: "c", target: "p", name: "", ...blank, sourceMultiplicity: "", targetMultiplicity: "", access: "Access", strength: "", directed: false }],
  ]);
  assert.match(exportExchange(model), /xsi:type="ApplicationProcess"/);
});

test("bad files give readable errors", () => {
  assert.throws(() => importFile("<model><a></model>"), /Mismatched closing tag on line 1/);
  assert.throws(() => importFile("<html></html>"), /not an ArchiMate file/);
  assert.throws(() => importFile('<!DOCTYPE x [<!ENTITY a "b">]><model/>'), /not supported/);
  assert.throws(() => importFile('{"a":1}'), /not made by this editor/);
  assert.equal(parseXml("<a>&#x41;&lt;<![CDATA[<b>]]></a>").text, "A<<b>");
});

test("CSV cells cannot start a formula", () => {
  const model = build(importFile(archi));
  for (const [id, e] of model.element) if (e.name === "Clerk") model.element.set(id, { ...e, name: '=HYPERLINK("x")' });
  assert.match(exportCsv(model), /"'=HYPERLINK\(""x""\)"/);
});
