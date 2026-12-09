# Daste Alpha 129 — device management and synchronization reliability preview (Windows x64)

Prerelease v0.1.0-alpha.129; native update protocol 129.

## Changes since Alpha 128

- Public pairing code contains the device ID and full certificate fingerprint in one copyable value. It is not a credential or authorization: independently verify the full ID and fingerprint before approving trust.
- Remembered per-peer endpoint and application policy are separate from startup consent; canonical private IPv4 validation rejects invalid/public endpoints before starting persistent sync.
- Device management entry in the existing settings panel, with individual connection status, stop, pending automatic queue clear and startup-disable actions. Clearing a queue requires an active service for that peer. No independent full-screen management window.
- Capture diagnostics count accepted and rejected observations, reporting the most recent rejection category without storing clipboard contents. Accepted means admitted to the transient mailbox, not successfully delivered.
- Automatic fanout skips peers whose trust has been removed in the writer transaction; manual transfers retain all-or-nothing semantics. Revocation initiates cancellation and removes startup consent before the trust storage operation. Confirm actual revocation result.
- Queue clearing invalidates old transient capture tickets and coordinates durable writes/purge in background workers. Already transmitted bytes may finish; newly captured content may be queued again. Invalidation can discard pending transient observations for other peers.
- Definitely deleted source records can be removed from automatic outbox without inventing an ACK. Changed or temporarily inaccessible records remain subject to existing revalidation and retry.
- Portable endpoint/pairing helpers and transport-independent length-frame adapter, preserving the existing pinned TLS protocol.

## Acceptance

1. Back up local history and sync sidecar on each PC. Upgrade to Alpha 129. Existing reciprocal trust should survive. For a new peer, view the local public pairing code and paste it into the remote draft form, then verify the full independent fingerprint on the other machine before trusting it. Use private LAN IPv4 and distinct listener ports; never disable the firewall.
2. Start matching automatic text or text/image modes on each direct peer. Review the application allow/exclude policy and explicitly confirm transfer. Verify new non-sensitive copies arrive in the other history; manually paste to check content. Unknown native formats and privacy markers can block capture. Review Capture diagnostics if nothing arrives.
3. Add a third trusted PC and verify independent delivery from the same source. Disconnect one remote peer while retaining its background worker and verify the other still receives; reconnect and verify one delivery of queued clips. No automatic transitive relay.
4. In Secure sync / device preparation / Manage sync devices, select a trusted device and inspect endpoint, counts and latest issue. Stop just that device and verify other connections remain active. With a service active, clear its pending automatic queue and verify manual queue and local history remain unchanged. Do not assume already transmitted items are recalled.
5. Explicitly permit startup restoration for a tested peer, then restart Daste and verify the connection and capture. Disable startup for that peer without stopping other services; revoke it and verify pending deliveries and restoration permission are removed. Test with a backup rather than replacing a live history file.
6. Verify text/image paste and extended running on real PCs. Report observed capture rejection, connection phase and Windows/app version when a test fails.

## Verification and limits

CI #317 passed 71/71 native tests and both Windows x64 builds, integrated panel checks, Linux/macOS portable-core jobs. Windows loopback uses actual Schannel/CNG, three physical history files and simultaneous peer sessions, with one peer disconnected while another continues to receive. Portable tests cover framing limits, parsing, mailbox invalidation and device lifecycle. This is not proof of clipboard capture or multi-PC startup restoration in a real deployment.

Up to eight direct peers; private IPv4, distinct listen ports; no discovery, cloud relay, file transfer or automatic HTML/RTF. Format and source compatibility remain conservative. Known privacy exclusions are not a universal secret detector. Transient mailbox and durable queues are bounded. Ordinary history is not fully encrypted. macOS and Android native applications have not been implemented. Long-duration physical acceptance remains outstanding.
