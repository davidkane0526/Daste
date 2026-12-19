# Daste standalone updater recovery

This is the new **source** protocol, not a claim about any published binary.
Alpha 186–190 installations run the updater that is already on disk for their
first upgrade. It cannot retroactively gain this protection. Both ends of the
new protocol must be installed before testing a managed update. A portable ZIP
still requires a manual upgrade. Do not put the installation in a profile directory.

## Transaction and rollback

1. The updater and startup cleanup share the legacy session mutex and an exclusive
   per-installation file handle. An empty `.daste-update.lock` is intentional; it
   is not a backup. Setup has its own mutex, also checked during recovery.
2. Downloads use a private temporary directory. Both the checksum and installer
   have byte limits and stream timeouts. Their exact paths are cleaned on normal
   exit, including failed downloads; unknown contents and other TEMP folders are
   not recursively removed. SHA-256 is not an independent publisher signature.
3. A same-volume `.daste-update-<32 hex digits>` directory records the root,
   versions, allowed old files and hashes. The rollback copies are verified before
   asking the host to exit. A second verification precedes the install marker.
   The opt-in installer writes its packaged file manifest before replacing the app.
   The manual installer does not create a transaction.
4. Success requires matching installed hashes, the expected version marker, the
   Acrylic smoke test, and a successful history frame from the same new PID and
   compiled version followed by a 2.5 s survival check. A valid empty history
   counts; setup exit code alone never commits. An unready live app or setup
   is not killed or overwritten.
5. On failed startup with no live process, the updater checks all affected bytes
   before moving anything. It parks only known target bytes and restores matching
   originals by same-volume renames, ending with the executable and version marker.
   Replaying either side of an interrupted rename is supported. Foreign bytes,
   changed backups, reparse points and missing evidence stop recovery. No live
   directory is recursively removed. This is a **program file** rollback,
   not a restoration of Inno's uninstall database, registry or shortcuts.
6. Resolved workspace cleanup checks the journal and every remaining file hash
   before removing a file, then deletes empty directories only. Legacy portable
   SHA-256 plans with one valid commitment or rollback marker are recognized.
   Pre-journal directories, stray or altered files, old unmarked TEMP folders,
   manual backups and uncertain transactions are retained. The updater does not
   manage history, favorites, profile data, UI overrides, sync identity or certificates.

## Interrupted update

Close Daste normally, make sure setup has exited, then run **Windows PowerShell**
from the installation directory:

```powershell
.\DasteUpdate.ps1 -RecoverPending
```

If the root script is unavailable, use the matching transaction's
`Recover-DasteUpdate.ps1 -RecoverPending` instead. Use only the helper created
by your own update. The command refuses multiple pending transactions. Do not
delete or combine workspaces, overwrite conflicts, or launch either copy during
recovery. Restart normally only after successful recovery. If the error names a
conflict, keep the workspace for inspection rather than forcing replacement.

`DasteUpdate.last-error.txt` and `DasteUpdate.last-success.txt` contain the latest
outcomes. `DasteUpdate.last-cleanup.json` records removed workspaces, logical
file bytes removed (not filesystem free-space delta), retained count and reasons.
Run `.\DasteUpdate.ps1 -CleanupResolved` to retry pruning safe entries.
A hard process kill can leave a partial download in TEMP; the updater deliberately
does not purge arbitrary historical TEMP folders.

## Reproducible checks

```powershell
powershell.exe -NoProfile -NonInteractive -File scripts/DasteUpdate.ps1 -SelfTest
python scripts/test-daste-update-packages.py <directory-with-the-four-verified-release-ZIPs>
```

The second check pins GitHub SHA-256 values for the exact
[157](https://github.com/davidkane0526/Daste/releases/tag/v0.1.0-alpha.157),
[158](https://github.com/davidkane0526/Daste/releases/tag/v0.1.0-alpha.158),
[189](https://github.com/davidkane0526/Daste/releases/tag/v0.1.0-alpha.189) and
[190](https://github.com/davidkane0526/Daste/releases/tag/v0.1.0-alpha.190)
Windows x64 ZIPs. It reconstructs the portable journal and replays new-protocol
file recovery with authentic package bytes. It does not run any downloaded
executable, read a user profile or claim to have obtained a user's historical
workspace. On POSIX it also checks a link and, when unprivileged, read-only
backup recovery. The packaging smoke adds an opt-in transaction manifest check
without replacing the existing manual update/reinstall tests.

Separate Windows acceptance still requires two builds that carry the new
protocol, a normal in-app upgrade, launch failure, a live unready process,
duplicate updaters, Windows file sharing and ACL failures, actual interruption
and restart, and real historical backup directories when explicitly supplied.

---

## Archive: Alpha 103 portable updater (not the standalone protocol)

Update transaction now records an immutable hash plan before moving any managed files. An independent recovery script is copied into the per-update workspace, including when the root updater is itself replaced. Existing clipboard databases, profile files and user UI configuration remain excluded. Dependencies first, executable next, version marker last.

After launch the updater requires both the expected native version and a successful actual history frame from the same PID. If the new process has exited or launch failed, verify the saved bytes, restore old managed files and restart the old executable. Never kill a live but unready process. Keep pending recovery if the process is running or bytes conflict.

To recover an interrupted future update: close Daste normally (check no instance is using this installation), find the matching .daste-update-* directory, run its Recover-DasteUpdate.ps1 with Windows PowerShell and -RecoverPending. The root DasteUpdate.ps1 also supports -RecoverPending. Do not delete the workspace or overwrite files manually. Recovery refuses multiple pending journals, reparse points and conflicting file hashes. It does not touch databases or profiles. Successful and rolled-back markers distinguish resolved transactions. No background update service.

CI: self-test covers simulated old-file rename, new-file rename, completed replacement without readiness, conflict refusal, repeat recovery, history preservation; real release package verification will exercise the durable path on a subsequent gated release. No real crash/power-cut or actual user-machine upgrade verified yet. Version 100's existing updater cannot retroactively use the new recovery logic for the first upgrade from 100; the new protection applies once the new updater is installed. SHA-256 is integrity verification, not an independent publisher signature. No new release requested in this increment.

### Alpha 103 Windows PowerShell compatibility correction
Run 47808415095: both Windows builds and UI passed; updater self-test rejected a recovery record before native CTest setup. Windows PowerShell 5.1 JSON array enumeration differs from modern PowerShell; normalize the assigned result, preserve explicit empty-string original hash for new files, assert three individual records round-trip, and report the failing record field and test stack. Prior generic error does not prove which field failed; rerun required. All original managed-path, duplicate and hash checks retained.


### Prior standalone cleanup and diagnostics
Resolved legacy .daste-update-GUID transactions were historically retained indefinitely. The standalone updater now prunes only positively identified committed or rolled-back legacy journals with recognized managed contents. Pending, unmarked, foreign or reparse-point workspaces remain untouched. Successful current transactions and resolved failed transactions remove their temporary copies; unresolved recovery data is retained. Startup requests the same cleanup under the old updater mutex. No database, manual backup or user UI settings are removed.

Local diagnostics are written to %LOCALAPPDATA%\\Daste\\Diagnostics, with bounded per-session logs and minidumps (not full memory dumps); old recognized files rotate at startup. Dumps may contain incidental private memory, so do not upload automatically. Runtime exit reasons distinguish capture failure, competing process, process scan uncertainty and actual unhandled exceptions. Process enumeration failure no longer triggers immediate termination; a same-session competing PID must be confirmed for six polls. Isolated deliberate crash fixtures verify the log and MDMP header (see docs/DIAGNOSTICS.md for levels, rotation, crash coverage and what to send). No physical crash root cause is asserted without user evidence.

A duplicate launch from the same executable path is ignored by the already-running host's periodic process scan (the startup mutex still rejects the duplicate). Logs and dumps remain local. The About dialog includes the diagnostics location; standalone CI preserves exact build PDB separately from the installer.
