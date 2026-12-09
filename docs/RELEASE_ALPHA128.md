# Daste Alpha 128 — multi-peer automatic text and image synchronization preview (Windows x64)

Prerelease v0.1.0-alpha.128; native update protocol 128.

## Changes since Alpha 127

- Application-owned fleet supports up to eight explicitly trusted peer connections. Each listener has its own endpoint/port, independent authenticated session, heartbeat and reconnect lifecycle.
- Per-peer application allowlist and exclusion list. Exact executable basenames, semicolon separated; exclusions take precedence. Known password-manager and self owners remain blocked. Unknown owners, privacy exclusion markers and unsupported native formats fail closed. Basenames are a convenience rule, not executable authentication.
- Broader Unicode capture with ANSI/Locale companion formats. Automatic projection selects one safe Unicode representation or, with explicit image consent, one supported DIB/PNG representation. The original local history clip is unchanged.
- LIVE/3 automatic text/image mode over pinned TLS, TextV1 for Unicode and PayloadV2 for supported images, bounded frames and chunked sends. LIVE/2 text-only mode remains available. Both endpoints must select matching modes. No automatic downgrade.
- One committed snapshot can fan out to multiple eligible active peers with shared DPAPI ciphertext and independent delivery/ACK state. Pending records retry after reconnect; imported items and changed/deleted sources are excluded.
- Active-device status and pending, sent, received, skipped counters, last issue, confirmed automatic queue clearing, stop-all and startup-disable controls.
- Separate opt-in for restoring exact peer, endpoint, format policy and history profile at application startup. The worker verifies the existing physical history binding, current trust and certificate before connecting. Explicit stop-all clears startup authorization; revoke removes the peer's authorization.

## Physical acceptance

1. Back up local history and sync storage on every PC before installing Alpha 128. Verify both device IDs and full certificate fingerprints independently, and establish reciprocal trust for every direct peer. Use reachable private LAN IPv4 addresses only. Never disable the firewall or expose the listener publicly.
2. On B open Secure sync / Device transfer / Start automatic text sync (or Start automatic text and image sync). Select A, choose listen, enter B's own LAN IPv4 and port (42620 by default). Configure allowed and excluded app names, confirm sending/receiving consent. Select matching mode on A and connect to B's endpoint. Decline startup restoration until the basic test is successful.
3. Copy a new short non-sensitive text in Notepad on A; inspect B's Daste history and manually paste to verify. Repeat B to A. Keep the panel hidden during transfer. Existing received items should not overwrite the system clipboard or be automatically forwarded.
4. For images, explicitly allow the actual copying app (for example mspaint.exe if that is the clipboard owner). Choose text/image mode on both ends. Copy a small supported bitmap, check destination history, preview and paste. The first image policy is restricted to supported uncompressed DIB or limited PNG, max 8 MiB; some screenshots or app-specific representations may be rejected.
5. Add a third PC by opening Device transfer again and starting a second explicitly trusted connection. If B listens for both A and C, use distinct ports (for example 42620 and 42621). Verify a new B copy appears independently on eligible A and C; a text-only peer must not receive images. This is direct-peer fanout, not automatic transitive relay.
6. Disconnect one peer while keeping its service active; copy a new allowed clip, verify the other peer remains connected, then reconnect and verify delivery once. Open Sync status and queue for per-peer counts and issues. Confirm clearing pending automatic queues leaves manual queues and local history unchanged; new copies may be queued again.
7. Enable startup restoration only after testing, then exit and restart Daste on both PCs. Check online state and copy new text. Stop all background connections to disable startup restoration, or use Disable sync on startup to remove future restore permission without stopping current connections. Revoke trust and confirm that peer stops and cannot restore. Do not change the history file underneath a running service.

## Validation and limitations

CI #315 passed 70/70 native tests, Windows Release x64 builds and integrated panel checks, and Linux/macOS portable-core jobs. Real CNG/Schannel loopback covers automatic bidirectional text and DIB delivery with reconnect and manual queue isolation. Portable fixtures cover multi-target capture, fleet lifecycle, and startup record parsing. The native test is not proof of simultaneous physical multi-PC TLS fanout, actual clipboard ownership, image paste or startup behavior.

Up to eight direct peers, distinct listen ports, private IPv4 only. No discovery, Internet/cloud relay, arbitrary image formats, file transfer or automatic HTML/RTF. Capture compatibility depends on native formats and clipboard owner; there is no universal sensitive-content detector. Do not include sensitive applications in allowlists or copy secrets in approved applications. The 32-item/32 MiB transient mailbox and durable quotas are bounded; membership changes can discard transient unqueued observations. Queue purge applies to active peers, not history or manual queues; already in-flight data may finish. Edited/deleted snapshots may be skipped pending explicit purge. Ordinary history is not fully encrypted. Physical acceptance and long-duration reliability remain required before stable release.
