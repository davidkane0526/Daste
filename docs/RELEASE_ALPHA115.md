# Daste Alpha 115 — UI / business-layer decoupling (Windows x64)

Native update protocol 115; prerelease tag v0.1.0-alpha.115. This acceptance build is based on validated Alpha 115 commit 7b3a7919e9eb5e87df408378845347d91b6ea212, with release version metadata and these notes only. Alpha 116 functionality is excluded. Not stable V1.0.

## Changes since Alpha 105
- Alpha 106–108: performance and rendering audits and incremental optimizations.
- Alpha 109–110: independent background database merge and preview persistence, with protected recovery copies and conflict detection.
- Alpha 111–112: background favorite, pin, delete, board creation/rename, batch movement and guarded card ordering.
- Alpha 113: bounded UHD DIB decoding, cooperative cancellation and worker-local thumbnail cache.
- Alpha 114: owned database task slots with shared gate and shutdown drain.
- Alpha 115: shared SQLite primitives and combined concurrency fixture.

Alpha 115 baseline CI: https://github.com/davidkane0526/Daste/actions/runs/47872143262 (passed). The release build must independently pass native, integrated UI, installer and updater packaging checks. The concurrent SQLite fixture is not a physical Windows clipboard benchmark.

## Acceptance
Back up Daste database and profile with Daste closed; retain the prior program files. Prefer a separate disposable portable test profile or a backed-up manual installation. Verify SHA256SUMS.txt. Test repeated hotkey opening/closing, rapid search, input focus/IME, material persistence across focus loss, 4K screenshots, preview save/overwrite/rollback, pin/favorite/delete, board changes and reorder, and live capture during history mutations. Check data after exit/restart. Report OS, GPU, display/DPI/HDR, material and exact reproduction steps without private clipboard content.

Empty-board deletion and some format preparation/GPU uploads remain synchronous; large merge shutdown may wait. Actual physical latency, 72-hour endurance, upgrade acceptance, real dual-device sync and macOS/Android remain unverified or unimplemented. No publisher signature claim. Earlier versions remain immutable.

Publication retry: retain independently verified package artifacts before the Release API step; owner-created tag must resolve to the pinned release source `311d7b24aab15744d9b784409569fa6c88cae244`. No new branch or permission escalation.
