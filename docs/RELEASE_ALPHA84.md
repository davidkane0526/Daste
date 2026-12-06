# Daste Beta 2 — capture privacy hardening (third pass)

Internal version 84; existing numeric release tag retained for updater compatibility.

- Existing Settings > History > Application capture rules already provide include/exclude wildcard lists. In addition to the foreground filter, check the resolved actual clipboard owner executable against the same exclusion list before loading content. Unknown owner remains subject to existing foreground rules; this is not a guarantee against all apps or brokers.
- Keep a single clipboard sequence and owner through capture, retry and enqueue. Drop stale captures rather than queue content from a different clipboard generation. The retry retains the full original parameters and uses a fresh CClip. This intentionally favors privacy over retaining ambiguous or rapidly changing captures; delayed-rendered formats may be skipped.
- Preserve the existing user-controlled Honor clipboard ignore formats option. If enabled, explicit CanIncludeInClipboardHistory is accepted only when a valid DWORD equals 1; malformed or inaccessible markers fail closed. Existing ExcludeClipboardContentFromMonitorProcessing and Ditto ignore behavior retained.
- Native fixture writes real registered Win32 formats and CF_UNICODETEXT: exclusion, DWORD zero, and malformed marker, then ordinary copy and prior save/rollback tests. No external data, automatic credential recognition, retroactive deletion, encryption or network changes. Real-machine clipboard compatibility and direct actual-owner exclusion scenario remain to be verified.
