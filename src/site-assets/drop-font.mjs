// One-off: builds drop.otf, the two-glyph font of the nav's ink drop (U+E000
// full, U+E001 empty). The drop is text, not an SVG, because the living ink
// (field-gpu.js) can only stencil text. Not part of the build and the only
// thing here with a dependency: run it from a directory that has opentype.js
// (`bun add opentype.js`), as `bun drop-font.mjs <out.otf>`.
import opentype from "opentype.js";
import { writeFileSync } from "node:fs";

// The drop in a 24-unit box, y down: tip (12, 2.6), a half circle of radius 6.8 around (12, 15.2).
const K = 0.5523 * 6.8;
const DROP = [
  [[12, 2.6], [5.2, 10.4], [5.2, 15.2]],
  [[5.2, 15.2 + K], [12 - K, 22], [12, 22]],
  [[12 + K, 22], [18.8, 15.2 + K], [18.8, 15.2]],
  [[18.8, 10.4], [12, 2.6], [12, 2.6]],
];
const S = 1000 / 24, X0 = 4.8; // glyph box: x 4.8..19.2 → advance 600
const pt = ([x, y], k) => [((12 + (x - 12) * k) - X0) * S, 800 - (15.2 + (y - 15.2) * k) * S];
// One contour, scaled by k around the circle's centre; `back` runs it the other way (a hole).
function contour(path, k, back) {
  const start = pt([12, 2.6], k);
  path.moveTo(...start);
  const segs = back ? [...DROP].reverse().map(([a, b, c], i, all) => [b, a, (all[i + 1] ?? [, , [12, 2.6]])[2]]) : DROP;
  for (const [a, b, c] of segs) path.curveTo(...pt(a, k), ...pt(b, k), ...pt(c, k));
  path.close();
}
const full = new opentype.Path(); contour(full, 1, false);
const empty = new opentype.Path(); contour(empty, 1, false); contour(empty, 0.74, true);
const glyph = (name, unicode, path) => new opentype.Glyph({ name, unicode, advanceWidth: 600, path });
const font = new opentype.Font({
  familyName: "bugs-drop", styleName: "Regular", unitsPerEm: 1000, ascender: 800, descender: -200,
  glyphs: [glyph(".notdef", 0, new opentype.Path()), glyph("drop-full", 0xe000, full), glyph("drop-empty", 0xe001, empty)],
});
writeFileSync(process.argv[2] ?? "drop.otf", Buffer.from(font.toArrayBuffer()));
