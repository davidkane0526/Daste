# Daste Alpha 31

Windows x64 preview for acceptance testing.

- Fix missing Windows transparency preference handling and retry initial compositor failures.
- Initialize glass materials consistently when showing the panel; rebuild the live renderer on appearance changes.
- Keep the default hotkey focus on the panel, not the search edit.
- Refresh the core tray menu after switching language; Simplified Chinese is the default.
- Locate standard and custom Ditto databases, with a manual file selection option.
- Import into a separate Daste snapshot and merge existing history, preserving group relationships, favorites, pinned ranks and clipboard payloads. Root entries with matching non-order metadata and exact payloads can be deduplicated; differing metadata and groups remain separate. Existing Daste copy-buffer assignments win conflicts.
- Never fall back to the discovered original Ditto database after a failed backup.

## Acceptance and limitations

Run Start-Daste.cmd (not the debug-only preview launcher) for normal migration and hotkey testing. Keep both original databases as backups. Reimporting may duplicate groups; legacy incompatible schemas fail closed. Actual blur depends on Windows composition, system accessibility settings and GPU support. Mica Glass is a translucent acrylic-based approximation, not native opaque Mica.

The native release is published only after the Windows build, regression tests and integrated GUI checks succeed. SHA-256 checksums are included.
