# TreeMk — feature list

**The single source of truth for what TreeMk does** (maintained by the human
owner). Seeded from `wx-migration-plan.md` §4 at S0; evolves from there.
Specs referenced live in `docs/specs/`; behavior questions are answered here +
specs, never by reading Qt code (the Qt app at `v0.2-final` was a one-time
reference and is not a dependency).

Status codes: `[ ]` unimplemented · `[~]` in progress · `[x]` done · `[m]`
merged into another feature · `[d]` dropped by decision · `[n]` new capability
vs. the old app. Spiral tags note where each lands.

## Editor
- [x] multi-tab editing + session restore (S1)
- [ ] focus mode, F11 (S1 chrome, polished S3)
- [~] find in document, regex (S1 find bar); replace later
- [x] auto-indent; auto-close brackets incl. nested pairs + selection wrap `[n]` (S1, `specs/keys.md`)
- [ ] line break/join; insert date/time; word count (S1 / S7)
- [x] paste images from clipboard → saved to `images/`, inserted, rendered (S4)
- [ ] markdown editing WITH live rendering in the same widget `[n]` (D1; S1
  text styling → S3 full; replaces the old separate preview pane `[m]`)
- [ ] word prediction: workspace vocabulary, ghost text + popup, Tab accept (S6)

## Navigation & organization
- [x] file-system tree: lazy, watcher-driven, new/rename/delete, hidden filter (S2)
- [x] recursive fuzzy filter on the tree (S2)
- [x] wiki links `[[note]]`, inclusion `[[!note]]`, markdown links; Ctrl+click
      follow; create-on-click-missing; backlinks panel (S2, `specs/links.md`)
- [~] per-tab navigation history (S2 done: Back/Forward w/ core/history) +
      history panel (S3)
- [x] outline panel + heading jump (S3)
- [x] quick open, Ctrl+P, fuzzy (S2)
- [x] recent folders menu (S1)
- [x] global search dialog (S2)
- [~] drag & drop file → editor link (S4 done); tree-internal move/copy
      deferred (logged)

## Content rendering (inside the editor widget)
- [x] headings / inline code / blockquote bars / rules drawn; emphasis
      + link + marker coloring via styledSpans paint (S3); fade model
      (markers hidden away from caret, Ctrl+Shift+M source mode) (S3)
- [x] task checkboxes: drawn, click + Ctrl+Space toggle, states ` ` `x` `X` `.`
      with parent derivation (`specs/tasks.md`) (S3)
- [x] inline images: async load, placeholder, width clamp, click → viewer (S4)
      (v1: local files only, network images render as placeholder)
- [~] GFM tables: measured columns, alignments, grid, caret-in-cell editing
      (S4 v1); word-wrap within cells deferred (v1 clips, documented)
- [ ] LaTeX `$…$` / `$$…$$` via pre-rendered SVG, node worker, source-text
      fallback when node absent (D2) (S5)
- [ ] Mermaid via pre-rendered SVG, same pipeline (S5)
- [ ] custom CSS: `[d]` as preview feature — replaced by theme tokens (S3);
      user stylesheet may return later `[n?]`

## Export & output
- [ ] HTML / PDF / DOCX / TXT via pandoc; args + outputs diff-tested vs
      `tests/baselines/export/` (S7, `specs/export.md`)
- [ ] mermaid-filter auto-probe in exports (S7)
- [ ] print/PDF of current document via the pandoc route `[d: no native print]` (S7)
- [ ] help viewer: wxHtmlWindow over own markdown docs (S7)

## Platform
- [~] settings persistence via wxFileConfig; keys compatible with the captured
      inventory (`tests/baselines/settings/keys.md`) (S1 core set, complete S7)
- [ ] one-time Qt-settings importer, `--import-qt-settings` (S7)
- [x] themes light/dark/sepia + OS dark-mode + live switch, no restart `[n]`
      tokens from `tests/baselines/theme/colors.md` (S3)
- [~] single instance (S1, warning-only today); open-with (tree menu, S2);
      reveal in file manager (S7)
- [ ] packaging: Void template, deb/rpm/AppImage, Windows NSIS, DMG; CI
      ubuntu+arch (S8)

## New-vs-old summary
Kept: everything above minus the drops. Dropped: separate preview pane `[m]`
(absorbed into the unified widget), embedded browser engine `[d]` (D2), native
print `[d]`. New: unified live-preview editing `[n]`, selection-wrap
auto-close `[n]`, live theme switching `[n]`, in-place rendered content
(checkboxes/images/tables editable where drawn) `[n]`.
