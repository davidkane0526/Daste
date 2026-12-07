# Alpha 115 — core boundary and acceptance

Baseline: Alpha 114 final CI run 47862752239 succeeded. Alpha 115 CI run 47872143262 passed native tests and both Windows builds, including the combined SQLite fixture.

## Existing reuse boundary

| Component | Dependency / porting status |
| --- | --- |
| DK/Core/TextModel.h, PairingSession.h, DeviceIdentity.h | Standard-library model and validation; audit identity provisioning separately |
| DK/Services/LatestQuery.h, BackgroundTask.h | Standard-library worker/task lifecycle; no HWND or OS clipboard dependency |
| DK/Adapters/SqliteWrite.h, ClipMutationJob.h, PreviewOverwriteJob.h | SQLite C API and existing Ditto schema; portable candidate, not a generic storage implementation |
| DK/Adapters/AdvancedSearch.h, OrderInsert.h, OrderSwap.h, PreviewSnapshot.h | Standard-library/SQL policy; preserve behavior and schema assumptions |
| DK/Adapters/HistoryReader.h | SQLite read adapter; Windows owner icon and WIC PNG paths remain conditional |
| DK/UI/Renderer/DibThumbnail.h, ThumbnailSourceCache.h | Standard-library bounded pixel conversion/cache; DIB is a Windows clipboard format |
| DK/Adapters/ExistingDittoDb.h, DatabaseMergeJob.h | Windows database discovery/publication and migration; need separate platform implementation |
| DK/Adapters/DittoOperations.h, DK/App/EmbeddedHistory.h | Win32/MFC/Ditto host; cannot be reused directly on macOS/Android |
| Windows clipboard capture, paste, focus, hotkeys, D2D/DWM, WIC, Schannel | Native platform adapters; not portable implementations |

Shared primitives are extracted from the preview job into SqliteWrite.h. No database schema change, no new dependency, and no change to the existing workflow. The Windows PCH SQLite contract stays intact.

## New integrated fixture

HistoryConcurrencyTest uses the real SQLite engine, separate WAL writer connections, production clip and preview adapters, production task gate and LatestQuery reader. It simulates capture via an independent SQL writer rather than the operating system clipboard. Verify all committed rows and payloads, distinct global order, consistent pin/ordinary layer snapshots, same-gate exclusion, successful drain and integrity_check. Prints aggregate wall time as observational CI evidence, not a UI frame-rate or real-machine target.

## Remaining risks and acceptance

* Existing native capture and paste use Ditto/MFC state. Actual concurrent capture/save and static duplicate-tracking metadata remain to be tested with live Windows clipboard events.
* Empty-board deletion and some platform actions remain synchronous. Large text format/CRC preparation and GPU resource upload remain UI-thread work.
* Explicit shutdown drains database workers; large merge shutdown latency and hard process termination require separate verification. Network jobs have separate lifecycles.
* Physical machine latency, memory pressure, 72-hour endurance, actual upgrade and dual-device sync remain NOT RUN by this fixture.
* macOS/Android native apps, OS clipboard permissions and platform-specific DB paths are not implemented. Do not call the Windows app cross-platform.

Next proposed increment: define a narrow platform clipboard contract with typed payload/result semantics and testable repository/service interfaces, retaining Ditto on Windows. Separate real-device acceptance from synthetic SQLite and protocol tests.
