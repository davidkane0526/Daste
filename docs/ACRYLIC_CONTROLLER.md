# Custom Desktop Acrylic

The optional native bridge uses the public Windows App SDK DesktopAcrylicController. It requires Windows App Runtime 1.8 x64. If loading or initialization fails, the existing DWM preset, Accent fallback and solid fallback remain available. Install the official runtime from https://learn.microsoft.com/windows/apps/windows-app-sdk/downloads and restart Daste if needed.

Settings > Appearance > Backdrop material > Acrylic parameters opens live sliders: system tint (default 12%), system luminosity (65%), and panel overlay (12%). The existing background color is the controller tint/fallback color. Apply persists values, Cancel restores them, Reset restores defaults. On preset fallback the two system sliders are disabled. Daste.AcrylicBackend: 1 controller, 2 DWM preset, 3 Accent fallback.

Acceptance: compile on Windows, verify existing UI regressions, install the runtime on a real Windows desktop, assert backend 1, drag sliders over a patterned window, test theme changes, cancel, reset, persistence, hide/reopen and runtime absence. Blur radius is not exposed by the controller. No visual verification is claimed until the native tests pass.
