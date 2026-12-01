#!/usr/bin/env node
// Mermaid -> standalone SVG, headless via jsdom (no browser engine in the
// app; plan D2 runtime-as-tool). Usage: node mermaid2svg.mjs [--out FILE]
// (graph text on stdin or argv). Exit 0 + SVG on success; exit 1 + stderr on
// parse error (app keeps raw source).
import fs from "node:fs";
import { JSDOM } from "jsdom";

const args = process.argv.slice(2);
const oi = args.indexOf("--out");
const out = oi >= 0 ? args[oi + 1] : null;
const rest = args.filter((a, i) => a !== "--out" && !(oi >= 0 && i === oi + 1));
let src = rest.length ? rest.join(" ") : fs.readFileSync(0, "utf8");
src = src.replace(/\r\n/g, "\n").trim();
if (!src) {
  console.error("empty input");
  process.exit(1);
}
const hardExit = setTimeout(() => process.exit(1), 20000);

const dom = new JSDOM(
  `<!DOCTYPE html><html><body><div id="c"></div></body></html>`,
  { pretendToBeVisual: false },
);
global.window = dom.window;
global.document = dom.window.document;
// Node >=21 exposes a getter-only global.navigator; redefine it.
Object.defineProperty(globalThis, "navigator", {
  value: dom.window.navigator,
  configurable: true,
  writable: true,
});
global.Element = dom.window.Element;
global.SVGElement = dom.window.SVGElement;
global.Node = dom.window.Node;
global.getComputedStyle = dom.window.getComputedStyle;
global.MutationObserver = dom.window.MutationObserver;
global.requestAnimationFrame = (cb) => setTimeout(cb, 16);
global.cancelAnimationFrame = (id) => clearTimeout(id);
// jsdom lacks these layout APIs mermaid measures with:
dom.window.SVGElement.prototype.getBBox = function () {
  return { x: 0, y: 0, width: 100, height: 40 };
};
dom.window.SVGElement.prototype.getComputedTextLength = function () {
  return (this.textContent || "").length * 8;
};

const mermaid = (await import("mermaid")).default;
mermaid.initialize({
  startOnLoad: false,
  securityLevel: "loose",
  fontFamily: "sans-serif",
  theme: "base",
});

try {
  const id = "treemk-" + process.pid;
  const { svg } = await mermaid.render(id, src);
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
  console.error(String(e && e.message ? e.message : e));
  process.exit(1);
}
process.exit(0);
