# Daste Alpha 27
- Native executable built as Daste.exe, including launchers, version resource, CI and future updater.
- Daste.Settings / [Daste], HKCU Software\Daste, Daste AppData/temp, separate main and elevated paste mutexes and hotkey atoms.
- First startup copies and converts the old portable profile in the same packaged directory without deleting the original; drops stale MainhWnd and verifies target executable identity before forwarding messages.
- Fresh databases use Daste.db; previous explicit database path and portable Ditto.db remain compatible. No automatic opening of globally installed Ditto database.
- Primary hotkey ID corrected to valid application range and Win modifier migration supported.
- **Manual transition from Alpha 25 or earlier:** exit Daste and Ditto; back up the current directory and any externally configured database. Extract this ZIP over a copy of the old portable installation, do not overwrite data, rename old Ditto.exe to Ditto.exe.legacy, then run Daste.exe or Start-Daste.cmd. The old updater cannot install a package with a renamed executable; future Daste.exe updates use the new updater. If the old Daste startup entry still points at Ditto.exe, toggle Start with Windows off/on in Daste settings. Do not rename the separately installed original Ditto.
- Existing database format is unchanged. If both products are explicitly pointed at the same DB, concurrent writes are not supported.
- Windows build and real desktop acceptance must succeed before publication. No result is claimed yet.

- Added actual portable-profile migration smoke check and preservation assertions for both old and new profiles; Windows results pending.

- CI runs 46839742049, 46842316008, 46842602363: compiled successfully; stopped at stale 13 DIP radius assertion (current default 14 DIP). Latest run verified Daste.exe startup and isolated profile migration. Updated both UI integration and unit assertions; full rerun required before release.
