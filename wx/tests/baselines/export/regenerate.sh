#!/usr/bin/env bash
# Regenerate export baselines with the box's pandoc. Run from repo root.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p html docx pdf
pandoc --version | head -1 > pandoc-version.txt
FILTER=()
if command -v mermaid-filter >/dev/null; then FILTER=(--filter mermaid-filter); fi
for f in fixtures/*.md; do
  b=$(basename "$f" .md)
  pandoc "$f" -o "html/$b.html" --standalone --mathjax "${FILTER[@]}"
  pandoc "$f" -o "docx/$b.docx" "${FILTER[@]}"
  pandoc "$f" -o "pdf/$b.pdf" --pdf-engine=xelatex "${FILTER[@]}"
done
echo "Regenerated against $(cat pandoc-version.txt) mermaid-filter=${#FILTER[@]}"
