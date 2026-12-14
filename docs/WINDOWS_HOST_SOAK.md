# Continuous Windows background-capture check

**Only on a clean, dedicated, unlocked Windows VM.** Disable clipboard
redirection and clipboard sharing with the host before starting. Use an empty
clipboard and no existing Daste/Ditto process or Daste profile. Do not use
a personal or production desktop. Requires a local console PowerShell -STA session and Python 3.9+ with
SQLite. From the repository, using a verified extracted Windows x64 package:

```powershell
$env:DASTE_DISPOSABLE_DESKTOP='1'
.\scripts\test-native-host-soak.ps1 -Executable C:\Fixture\Daste.exe -DisposableDesktop -ClipboardSharingOff -Minutes 4320
```

Start with a separate 2-minute smoke run on a clean snapshot. The script
launches the packaged program with its own new profile, text-only capture and
a single-source allowlist. It hides the panel, publishes synthetic text
every 30 seconds, checks the SQLite row count, order, source and title,
and records PID, private bytes, handles, threads and GUI resources. It does
not read clipboard contents and stops before overwriting another source's
clipboard. The VM retains synthetic data and any local diagnostics. Discard
the VM after reviewing evidence; do not upload the profile or raw dumps.

The printed local JSONL file is append-only during a run. Require the
expected executable hash, one process, no gaps or failures and a completed
record after at least 259,200,000 ms for the 72-hour capture check. Inspect
private memory and handles after warmup separately for growth. A shorter
run, an interrupted session or only an in-process storage test is **not**
72-hour acceptance. This does not test login, actual suspend/resume, HDR,
Office, cross-device delivery, or the cause of a historical user crash.
