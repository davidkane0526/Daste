# Alpha 108 — renderer resource lifetime

Alpha 107 CI 47829029684 passed. Existing event-driven rendering and hidden-paint suppression retained.

## Implemented
- A duplicate WM_SIZE formerly entered the HWND Resize or composition ResizeBuffers path even when pixel dimensions were unchanged. For acrylic, the old path detached the target, reset HDR intermediates and rebuilt the composition surface. Compare actual current target physical pixel dimensions before performing any of that work.
- The per-frame DPI setter now compares actual current DPI and skips only exactly unchanged values. New target construction still sets its DPI; changing scale/DPI still updates or rebuilds as before.
- Diagnostics expose counts of resize attempts/skips and DPI setter attempts/skips after successful present; counters use +1 so a zero count remains distinguishable from a missing property.
- Regression: real integrated HWND with five same-size messages, verify no resize calls, no DPI setter calls, unchanged target generation, and a fresh successful history frame, for both solid and material-enabled profiles. Actual top-edge drag must still cause a resize. Existing focus/material/HDR and cache tests retained.

## Scope
No opacity, blur, corner geometry, vsync, swap-chain format, rendering fidelity, target recovery or material selection policy change. Do not suppress actual size changes. This increment is not a GPU benchmark: hardware GPU utilization, VRAM, frame-time P95, physical HDR and mixed-DPI tests remain NOT RUN. No new release, program protocol remains 105; CI pending.
