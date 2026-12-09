# Daste Alpha 143 — native history and capture candidate preview

Based on Alpha 140. Shipping Daste UI, database, device trust and sync behavior remain on the integrated provider.

- Independent Win32 owner-thread message host and explicit native capture worker composition.
- Vendor-free capture coordinator with stable source checks, exact deduplication and durable local insertion.
- Versioned native SQLite database and read-only transactional Ditto history import with raw format preservation, metadata and unsupported-load rejection.
- Fixture tests verify storage, migration and host contracts. No production backend switch or automatic database migration. Native capture/format parity, full repository operations, migration of settings and sync receipts, physical-device acceptance and replacement of the MFC shell remain outstanding.

See docs/ALPHA141_143_NATIVE_HISTORY.md for scope and restrictions. Back up history before upgrading.
