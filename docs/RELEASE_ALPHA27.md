# Daste Alpha 27
- Native executable built as Daste.exe, including launchers, version resource, CI and future updater.
- Daste.Settings / [Daste], HKCU Software\Daste, Daste AppData/temp, separate main and elevated paste mutexes and hotkey atoms.
- First startup copies and converts the old portable profile in the same packaged directory without deleting the original; drops stale MainhWnd and verifies target executable identity before forwarding messages.
- Fresh databases use Daste.db; previous explicit database path and portable Ditto.db remain compatible. No automatic opening of globally installed Ditto database.
- Primary hotkey ID corrected to valid application range and Win modifier migration supported.
- **Manual transition from Alpha 25 or earlier:** exit Daste and Ditto; back up the current directory and any externally configured database. Extract this ZIP over a copy of the old portable installation, do not overwrite data, rename old Ditto.exe to Ditto.exe.legacy, then run Daste.exe or Start-Daste.cmd. The old updater cannot install a package with a renamed executable; future Daste.exe updates use the new updater. If the old Daste startup entry still points at Ditto.exe, toggle Start with Windows off/on in Daste settings. Do not rename the separately installed original Ditto.
- Existing database format is unchanged. If both products are explicitly pointed at the same DB, concurrent writes are not supported.
- Alpha 27 Windows build validation: C++ compilation passed (0 errors); native unit tests passed 31/31; Daste.exe launched in the Windows runner; Direct2D render passed; isolated portable-profile migration passed and legacy profile hash remained unchanged; 48 history-card UI fixture passed. The full interaction suite and packaging job completed successfully on commit 6c050d2. Release publication initially stopped only because the git ls-remote freshness guard falsely rejected the current main SHA; this guard is replaced with an authenticated GitHub API comparison.

- Added actual portable-profile migration smoke check and preservation assertions for both old and new profiles; Windows run passed.

- CI run 46844644990: all build, native-test and Daste UI-test jobs passed; release archives were built and ZIP integrity checked. The release step failed only at a false-positive git ls-remote SHA guard. Replaced with authenticated GitHub API SHA comparison; a complete rerun is required before the release is considered published.
