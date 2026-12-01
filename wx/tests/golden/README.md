# Model goldens

Snapshot tests for the toolkit-free render model (S3.9): what
`MarkdownView` painting consumes — outline, inline styled spans, link spans,
task parse — as text dumps per fixture. NOT pixel snapshots (no Xvfb on the
dev box; pixels are covered by the manual checklists and, in CI, by the
headless widget-construction test).

Regenerate after intentional behavior changes:

```
cmake --build build && GOLDEN_WRITE=1 ./build/tests/test_model_golden
```

Then review the diff and commit. The test itself fails on any mismatch.
