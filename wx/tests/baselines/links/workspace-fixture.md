# Workspace fixture layout for link-resolution baselines

Recreate this tree in a temp dir and run the cases from
`link-resolution.json` against it. Captured from the old app's
`LinkParser::resolveLinkTarget` + `MainWindow` click-follow behavior
(reference tag `v0.2-final`), then rewritten as data (D5).

```
workspace/
├── root.md                  # current file for most cases
├── note.md
├── Folder With Spaces/
│   └── deep note.md
├── sub/
│   ├── subnote.md
│   ├── Nested/
│   │   └── target.md
│   └── other.markdown
└── images/
    └── pic.png
```

Cases in `link-resolution.json` use `from` = path of the file containing the
link, `link` = raw target text, `expect` = path resolved (relative to
workspace/), `null` = unresolved (create-on-missing flow).

Rules encoded (see `docs/specs/links.md` for prose):

1. Extensions tried in order: `.md`, `.markdown`, none (literal name).
2. Exact relative path from the current file's dir is tried first.
3. Then a recursive case-insensitive **basename** (name without extension)
   search within the current dir, depth ≤ `linkSearchDepth` (default 2).
4. Then for each level up to `linkSearchDepth` parents: same recursive basename
   search in sibling directories of that ancestor.
5. Search never crosses above the home directory (boundary rule).
6. `#anchor` only → internal jump in current doc; `file#anchor` → resolve
   file, then jump to heading slug.
7. Slug: trim → lowercase → whitespace runs to `-` → strip non-word chars
   (keep `-`, `_`) → strip leading/trailing `-`.
