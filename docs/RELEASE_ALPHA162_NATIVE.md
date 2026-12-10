# Daste Native — Alpha 162 (standalone preview)

This is the independent Windows executable with the existing Daste card panel.
It does not use the Ditto executable, MFC runtime, legacy profile or legacy database
for fresh native history. It is a separate distribution, not an in-place upgrade.

- Exit all existing Daste and Ditto instances first.
- Launch DasteNativeCandidate.exe. First launch offers an isolated database at
  %LOCALAPPDATA%\\DasteNative\\History.db. Confirm the exact capture allowlist.
  On subsequent launches the same physical profile and stored policy are checked.
- To change the allowlist explicitly, launch with --fresh --allow "notepad.exe;explorer.exe;WINWORD.EXE".
  Add --images to allow supported image payloads. Unknown owners and sensitive apps
  remain blocked; there is no wildcard capture. A different physical file is not
  silently adopted. The standalone file is never overwritten or deleted by setup.
- A previously prepared native archive remains accessible using --source "path to original Daste.db".
  That mode still uses the separately bound review journal, not a permanent migration.
  --forget clears the saved review selection; --fresh selects the independent profile.
- Native-only legacy features are marked unavailable rather than pretending they work.
  Native secure sync requires fresh explicit device trust and an isolated sidecar.
  Legacy sync grants and database IDs are not automatically migrated.
- Direct2D/Win32 material fallback works without the optional private Windows App SDK
  acrylic bridge. The -WithAcrylic build option packages the private SDK bridge.
- Do not install the legacy release updater over this separate package.
- Back up the native history and its separately bound sync sidecar while the app is closed.

Build from Windows x64 with CMake, MSVC, Python, and vcpkg:
`powershell -ExecutionPolicy Bypass -File scripts/build-native.ps1`.
For optional acrylic support add `-WithAcrylic` and ensure MSBuild is available.
No vendor submodule initialization is needed. The install-tree smoke test starts
the real panel with a temporary native fixture, verifies pinned/ordinary history,
clean shutdown and remembered profile restart. It does not read/write user
clipboard data, test cross-device transfer or prove GPU/material parity.

On a successful existing Windows CI run, the verified standalone ZIP and SHA-256 checksum are included in the `native-test-logs` artifact. This is CI evidence, not a tagged public release.


Alpha 166 compatibility preview (pending CI): launch --fresh --local-formats --allow "notepad.exe;WINWORD.EXE;EXCEL.EXE;POWERPNT.EXE;explorer.exe" and explicitly approve the local rich-data session. The additional mode is session-only. Named HGLOBAL/IStream, typed GDI and bounded regular virtual files are implemented; special legacy remote-file fetching and unrestricted formats are not promised. Arbitrary formats do not automatically sync. Retain your existing Daste installation and original DB until physical acceptance. The packaging label remains Alpha 162 until the native release/version gate is advanced.
