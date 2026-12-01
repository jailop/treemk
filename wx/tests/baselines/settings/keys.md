# Settings key inventory

Captured from the Qt app at `v0.2-final` (grep of `settings->value/setValue`
across `src/`). Organization: `QSettings(APP_LABEL, APP_LABEL)` → INI under
`~/.config/TreeMk/TreeMk.conf` on Linux. The wx port uses `wxFileConfig` with
the **same key names + defaults** so the `--import-qt-settings` importer (S7)
is a copy. Keys without a `/` are top-level (mostly legacy/session blobs).

`APP_LABEL = "TreeMk"`. Default when absent noted.

## appearance / theme
| Key | Type | Default | Read in |
|---|---|---|---|
| `appearance/appTheme` | str: system/light/dark | "system" | thememanager, settings dialog |
| `appearance/editorColorScheme` | str: auto/light/dark/solarized-light/solarized-dark | "auto" | thememanager::setEditorColorScheme |
| `appearance/previewColorScheme` | str: auto/light/dark/sepia | "auto" | settings dialog |
| `previewTheme` | str: light/dark/sepia | "light" | markdownpreview, view.cpp |

## editor
| Key | Type | Default |
|---|---|---|
| `editor/font` | str (family) | platform default |
| `editor/fontSize` | int | 11 (approx) |
| `editor/tabWidth` | int | 4 |
| `editor/wordWrap` | bool | true |
| `editor/autoIndent` | bool | true |
| `editor/autoCloseBrackets` | bool | true |
| `editor/showLineNumbers` | bool | false |
| `editor/highlightCurrentLine` | bool | true |
| `editor/enableCodeSyntax` | bool | true |
| `editor/enableWordPrediction` | bool | true |
| `editor/lineBreakEnabled` | bool | false |
| `editor/lineBreakColumns` | int 40–200 | 80 |
| `editor/lastDateFormat` | str | "" |
| `editor/lastTimeFormat` | str | "" |

## general / workspace
| Key | Type | Default |
|---|---|---|
| `general/defaultFolder` | path | home |
| `general/openLastFolder` | bool | true |
| `general/confirmDelete` | bool | true |
| `general/restoreSession` | bool | true |
| `workspace/linkSearchDepth` | int | 2 (DEFAULT_LINK_SEARCH_DEPTH) |

## ai
| Key | Type | Default |
|---|---|---|
| `ai/enabled` | bool | false |
| `ai/provider` | str: ollama/openai | "ollama" |
| `ai/ollama/endpoint` | url | http://localhost:11434 |
| `ai/ollama/model` | str | "llama3" (approx) |
| `ai/ollama/timeout` | int | |
| `ai/openai/endpoint` | url | |
| `ai/openai/apikey` | str | "" |
| `ai/openai/model` | str | "" |
| `ai/openai/timeout` | int | |

## preview
| Key | Type | Default |
|---|---|---|
| `preview/customCSS` | path/str | "" |
| `preview/fontSize` | int | |
| `preview/refreshRate` | int (ms) | |

## session / window state (top-level, Qt type blobs — importer must convert)
| Key | Type | Notes |
|---|---|---|
| `session/openFiles` | strlist | tab paths |
| `session/activeTab` | int | |
| `session/fileTreeRoot` | path | |
| `recentFolders` | strlist | |
| `focusMode` | bool | |
| `editorVisible` / `previewVisible` / `sidebarVisible` | bool | pane toggles |
| `mainSplitter` | QByteArray | QSplitter sizes — NOT portable; importer drops, wx re-derives |
| `autoSaveEnabled` | bool | |
| `autoSaveInterval` | int | |
| `lastFolder` | path | |

Keys bare like `enabled`,`name`,`id`,`href`,`isLink`,`prompt`,`order`,`pos`,`size`
appear inside **array/map entries** for AI system-prompts (`SystemPrompts`
singleton) — stored as `systemPrompts/<n>/name` etc. The importer flattens them
into the new prompt-store format.

## Importer rules (S7 `--import-qt-settings`)
- Copy all `appearance/* editor/* general/* workspace/* ai/* preview/*` verbatim
  (same key names).
- `mainSplitter`, `previewTheme` (superseded by `appearance/previewColorScheme`)
  → skip/remap.
- Window geometry (`pos`,`size`) → drop, let wx re-derive.
