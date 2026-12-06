# Alpha 77 — edit integrity, first pass

- Capture bounded exact text format bytes and CRC in the same SQLite read transaction as the preview; compare on the write connection inside BEGIN IMMEDIATE. Unknown, duplicate or oversized formats cannot be overwritten.
- Overwrite creates a visible protected favorite `[Daste backup]` with original format bytes and group in the same transaction; source identity, favorite, pin and shortcuts retained. Recovery copy is deliberately not pinned and has no shortcut. Delete the backup explicitly when no longer needed. No extra hidden backup file or cloud upload.
- Keep editor open on repeated hotkey and page refresh. Settings requests use the existing discard confirmation; failed saves keep the draft. This is not crash recovery or an unlimited version history.
- Tests: read snapshot unit evidence and real native save-as-new, overwrite, protected copy and exact Unicode payload verification. Conflict and rollback injection and real-machine rich-text/IME acceptance remain outstanding. All existing publication gates retained.
