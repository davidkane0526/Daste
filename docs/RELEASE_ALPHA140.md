# Daste Alpha 140 — history and capture boundary preview

Incremental architecture release based on Alpha 137. Existing Windows UI, configuration, clipboard formats, history database, synchronization protocol and device trust remain on the integrated production path.

- Main panel no longer directly references Ditto's global application object or Ditto operations namespace. Compatibility functions are selected by the application backend.
- Local capture commits use an explicit origin and observation contract.
- Manual and automatic transfer use an independent history-store interface backed by the existing validated Ditto history adapter. Source validation, durable replay receipts and sidecar binding remain.
- Portable and Windows regression tests cover the new boundaries. The old host and database schema remain selected; this is not a completed independent core, nor a macOS app. Real two-device and migration acceptance are pending. Back up history before upgrading.
