# Spec: task-list checkboxes

Status: S0 first-draft (D5). The markdown source is the single truth: a task is
a list item whose text starts with a checkbox `[ ]` / `[x]` / `[X]` / `[.]`.
The live-preview widget **draws** the checkbox (plan D1) instead of showing the
literal bracket glyphs, but every edit changes the underlying text, so plain
markdown round-trips.

## 1. Syntax / recognition

A **task item** line matches, in order: optional leading whitespace (indent), a
bullet `-`, `*` or `+`, one-or-more spaces, `[` + state char + `]`, optional
space, content.

```
^(\s*)([-*+])\s+\[([ xX.]?)\]\s*
```

State char meaning:
| Char | Rendered | Meaning |
|---|---|---|
| ` ` (space) | empty box | pending |
| `x` / `X` | checked box | done |
| `.` | half/indeterminate box | mixed (has both done & pending children) |

`isTaskChecked(line)` is true for `x`, `X`, and `.` (only plain space is
"unchecked"). An empty state `[]` is treated as pending for toggling.

## 2. Toggle (single item)

Toggling replaces the state char in place (caret and undo preserved — one undo
step per toggle). Cycle:

| Current state | New state |
|---|---|
| ` ` (space) | `X` (done) |
| `x` or `X` | ` ` (pending) |
| `.` | `X` (done) |
| anything else / empty | `X` |

After toggling a task:
1. **Update ancestors** (§4) — always.
2. If the new state became **pending** (` `), **uncheck all direct children**
   (§5). (Checking a parent does not touch children; unchecking a parent resets
   children to pending.)

## 3. Interaction (two entry points, same code)

- **Mouse click** on the drawn checkbox → toggle that item. A click counts as
  "on the checkbox" when the caret/click column falls within the checkbox's
  rendered span, i.e. from the `[` to just past the `]` (bracketStart ..
  bracketEnd+1 in the source line).
- **Ctrl+Space** anywhere on a task line → toggle that item.
Both call the identical `toggleTaskAtPosition`; drawn box vs keyboard must give
the same result including parent/child updates.

## 4. Parent state derived from children

A parent task's state is **computed from its direct children** (never
auto-set by the user's own toggle unless it also happens to match):

```
hasDone    = any direct child state is x/X
hasPending = any direct child state is ' ' (space)
a child marked '.' counts as BOTH done and pending
newState = '.'  if hasDone and hasPending
         = 'X'  if hasDone only
         = ' '  if neither (all pending)
```

Applied recursively upward after every toggle: toggle a child → recompute its
parent → recompute the parent's parent → … (see `updateParentTask`). Only
writes when the computed value differs from the current char.

**Direct children** = the task lines immediately following the parent whose
indent is greater than the parent's, taken at the *first* deeper indent level
encountered; iteration stops at the first line whose indent is ≤ the parent's
(non-task lines at the child indent are skipped, not descended past). Indent =
count of leading spaces; a tab counts as 4 columns.

**Parent lookup** for a block: the nearest preceding line with a smaller indent
that is itself a task item.

## 5. Unchecking children

When a task transitions to pending (space), every direct child that is currently
done (`x`/`X`/`.`) is reset to pending (` `). Grandchildren are left to their
own parent's update; because each such child just became pending, the cascade of
§4 from the top parent recomputes correctly. Implemented by rewriting each child
line in place.

## 6. New task on Enter

Enter at the end of a task line with non-empty content continues the list:
`\n{same indent}{same bullet} [ ] ` (new item unchecked). Enter on an *empty*
task line exits the list to a single blank line. (Details in `keys.md` §3.)

## 7. Examples

```
- [ ] Parent            click Parent box  →  - [X] Parent
- [ ] child
  (parent recomputed after child toggles)

- [ ] Buy groceries     Ctrl+Space on it  →  - [X] Buy groceries
- [ ] Milk              (child, unchanged)
```

Mixed parent (derived, shown when you toggle a child):
```
- [.] Todo              ← has one done + one pending child
  - [x] done thing
  - [ ] pending thing
```
Toggling the last pending child to done recomputes the parent to `[X]`.
Clicking the `[.]` parent directly cycles it to `[X]` (and per §2 that does NOT
touch children).
Unchecking the `[X]` parent sets parent to `[ ]` AND its direct children to
`[ ]`.

## 8. Deviation from the reference (intentional fix)

The old app's parent recompute matched only an **uppercase** `X` for
"done" while the toggle writes uppercase, but GFM/other editors use lowercase
`x`. A child written as `- [x]` by hand was silently not counted as done when
deriving the parent state. The wx port counts **both `x` and `X`** as done in
§4 (and §5's "done" reset covers both). This is the "fix the flaw by design"
approach (plan §6.6 / D5) — behavior is defined by this spec, not by the old
code.
