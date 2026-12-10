# Daste Native — Alpha 166 compatibility preview

Independent Windows x64 candidate. It compiles without a Ditto checkout, MFC runtime or the legacy live sync history provider. It is a separate installation, not an in-place upgrade. Full desktop compatibility has not been signed off.

- Exit other Daste and Ditto instances. Keep the original database and installation for rollback.
- Run DasteNativeCandidate.exe. The native database is %LOCALAPPDATA%\DasteNative\History.db. First startup asks for approval of an exact application allowlist.
- For a new native profile, use --import "path\to\Daste.db" to import a closed legacy database without overwriting it. An existing native profile is never replaced. Old pairing grants are not migrated.
- Enable richer local capture with --fresh --local-formats --allow "notepad.exe;WINWORD.EXE;EXCEL.EXE;POWERPNT.EXE;explorer.exe". Approve the displayed policy. The extended grant is remembered for the exact profile and allowlist; --basic-formats explicitly revokes it on approval.
- Extended capture supports named HGLOBAL/IStream, bitmap, palette, metafiles, bounded indexed virtual files and migrated embedded file content. Local bound: 512 entries, 256 MiB, up to 256 virtual files. Owner-display and raw legacy handles are not replayed. Old Ditto remote-file fetching is not supported.
- The secure sync wire keeps its established narrow format and privacy restrictions. Other formats remain local. Fresh explicit pairing is required.
- The standalone program has no legacy release updater. Do not install legacy release updates over it.

Build: powershell -ExecutionPolicy Bypass -File scripts/build-native.ps1
The optional -WithAcrylic packages the independent Windows App SDK bridge. CI checks installed startup and PE imports, and archives DasteNative-alpha166-win-x64.zip with source commit and SHA-256. This is a test artifact, not a formal tagged release. Actual Office/Explorer and two-PC acceptance remain required before deleting the older compatibility source and distribution path.

Final cutover candidate: Windows default CMake builds the independent target, without vendor checkout. The complete regression suite remains available with explicit DASTE_NATIVE_ONLY=OFF. CI publishes a named **DasteNative-alpha166-win-x64** test artifact for 14 days after successful standalone package checks; it is not a formal Release or an old-updater payload. Mixed-format previews use a local-only projection. Actual desktop Office and Explorer interoperability and physical peer tests remain outstanding.
