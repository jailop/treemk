# Spec: links (wiki links, markdown links, resolution, follow)

Status: S0 first-draft (D5). Authority = this document. Fixture data verified
against the reference resolver lives in `tests/baselines/links/`.

## 1. Syntax

### Wiki link
`[[target]]`, `[[target|display]]`, inclusion `[[!target]]` / `[[!target|display]]`.
- `target`: file reference WITHOUT `.md` (extension implied; `.markdown` also
  accepted when resolving). May contain spaces, `/` for subpaths.
- `display`: shown text; defaults to `target` when omitted.
- `!` prefix = **inclusion**: the referenced file's rendered content is embedded
  in place (live-preview widget renders the included doc inline; editing the
  link text still edits the link, not the content).
- Regex (for reference): `\[\[(!)?([^|\]]+)(\|([^\]]+))?\]\]`. target/display are
  trimmed of surrounding spaces.

### Markdown link
`[text](url)` and image `![alt](path)`.
- `url` starting with `http://`, `https://`, or `mailto:` = **external** — never
  treated as an internal file link, opened in the system browser.
- otherwise `url` is a file (optionally `file#anchor`), resolved like a wiki
  target but **relative-first** (see §3).

### Anchor forms
- `#heading` alone → internal jump in the current document.
- `file#heading` → resolve `file`, open, then jump to the heading.
- **slug** of a heading (used to match anchors): trim → lowercase → runs of
  whitespace → `-` → remove every char that is not a word char, `-` or `_` →
  strip leading/trailing `-`. Unicode word chars count (é is kept). Examples in
  `baselines/links/link-resolution.json.slugs`.

## 2. Click / keyboard follow

- **Ctrl+click** (Cmd on mac) on a link → follow in the current tab.
- **Ctrl+Shift+click** → open in a new tab. Context-menu equivalents exist.
- **Ctrl+Enter** with caret in a link → follow (see `keys.md` §6).
- Follow order at a position: wiki link → markdown link → external url.

## 3. Resolution rules

Constants: extensions tried `[".md", ".markdown", ""]`. `linkSearchDepth` default
**2** (setting `workspace/linkSearchDepth`). Home-boundary rule: search never
ascends above the user's home directory when enforced.

Given current file `C` (dir `d(C)`) and raw target `T` (after stripping anchor,
trimming):

1. **Literal relative**: for each ext E, if `d(C)/T+E` exists → that file. (This
   makes `sub/note.md`, `sub/note`, `../note` work directly.)
2. **Basename search down from `d(C)`**: recursive, case-**in**sensitive match
   on the file's base name (name minus extension) == `T`. Depth-first within
   `d(C)`: first all files in the current dir (name order), then each
   subdirectory (name order) recursed to depth `linkSearchDepth`. First match
   wins. (So `note` finds `d(C)/note.md`, or a nested `Note.md` within depth.)
3. **Basename search up/sideways**: for `k` = 1..`linkSearchDepth`, climb one
   parent at a time (cumulatively, from `d(C)` up; stop if the boundary rule is
   violated at any climb). At each ancestor, for every immediate subdirectory
   (name order) run the same depth-first basename search to the FULL
   `linkSearchDepth`. First match wins. This is how a file in a *sibling* folder
   of an ancestor is found from `d(C)`.
4. Nothing matched → **unresolved** → create-on-missing flow (§4).

Markdown links use the same steps but start from the literal relative path and
only fall back to search when that literal path (with `.md` appended if it has
no suffix) does not exist. Images (`![]()`) resolve the literal relative path
only (no basename search); if missing → broken-image style.

Examples — see `tests/baselines/links/link-resolution.json` (all verified against
the reference resolver; `workspace-fixture.md` gives the tree).

## 4. Create-on-missing

When a followed internal link resolves to nothing:
- Ask: "The file '<name>' does not exist. Do you want to create it?" Yes/No.
- Yes: create the file with parent dirs, initial content
  `# <title>\n\n` where `<title>` = the link's **display text** if non-empty,
  else the base name of the path. Then open it (and jump to anchor if the link
  had one).
- No: cancel; status message only.
- New file is created relative to the current file's directory (`d(C)/T.md`).

## 5. Backlinks

For file F: the set of workspace files whose extracted link targets (§1, both
syntaxes, deduped) resolve to F. Built from a **forward-link index** (one scan
of the workspace to `linkSearchDepth`) normalized once per path (single
canonicalization pass + hash map — the O(N) fix; see old-app `report.md` flaw).
Case-insensitive basename keying, matching §3. Rendering updates when the index
rebuilds after file changes.

## 6. Index building

On folder open / after external changes: scan `.md`/`.markdown` files to depth
`linkSearchDepth` under the workspace root (skipping files outside home when
enforced), extract each file's link targets, build forward map + backlink graph.
Coalesced with the file watcher; a save made by the app suppresses its own
re-scan trigger.
