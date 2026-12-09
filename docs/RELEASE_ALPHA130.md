# Daste Alpha 130 — portable sync architecture and reliability preview (Windows x64)

Prerelease v0.1.0-alpha.130; native update protocol 130.

This release packages the approved main architecture closeout, based on 6599b8bd1275d3bfc5d4fb3c9d8329073e6e0f29. It is the existing Windows integrated Daste runtime, not the separate standalone Alpha 142 experiment.

- Portable session orchestration, heartbeat and automatic delivery engine with explicit trust, queue, history, capture storage and transport ports.
- Separate Win32 capture handoff, authenticated transport adapters and opaque profile keys; common static core dependency boundary enforced at build time.
- Exact durable applied ACK, queue preservation across failures, replay and stale-history handling, and physical-history replacement checks.
- Existing Windows clipboard, history, pinboards, paste, device management, encrypted automatic synchronization and startup configuration retained.
- No wire protocol change (LIVE/1–3); existing history schema and trust settings retained.

The source closeout passed all five build/test jobs in run 48261859267. Publication repeats the existing full native, portable, Windows integrated, installer and updater gates.

## Acceptance and limitations

Back up both PCs' histories and sync sidecars before upgrading. Use reciprocal verified device enrollment and the same supported synchronization mode on both PCs. Automatic text and optionally PNG/DIB transfers are restricted by the application and format allowlists. Incoming clips enter history; they do not overwrite the OS clipboard. Private IPv4 endpoint validation does not currently admit Tailscale CGNAT addresses; use reachable trusted private networking only. Physical two-PC testing, remote pairing usability, long-duration running and native macOS/Android applications remain open. No cloud relay or unauthenticated fallback.

See docs/RELEASE_ALPHA129.md for the existing device configuration and acceptance procedure.
