# Alpha 160 — existing panel compatibility extraction
The existing 4,474-line panel retains its layout, rendering, actions and menus.
Legacy settings, friend entries, copy-buffer sound and script XML are behind
ILegacyPanelOptions and the Ditto adapter. The panel uses standard wide strings
for UI/profile/sync text. Legacy MFC exception cleanup stays in the adapter.
No legacy engine feature is silently implemented as a native no-op. The
current composition still supplies the Ditto adapter; the independent host
must supply an alternative frontend capability policy before cutover.
CI pending. This is not a standalone build or a completed native cutover.
