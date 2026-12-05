# Alpha 56 — compact pinned cards

A separate pure C++ layout owns compact widths and animated expansion. One hovered or selected pin gets full card width, other visible pins stay compact. Total fixed-region width is constant. Smooth 180 ms transitions retarget from the current geometry and respect reduced motion. On leave the selected pin stays expanded; otherwise the first is restored. Paint, hit-testing, quick actions and accessibility use the same slices. Quick actions appear on expanded pins only. Visible pins remain bounded by available slots and eight; overflow remains available.

Added independent geometry and motion tests and a real two-pin Windows fixture for hover, leave, selection and scrolling. Existing single-pin, clipboard and material regressions remain required. No database, SDK, tray or package layout changes. Visual acceptance remains pending.
