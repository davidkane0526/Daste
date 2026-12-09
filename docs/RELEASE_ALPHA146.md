# Daste Alpha 146 — native backend composition preview

Based on Alpha 143, with native persistent repository, capture handoff, independent sync-history receipts and candidate runtime composition. Existing Windows UI, live history, paired devices and transport are unchanged. The application still selects the integrated Ditto provider.

- Native history schema v2 and repository search, pagination, favorites/pins, groups, ordering and guarded text editing with backup.
- Native local capture can hand off committed content to the existing mailbox contract; native sync store has transactional protected receipts and replay checks.
- NativeBackend and common panel data seam plus Win32NativeRuntime candidate, with tests and explicit listener authorization.
- No full legacy format, rich edit, migration, settings or UI host parity yet. No automatic database switching or physical dual-device acceptance. Back up history before upgrading.

See docs/ALPHA144_146_NATIVE_BACKEND.md for remaining gates.
