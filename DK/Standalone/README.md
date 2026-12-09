# Daste standalone runtime

This target is a new product executable, not a patched Ditto build. It owns a Daste-only SQLite history file under the current user's LocalAppData folder, observes the Windows clipboard from a dedicated message thread, stores bounded native payload snapshots, exposes a searchable native history picker, and restores the selected formats before issuing Ctrl+V to the previously focused target. The first vertical slice supports Unicode/ANSI text, RTF, HTML, PNG, DIB/DIBV5 and file-drop blocks. It does not load Ditto libraries, read Ditto.db, use MFC, or require the vendor submodule.

The current UI is deliberately a functional native Win32 shell, not the final Daste glass UI. Pin/favorite controls, rich previews, thumbnail decoding, board management, settings, updater, multi-device sync integration, macOS and Android frontends remain follow-up work. Existing Ditto history will be supported only by an explicit one-time importer into the Daste schema; Ditto will not be a runtime storage backend.

Build on Windows with:

```powershell
vcpkg install sqlite3:x64-windows-static
cmake -S DK/Standalone -B build/standalone -A x64 -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_INSTALLATION_ROOT/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows-static
cmake --build build/standalone --config Release --parallel 4
ctest --test-dir build/standalone -C Release --output-on-failure
```

## Alpha 132

The new standalone runtime starts in the tray, uses Ctrl+Shift+V (or tray icon) and a persistent hidden panel. Exit from the tray menu. HistoryWorker owns SQLite access after startup; the clipboard listener submits bounded payloads, queries are coalesced and stale results ignored, accepted captures drain on normal exit. Paste uses the common FocusPastePolicy plus exact native target and clipboard-sequence validation. It cancels on focus/clipboard changes or timeout; clipboard restoration cannot guarantee rollback if a native SetClipboardData call fails partway through. Theme palette and DWM rounded corners are reused; the full card/Direct2D/acrylic renderer, settings, import and sync remain pending. No legacy DLL is required.

The CI-only native clipboard roundtrip test uses `DASTE_TEST_NATIVE_CLIPBOARD=ON`; this option deliberately changes the test session clipboard and is disabled by default for local builds. Paste rechecks the source clipboard sequence while holding the clipboard open and checks the resulting sequence and owner before injection. Actual end-to-end cross-application paste and tray interaction require Windows desktop acceptance.

## Alpha 133

Independent Direct2D/DirectWrite card rows reuse the Daste palette, with native keyboard/scrolling and a fallback renderer. Right click a card to pin, favorite, delete or preview; use Space or the Preview button to open the embedded preview. Preview and mutations are processed by the history worker. Supported previews: bounded Unicode text, passive HTML, file names and bounded DIB/PNG. No active content and no file access. The real glass/acrylic composition, advanced cards and full UI parity remain pending.

### Standalone settings (Alpha 134)

From Alpha 135, the history panel also offers Solid, Acrylic and Mica. Acrylic and Mica use Windows 11 system backdrops starting with build 22621. Solid remains the default for existing and new profiles. The panel falls back to solid if the system backdrop is unavailable or high contrast is on.
Open Settings from the tray or selected-card context menu. Save persists the independent dark/light palette, panel width (360/460/560 DIP), and deactivate-hide option under the current user's Daste Standalone registry key. Cancel does not apply changes. Native controls remain native; acrylic/Mica and full visual parity are not implemented by this increment.
