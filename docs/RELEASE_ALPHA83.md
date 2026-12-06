# Daste Beta 2 — local text tools (second pass)

Internal version 83; existing numeric update tag remains compatible.

- Native preview context menu with copy selection and select all; editable preview also exposes undo, paste, trim selected whitespace, ASCII uppercase/lowercase and explicit ASCII/full-width digit masking. Reuses existing material-aware popup implementation. Transformations only affect selected plain-text drafts, retain surrounding text, and do not commit until the user saves. Rich text is excluded from transforms to avoid flattening mixed formatting. No network or AI requests.
- Digit masking is a manual redaction aid, not sensitive-data detection or secure erasure. Original clips and existing backups remain unchanged unless explicitly saved/deleted; passwords, letters, and non-digit identifiers may still be sensitive. No automatic capture exclusion or encrypted storage in this release.
- Regression tests cover Unicode retention, whitespace, case, full-width digits, and native selected-text replacement before the existing save/rollback/conflict tests. Real menu rendering and input-device acceptance still pending. Keep all prior release gates. More Beta 2 features and real-machine stability remain tracked.
