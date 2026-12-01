#!/usr/bin/env node
// TeX -> standalone SVG via MathJax 3 (no browser; plan D2 runtime-as-tool).
// Usage: node tex2svg.mjs [--display] [--out FILE] "tex source"
//        echo 'tex' | node tex2svg.mjs --display
// Exit 0 + SVG on stdout (or file); exit 1 + stderr on error (app then keeps
// the raw source — the documented degradation path).
import { mathjax } from "mathjax-full/js/mathjax.js";
import { TeX } from "mathjax-full/js/input/tex.js";
import { SVG } from "mathjax-full/js/output/svg.js";
import { liteAdaptor } from "mathjax-full/js/adaptors/liteAdaptor.js";
import { RegisterHTMLHandler } from "mathjax-full/js/handlers/html.js";
import fs from "node:fs";

// Curated package set. The full AllPackages list includes mhchem/verb/
// unicode/mhchem which HANG (never resolve, ~20s+) on some malformed inputs
// in the headless lite adaptor; these parse/abort promptly (measured
// 2026-11-30). `ams` gives \text/\mathbb/...; a11y not needed for raster.
const SAFE_PACKAGES = [
  "base", "action", "ams", "boldsymbol", "braket", "cancel", "cases",
  "colortbl", "configmacros", "html", "newcommand", "noerrors",
  "noundefined", "tagformat", "textmacros",
];

// Hard self-timeout so a pathological formula can never wedge the pool.
const hardExit = setTimeout(() => process.exit(1), 12000);

const args = process.argv.slice(2);
const display = args.includes("--display");
const oi = args.indexOf("--out");
const out = oi >= 0 ? args[oi + 1] : null;
const rest = args.filter((a, i) => a !== "--display" && a !== "--out" && !(oi >= 0 && i === oi + 1));
let tex = rest.length ? rest.join(" ") : fs.readFileSync(0, "utf8");
tex = tex.trim();
if (!tex) {
  console.error("empty input");
  process.exit(1);
}

const adaptor = liteAdaptor();
RegisterHTMLHandler(adaptor);
const texInput = new TeX({ packages: SAFE_PACKAGES });
const svgOut = new SVG({ fontCache: "none" });
const doc = mathjax.document("", { InputJax: texInput, OutputJax: svgOut });

try {
  const node = doc.convert(tex, { display });
  const svg = adaptor.outerHTML(node);
  const m = svg.match(/<svg[\s\S]*<\/svg>/);
  if (!m) {
    console.error("no svg produced");
    process.exit(1);
  }
  let body = m[0];
  if (!body.includes("xmlns=")) {
    body = body.replace("<svg", '<svg xmlns="http://www.w3.org/2000/svg"');
  }
  clearTimeout(hardExit);
  if (out) fs.writeFileSync(out, body);
  else process.stdout.write(body);
} catch (e) {
  console.error(String((e && e.message) || e));
  process.exit(1);
}
process.exit(0);
