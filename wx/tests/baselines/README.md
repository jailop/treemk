# Baselines

One-time knowledge capture from the reference Qt app (tag `v0.2-final`, HEAD
`a5c1aba`, CMake `project(treemk VERSION 0.2.0)`). These are **external
reference data**, not build inputs — nothing in `src/` or `core/` links against
Qt or reads these at runtime. After S0 the Qt tree is only reading material.

| Dir | Contents | Produced how |
|---|---|---|
| `export/` | pandoc arg lists (`args.md`), fixture docs, HTML/DOCX/PDF outputs, `pandoc-version.txt` | `export/regenerate.sh` (pandoc 3.6) |
| `links/` | link-resolution cases + slug table (`link-resolution.json`), workspace layout (`workspace-fixture.md`) | validated against the reference `LinkParser::resolveLinkTarget` via a throwaway Qt harness |
| `theme/` | light/dark/solarized color tables (`colors.md`) | transcribed from `include/colorpalette.h` + `thememanager.cpp` |
| `settings/` | settings key inventory + defaults (`keys.md`) | grepped from `src/` `QSettings` calls |

## Drift & regeneration
- **pandoc**: PDF/DOCX bytes depend on the pandoc version. `export/regenerate.sh`
  refreshes outputs and stamps `pandoc-version.txt`. Commit regenerated outputs
  only with a version note. HTML is diffed textually; DOCX/PDF are checked by
  "opens + renders" / structural hash, not byte-equal (zip/PDF embed
  timestamps).
- **These files never gate the build.** They gate the S7 export diff-test and
  inform specs. If the app and a baseline disagree, the spec (not the Qt code)
  is the authority.
