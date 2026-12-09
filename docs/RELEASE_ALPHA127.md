# Daste Alpha 127 — automatic text synchronization preview (Windows x64)

Prerelease v0.1.0-alpha.127; native update protocol 127.

## Changes since Alpha 126

- Persistent mutually authenticated TLS connection, encrypted heartbeats, online state and bounded 0.5–30 s reconnect backoff. Private IPv4 endpoint only.
- Application-owned background worker survives hiding or destroying the history panel, cancels on active history change or trust loss, and joins on application exit.
- Runtime-only explicit automatic text consent for one selected trusted peer, independent of mere connection consent. Endpoint details are remembered, permission is not automatically restored.
- New successful local copy capture through the existing Ditto save path, narrow Notepad-only Unicode policy, explicit privacy marker and unknown-owner exclusion, bounded mailbox and encrypted durable queue. No historical scan.
- Sidecar v10 adds transactional automatic event scope, preserving manual queue and trust records. Manual and automatic claims, recovery and final ACK are isolated.
- LIVE/2 mutual opt-in protocol alternates bounded send and receive turns. Pending automatic text retries on reconnect; current source bytes are rechecked. Receiver saves to history using durable replay receipts, without overwriting the OS clipboard. Final Applied ACK follows history commit.
- Connection-only and queue-only modes remain available, as do Alpha 126 manual text and supported image/rich-text transfer when the background connection is stopped.

## Physical two-PC acceptance

1. Back up the Daste history and sync sidecar on each PC before upgrading. Install Alpha 127 on both. Verify device IDs and full certificate fingerprints independently and establish reciprocal trust. Use reachable private LAN addresses; do not disable the firewall or expose the listener publicly.
2. On PC B, open Secure sync / Device transfer / Start automatic text sync. Choose PC A, select listen (Yes), enter B's own LAN IPv4 address and a port (default 42620). Read and confirm automatic send and receive consent.
3. On PC A choose the same automatic text sync mode, choose PC B, select connect (No), and enter B's address and matching port. Both should report Online (automatic text sync). No need to keep the history panel open.
4. Copy a short unique non-sensitive text in Notepad on A. Open B's history and check for that text; manually paste it to verify. Repeat from B to A with another unique text. A received record must not overwrite the OS clipboard automatically.
5. First automatic capture policy accepts a positively identified notepad.exe owner, one native CF_UNICODETEXT format only, <=64 KiB and no privacy exclusion marker. Some Windows versions or Notepad configurations publish additional formats or a different owner. Such copies will be skipped; do not assume an online state proves clipboard capture succeeded. If no record arrives, report Windows/Notepad version and the exact transfer status. Use Alpha 126's manual mode for comparison after stopping the background connection.
6. Disconnect the network briefly while keeping both services running, copy new unique eligible text, then reconnect. Verify online state returns and the pending record arrives once. Check both directions and hide/reopen the panel during the test.
7. Click the Device transfer row to stop the active background service, and confirm. New automatic capture should stop. Restarting automatic sync requires explicit consent and can send previously approved pending automatic entries for that same peer/profile. Verify revoking trust stops the service and removes pending outbox deliveries for that peer.

## Verification and limits

CI #313 passed 70/70 native tests, actual Windows x64 builds, integrated panel gates and Linux/macOS portable core jobs. Real Schannel/CNG loopback fixtures exercise persistent connections, bidirectional history insertion, reconnection/offline replay and manual queue isolation. Native clipboard capture on two independent physical PCs has not yet been demonstrated; the loopback tests use seeded durable queue records, not actual Notepad copy actions.

One active peer, private IPv4, explicit runtime consent; no discovery, cloud relay, multi-peer simultaneous synchronization or automatic startup. Automatic transfer only supports the narrow Unicode policy; images, HTML and RTF remain manual. No secret detector: do not copy sensitive content in approved sources. In-memory mailbox and encrypted storage have quotas, so automatic delivery is not a guaranteed backup. Deleted or edited source records are skipped but stale queue entries are not automatically purged. Ordinary history itself is not fully encrypted. No automatic remote OS clipboard replacement. Physical acceptance and broader capture compatibility are required before a stable release.
