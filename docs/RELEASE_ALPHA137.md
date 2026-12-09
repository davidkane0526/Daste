# Daste Alpha 137 — incremental backend separation preview

This prerelease includes Alpha 132–137 incremental changes on the approved integrated Alpha 131 line. Alpha 131 synchronization protocol, trusted device configuration, history schema and existing Windows UI remain. No alternate production executable or migration is selected.

- Daste-owned settings, rich history view/edit, clipboard load, focus/paste target and provider selection are separated into narrow contracts.
- Logical shortcut registry, startup settings, capture control, host lifecycle and tray command dispatch are wrapped; existing native registration and MFC shell remain.
- Native clipboard reader/writer candidates, generic payload loader and a vendor-free test provider exercise the independent contracts. They do not replace the production Ditto capture/storage/load backend yet.
- Existing production clipboard formats, scripts, multi-copy and capture semantics are intentionally retained. The alternative fixture supports only its documented subset.
- Build and release gates must pass before publication. Real-world two-computer sync, upgrade, full independent storage/capture/host and migration acceptance are outstanding. Back up history and use the existing Alpha 131 pairing flow. No promise of macOS/Android applications or complete Ditto removal.
