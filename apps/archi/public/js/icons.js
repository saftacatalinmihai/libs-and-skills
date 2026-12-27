// The notation and tool icons as inline SVG, for panels and menus.
import { CONCEPTS, DOMAINS, RELATIONS } from "./metamodel.js";
import { ICONS, INK, LINE_STYLE } from "./scene.js";
import { el } from "./dom.js";

const svg = (size, box, ...children) => el("svg", { width: size[0], height: size[1], viewBox: box, "aria-hidden": "true", fill: "none", "stroke-linecap": "round", "stroke-linejoin": "round" }, children);
const path = (d, props) => el("path", { d, ...props });

const UI = {
  plus: "M8 3V13M3 8H13", undo: "M6 3L2.5 6.5L6 10M2.5 6.5H10A3.5 3.5 0 0 1 10 13.5H7", redo: "M10 3L13.5 6.5L10 10M13.5 6.5H6A3.5 3.5 0 0 0 6 13.5H9",
  fit: "M2 6V2H6M10 2H14V6M14 10V14H10M6 14H2V10", arrange: "M6 2H10V5.5H6ZM1.5 10.5H5.5V14H1.5ZM10.5 10.5H14.5V14H10.5ZM8 5.5V8M3.5 10.5V8H12.5V10.5",
  share: "M10 5.5L6 7.5M6 8.8L10 10.8M12 6A2 2 0 1 0 12 2A2 2 0 1 0 12 6ZM4 10.2A2 2 0 1 0 4 6.2A2 2 0 1 0 4 10.2ZM12 14A2 2 0 1 0 12 10A2 2 0 1 0 12 14Z",
  file: "M3.5 1.5H9.5L12.5 4.5V14.5H3.5ZM9.5 1.5V4.5H12.5", view: "M1.5 3H14.5V13H1.5ZM4 6H7.5V8.5H4ZM9.5 8.5H12V10.8H9.5Z", more: "M3 8H3.01M8 8H8.01M13 8H13.01",
  note: "M2.5 2.5H13.5V10L10 13.5H2.5ZM5 6H11M5 9H8.5", group: "M2 5H8V2.5H2V13.5H14V5H8", select: "M3 2L12.5 7.5L8.4 8.6L6.6 12.8Z", help: "M6 6A2 2 0 1 1 8.6 7.9Q8 8.2 8 9.4M8 12H8.01",
  rename: "M2.5 13.5L3.3 10.3L11 2.6L13.4 5L5.7 12.7ZM9.5 4.1L11.9 6.5", copy: "M5.5 5.5H13.5V13.5H5.5ZM10.5 5.5V2.5H2.5V10.5H5.5", sliders: "M2 4.5H8M12 4.5H14M2 11.5H4M8 11.5H14M10 2.7V6.3M6 9.7V13.3",
  panel: "M1.5 2.5H14.5V13.5H1.5ZM6 2.5V13.5", trash: "M3 4.5H13M6 4.5V2.5H10V4.5M4.5 4.5L5 13.5H11L11.5 4.5", search: "M7 11.5A4.5 4.5 0 1 0 7 2.5A4.5 4.5 0 1 0 7 11.5ZM10.5 10.5L14 14", home: "M2 7.5L8 2.5L14 7.5M3.8 6.2V13.5H12.2V6.2",
};

export const iconSvg = {
  element(type, size = 18) {
    const { icon, domain } = CONCEPTS.get(type), fill = DOMAINS[domain].fill;
    return svg([size, size], "0 0 16 16", ICONS[icon].map(([d, mode]) =>
      path(d, { fill: mode === "p" ? (domain === "other" ? "#fff" : fill) : mode === "k" ? "currentColor" : null, stroke: "currentColor", "stroke-width": mode === "b" ? 2 : 1.1, "stroke-dasharray": mode === "d" ? "2 1.5" : null })));
  },
  relation(type, width = 34) {
    const { start = "", end = "", dash = null } = type === "Access" ? { ...LINE_STYLE.Access, end: "open" } : LINE_STYLE[type];
    const ink = { stroke: "currentColor", "stroke-width": 1.2 }, solid = { ...ink, fill: "currentColor" }, hollow = { ...ink, fill: "var(--panel)" };
    const heads = {
      diamond: ["M1 7L7 3.5L13 7L7 10.5Z", solid], "diamond-open": ["M1 7L7 3.5L13 7L7 10.5Z", hollow], dot: ["M1 7A2.4 2.4 0 1 1 5.8 7A2.4 2.4 0 1 1 1 7Z", solid],
      triangle: ["M33 7L24 2.5V11.5Z", hollow], solid: ["M33 7L26 3.8V10.2Z", solid], open: ["M27 3L33 7L27 11", ink],
    };
    return svg([width, 14], "0 0 34 14", path("M1.5 7H32.5", { ...ink, "stroke-dasharray": dash?.join(" ") }), start && path(...heads[start]), end && path(...heads[end]));
  },
  ui: (name, size = 16) => svg([size, size], "0 0 16 16", path(UI[name], { stroke: "currentColor", "stroke-width": name === "more" ? 2.4 : 1.4 })),
};
export const relationLabel = (type) => RELATIONS.get(type).label;
export { INK };
