# Spec: export (pandoc pipeline)

Status: S7 draft (D5). Reference behavior captured in
`tests/baselines/export/args.md` at tag `v0.2-final`; this spec restates it
as the product contract. Fixture outputs in `tests/baselines/export/{html,
docx,pdf}/` are the golden baseline for diff tests.

## 1. Pipeline

Export operates on the **saved file** (reference parity): if the document
has unsaved changes, save first; unsaved untitled documents export nothing
(status prompt to save). Working directory = the document's directory (so
relative images resolve). Tool: `pandoc` on PATH; run asynchronously;
timeouts per format.

## 2. Argument lists (exact)

| Format | argv | timeout |
|---|---|---|
| HTML | `pandoc <in> -o <out> --standalone --mathjax` | 30 s |
| PDF  | `pandoc <in> --filter mermaid-filter -o <out> --pdf-engine=xelatex` | 60 s |
| DOCX | `pandoc <in> --filter mermaid-filter -o <out>` | 30 s |
| TXT  | no pandoc: write the editor buffer text directly | — |

`--filter mermaid-filter` is appended **only when** `mermaid-filter` is on
PATH (probe once, e.g. `which mermaid-filter`). For HTML the filter goes at
the end; for PDF/DOCX before `-o` — same effective command.

Default output path: input path with the extension swapped
(`.html`/`.pdf`/`.docx`/`.txt`); user confirms via save dialog.

## 3. Results

- success: status message "Exported to <FORMAT>: <path>".
- timeout: "…process timed out."
- failure: message box with pandoc's stderr.

## 4. Diff-test policy (CI / local)

HTML: text-diff against `tests/baselines/export/html/<fixture>.html` —
equal modulo pandoc-version line and date noise (test normalizes
`<meta name="generator" content="pandoc-X.Y.Z">` and `date` timestamps).
PDF/DOCX: container + magic checks only (byte equality impossible: embedded
timestamps); regenerate procedure in `tests/baselines/README.md`.
If the local pandoc ≠ `pandoc-version.txt`, the test SKIPs with a notice
(baseline drift guard).
