# Daste Beta 2 — local JSON tools (fourth pass)

Internal version 85; existing numeric update tag retained.

- In a plain-text preview edit, select JSON and right-click to format with two-space indentation or minify. Keep exact number spellings, string escapes, key order and duplicate keys. All processing is local; no evaluation, network, external libraries or automatic history rewrite.
- Strict syntax validation and bounded input (65536 wide characters), nesting (32 levels) and output (1048576 wide characters). Invalid or oversized data leaves the draft unchanged and shows a warning. Existing undo, save-new and protected overwrite mechanisms remain. Rich-text transforms remain disabled to protect formatting.
- Unit tests cover round trip, very large numeric tokens, quoted whitespace, escapes, duplicate keys, invalid grammar and resource limits. Native integration tests exercise actual editor formatting/minification and existing save/rollback paths. Full CI and real-machine menu acceptance pending.
- Markdown rendering, richer code highlighting, advanced visual search, optional AI and additional privacy functionality remain pending.
