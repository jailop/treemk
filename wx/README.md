# TreeMk (wxWidgets)

TreeMk is a desktop markdown editor for note workspaces: live-preview editing
in a single unified widget (no browser engine), wiki links `[[like this]]`
with backlinks, a file-tree workspace, pandoc export, AI assistance and word
prediction. Built on wxWidgets 3.2 + md4c + PCRE2; C++17; GPL v3.

## Build & run (Void Linux)

```
sudo xbps-install -S wxWidgets-gtk3-devel wxWidgets-common-devel \
  libpcre2-devel libmd4c-devel        # + pandoc, imagemagick, node (optional)

cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/treemk [file.md ...]
```

The gtk3 flavor (`wx-config-gtk3`) is auto-detected. Run the tests:
`ctest --test-dir build`.

Optional runtime tools (graceful degradation when absent):
- **pandoc** — HTML/PDF/DOCX export
- **node** + `tools/prerender` deps — formula/diagram pre-rendering
  (`cd tools/prerender && npm install`); also **magick** (RSVG-backed)
  for rasterization
- **curl** — AI provider requests (no library dependency by design)

### AI assistant

Tools ▸ AI Assistant (Ctrl-Shift-A). Provider settings live in
`~/.config/TreeMk/treemk.conf`; if unset, `PARVO_API_KEY`,
`PARVO_BASE_URL`, `PARVO_MODEL` from the environment are used as fallback
(OpenAI-compatible). Set `ai/enabled=true` or just export those vars.

### Side panel

Workspace (file tree), Outline, and Backlinks share one docked panel as
tabs (right side; toggle with View ▸ Side Panel / F9).

## Layout

- `src/` — wx application (app/, ui/window, ui/editor, ui/tree, ui/panels,
  ui/dialogs, ui/net)
- `core/` — toolkit-free C++17 static library (links, model, toc, search,
  history, predict, settings-keys, export args, AI payloads, Qt-settings
  importer; PCRE2 via system lib, nlohmann/json vendored)
- `docs/` — features.md (product truth), specs/ (behavior specs), help/
- `tests/` — unit + golden (doctest, vendored), baselines/ (captured
  reference data), manual-checklists/

## Status

Feature-complete against the old Qt app per docs/features.md (S0–S7); S8 =
dogfood + polish. See CHANGELOG.md.
