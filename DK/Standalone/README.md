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
