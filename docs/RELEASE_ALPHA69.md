# Alpha 69 — live range preview and hover refinement

- Panel width, card width and display scaling preview on the live panel while dragging or entering a number; Apply persists and Cancel/close restores the original values. Opacity keeps its existing preview.
- Range hints use an escaped Unicode en dash to prevent ANSI source decoding corruption. Shared dialog close button uses equal top/right DIP insets.
- Slightly stronger three-stroke card halo; favorite and pin icons retain neutral outlines when inactive at rest, preview the action color on hover, and use a tiny translucent hover surface. Pointer exit invalidates immediately.
- Regression tests verify actual painted scale before Apply, Cancel restoration, Unicode hint and close-button geometry. Native HDR is not added: the UI remains an SDR BGRA8 composition surface. Visual hardware acceptance is still required.
