# Daste Alpha 199 — automatic device sync routing

Windows x64 test prerelease.

- Apply changed relay address, port or access key to active workers without exiting Daste.
- Prefer the configured relay; fall back to an existing private Tailscale or LAN address; recover relay between completed transfer turns.
- Show actual authenticated route and per-route diagnostics; remove manual backup-path control.
- Preserve trusted device identities, startup preferences, history and pending queue.
- Regression coverage includes old-key recovery, real relay outage and restoration, and queue delivery without duplicate history records.
- For explicit relay authentication and waiting diagnostics, update the relay server script using the existing installation procedure. Existing relay installations can still forward data.
- A relay-only device with no known direct address cannot fall back to an invented address.

This prerelease is for manual installation or portable testing. The public automatic update channel remains on Alpha 198 until the previous installed updater is independently verified.
