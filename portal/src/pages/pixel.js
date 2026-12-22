// Pixel glyphs on whole cells, Zyper's way (DESIGN.md 10.1): drawn in the
// text's own color, crisp at any size that is a whole number of cells. The
// glyphs are design/pixel/glyphs/, shared with the launcher and the site.
import { raw } from "../http.js";
import { GLYPHS } from "../gen/pixel.js";

const cache = {};
function path(rows) {
  let d = "";
  rows.forEach((r, y) => { for (const m of r.matchAll(/X+/g)) d += `M${m.index} ${y}h${m[0].length}v1h-${m[0].length}z`; });
  return d;
}

// A glyph's cells as one path, for drawing it into another SVG (src/card.js)
export function glyphPath(name) {
  const rows = GLYPHS[name];
  return { d: path(rows), w: rows[0].length, h: rows.length };
}

// px("bug") -> an inline SVG glyph, its size set by CSS (.px)
export function px(name, cls = "") {
  const rows = GLYPHS[name];
  if (!cache[name]) cache[name] = path(rows);
  return raw(`<svg class="px px-${name}${cls ? " " + cls : ""}" viewBox="0 0 ${rows[0].length} ${rows.length}" aria-hidden="true" shape-rendering="crispEdges"><path fill="currentColor" d="${cache[name]}"/></svg>`);
}
