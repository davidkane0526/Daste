# Daste standalone runtime

DasteStandalone.exe uses Win32, Direct2D, DirectWrite and its own SQLite history at `%LOCALAPPDATA%\Daste\history-v1.db`. The executable runs independently of the Ditto submodule and MFC. The pinned upstream reference and the earlier Daste installation remain available for compatibility and recovery.

## Build and run

```powershell
vcpkg install sqlite3:x64-windows-static
cmake -S DK/Standalone -B build/standalone -A x64 -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_INSTALLATION_ROOT/scripts/buildsystems/vcpkg.cmake" -DVCPKG_TARGET_TRIPLET=x64-windows-static
cmake --build build/standalone --config Release --parallel 4
ctest --test-dir build/standalone -C Release --output-on-failure
```

Run `DasteStandalone.exe --open` to open the history panel on launch. After that, use the tray or the global shortcut, which defaults to Ctrl+Shift+V. Exit from the tray menu. Settings offers Solid, Acrylic and Mica, dark and light palettes, three panel widths and three activation shortcut choices. Windows 11 build 22621 and later supports the system-backed materials. The panel falls back to Solid when composition is unavailable.

Use a card's context menu for preview, text editing, pinning, favorites and Pinboard membership. Editing saves a separate plain-text item. The import command examines the chosen Ditto database and keeps source and destination snapshots before committing compatible data.

## Sync and updates

Open Secure clipboard sync from the tray. Pair both devices with independently checked fingerprints, then authorize a private IPv4 session. Supported captures from the allowed applications are sent only when explicitly enabled for the session. Images require separate consent. Incoming items enter history without replacing the system clipboard. The current dialog supports one running peer. See the development plan for remaining parity and physical acceptance.

Build local installer, ZIP, source archive and checksum assets with `scripts/package-standalone.ps1`, using an Inno Setup compiler and the exact source commit used for the executable. Setup installs into a dedicated per-user directory. The update action checks for a newer stable standalone installer and requires matching valid Authenticode signatures on the running executable and installer.

The `DASTE_TEST_NATIVE_CLIPBOARD` CMake option adds tests that exercise the actual clipboard and foreground window. Use it in a disposable interactive Windows session. Existing standalone history is protected by skipping the cross-process fixture on that profile.

- [Development status](../../docs/NEXT_PHASE.md)
- [Acceptance results](../../docs/ACCEPTANCE_TEST.md)
