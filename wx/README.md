# TreeMk (wxWidgets)

TreeMk is a desktop markdown editor for note workspaces: live-preview editing
in a single unified widget (no browser engine), wiki links `[[like this]]` with
backlinks, a file-tree workspace, pandoc export, AI assistance and word
prediction. Built on wxWidgets 3.2 + md4c + PCRE2; C++17; GPL v3.

This tree (`wx/`) is the independent wxWidgets rewrite; spiral plans in
`wx-migration-plan.md`, feature truth in `docs/features.md`.

## Build

```
cmake -B build -S . && cmake --build build --parallel && ./build/treemk
```

Requires: wxWidgets ≥3.2 (core,base,adv,aui,html), a C++17 compiler, CMake
≥3.20. Optional runtime: pandoc (export), node (formula/diagram pre-render).

On Void Linux the gtk3 flavor is auto-detected (`wx-config-gtk3`).

## Layout

- `src/` — wx application (app/, ui/window, ui/editor …)
- `core/` — toolkit-free C++17 static library (links, model, settings-keys…)
- `docs/` — features.md (product truth), specs/ (behavior specs), decisions/
- `tests/` — unit (doctest, vendored), baselines/ (captured reference data)

## Status

S0 (skeleton): opens, New/Open/Save into a temporary plain editor. See
CHANGELOG.md.
