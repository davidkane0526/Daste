# Daste V1.0 Release Candidate 1 — Alpha 105 (Windows x64)

Native update protocol 105; prerelease tag v0.1.0-alpha.105. This is a Windows release candidate, not stable V1.0. The prior release remains immutable. All release artifacts must come from the verified source commit and pass the existing native/UI/packaging/install/update gates before publication.

## Improvements since Alpha 100
- Alpha 101: render target teardown/recreation guard, bounded frame recovery, same-window theme rebuild; persistent material desktop response tested through actual focus transitions with coherent samples.
- Alpha 102: backup and protected/full imports use private same-directory SQLite staging, FULL synchronous writes, quick_check, schema and sidecar validation, flush and no-overwrite publication. Committed WAL snapshot, competing destination and abrupt child process interruption regressions. No automatic live database repair or deletion of orphan partial snapshots.
- Alpha 103: updater writes durable managed-file hash plan before replacement, retains independent recovery script, verifies actual first frame and version, restores old managed files if new process has exited, refuses conflicting files or live process rollback. History/profile excluded. See UPDATE_RECOVERY.md in source archive.
- Alpha 104: stop hidden search timers and submissions, restore default query on wake, release disposable render caches after 10s hidden without destroying panel or material host; ten real hotkey/Escape cycles and cache restoration test.

## Verified development runs
| Stage | Passing run |
|---|---|
| 101 | 47792589108 |
| 102 | 47795959847 |
| 103 | 47812029813 |
| 104 | 47816223001 |

Alpha 104 short synthetic Windows fixture: GDI objects 37; USER objects 53 to 50; handles 380–382; private bytes 14364672 to 14385152. This is not an absolute memory ceiling, idle CPU measurement or 72-hour endurance result. RC1 release run must independently pass.

## Installation and recovery
Back up your active Daste database and profile while Daste is closed, before upgrading. Keep a copy of the previous program files. Obtain the online setup, offline setup or portable ZIP from the release; verify SHA256SUMS.txt. Installed and portable updates use their corresponding archives. Do not extract over a running instance. Version 100 has the older updater: its first upgrade to 105 does not retroactively gain the new transaction recovery protection. For this transition prefer a backed-up manual installation or separate disposable test profile; the new protection applies to subsequent updates made by the new updater.

If a future update using the new updater is interrupted, close all Daste instances at the affected installation. The corresponding .daste-update-* workspace contains Recover-DasteUpdate.ps1; run it with Windows PowerShell and -RecoverPending. Do not manually delete recovery files. Recovery verifies hashes and refuses ambiguous journals, changed managed bytes or running instances. A live but unready new process is not forcibly killed. Recovery restores program files, not database state. If recovery refuses, retain files and report the diagnostic.

## Manual acceptance — NOT RUN
1. Preserve a backed-up test profile; verify installer and portable start, version, current database, historic text/images/files, protected favorites, pins and groups. Verify original Ditto database is not modified by migration.
2. Test hotkey, original external caret paste, clipboard capture, search and Chinese IME candidate placement, real input composition, preview selection/editing, cancel/save and draft preservation; inspect settings and menus in both languages.
3. On both physical Windows computers test theme and material changes, repeated focus loss, modal/menu focus, first-frame transparency, corners, mixed DPI and monitor movement. Experimental HDR is off by default and session-only; only supported material modes 7 and 8 use calibrated scRGB FP16 when capability is confirmed. See RELEASE_ALPHA100.md for exact hardware scope. Unsupported output falls back to SDR. No claim of universal material/HDR compatibility.
4. Test update/rollback with a backed-up disposable profile, including a normal real two-version update, wrong package rejection and interruption at controlled boundaries. Verify retained data and original program recovery. No real power-cut test.
5. Run at least 72h on representative Windows hardware with typical capture/search/paste use. Log private bytes, GDI/USER objects, handles, idle CPU/GPU, cold/warm latency, hangs and crashes. Report any sustained growth or data loss. Short CI fixture is not a substitute.

## Scope exclusions
Secure sync is an offline/test foundation; no live production network service or automatic cross-device clipboard transfer. macOS/Android versions are not shipped. No independent publisher signature claim; SHA256 checks archive integrity. Experimental HDR and physical IME/focus compatibility still require real-machine acceptance. V1.0 stable release is not authorized by CI alone.

Please report Windows version, GPU, monitor/DPI/HDR state, selected material, exact reproduction steps, expected/actual behavior and relevant logs/screenshots without private clipboard contents.
