# Alpha 131 dependency audit and incremental replacement contract

Baseline main: 9a8d3213381330755d1f463f78053409294c3fef; Alpha 131 release 010593190746a413dfc3dfca2cd03baddceaba27, CI run 48315880029 passed. Physical two-PC cross-network acceptance remains pending. Do not replace the shipped UI or create a parallel executable. This audit is not a declaration of completed separation.

## Actual coupling map

Textual counts in baseline DK/App/EmbeddedHistory.h (4363 split lines): CGetSetOptions:: 341, theApp. 68, CString 43, dk::ditto:: 7, DittoHistoryRepository 3, GetDBPath 17. Counts are occurrences, not unique methods or functions. scripts/stage_daste.py contains 22 distinct src/ C++ source/header edit targets. The vendor submodule and staged MFC host are still required to build the integrated application.

| Area | Current implementation | Existing seam | Work remaining |
|---|---|---|---|
| Application lifetime | Staged CP_Main/MainFrm, NTray, MFC message loop, DB readiness and shutdown | SyncServiceFleet; host timers | IAppLifecycle/host notification and command routing; central composition root |
| Native UI | EmbeddedHistory.h, DK/UI Direct2D/DWrite/DWM/Acrylic | Independent renderer/layout/theme/animation | Remove global theApp, CGetSetOptions, vendor message IDs, concrete repositories from UI; preserve all visible features |
| Settings | CGetSetOptions, registry/profile, old option pages, vendor language and scripts | DasteProfileMigration | Typed ISettingsStore + IEngineSettings; distinguish Daste-only visual settings from backend controls, maintain existing key values |
| Capture | Ditto ClipboardViewer/CopyThread, Clip::Save, native format/OLE, commit hook | IClipboardCapturePort, IClipboardPayloadReader, ClipboardCaptureCoordinator, CaptureMailbox | Separate event subscription, source/privacy filtering, full native format snapshot, dedupe and commit ownership; independent Windows adapter; current native reader tests do not prove replacement of production capture |
| Load and paste | CProcessPaste via DittoClipboardLoadPort, target and focus logic | IClipboardLoadPort, FocusPastePolicy | Native focus port, independent payload writer and native format fidelity; keep clipboard staging distinct from actual paste dispatch |
| History | Ditto Main/Data/Types/CopyBuffers/MainDeletes and extra Daste metadata | IHistoryRepository, DittoHistoryRepository, worker-owned read/write connections | Complete typed page/detail/payload/edit/write/import/event contract. queryLayers/detail are still concrete adapter extensions, renderer DTOs and Windows thumbnails are coupled. Keep legacy deletion/retention/order semantics |
| Manual editor | WM_EDIT_CLIP, CClip creation/format writing | PreviewOverwriteJob | Typed edit/create/script operations, no vendor UI invocation except via compatibility adapter |
| Shortcut/tray | DasteHotkeyManager primary hotkey, g_HotKeys/CHotKey and vendor tray | ShortcutPolicy | IShortcutRegistry and tray commands; secondary keys, conflicts, profile migration |
| Sync | Daste LIVE/1-3, portable persistent engine, Windows pairing and native storage | SyncConnectionPort, SyncAuthorityPort, AutomaticQueuePort, AutomaticHistoryPort, CaptureStoragePort, PayloadProtector | Preserve protocol, isolate native invitation/identity/trust and profile persistence. ReceivedTextHistory/WindowsTextHistory still read/write Ditto schema, including physical DB binding and replay transaction. Replace both sides of that boundary before migrating storage |
| Legacy networking | Ditto network controls and counters still reachable in settings | Separate Daste secure transport | Audit actual enabled state; separate legacy compatibility controls, disable only after explicit migration and tests; no silent change |
| Import | ExistingDittoDb, DatabaseMergeJob, profile discovery | Separate jobs | Retain as explicit read-only source/migration adapters when runtime dependency is removed; do not mutate source database |

IClipboardService is an old narrow sketch, not the production composition root. Do not add a second umbrella interface with overlapping ownership. Use the proven narrow contracts and extend only when a production caller is migrated.

## Target composition (not new parallel app)

Daste UI / platform-native shells -> Daste application commands and view DTOs -> common policy/sync engine + narrow backend ports -> concrete backend bundle. Windows first uses a Ditto compatibility bundle, later a Daste-owned Windows bundle. macOS and Android use native clipboard, paste/permissions, key storage, background lifecycle and UI shell adapters. Same common core and protocol where appropriate; replacing one backend cannot make Win32 rendering run on another OS. For a future Rust or Swift implementation use a versioned C ABI/JNI or platform bridge with explicit memory ownership, not cross-compiler C++ virtual ABI.

Required contracts: history read/write/payload and event subscription, capture and clipboard write, paste target and dispatch, settings/profile scope, host lifecycle and capabilities, shortcut registry, device trust, authenticated transport, durable queue/receipt and platform crypto. Stable opaque IDs; explicit error/unsupported/permission/cancel outcomes; owner-thread affinity, worker lifetimes, no database handles/native windows across portable boundaries; preserve atomic receipt-before-ACK and no re-capture of imported clips. No blanket platform abstractions that expose CString, SQLite, HWND, CClip or Ditto schemas.

## Sequence and gates

1. Alpha 132: extract pure Windows focus/input from DittoOperations into Win32PasteTarget + IPasteTargetPort; actual UI calls use port; existing native target binding/layout stays host-specific. Continue with typed application/settings boundaries one small migration at a time. First change intentionally does not modify release version or sync code; validate on main via existing CI.
2. Expand history DTO/read/mutation/payload and commit-event seams; remove direct database and concrete adapter construction from UI. Keep schema and ID semantics until equivalent backend tests pass.
3. Migrate independent capture and clipboard writer, duplicate/format/privacy/retention rules, local and remote receipt paths. Prove text/image/HTML/RTF/file compatibility before changing default provider.
4. Isolate shortcuts, settings, lifecycle, tray, legacy network controls, and editor routing. Compose host via injected backend ports, not vendor globals. No changes to user-visible renderer/layout as part of this work.
5. Implement Daste-owned Windows backend incrementally, keep the old provider as a build/test reference until equivalent behavior is demonstrated. Switch only after data migration (backup, rollback, existing trust) and real clipboard/paste/upgrade/sync acceptance. Remove vendor build dependency only when all provider references are gone; retain required licenses.
6. Build macOS/Android native adapters against the same common policy and protocol; separate native UI/permissions. Do not claim mobile unrestricted background clipboard access.

Per change: compile and portable tests; integrated Windows native tests, clipboard/paste/hotkey/history/settings regression, unchanged Alpha 131 enrollment and TLS sync tests. Release only from verified main with matching version/source. No new branches/workflows, no forced history changes, no broad rewrite. Real cross-network two-PC acceptance and physical upgrade remain manual gates. Do not assign arbitrary separation percentages or claim success from mere interfaces.

## First extraction scope

Move existing Win32 target/focus/input code out of DittoOperations without changing the focus timing, selection restoration, identity and clipboard generation checks or input batch. IPasteTargetPort is compiled in the vendor-independent core closure; Win32PasteTarget contains Windows APIs only. The production UI uses the port for target operations but still uses the concrete native binding/handles for Windows layout. IClipboardLoadPort remains backed by CProcessPaste; this change does not replace clipboard writing or the MFC host. Add a native test compiling the adapter without the Ditto PCH and rejecting unbound target operations. CI verification pending.
