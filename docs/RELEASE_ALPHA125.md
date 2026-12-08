# Daste Alpha 125 — manual text synchronization preview (Windows x64)

Prerelease v0.1.0-alpha.125; native update protocol 125. Not stable V1.0.

## Changes since Alpha 124

- First manual text transfer from a selected local Daste history card to the history of an explicitly trusted Windows peer. Both endpoints must approve each one-shot operation.
- Reuses pinned mutual TLS and the existing background worker. The existing connection test is retained.
- Protected outbox and receiver quarantine; sync sidecar schema v8, preserves existing device identity and trust. Received Main/Data and an encrypted exact-event receipt are committed in one history transaction.
- Exact Applied ACK releases only the matching pending sender item. Lost ACK/replay does not reinsert the same event. Imported clip IDs are rejected by the selected-record sender.
- Native context menu Send text to device; Secure sync / Device preparation / Device transfer / Receive one text clip. Progress, cancellation and asynchronous history refresh; Chinese/English labels.
- Existing ordinary history DB only, with physical file identity binding, separate sidecar and worker-owned handles. No remote write to the operating system clipboard.

## Two-PC acceptance

1. Back up each PC's Daste profile and history (including sync sidecar). Install Alpha 125 on both PCs. Prefer a simple test string copied in Notepad; the source record must contain exactly one CF_UNICODETEXT format, at most 1 MiB. The UI text category alone does not guarantee this.
2. On both PCs open Secure sync and independently compare the other PC's full device ID and SHA-256 certificate fingerprint. Add and approve reciprocal trust in Device preparation.
3. Determine the receiving PC's own LAN IPv4 address using ipconfig. Make sure the PCs can reach one another; keep the firewall enabled and do not expose the port to the Internet.
4. On the receiving PC choose Device transfer / Receive one text clip, select the sender, enter the receiving PC's IPv4 and port (default 42620), and confirm. Wait for Listening.
5. On the sending PC right-click the selected text card, choose Send text to device, choose the receiver, enter the same receiver IPv4 and port, confirm within the receiver's 30-second window. Both must approve the same transfer. Prepare the sender first if needed, but start the receiver listening before the sender connects.
6. Expect Text delivered on sender and Text saved to history on receiver. Close the receiver settings to see its updated history. Paste the received card into Notepad and compare the full text. The system clipboard should not change merely on receipt.
7. Try a new distinct text record in the other direction. Repeat with a cancelled or failed attempt; the same pending source snapshot may be retried subject to backoff. A successfully delivered source clip is currently not requeueable. The connection closes after one attempt.
8. If transfer is denied, verify exact reciprocal trust, correct endpoint, single supported format, unmodified local clip, and unchanged history DB file. Mixed-format clips and imported clip IDs are intentionally rejected. Private-network firewall policy may require owner configuration. Do not disable firewall or alter the database manually.

## Validation and limits

CI #301 (48101889327) passed 65/65 native tests, both Windows Release x64 builds, native panel checks and Linux/macOS portable-core jobs. Real Windows CNG/Schannel TLS fixture exercises independent history and sidecar stores, exact selected text transfer, rollback, lost ACK/replay, wrong CRC, profile mismatch and imported-ID rejection. Release packaging must repeat existing verification gates. Interactive dialog flow and physical dual-PC acceptance are not covered by these worker fixtures.

Manual single-item Unicode text only. No automatic continuous synchronization, persistent listener, multi-format transfer, reconnect, discovery, cloud relay or clipboard overwrite. Sidecar is bound to one physical history file; profile replacement/rebind is not supported yet. The protected history receipt store is bounded at 4096 items / 64 MiB and fails closed on quota; no automatic receipt purge. The ordinary history database is not fully encrypted. CRC is a stale-record check, not cryptographic preview verification. No macOS/Android application is included.
