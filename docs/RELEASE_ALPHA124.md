# Daste Alpha 124 — authenticated LAN connection preview (Windows x64)

Prerelease v0.1.0-alpha.124; native update protocol 124. Not stable V1.0.

## Changes since Alpha 123

- Manual authenticated connection test in Secure sync / Device preparation. Select an already trusted peer, choose listening or connecting, specify the IP address and port, and explicitly confirm.
- Numeric IPv4 listener bound to the chosen interface rather than all adapters; cancellable TCP and pinned mutual TLS. One-shot encrypted control exchange includes both device identities and does not send clipboard contents.
- Background worker owns its SQLite sidecar connection, certificate and sockets. Current persisted identity and peer trust are rechecked during the probe. Revocation and cancellation fail closed.
- C++17 host-facing interface with separate C++20 network implementation. No project-wide compiler standard or PCH change.
- Corrected CNG certificate key usage and key provider metadata. Legacy metadata normalization uses a detached certificate context without changing DER, fingerprint or persisted private key. Actual installed Alpha 123 upgrade compatibility remains a physical acceptance item.

## Two-PC connection acceptance

1. Install Alpha 124 on both Windows PCs; back up each existing Daste profile and history first.
2. Open Secure sync settings on both PCs. Independently verify the full local device ID and SHA-256 fingerprint on the other screen. Add and verify/trust each other in Device preparation.
3. On the first PC, determine its own LAN IPv4 address with ipconfig. In Device preparation / Connection test, choose the trusted second PC, select Yes (listen), enter the first PC's own IPv4 address and port 42620, then confirm.
4. On the second PC, choose the trusted first PC, select No (connect), enter that same first-PC IP and port, and confirm within the listener's 30-second window. Both should report Verified / disconnected. Clicking the connection row again cancels a running attempt.
5. If blocked, check private-network firewall policy, network reachability, exact reciprocal trust and matching port; do not disable the firewall or expose the port to the Internet. No firewall rules are automatically created. A completed probe closes its sockets; it does not mean a persistent connection is online.

## Validation and limits

CI #296 (48072361706) passed 64/64 native tests, Windows Release x64 builds, integrated panel startup/history/Pinboards checks and Linux/macOS portable core jobs. The new network fixture uses two independently generated application CNG certificates and separate persisted trust stores; tests cover verified connection, unconfirmed/forged/untrusted denial, cancellation and revocation. The release candidate must repeat the existing package, installer and updater gates. No physical two-machine or manual connection UI acceptance is claimed.

This release is connectivity only. No clipboard transmission, persistent listener, auto-reconnect, incoming clipboard overwrite, cloud relay or Internet discovery. The automatic sending and receive-to-clipboard switches remain disabled. Alpha 125 targets the first actual text exchange, with explicit approval, durable receipt and loop suppression.
