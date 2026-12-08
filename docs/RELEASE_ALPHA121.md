# Daste Alpha 121 — architecture acceptance (Windows x64)

Prerelease v0.1.0-alpha.121; native update protocol 121. Not stable V1.0. Supersedes the unlisted Alpha 115 acceptance package, and updates the published Alpha 105 baseline.

- Alpha 106–108: hidden-window refresh, cancellable queries and render lifetime optimization.
- Alpha 109–115: background database merge, preview save, favorites/pin/delete, boards, ordering, thumbnail cache and coordinated database shutdown; combined SQLite concurrency fixture.
- Alpha 116–120: portable clipboard loading, focus policy, capture identity and commit signals, shortcut rebind/access outcomes, history repository with Ditto-compatible SQLite adapter and asynchronous empty-board deletion.
- Alpha 121: standalone CMake core target and Linux/macOS test matrix, retaining all Windows build, interaction, packaging, installer and updater gates. Portable tests do not build or certify macOS/Android applications, nor real TLS on those platforms.

Back up clipboard database and profile before upgrading. Close Daste, use the in-app update or corresponding Windows x64 package. Test hotkey, search/IME, glass focus behavior, preview editing, live capture, favorites, pinboards and restart. Compare SHA256SUMS.txt.

Remaining: real-machine performance, actual mixed-monitor HDR, 72-hour endurance, physical-device sync, macOS and Android native frontends. No schema migration or live sync activation. No promise of publisher signing. Verified release packages are also retained as an Actions artifact for seven days, even if publication fails.
