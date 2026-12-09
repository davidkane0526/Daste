# Alpha 138–140 history boundary increment

Baseline Alpha 137 release, CI 48334543139 all six jobs passed. Main metadata refresh a7e5afe. No new branch/workflow or parallel application.

## 138 — real UI dependencies
EmbeddedHistory.h no longer accesses theApp., dk::ditto::, or CClip static members directly. IEngineCompatibility selected by IApplicationBackend owns capture format read/write, language, legacy counters/network stop, board protection, count, preview notification and existence checks. Win32 target fallback stays at the host boundary. Remaining CGetSetOptions calls for legacy options, vendor message/resource/format/script helpers and host integration remain; zero direct global references is not zero Ditto dependency.

## 139 — capture submission and source
ICaptureCommitPort accepts a typed local commit and observation epoch, disallowing duplicates, remote imports, failure and excluded/unknown format sources. Existing AutoCaptureMailbox facade and actual staged CClip new-record path use this contract; legacy CClip still owns native format loading, database persistence and deduplication. Preserve existing sequence checks, exclusions, icon capture and capture policy. No second capture listener, no format change. Tests exercise explicit rejected duplicate/remote/failed, privacy, stale and valid commits. Native executable resolution remains in existing staged capture flow; planned extraction deferred to avoid a mismatched staging edit. No standalone persistence claimed.

## 140 — sync history storage
ISyncHistoryStore selects exact snapshots, inspects a pending source, admits validated formats and commits remote history with replay receipt. Both automatic and manual Windows transfer paths use DittoSyncHistoryStore; file identity, existing schema checks and SQLite handle ownership are inside that adapter. Existing transaction, encrypted receipt, protected inbox, exact peer trust, sidecar binding, no retransmission of imported records, PNG decoding and source revision rules remain. Actual SQLite tables are unchanged; this isolates, rather than migrates, the schema. Existing sidecar queue/authority adapters stay in place. Tests cover exact/changed/missing sources, denied forwarding, existing bidirectional/TLS paths. Physical cross-network acceptance and independent database migration remain open.

## Release
Alpha 140 publication requires existing build and regression gates. Production backend is still Ditto and the MFC host; independent capture/deduplication and persistent storage, format parity and safe migration/rollback remain necessary before removing it.
