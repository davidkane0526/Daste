# Physical HDR and device-sync acceptance — NOT RUN

The sampler scripts/Collect-DasteAcceptance.ps1 reads only numeric window properties from the current session, without clipboard contents, peer identifiers, network addresses or screenshots. Run it in a normal PowerShell window using the same elevation as Daste:

    powershell -NoProfile -File .\scripts\Collect-DasteAcceptance.ps1 -Seconds 120 -Label HDR -Output .\hdr-local.json

While it runs, open the panel, view a real tagged HDR image, open a root and cascading submenu, and open a message dialog. Toggle Off/Auto/On and move to an SDR monitor if available. For actual FP16 output, the applicable property Daste.HdrOutput / MenuHdrOutput / DialogHdrOutput must be 2; Daste.HdrImageOutput=2 means an actual image was presented in FP16. Value 1 is SDR. Missing means not observed, not pass. White level minus one is Windows SDRWhiteLevel; multiply by 0.08 for nits. Confirm visually that text and keyboard focus remain correct and that no region paints across card clips. Test native editing, IME candidate positioning, selection, shortcuts and high-contrast fallback separately. Native Windows editing is intentionally SDR. A readback or numeric property is not a measurement of the monitor's optical output.

## Two real PCs on separate networks

1. Install the exact same verified build on both PCs and record source commit/build. Connect both to Tailscale or your chosen private network. Do not send pairing secrets or real clipboard data in reports.
2. Create a one-use invitation on PC A and join from B. Select rich mode if both devices support it. On each PC, keep the Device sync status page open and run the sampler with a distinct label and local output. Numeric counters are encoded as count+1; absent properties mean no observed presentation. Compare deltas within the same process lifetime; counts reset on worker restart.
3. In a permitted editor, manually copy a unique synthetic marker on A (e.g. DASTE-TEST-A-001), confirm B shows exactly one matching new entry, then reverse direction. Repeat with a disposable image and safe formatted text; compare actual pasted formats and verify the original local copy is unchanged. Confirm disallowed app capture does not sync. If receive-to-clipboard is disabled, inspect history rather than the OS clipboard.
4. Disconnect/reconnect the private network, copy another marker while offline, and verify once-only eventual delivery. Restart the applications, confirm authorized automatic reconnection, repeat. Pause and resume, test revocation and ensure no new records arrive after revoke. Existing data is not deleted.
5. Record expected and actual text/image/format counts, timestamps, duplicate count, errors, and anonymized logs. Report failures with the relevant .log (and only if necessary .dmp) from %LOCALAPPDATA%\Daste\Diagnostics. Do not expose private clip contents. Report PASS, FAIL or NOT RUN per case; the collector by itself cannot prove data equality or network topology.

## Current limitations

Actual physical displays, optical measurement and the user's two devices are not available to the repository agent. These scenarios are not marked as passed by CI or this document. WIC HEIF/AVIF availability depends on installed codec extensions; profile-bearing and gain-map-only images are not decoded as native HDR by guessing.

## Alpha 190 and the follow-up candidate

- Published Alpha 190 is from `be5d97b89a8acd01c6df58d2d30b43f5c90425bf`. The Windows setup, portable ZIP and both SHA-256 files match [CI #517](https://github.com/davidkane0526/Daste/actions/runs/49136502665) byte-for-byte. Edge and Chrome (direct and automatic replay) passed. Word and Excel were blocked because the runner had no registered Office application. Older desktop Office evidence is not Alpha 190 evidence.
- A separate `published-upgrade189-190` job runs the actual published Alpha 189 updater with the actual Alpha 190 feed, on a disposable Windows VM only. Its JSON report is the acceptance record. A Linux PowerShell replay of genuine package bytes verifies file rollback and data preservation, but does not prove a Windows installation or physical interruption.
- The follow-up candidate includes diagnostic, synchronization order, format replay, HDR archive handling and updater changes. Do not interpret simulator, Linux CTest, cross-compilation or an HDR codec reference decode as a real Windows crash diagnosis, two-device sync test, or physical HDR result. Do not use an existing local database, user clipboard or installed app for CI simulations.
