# Alpha 147–149 native platform and trial readiness

Baseline Alpha 146 passed all six CI tasks (48347231905). One main branch, existing workflow. Current shipping integrated host still selects Ditto. No parallel executable.

## 147 — platform implementations
NativeSettingsStore persists typed settings in native history, no implicit legacy consent or credentials import. NativeHistoryLocation and NativeEngineCompatibility provide native counts, existence and language. Win32NativePlatform owns native ports, startup, tray and activation shortcuts; native shell has owner-thread HWND, RegisterHotKey rollback and persisted slots, tray icon and explicit action dispatch. Position/save/buffer/text-only shortcut behavior, physical hook fallback, retry, Explorer restart and complete native settings/format filtering are not implemented. Capture status must be driven by the actual host; no false activation.

## 148 — explicit sync history selection and format subset
Existing Windows manual and persistent services can select the native history provider explicitly. Default is legacy; native requires explicit existing sidecar path, pinned distinct ordinary files and an existing matching physical binding. WindowsHistorySelection provides explicit preparation for an empty delivery ledger, not automatic rebind; retain old sidecar and old receipts. Existing TLS pinning, encrypted inbox/outbox and trust gates unchanged. The native runtime may pass the mailbox commit port. Explicit multi-selection plain text joins Unicode records with CRLF; original-format multi-copy, full ANSI locale, file/custom format write, rich edit and complete preview parity still unsupported. No claim that paired devices are automatically migrated; native selection is not exposed in the shipping UI.

## 149 — safe trial journal
BackendTrialPolicy and NativeTrialJournal persist prepared/armed/running/accepted/rolledBack states in native profile, bind source identity, reject transitions without explicit readiness. Interrupted running trial defaults away from native; rollback never deletes or modifies either source or candidate. Readiness flags must be determined by a real host, not supplied as fake successes. No shipping startup cutover yet, because the full native UI, capture, format, sync provisioning and migration acceptance gates are not met. No existing user database or settings modified. Native candidate data is retained, not automatically merged back.

## Validation
Existing fixture tests cover typed settings persistence, trial guards/crash/recovery, native platform compilation and denied shell activation, multiple plain text loading, and existing transport/storage regression. Actual native worker two-peer test and physical desktop shell/capture are outstanding. A passed legacy build is not proof of complete native parity.
