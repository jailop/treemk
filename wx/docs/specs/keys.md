# Spec: editor keyboard behavior

Status: S0 first-draft. Source authority is THIS document (D5) — the Qt app at
`v0.2-final` was read once to author it. Implementations in
`src/ui/editor/MarkdownView` are tested against the rules + examples here, not
against Qt code.

Keybindings come from the `ActionRegistry` (D3); the shortcuts *dialog* and
menus are generated from that same table. Below is the default map for
in-editor editing keys. "Cmd" = Ctrl on Linux/Windows, Cmd on macOS.

## 1. Cursor movement

| Key | Action |
|---|---|
| Home / End | start / end of visual line (with wrap, smart: first press → first non-space) |
| Cmd+Home / Cmd+End | start / end of document |
| Cmd+Left / Cmd+Right | previous / next word |
| Cmd+Up / Cmd+Down | previous / next paragraph (block) |
| PageUp / PageDown | scroll one page, caret follows |
| Shift+<any of the above> | same, extend selection |

Word boundary = same as platform default (letters+digits+underscore).

## 2. Deletion

| Key | Action |
|---|---|
| Cmd+Backspace | delete word to the left |
| Cmd+Delete | delete word to the right |
| Cmd+Shift+Backspace | delete to start of line |
| Cmd+Shift+Delete | delete to end of line |

Each is one undo step.

## 3. Enter (auto-indent + list continuation)

Governed by `editor/autoIndent` (default **on**). On plain Enter:

1. **Task item** line (`isTaskItem`, see `tasks.md`) **and caret at/after end of
   line**:
   - content after checkbox is empty → replace the whole line with a single
     blank line (exit the task list). One newline, no leftover bullet.
   - else → insert `\n{indent}{bullet} [ ] ` (continue with unchecked box).
   - caret mid-line (not at end) → just a newline preserving current leading
     indent; do **not** add a bullet.
2. **List item** line (bullet `- * +` or ordered `1.`), caret at end:
   - content after marker empty → blank line (exit list).
   - else → `\n{indent}{marker} ` with `marker` = same bullet, or for ordered
     lists the **number incremented** (`3.` → `4.`).
   - caret mid-line → newline with current indent only.
3. **Any other line** → newline copying the leading whitespace of the current
   line (space = 1, tab = 4 columns).

Examples (`|` = caret):

```
- [ ] do thing|        Enter →  - [ ] do thing
                                 - [ ] |

- [ ] |                Enter →  (blank line)|        # exits list

- item|                Enter →  - item
                                 - |

3. third|              Enter →  3. third
                                 4. |

    code line|         Enter →  (4 spaces)newline, indent preserved
```

## 4. Tab / Shift+Tab

- Line is a list item: **Tab** inserts two spaces at the start of the line
  (indent); **Shift+Tab** removes up to two leading spaces (outdent). One undo
  step each.
- Line is not a list item: Tab inserts a literal tab (default) / follows
  platform indent setting.
- Tab also **accepts the word-prediction ghost text** if one is showing (see §7).

## 5. Auto-close brackets

Governed by `editor/autoCloseBrackets` (default **on**). Handled pairs:
`(` `)`, `[` `]`, `{` `}`, backtick-backtick.

- Typing an **opening** bracket inserts the pair `Xx` and leaves the caret
  **between** them, but only when the char after the caret is: end-of-line,
  whitespace, or a closing bracket (the nested-pair fix). If it is a normal
  character, insert the opening bracket alone.
- Typing a **closing** bracket when the char right after the caret is that same
  closing bracket → **move over** it (do not insert a duplicate).

Examples (`|` = caret; the char inspected is the one **after** the caret):

```
(|)          type (   →  ((|))        # after-caret is ')' → pair fires (nested fix)
[|]          type [   →  [[|]]        # same, brackets
{|}          type {   →  {{|}}        # same, braces
(|           type (   →  ((|)         # end-of-line → pair fires
|hello       type (   →  (|hello      # after-caret is letter → single insert only
ab|cd        type (   →  ab(|cd       # letter after → single insert, no auto-pair
(|)          type )   →  ()|          # after-caret is ')' → skip over, no duplicate
()|          type )   →  ()|          # nothing after → normal insert of ')'
```

The pair fires whenever the after-caret char is EOL, whitespace, `)`, `]`, `}`,
or a backtick. This is the **nested-pair fix** — a gap in the old app
(documented in its `eval.md` §1: the old guard only accepted EOL/whitespace).
The skip-over rule for a typed closing bracket is unchanged.

**Selection wrap (planned improvement, not in reference):** with a non-empty
selection, typing an opening bracket wraps the selection: `(sel)` with caret
after `)`. Marked `[n]`; implement behind the same toggle.

Quotes (`"` `'`) are **not** auto-closed in the reference; out of scope for S0
spec (candidate `[n?]`).

## 6. Ctrl+Enter — follow link under caret

Order of checks at the caret (first hit wins):
1. wiki link `[[…]]` at caret → emit "open wiki link" with the target.
2. markdown link `[t](url)` at caret → emit "open markdown link" with the url.
3. external `http(s)://…` url at caret → open in system browser.
Resolution + create-on-missing follows `links.md`.

## 7. Ctrl+Space — toggle task

Toggles the checkbox on the current line per `tasks.md` (click semantics are
identical to the keyboard toggle; both call the same `toggleTaskAtPosition`).

## 8. List-item moving

`Cmd+Up` / `Cmd+Down` double as **move list item up/down** when the caret is on
a list item; checked **before** plain paragraph movement, so they take
precedence. The move swaps the current line with the neighbour line only when:
the neighbour exists, the neighbour is also a list item, and the neighbour's
indent is **not less than** the current line's (so you never move an item out
from under a less-indented context — and if it doesn't apply, the key falls
through to normal paragraph up/down).

## 9. Word prediction dismissal

Prediction popup hides on any of: Left, Right, Up, Down, Home, End, PageUp,
PageDown, Escape. Tab accepts (see §4).

## 10. Insert date/time, line break/join, word count

Menu/shortcut actions (not free keys): insert formatted date or time
(`editor/lastDateFormat`/`lastTimeFormat` remember the format used);
split-into-lines / join-lines around the selection; word-count status message.
Behavior detailed in `editor.md` (S1+); listed here so the keys table is
complete.
