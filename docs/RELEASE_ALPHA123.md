# Daste Alpha 123 — secure sync foundation (Windows x64)

Prerelease v0.1.0-alpha.123; native update protocol 123. Not stable V1.0.

## Changes since Alpha 122

- Separate LocalAppData sync sidecar, version 7, with durable per-peer DCP1 queue and current-user DPAPI protection. Original Ditto history remains independent.
- Persistent random installation ID, editable local device label, default-off consent and non-exportable CNG certificate in CurrentUser/My (not Root).
- Full SHA-256 certificate fingerprint display, independently verified manual device trust, persisted trust and explicit revocation with pending-delivery cleanup.
- Background settings worker; no network or clipboard transfer on visiting settings.

## Validation

CI #290 (48047126956): 63/63 Windows tests, both Windows Release x64 builds, integrated panel startup and history/Pinboards checks, Linux and macOS portable-core jobs passed. This release candidate must repeat these gates and the actual installer, archive, checksum and updater verification before publishing.

## Limits and acceptance

This release does not enable live sync, a listener, automatic capture handoff or remote clipboard writes. Pairing is manual trust preparation, not proof of remote private-key possession. Production TLS, receipt/import and physical dual-device acceptance remain future work. The sidecar is protected at rest for queued payload bytes; the ordinary history database is not encrypted by DPAPI. No macOS or Android frontend is included. Back up the profile before upgrading and verify secure-sync settings, stable identity, normal history/paste and installed update on the target Windows PC.
