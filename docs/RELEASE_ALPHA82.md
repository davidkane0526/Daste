# Daste Beta 2 — local advanced search, first pass

Internal version 82; tag `v0.1.0-alpha.82` retained for old update clients.

Ordinary search remains a literal case-sensitive substring. Enter `? ` (question mark and space) for advanced search. Examples:

- `? meeting notes` — both words in any order (ASCII case-insensitive).
- `? "Meeting notes" is:favorite` — phrase plus favorites.
- `? app:notepad type:text` — stored source executable name and text type.
- `? is:pinned type:link` — pinned links.

Types: text, image, link, file, rich, code. Filters combine with the selected toolbar type, board and favorite scope. Unknown provenance does not match an app filter. Malformed or incomplete advanced query yields no matches until corrected. Quote a token to search literally rather than interpret a filter. Unicode text matches literally; full Unicode case folding, pinyin, fuzzy matching, OCR and full stored payload indexing are not implemented. Search remains on stored summaries and metadata. No new network calls or database schema migration.

Test literal compatibility, SQL punctuation, old schema, combined filters, pinned/ordinary split and native live search focus. Smart preview, privacy features and optional AI remain planned, not implemented in this first pass. Beta 1 crash recovery and real-machine acceptance remain tracked.
