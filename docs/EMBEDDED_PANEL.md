# Experimental in-process Daste panel

Unlike the standalone probe, the new header is compiled into the Ditto main application by scripts/stage_daste.py. Original vendor submodule remains unchanged. The staged build reuses Ditto capture, database, OLE formatting, tray, registered hotkeys, and old UI. The new panel uses the pinned SQLite amalgamation (no second SQLite runtime), worker query, Direct2D HWND and DirectWrite.

Build in a Visual Studio Developer PowerShell with Git, Python, NuGet and required MFC/SDK:
```powershell
.\scripts\build-upstream.ps1
.\scripts\build-daste.ps1
```
The staged build remains upstream-named Ditto.exe; no new installer or branding yet. First close any original running Ditto instance and use an isolated backed-up test database/profile. Set `$env:DASTE_NATIVE_PANEL = '1'` before starting the staged binary to enable the experimental panel. Default off. Use the existing Ditto activation hotkey. F12 (when the card panel has keyboard focus) disables it for that session, next hotkey opens legacy UI. Reopen after DB changes; do not test on valuable records. The script refuses a dirty or unexpected checkout, stages only into a separate Git worktree; no CI.

Implemented source: search/pagination, card selection, Enter/double-click, Shift+Enter plain text, Ctrl+C copy-only, Delete with confirmation, original target HWND/focus/PID/thread validation and foreground check. CProcessPaste loads formats without sending keys; then the panel hides, attempts foreground restoration, verifies focus and calls existing SendPaste with a guard. If focus restoration fails, leaves clip copied only. Guard rejects configured elevated-paste helper and rechecks foreground/focus before sending. No claim of guaranteed delivery: Windows global keyboard dispatch still has a focus race and upstream custom send sequences may delay; must test and harden before enabling by default. Upstream OLE/DB operations on UI thread follow current Ditto behavior; may block and need measurement. Read-only history supports ordinary DB path; encrypted/unsupported DB may fail and needs explicit fallback. ID sort differs from original Ditto clipOrder; record identity can change after database restore at same path; do not restore while panel is open.

Legacy Ditto networking is not modified by this work; do not enable its auto-send/network while testing new sync. New Daste transport not implemented. Windows compilation, actual patch execution, hotkey, focus, clipboard formats, deletion, DPI/IME and performance NOT RUN; only static upstream anchor inspection. This is an integration candidate, not a release.
