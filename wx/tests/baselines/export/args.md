# Pandoc export argument lists

Captured from the Qt app at `v0.2-final` `src/mainwindow/export.cpp`. These are
the exact argv passed to `pandoc` (working directory = the source file's
directory, needed so mermaid-filter and relative image paths resolve).

| Target | Arguments | Timeout |
|---|---|---|
| HTML | `<input> -o <output> --standalone --mathjax` (+ `--filter mermaid-filter` if on PATH) | 30 s |
| PDF  | `<input> -o <output> --pdf-engine=xelatex` (+ filter inserted before `-o`) | 60 s |
| DOCX | `<input> -o <output>` (+ filter inserted before `-o`) | 30 s |
| TXT  | **not pandoc** — `editor->toPlainText()` written directly | — |

Mermaid-filter probe: `which mermaid-filter`; if exit 0, add `--filter
mermaid-filter`. For PDF/DOCX the filter is inserted at `size-2` (just before
`-o <output>`), for HTML appended at the end — same effective argv.

The wx port builds the same argv from `core/export` (no Qt) and diff-tests
outputs against `html/ docx/ pdf/` here. PDF via xelatex; where a native print
is wanted it routes through the same pandoc PDF call (plan §4: no native print).

## Regeneration procedure
```
./regenerate.sh            # re-runs pandoc 3.6 over fixtures/, refreshes pandoc-version.txt
```
Pin the pandoc version; if the box's pandoc changes, bump
`pandoc-version.txt` and note the diff. `baselines/README` explains drift.
