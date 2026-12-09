# Ditto adapter boundary

HistoryReader.h implements a standalone worker-owned read-only SQLite connection using the pinned upstream Main schema. It supports literal summary search and ID-based pagination, not upstream clipOrder/sticky ordering. It is used by the standalone HistoryProbe worker, not yet by IClipboardService or the production Ditto window. HistoryProbe keeps record IDs and cursor pages (100 rows); Windows remains untested. Fixture tests pass on Linux; a real Ditto DB and Windows are untested.

Upstream integration points inspected: CQPasteWnd::OpenID (src/QPasteWnd.cpp) delegates to CProcessPaste (src/ProcessPaste.cpp), including OLE rendering, ignore-clipboard marker, mark-as-pasted, and optional target activation/paste. Reuse that path instead of rebuilding clipboard serialization. Do not treat CProcessPaste::DoPaste's return as proof that the target received content. UI thread must validate the saved target HWND before paste and avoid misdirected keystrokes. Copy-only must disable both send and target activation; integrate against actual MFC/OLE ownership before shipping. Deletion must use upstream semantics; MainDeletes trigger stages removal and later cleanup. No destructive adapter is enabled.

Fifth round: DittoOperations.h and EmbeddedHistory.h provide opt-in in-process source integration. Native CProcessPaste copy-only loads original or plain text, guarded paste requests reuse the upstream keyboard sender only after focus checks; CClipIDs::DeleteIDs is used after confirmation. No delivery guarantee, no Windows build yet. See docs/EMBEDDED_PANEL.md.


## Alpha 120: repository facade

`DK/Storage/HistoryRepository.h` is the platform-neutral query/mutation contract. `DK/Adapters/DittoHistoryRepository.h` composes the existing read-only `HistoryReader` and transactional `mutateClips` adapter. The embedded production panel now calls the facade for paged queries, detail reads, and favorites/pin/board/order/delete mutations. Rich preview DTOs remain an adapter extension; this increment does not claim that the renderer or native clipboard layer is cross-platform. It does not alter Ditto schema or migrate a live database. Query connections are read-only and worker-owned; each mutation uses a short-lived writer connection with `BEGIN IMMEDIATE`.


## Retired as a product dependency

The Ditto adapters in this directory describe the previous embedded implementation only. They are not part of the new standalone runtime and must not be added to `Daste::Core` or `DK/Standalone`. The new product stores its own history and payloads. A future importer may read a backed-up Ditto database once and write into the Daste schema; the running application will never use a Ditto database as its live repository.
