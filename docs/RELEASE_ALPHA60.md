# Alpha 60 — actual live glass on inactive windows

Alpha 59 kept IsInputActive true, but the controller can still choose its solid fallback. This release instead uses the existing live, click-through CompositionBackdropBrush host and a real Gaussian blur effect graph when an Acrylic, Mica, Mica Alt or Aero window loses focus. Focused windows retain the selected native material. The independent host is kept behind its window and never takes focus, samples screenshots, reads the clipboard or writes image files. UI content remains on the existing D2D or native child HWND surface. The native material setting is not changed.

The panel, native editor and modal confirmation have explicit lifecycle handling for activation, hide, resize, and destruction. Menu dismissal remains unchanged. Liquid Glass and transparent modes keep their previous rendering. Inactive Mica/Acrylic are visual approximations using live blur and tint, not identical SDK recipes. Respect existing transparency/high-contrast eligibility and preserve fallback behavior if composition fails.

Windows integration testing must prove the inactive parent actually exposes the synthetic desktop pattern, as well as checking both inactive windows' independent blur graphs and restoring the original SDK controller on focus. Actual modal pixels, blur radius fidelity and transitions still need visual acceptance.
