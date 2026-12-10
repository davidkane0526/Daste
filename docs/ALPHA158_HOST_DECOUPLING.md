# Alpha 158 — portable native-trial lifecycle and path boundary

## Scope
- Move the native trial capture lifecycle into a UI-framework-free service state machine.
- Keep Win32 paths and capture exclusion in platform adapters; the shared session exposes UTF-8 paths only.
- Compile the service contract in the vendor-free portable core and exercise it on Linux/macOS/Windows.
- Preserve the current MFC panel, Ditto provider, source database, legacy startup settings, sync identities and existing UI.

## Lifecycle contract
The controller refuses activation when legacy capture is requested or connected, rejects invalid sessions, owns exactly one capture lease, rejects duplicate activation, verifies the worker after startup (including a worker that returns success but is not actually running), cleans up a failed partial start, and drains the worker on stop. It is a single-owner-thread coordinator; the capture implementation remains responsible for its own OLE thread and shutdown.

## Boundary changes
`INativeTrialSession` now exposes `historyPathUtf8()` and `sidecarPathUtf8()`; the service interface no longer contains `std::wstring`. Win32 archive dialogs and MFC convert paths at the UI edge. The legacy CopyThread exclusion flag is housed in `DK/Adapters/Win32NativeTrialCaptureGate.h`; the old service include remains only as a compatibility forwarding header. The portable core compiles the trial contract without including Windows or SQLite SDK headers.

## Explicit non-goals
No permanent default backend switch, no migration of existing startup trust or sync queues, no deletion of Ditto/MFC, no independent native UI executable, no macOS/Android capture or UI implementation, and no automatic merge of trial history into the original Ditto database.

## Validation
New platform-neutral controller tests cover legacy requested/connected denial, invalid session, partial-start cleanup, exclusive single-session ownership, unexpected capture termination, retry and repeated stop. Existing Windows integration fixture verifies the real native listener lifecycle still goes through the controller. Full Actions result and physical-device acceptance are recorded in the release/roadmap after CI.
