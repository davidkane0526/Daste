# Alpha 106 performance and architecture audit

## Implemented
- Preserve core clipboard capture/DB commits while hidden. No history-refresh timer for hidden, iconic, closing panel. Dirty flag triggers the existing wake-time default-page request; visible refresh retry behavior retained.
- No animation timer from hidden/closing async query completion. Hidden WM_PAINT validates update region without entering GPU frame setup.
- Real Windows disposable fixture checks actual hidden clipboard commit, unchanged refresh-arm, page-generation and paint counters, same HWND reopened and exact stored payload, then cleans only verified synthetic records.

## Architecture observations
| Area | Current source structure | Remaining work |
|---|---|---|
| UI | Win32/MFC/Direct2D/DirectWrite, separate owned native edit surfaces | Retain platform-specific HWND/IME/compositor ownership |
| History read | LatestQuery single condition-variable worker, one pending and one result; reader opened per request; old result discarded | In-flight scan is not cancelled; benchmark large DB and then consider cooperative SQLite progress cancellation and query/index design |
| Capture/write | Ditto core commits, atomic coalesced PostMessage notification to UI, existing guarded edit transaction | Audit remaining synchronous UI mutation paths and move only where SQLite/COM ownership permits |
| Rendering | Persistent swap chain and live material companion; disposable caches trimmed after 10 seconds | Measure actual hidden GPU activity and per-display first-frame latency; don't destroy material on every hide |
| Remote UI | Explicit/default configured 15-minute remote check and short result polling; local file watcher | Separate necessary user-configured work from frame activity; not disabled in this change |
| Sync | C++ portable text DTO, SQLite outbox/inbox, TLS test foundation | Production device service and real two-device acceptance remain open |

Rust migration: retain Ditto capture/paste and Windows platform UI until stable. Define narrow portable service/DTO and storage/transport boundary; benchmark C++ baseline; prototype a Rust core behind an explicit C ABI only if ownership and tests support it. No Rust migration or new dependency in Alpha 106.

## Acceptance status
Alpha 105 RC1 published. Alpha 106 CI pending. No new release requested; program protocol remains 105. No quantitative CPU/GPU speedup, large database P95, physical hardware IME, or 72-hour endurance claim. No new branches or workflows.
