// The ArchiMate 4 language as data: 42 elements in 7 domains, 2 junctions, 11 relationships.
// Which relationship may join which elements is in relations.js.

export const DOMAINS = {
  motivation:     { label: "Motivation",                 letter: "M", fill: "#D1BADC" },
  strategy:       { label: "Strategy",                   letter: "S", fill: "#F3CF86" },
  common:         { label: "Common",                     letter: "C", fill: "#E5DFD3" },
  business:       { label: "Business",                   letter: "B", fill: "#F4E489" },
  application:    { label: "Application",                letter: "A", fill: "#B0D8E4" },
  technology:     { label: "Technology",                 letter: "T", fill: "#BCDDAE" },
  implementation: { label: "Implementation & Migration", letter: "I", fill: "#F5C4C0" },
  other:          { label: "Junctions",                  letter: "",  fill: "#1d2430" },
};

// shape: "square" for structure, "round" for behaviour, "cut" for motivation.
const define = (domain, shape, rows) =>
  rows.map(([type, label, icon, hint]) => ({ type, label, domain, shape, icon, hint }));

export const ELEMENTS = [
  ...define("motivation", "cut", [
    ["Stakeholder", "Stakeholder", "cylinder", "Someone with an interest in the architecture"],
    ["Driver", "Driver", "driver", "A condition that motivates change"],
    ["Assessment", "Assessment", "lens", "The result of analysing a driver"],
    ["Goal", "Goal", "goal", "A high-level intent or desired end state"],
    ["Outcome", "Outcome", "outcome", "An end result that has been achieved"],
    ["Principle", "Principle", "principle", "A general property that applies to any system in a context"],
    ["Requirement", "Requirement", "requirement", "A need that the architecture must meet"],
    ["Meaning", "Meaning", "cloud", "The knowledge or interpretation of a concept"],
    ["Value", "Value", "ellipse", "The worth or importance of a concept"],
  ]),
  ...define("strategy", "square", [
    ["Resource", "Resource", "resource", "An asset owned or controlled by an individual or organization"],
  ]),
  ...define("strategy", "round", [
    ["Capability", "Capability", "steps", "An ability that an active structure element has"],
    ["ValueStream", "Value Stream", "chevron", "A sequence of activities that creates a result for a customer"],
    ["CourseOfAction", "Course of Action", "course", "An approach for using capabilities and resources to reach a goal"],
  ]),
  ...define("common", "square", [
    ["Role", "Role", "cylinder", "The responsibility for behaviour, played by any active structure"],
    ["Collaboration", "Collaboration", "collaboration", "Active structure elements working together"],
    ["Path", "Path", "path", "A link through which active structures exchange data, energy or material"],
  ]),
  ...define("common", "round", [
    ["Service", "Service", "pill", "Explicitly defined behaviour offered to the environment"],
    ["Process", "Process", "arrow", "A sequence of behaviours that achieves a result"],
    ["Function", "Function", "function", "Behaviour grouped by resources, skills or knowledge"],
    ["Event", "Event", "event", "A state change"],
  ]),
  ...define("common", "square", [
    ["Grouping", "Grouping", "grouping", "Concepts that belong together by some shared characteristic"],
    ["Location", "Location", "pin", "A place where concepts are located"],
  ]),
  ...define("business", "square", [
    ["BusinessActor", "Business Actor", "actor", "A person or organization that performs behaviour"],
    ["BusinessInterface", "Business Interface", "interface", "A channel where a service is made available"],
    ["BusinessObject", "Business Object", "object", "A concept used within the business"],
    ["Product", "Product", "product", "Services and passive structure offered as a whole, with a contract"],
  ]),
  ...define("application", "square", [
    ["ApplicationComponent", "Application Component", "component", "A modular, deployable unit of application functionality"],
    ["ApplicationInterface", "Application Interface", "interface", "A point of access to application services"],
    ["DataObject", "Data Object", "object", "Data structured for automated processing"],
  ]),
  ...define("technology", "square", [
    ["Node", "Node", "box", "A resource that hosts, manipulates or interacts with others"],
    ["Device", "Device", "device", "A physical IT resource"],
    ["SystemSoftware", "System Software", "software", "Software that provides an environment for other software"],
    ["TechnologyInterface", "Technology Interface", "interface", "A point of access to technology services"],
    ["CommunicationNetwork", "Communication Network", "network", "Structures that transmit and route data"],
    ["Equipment", "Equipment", "gears", "Physical machines, tools or instruments"],
    ["Facility", "Facility", "factory", "A physical structure or environment"],
    ["DistributionNetwork", "Distribution Network", "distribution", "A physical network that transports material or energy"],
    ["Artifact", "Artifact", "document", "Data used or produced in software development or operation"],
    ["Material", "Material", "hexagon", "Tangible matter or energy"],
  ]),
  ...define("implementation", "round", [
    ["WorkPackage", "Work Package", "loop", "A series of actions with a result, in limited time"],
  ]),
  ...define("implementation", "square", [
    ["Deliverable", "Deliverable", "wave", "A precisely defined result of a work package"],
    ["Plateau", "Plateau", "plateau", "A relatively stable state of the architecture"],
  ]),
];

export const JUNCTIONS = [
  { type: "AndJunction", label: "And Junction", domain: "other", shape: "junction", icon: "and", hint: "All joined relationships apply together" },
  { type: "OrJunction", label: "Or Junction", domain: "other", shape: "junction", icon: "or", hint: "One or more of the joined relationships apply" },
];

export const CONCEPTS = new Map([...ELEMENTS, ...JUNCTIONS].map((concept) => [concept.type, concept]));
export const isJunction = (type) => type === "AndJunction" || type === "OrJunction";

// key: the letter used in relations.js. verb reads source -> target.
export const RELATIONS = new Map([
  ["Composition",    { key: "c", label: "Composition",    group: "Structural", verb: "is composed of" }],
  ["Aggregation",    { key: "g", label: "Aggregation",    group: "Structural", verb: "aggregates" }],
  ["Assignment",     { key: "i", label: "Assignment",     group: "Structural", verb: "is assigned to" }],
  ["Realization",    { key: "r", label: "Realization",    group: "Structural", verb: "realizes" }],
  ["Serving",        { key: "v", label: "Serving",        group: "Dependency", verb: "serves" }],
  ["Access",         { key: "a", label: "Access",         group: "Dependency", verb: "accesses" }],
  ["Influence",      { key: "n", label: "Influence",      group: "Dependency", verb: "influences" }],
  ["Association",    { key: "o", label: "Association",    group: "Dependency", verb: "is associated with" }],
  ["Triggering",     { key: "t", label: "Triggering",     group: "Dynamic",    verb: "triggers" }],
  ["Flow",           { key: "f", label: "Flow",           group: "Dynamic",    verb: "flows to" }],
  ["Specialization", { key: "s", label: "Specialization", group: "Other",      verb: "is a kind of" }],
]);

export const STRUCTURAL = new Set(["Composition", "Aggregation", "Assignment", "Realization"]);
export const ACCESS_TYPES = ["Access", "Read", "Write", "ReadWrite"];

// "1", "*", "0..1", "2..*". Empty means not stated.
export const MULTIPLICITY = /^(\*|\d{1,6}|\d{1,6}\.\.(\*|\d{1,6}))$/;
export function multiplicityOk(text) {
  if (text === "") return true;
  if (!MULTIPLICITY.test(text)) return false;
  const [low, high] = text.split("..");
  return high === undefined || high === "*" || Number(low) <= Number(high);
}

const domainTypes = (...domains) => ELEMENTS.filter((e) => domains.includes(e.domain)).map((e) => e.type);
const COMMON = domainTypes("common");
const BEHAVIOUR = ["Service", "Process", "Function", "Event"];

// Example viewpoints: a name, and the element types worth offering first. `null` offers all.
// The 3.2 example viewpoints, restated in ArchiMate 4 types. A viewpoint guides; it never blocks.
export const VIEWPOINTS = new Map([
  ["", { label: "No viewpoint", types: null }],
  ["organization", { label: "Organization", types: ["BusinessActor", "Role", "Collaboration", "BusinessInterface", "Location", "Grouping"] }],
  ["business_process_cooperation", { label: "Process Cooperation", types: ["BusinessActor", "BusinessInterface", "BusinessObject", "DataObject", "ApplicationComponent", "ApplicationInterface", ...COMMON] }],
  ["product", { label: "Product", types: [...domainTypes("business"), "ApplicationComponent", "ApplicationInterface", "DataObject", "Artifact", "Material", "Value", ...COMMON] }],
  ["application_cooperation", { label: "Application Cooperation", types: [...domainTypes("application"), ...COMMON] }],
  ["application_usage", { label: "Application Usage", types: [...domainTypes("business", "application"), ...COMMON] }],
  ["implementation_deployment", { label: "Implementation and Deployment", types: [...domainTypes("application", "technology"), ...COMMON] }],
  ["technology", { label: "Technology", types: [...domainTypes("technology"), ...COMMON] }],
  ["technology_usage", { label: "Technology Usage", types: [...domainTypes("application", "technology"), ...COMMON] }],
  ["information_structure", { label: "Information Structure", types: ["BusinessObject", "DataObject", "Artifact", "Meaning", "Grouping"] }],
  ["service_realization", { label: "Service Realization", types: [...domainTypes("business", "application"), ...COMMON] }],
  ["physical", { label: "Physical", types: ["Node", "Device", "Equipment", "Facility", "DistributionNetwork", "CommunicationNetwork", "Material", ...COMMON] }],
  ["layered", { label: "Layered", types: null }],
  ["stakeholder", { label: "Stakeholder", types: ["Stakeholder", "Driver", "Assessment", "Goal", "Outcome", "Grouping"] }],
  ["goal_realization", { label: "Goal Realization", types: ["Goal", "Outcome", "Principle", "Requirement", "Meaning", "Value", "Grouping"] }],
  ["requirements_realization", { label: "Requirements Realization", types: null }],
  ["motivation", { label: "Motivation", types: [...domainTypes("motivation"), "Grouping"] }],
  ["strategy", { label: "Strategy", types: [...domainTypes("strategy"), "Outcome", "Grouping"] }],
  ["capability_map", { label: "Capability Map", types: ["Capability", "Outcome", "Resource", "Grouping"] }],
  ["value_stream", { label: "Value Stream", types: ["ValueStream", "Capability", "Outcome", "Stakeholder", "Value", "Grouping"] }],
  ["outcome_realization", { label: "Outcome Realization", types: [...domainTypes("strategy"), "Outcome", "Value", "Meaning", "Grouping"] }],
  ["resource_map", { label: "Resource Map", types: ["Resource", "Capability", "WorkPackage", "Grouping"] }],
  ["project", { label: "Project", types: [...domainTypes("implementation"), "Goal", "BusinessActor", "Role", "Event", "Grouping"] }],
  ["migration", { label: "Migration", types: ["Plateau", "Assessment", "Grouping"] }],
  ["implementation_migration", { label: "Implementation and Migration", types: [...domainTypes("implementation"), "Requirement", "Assessment", "Goal", "BusinessActor", "Role", "Location", "Event", "Grouping"] }],
]);
