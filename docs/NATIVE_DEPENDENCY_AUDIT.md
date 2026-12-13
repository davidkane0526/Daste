# Native dependency and behavior audit

Evidence: [verified standalone package, 8328677](https://github.com/davidkane0526/Daste/actions/runs/48777170849/artifacts/16518504143), [binary replay](https://github.com/davidkane0526/Daste/actions/runs/48777170849/artifacts/16519273858), [pinned Ditto](https://github.com/davidkane0526/Daste/actions/runs/48777170849/artifacts/16520545505). New changes pending CI.

| Boundary | Native path | Remaining Ditto relationship | Remaining gap |
|---|---|---|---|
| Build | CMakeLists.txt DASTE_NATIVE_ONLY, cmake/NativeApplication.cmake | Vendor checkout not required, separate compatibility build | PE normal/delay imports and Acrylic bridge audited in package test. |
| Capture | Win32NativeCaptureSession, NativeCapturePipeline, Win32LocalNamedClipboardReader | Independent | Actual burst, raw bytes, source icons tested. Every external provider not proven. |
| History | NativeHistoryStore/Repository/SettingsStore | Read-only Main/Data/CopyBuffers, source/icon and shortcut schema compatibility | Source preserved, ID remap and native snapshot tested; new shortcut tests pending. |
| Paste | PayloadClipboardLoader, Win32ClipboardPayloadWriter, Win32PasteTarget, ClipboardSnapshot | Independent | Actual foreground paste and all 15 buffer actions tested. Complex RTF lists/images/fields/objects and arbitrary multi-format composition remain. |
| Shell and UI | NativePanelMain, NativeShell, EmbeddedHistory, LiquidGlass | Legacy option port and branches removed; settings use native keys only | Actual Explorer restart, history/settings dispatch verified; all modal tray actions not verified. |
| Shortcuts | NativeShortcutRegistry and history ID mapping | Import legacy shortcut metadata | Fixed slots tested; global record paste/open implemented pending CI; local-only and copy-to-group not implemented. |
| Sync | WindowsPeerConnection, native sync store, portable protocol | Independent protocol | Not interoperable with old Ditto peer protocol. |
| Legacy fallback | Removed: scripts/stage_daste.py, Ditto host adapters, vendor/Ditto, ditto-build and clipboard-parity jobs | None; see [license audit](LICENSE_AUDIT.md) | Old Ditto databases are still imported through ExistingDittoDb.h. |

Old release tags are kept. No production data touched. Runtime independence does not establish complete feature parity. Keep evidence tied to exact candidate SHA and artifact; never mark a skipped job as passed.

- Global copy-to-group runtime and direct packaged shortcut replay added after bdbed05 (pending CI). Verified baseline package: [48783178238](https://github.com/davidkane0526/Daste/actions/runs/48783178238/artifacts/16523635931). Local panel bindings remain open; integrated legacy build remains skipped.

- Panel shortcut scope/dispatch implemented pending CI. RTF list tables, fields and object embedding remain open; actual local shortcut and modal tray command verification remains open. Verified adc951e [package](https://github.com/davidkane0526/Daste/actions/runs/48807838596/artifacts/16537351913).

- RTF hexadecimal PNG/JPEG resource merge implemented; no claim of arbitrary object/list/field equivalence. Pending CI.
