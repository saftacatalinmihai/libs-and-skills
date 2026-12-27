// The example model: a city bike-sharing service, touching every ArchiMate 4 domain.
import { blankEdge, blankElement, blankRelation, defaultSize } from "./commands.js";
import { newId } from "./model.js";

export function sampleOps() {
  const ops = [["set", "info", "model", { name: "City bike sharing", documentation: "An example model. Change anything: it is your own copy." }]];
  const element = {}, relation = [];
  const add = (key, type, name, documentation = "", extra = {}) => { element[key] = newId(); ops.push(["add", "element", element[key], { ...blankElement(type, name), documentation, ...extra }]); };
  const relate = (type, a, b, extra = {}) => { const id = newId(); relation.push([id, a, b]); ops.push(["add", "relation", id, { ...blankRelation(type, element[a], element[b]), ...extra }]); };
  const sizes = {};
  const view = (name, viewpoint, documentation, placed, notes = []) => {
    const id = newId(), nodes = {};
    let z = 0;
    ops.push(["add", "view", id, { name, documentation, viewpoint, properties: [] }]);
    const figure = (key, record) => { nodes[key] = newId(); ops.push(["add", "node", nodes[key], { view: id, kind: "element", element: "", parent: "", z: z++, text: "", fill: "", line: "", ink: "", fontSize: 12, figure: "box", ...record }]); };
    for (const [key, x, y, w, h, parent] of placed) {
      const [dw, dh] = sizes[key] ?? defaultSize("Process");
      figure(key, { element: element[key], x, y, w: w ?? dw, h: h ?? dh, parent: parent ? nodes[parent] : "" });
    }
    notes.forEach(([text, x, y, w, h], i) => figure("note" + i, { kind: "note", text, x, y, w, h }));
    for (const [rid, a, b] of relation) if (nodes[a] && nodes[b]) ops.push(["add", "edge", newId(), blankEdge(id, rid, nodes[a], nodes[b])]);
  };

  add("rider", "BusinessActor", "Rider", "Anyone who rents a bike.");
  add("operator", "BusinessActor", "Bike operator");
  add("crew", "Role", "Rebalancing crew", "Moves bikes from full docks to empty ones. The role can be played by people or by a machine.");
  add("rental", "Service", "Bike rental");
  add("availability", "Service", "Bike availability");
  add("rent", "Process", "Rent a bike");
  add("unlock", "Process", "Unlock bike");
  add("ride", "Process", "Track ride");
  add("settle", "Process", "Settle payment");
  add("rebalance", "Process", "Rebalance docks");
  add("returned", "Event", "Bike returned");
  add("contract", "BusinessObject", "Rental agreement", "", { specialization: "Contract" });
  add("app", "ApplicationComponent", "Rider app");
  add("platform", "ApplicationComponent", "Fleet platform");
  add("payment", "ApplicationComponent", "Payment gateway");
  add("rideData", "DataObject", "Ride record");
  add("cloud", "Node", "Cloud platform");
  add("dock", "Device", "Docking station");
  add("bike", "Equipment", "Bike");
  add("mobile", "CommunicationNetwork", "Mobile network");
  relate("Serving", "rental", "rider");
  relate("Realization", "rent", "rental");
  relate("Composition", "rent", "unlock"); relate("Composition", "rent", "ride"); relate("Composition", "rent", "settle");
  relate("Triggering", "unlock", "ride"); relate("Triggering", "ride", "settle");
  relate("Triggering", "returned", "rebalance");
  relate("Assignment", "crew", "rebalance"); relate("Assignment", "operator", "crew");
  relate("Access", "settle", "contract", { access: "Read" });
  relate("Realization", "platform", "availability"); relate("Serving", "availability", "rebalance");
  relate("Serving", "app", "unlock"); relate("Serving", "payment", "settle"); relate("Serving", "platform", "ride");
  relate("Flow", "platform", "payment", { name: "ride cost" });
  relate("Access", "platform", "rideData", { access: "ReadWrite" });
  relate("Serving", "cloud", "platform"); relate("Serving", "mobile", "dock");
  relate("Association", "dock", "bike", { sourceMultiplicity: "0..1", targetMultiplicity: "0..*" });
  relate("Association", "cloud", "mobile");
  view("Rental overview", "layered", "From the rider down to the docks.", [
    ["rider", 260, 20], ["rental", 260, 130],
    ["rent", 40, 240, 580, 120], ["unlock", 60, 280, null, null, "rent"], ["ride", 260, 280, null, null, "rent"], ["settle", 460, 280, null, null, "rent"],
    ["contract", 680, 280], ["returned", 880, 180], ["rebalance", 880, 280], ["crew", 1080, 280], ["operator", 1080, 180],
    ["app", 60, 440], ["platform", 260, 440], ["payment", 460, 440], ["availability", 880, 440], ["rideData", 60, 550],
    ["cloud", 260, 660], ["mobile", 460, 660], ["dock", 660, 660], ["bike", 880, 660],
  ], [["Try it: drag a figure, then pull a line from one of the blue dots of a selected figure.", 1080, 440, 160, 90]]);

  add("city", "Stakeholder", "City council");
  add("congestion", "Driver", "Traffic congestion");
  add("finding", "Assessment", "Short car trips dominate the centre");
  add("fewer", "Goal", "Fewer car trips");
  add("share", "Outcome", "1 in 10 short trips by bike");
  add("open", "Principle", "Open to every resident");
  add("near", "Requirement", "A dock within 300 m");
  add("privacy", "Requirement", "Delete ride data after 90 days", "", { specialization: "Constraint" });
  add("mobility", "Capability", "Shared mobility");
  add("expand", "CourseOfAction", "Expand the dock network");
  add("fleet", "Resource", "Bike fleet");
  relate("Association", "city", "congestion"); relate("Association", "congestion", "finding");
  relate("Influence", "finding", "fewer", { strength: "+" });
  relate("Realization", "share", "fewer"); relate("Realization", "near", "share"); relate("Realization", "near", "open");
  relate("Influence", "privacy", "open", { strength: "+" });
  relate("Realization", "mobility", "share"); relate("Realization", "expand", "near"); relate("Assignment", "fleet", "mobility");
  relate("Serving", "mobility", "expand");
  view("Why we do it", "motivation", "Goals and the strategy that serves them.", [
    ["city", 40, 40], ["congestion", 260, 40], ["finding", 480, 40, 160], ["fewer", 720, 40], ["share", 720, 170], ["open", 480, 170, 160], ["privacy", 260, 170, 150],
    ["near", 480, 300, 160], ["mobility", 720, 420], ["expand", 480, 420, 160], ["fleet", 940, 420],
  ]);

  add("now", "Plateau", "12 docks");
  add("next", "Plateau", "80 docks");
  add("gap", "Assessment", "68 docks short", "", { specialization: "Gap" });
  add("build", "WorkPackage", "Build docks");
  add("integrate", "WorkPackage", "Connect payments");
  add("network", "Deliverable", "Dock network");
  relate("Triggering", "now", "next"); relate("Association", "gap", "now"); relate("Association", "gap", "next");
  relate("Triggering", "build", "integrate"); relate("Realization", "build", "network"); relate("Realization", "network", "next");
  view("Roadmap", "implementation_migration", "How the network grows.", [
    ["now", 40, 40], ["next", 520, 40], ["gap", 280, 150], ["network", 520, 270], ["build", 520, 400], ["integrate", 760, 400],
  ]);
  return ops;
}
