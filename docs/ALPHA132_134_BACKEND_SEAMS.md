# Alpha 132–134 incremental backend seams

Baseline Alpha 131 release, followed by the successful focus extraction c42c774 (CI 48319706338). No parallel executable, no migration of the live history schema, no synchronization protocol change.

## 132: application composition and settings
- Daste-owned profile keys use ISettingsStore (UTF-16 strings, signed 32-bit profile integers); active history location uses IHistoryLocation. Current backend wraps the existing keys and profile selection, avoiding settings migration. Legacy vendor engine options still remain on CGetSetOptions.
- DK/App/DittoBackend.h is the existing host composition seam for these settings, history view and clipboard-load ports. MFC compatibility bridge remains there, not in the public interfaces. Existing lifecycle/tray and protected engine controls still need later stages.
- Prior focus target extraction remains in Win32PasteTarget and IPasteTargetPort.

## 133: history views and edits
- IHistoryViewRepository extends existing history query/mutation contract with pinned/ordinary page, detail and owned edit values. Thumbnail, file list and preview revision DTOs no longer live in the concrete SQLite reader/renderer implementation. No native handles or SQLite handles in the contract.
- The integrated panel obtains history through the provider factory, including search, pinned groups, favorites, mutations and preview save-as-new/overwrite. Legacy CRC/description computation remains in the provider's owner-thread preparation; worker writes retain existing transactions and backup/conflict behavior.
- Existing SQL adapters still implement the Ditto schema. Sync receipt SQL, import, existing manual editor and other vendor engine settings are not a generic new repository. This stage establishes seams, not an independent history database.

## 134: clipboard boundary
- The production UI obtains IClipboardLoadPort through the composition seam rather than constructing a Ditto load adapter itself. Existing CProcessPaste is retained for arbitrary formats, script hooks, multi-copy and ignore-capture semantics.
- IClipboardCaptureSource and IClipboardPayloadWriter expose owned snapshot/write results; vendor-free Windows clipboard-change listener and OLE IDataObject writer are independent candidates. Reader/writer test uses a mock OLE endpoint, including format enumeration, byte fidelity and permission failures, not the real system clipboard. Native writer rejects ANSI-only/source locale ambiguity rather than corrupting it; file lists/custom formats remain unsupported by portable ClipboardPayload. The existing production provider preserves these formats.
- Native source still needs source/privacy policy, deduplication, commit ownership and loop suppression integration before it can replace production capture. Do not activate it alongside the Ditto capture listener. No switch to candidate native write path until actual multi-format, copy-only, paste, self-capture, script and sync tests pass.

## Verification and next gates
Existing CI should compile the expanded portable API, real SQLite fixture and native OLE test without a vendor PCH, plus integrated app and Alpha 131 TLS regression. Full physical dual-device acceptance, production replacement of legacy capture/storage and removing Ditto references from settings/tray/lifecycle remain outstanding. No new branch or workflow. Keep Alpha 131 release immutable until a verified increment is explicitly packaged.

Provider review: IApplicationBackend and IHistoryReadSession now own the choice of implementation and worker-local cache/diagnostics; the UI no longer creates the concrete repository or its thumbnail cache. The only composition selection remains the current Windows host. No hot swapping or new binary ABI is claimed. Settings integer write reports the actual underlying BOOL result.
