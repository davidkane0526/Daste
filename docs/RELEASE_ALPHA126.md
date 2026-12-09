# Daste Alpha 126 — manual multi-format synchronization preview (Windows x64)

Prerelease v0.1.0-alpha.126; native update protocol 126. Not stable V1.0.

## Changes since Alpha 125

- Add explicit manual image and rich-text transfer using the DCP1 multi-format envelope over a distinct PayloadV2 protocol. TextV1 remains available for pure Unicode text and Alpha 125 compatibility; no silent protocol fallback.
- Bounded segmented TLS transmission, exact peer authentication, protected outbox and durable receive quarantine. Sidecar schema v9 preserves local identity, trust and existing pending text records.
- Transactional history insertion retains supported native formats in one clip. Exact final ACK after durable history commit; replay and cross-protocol conflict checks, received-item forwarding prevention.
- Conservative format admission: Unicode text, uncompressed 24/32-bit BITMAPINFOHEADER DIB, restricted 8-bit RGB/RGBA PNG with complete WIC pixel decode, restricted passive HTML and allowlisted text-only RTF.
- Native card action Send image or rich text; Device transfer / Receive one rich clip. Bilingual status, cancellation and asynchronous history refresh. Receive does not overwrite the system clipboard.

## Two-PC acceptance

1. Back up the history and sync sidecar on both PCs before upgrading. Install Alpha 126 on both. Existing identity and trust should remain available; do not manually alter the databases.
2. Independently verify both full device IDs and certificate fingerprints; approve reciprocal trust if not already trusted. Use reachable private LAN IPv4 addresses, without disabling the firewall or exposing the port to the Internet.
3. Verify ordinary text with the existing Send text to device / Receive one text clip modes.
4. Copy a small screenshot or bitmap into the sending PC's clipboard so it appears in Daste history. On the receiving PC open Secure sync / Device preparation / Device transfer / Receive one rich clip, select the sender, enter the receiver's own LAN IPv4 and port (default 42620), confirm and wait for Listening.
5. On the sender right-click the image or rich-text card, choose Send image or rich text, select the receiver, enter the receiver's IP and same port, and confirm before the 30-second listener window closes. A connected rich transfer has its own bounded 30-second window.
6. Expect Clip delivered on the sender and Clip saved to history on the receiver. Close settings to refresh the history. Preview and manually paste into a suitable local application; compare the actual content and formats. The system clipboard should remain unchanged until a user copies or pastes the received item.
7. Repeat in the reverse direction with a new clip and try a simple supported HTML/RTF record. Unsupported additional formats, active HTML, arbitrary RTF controls, DIBV5, ANSI, files and complex PNG variants are intentionally rejected; no automatic conversion or stripping. A card classified as an image/rich text is not a guarantee of supported underlying formats. Record actual failure/status and format details for further compatibility work.
8. Test a cancelled transfer and retry of the same pending event. After successful delivery, requeueing the same source clip is not supported yet.

## Validation and limits

CI #307 (48208555992) passed 67/67 native tests, Windows x64 builds, integrated native panel checks and Linux/macOS portable-core jobs. Actual Schannel/CNG fixtures exercise large framed TLS messages, encrypted quarantine, replay, multi-format DIB/text history insertion and production worker transfer. Portable tests exercise structural admission and cross-protocol identity checks. Release packaging repeats the existing gates. No physical two-PC UI, image paste or HTML/RTF paste acceptance is claimed.

Manual one-item transfer only, with a DCP1 envelope limit of 16 MiB minus 4096 bytes, additional format/dimension/markup limits, and shared bounded receipt/quarantine quotas. Existing ordinary history is not an encrypted database. Full receipt content remains DPAPI-protected and bounded; automatic receipt purging/rebinding of a replaced history file is not yet supported. No automatic continuous clipboard capture, persistent listener, discovery, reconnect, cloud relay, cross-platform application or file transfer. Alpha 127 focuses on persistent opt-in synchronization and reliability.
