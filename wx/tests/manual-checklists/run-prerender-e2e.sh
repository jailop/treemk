#!/usr/bin/env bash
# S5 end-to-end worker test: node -> SVG -> magick -> PNG for both kinds.
# Skips (exit 0) when node or magick is absent so CI never reds on missing
# optional tooling (plan: math/diagrams are a degradation-tested feature).
set -u
cd "$(dirname "$0")/../../tools/prerender"
command -v node >/dev/null || { echo "SKIP: node missing"; exit 0; }
command -v magick >/dev/null || { echo "SKIP: magick missing"; exit 0; }
[ -d node_modules/mathjax-full ] || { echo "SKIP: npm deps not installed"; exit 0; }
tmp=$(mktemp -d)
fail=0
run_tex() {
  timeout 25 node tex2svg.mjs --display --out "$tmp/a.svg" "$1" || { echo "tex worker FAILED: $1"; return 1; }
  timeout 25 magick -density 192 -background none -fill black "$tmp/a.svg" "$tmp/a.png" || { echo "tex raster FAILED"; return 1; }
  file "$tmp/a.png" | grep -q PNG || { echo "tex not PNG"; return 1; }
}
run_mmd() {
  timeout 25 node mermaid2svg.mjs --out "$tmp/m.svg" "$1" || { echo "mmd worker FAILED"; return 1; }
  timeout 25 magick -density 144 -background none "$tmp/m.svg" "$tmp/m.png" || { echo "mmd raster FAILED"; return 1; }
  file "$tmp/m.png" | grep -q PNG || { echo "mmd not PNG"; return 1; }
}
run_tex "\\int_0^1 x^2 dx = \\frac{1}{3}" || fail=1
run_mmd "graph TD; A-->B; B-->C;" || fail=1
rm -rf "$tmp"
[ "$fail" -eq 0 ] && echo "PASS: prerender e2e"
exit "$fail"
