# Spec: AI assistance (providers, prompts, flows)

Status: S6 draft (D5 — written after one read of the reference at
`v0.2-final`; authority = this document). Mirrors the old behavior where it
is sound; fixes the sync-over-async anti-pattern (all flows callback-based,
never a blocking loop).

## 1. Providers

Two provider kinds, configured in settings (keys per
`tests/baselines/settings/keys.md` §ai):

| Setting | ollama default | openai default |
|---|---|---|
| `ai/provider` | `"ollama"` | — |
| `ai/enabled` | false | false |
| `ai/ollama/endpoint` | `http://localhost:11434` | — |
| `ai/ollama/model` | `llama3.2` | — |
| `ai/ollama/timeout` | 60 (seconds) | 30 |
| `ai/openai/endpoint` | — | `https://api.openai.com/v1` |
| `ai/openai/model` | — | `gpt-4o-mini` |
| `ai/openai/apikey` | — | empty |
| `ai/openai/timeout` | — | 30 |

## 2. Request shapes (payload logic lives in `core/ai`, toolkit-free)

**Ollama** — `POST {endpoint}/api/generate`, JSON body:
`{ "model": M, "stream": false, "prompt": P }` where
`P = systemPrompt + "\n\n" + userPrompt`. Response: `{ "response": "..." }`.

**OpenAI-compatible** — `POST {endpoint}/chat/completions`, header
`Authorization: Bearer {apikey}`, body:
`{ "model": M, "messages": [ {"role":"system","content":S},
{"role":"user","content":U} ] }`. Response: `choices[0].message.content`.

Error payload fallback: OpenAI may return `{ "error": { "message": ... } }`;
Ollama errors are transport-level. Error text is surfaced verbatim to the
user pane.

## 3. System prompt (verbatim port of the reference contract)

```
You are a helpful writing assistant. Respond with the modified or generated
text in markdown format. Place the main result text inside a code block
delimited by triple backticks (```) with 'result' as the language
identifier. Example format:
```result
your modified text here
```
You may include brief explanations outside the code block if helpful, but
the edited text must be inside the ```result code block.
```

Extractable via the result-block rule (§4). User-editable system prompts
(overrides with names) belong to the settings-store `systemPrompts/*`
entries (S7 dialog); until then the fixed prompt above is used.

## 4. Result extraction

Find the first fenced block whose info string is exactly `result`
(regex ```` ```result[^\n]*\n([\s\S]*?)``` ``` ``, non-greedy). If found,
return its inner text; otherwise return the whole response unchanged.

## 5. User prompt assembly

`userPrompt = instruction` and, when a document context is attached,
`userPrompt += "\n\nContent:\n" + documentText` (reference: selection or
full document, whichever the dialog passes).

## 6. Flows (UI contract)

- Ask: user types instruction; optional checkboxes: include selection /
  include document. Disabled while a request is in flight (single-flight).
- Callbacks land on the UI thread; a timed-out or failed request shows the
  error string; cancel = ignore late callbacks (request sequence guard).
- Insert: result text replaces the selection if one existed, otherwise is
  inserted at the caret (both as plain text).
- Availability probe: `GET {endpoint}` root (ollama answers "Ollama is
  running"); treat any HTTP response as available. Not required for v1 flow
  (requests fail with network errors anyway).

## 7. Timeouts

Client-side wall-clock timeout = configured seconds; on expiry abort the
request and report "Request timed out. The model might be too slow or
unavailable." (reference wording).
