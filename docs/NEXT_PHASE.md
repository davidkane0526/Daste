# Daste next-phase roadmap — 2026-12-06
This is the current execution ledger; historical ROADMAP.md and release notes remain intact.
| Stage | Scope | Status / exit criteria |
|---|---|---|
| Alpha 75 | Transparent selectable/editable preview | Published 2026-12-06 13:59 SGT; user visual acceptance pending |
| Alpha 76 | Baseline and low-risk render optimization | Published 2026-12-06 14:41 SGT; CI passed; real-machine performance/visual acceptance pending |
| Alpha 77 | Data integrity | Published 2026-12-06 15:13 SGT; full CI including overwrite and protected recovery copy passed. Remaining: conflict/rollback injection, rich-text and crash-recovery acceptance |
| Alpha 78 | Shared rendering/input lifetime | Published 2026-12-06 16:25 SGT; full CI passed. Dialog/material engine consolidation and real-machine IME/DPI acceptance remain incremental |
| Alpha 79 | Performance | Published 2026-12-06 16:58 SGT; full CI passed. CI cold first present 49821 us, warm 3906 us, page query 5191 us, paint 4075 us/peak 16788 us; not a controlled speedup measurement |
| Alpha 80 | Interaction polish | Published 2026-12-06 21:47 SGT; native tests, Windows integration and packaging passed. Release-index job failed on Windows command-line size after all seven assets uploaded; native pointer already 80. Index restored and script changed to stdin JSON; large-payload regression passed. Real-machine acceptance and remaining search/stack polish tracked for Beta 1 |
| Beta 1 | Windows stabilization | Published 2026-12-06 22:15 SGT; full CI including real SQLite rollback and revision conflict passed. Crash recovery and actual hardware display/DPI/IME acceptance remain pending |
| Beta 2 | Advanced local features | Versions 82–85 and 87 published; full CI passed after query generation regression correction. Version 88 in progress: opt-in session-only OpenAI-compatible HTTPS Chat Completions, selected text only, confirmation for each request, asynchronous result review and explicit save-new. No automatic upload or key persistence. Full provider/transport and actual hardware acceptance remain pending; full Markdown grammar, fuzzy/pinyin and automatic secret recognition tracked |
| Beta 3 | Sync and portable core | Started 2026-12-07: 89 portable text model CI passed (run 47728033020). 90 pairing foundation CI passed (run 47730829596). 91 binds session gate to exact peer identity and verifies local certificate identity; real TLS loopback gate added to existing CI. Initial run 47737385201: 35/36 tests passed; client.start failed, both Release builds passed. Second run 47745954344: 35/36 tests, first client SSPI call returned 0x80090302. Third run 47747663681: same first-client-call failure despite ALERT and TargetDataRep fixes. Align client request flags with established Schannel practice, use fixed non-routing target label, keep explicit certificate checks and mandatory server-side client cert, add isolated ClientHello plus differential diagnostics; fourth run 47748906224 passed all 36 registered tests including real TLS and both Windows builds. 92 first durable delivery increment: strict persisted ACK matching, retry clock recovery, disk reopen and rollback tests; CI pending. Plan: 89 core, 90 pairing, 91 authenticated transport, 92 durable recovery, 93 conflicts, 94 settings, 95 integration. Existing production networking stays disabled. |
| Beta 4 | HDR/rendering | Capability detection, scRGB/SDR white level, display switching, fallback |
| V1.0 | Stable Windows | No unresolved critical regressions, install/update/rollback |
| V2.0 | macOS and Android | Native frontends; platform restrictions and permission-aware behavior |
## First static audit
- EmbeddedHistory.h is 3,102 lines at Alpha 75 baseline, mixing window lifecycle, data, UI state and rendering. Extract incrementally with tests; do not replace entire working panel.
- LatestQuery already has a background latest-only query worker; its stop joins in-flight work. No evidence that all UI/database work is asynchronous: save/mutation and compositor lifecycle require timing and review.
- D2DRenderer::cardHeaderText creates two DirectWrite layouts per rendered card each paint. Alpha 76 caches bounded layouts keyed by text, exact width and typography role; page/typography/render resource invalidation clears cache. No disk persistence.
- placePreview previously repositions and synchronously repaints the entire native surface on every WM_MOVE/WM_SIZE. Alpha 76 avoids redundant sizing and forced repaint for move-only changes; preserves transparent host and existing editor.
- AcrylicLayer::reset waits for compositor completion, and alpha probe performs one synchronous GPU readback. Measure these paths before altering them; preserve existing pixel tests.
- Multiple animation timers and UI-thread save operations are review targets, not confirmed performance failures.
## Measurement
Record actual UI paint CPU wall time (including draw/present; not display scan-out latency), last/peak microseconds and paint count; record header layout cache hit/miss counters and bounded count. CI checks real repaint reuse, not a synthetic frame-rate claim. Do not impose unsupported performance targets until a real-machine baseline exists.
## Working rules
Keep main branch, existing immutable release pipeline, no test bypass. Report every stage transition, failure, release and acceptance requirement. Treat Alpha 76–80 allocations as an execution proposal; adjust with measured results. No background development implied by monitoring reminders.

- Version 87 initial CI: build, native tests, visual filters and styled reading checks passed; later RTF preview timed out. Correct same-count query generation synchronization and guard stale-result actions; repeat all release gates.
