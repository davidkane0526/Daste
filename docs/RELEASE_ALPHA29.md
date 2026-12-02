# Daste Alpha 29

Windows x64 preview release. This release builds on Alpha 28 and is intended to be a normal in-place update for Alpha 28 installations.

## User-visible changes
- Glassmorphism now uses the documented Windows DWM Desktop Acrylic backdrop instead of relying on the legacy accent-blur path on supported Windows versions.
- Lower default backdrop overlay opacity (12%) and lighter light-theme treatment; dark and light modes use their own DWM appearance.
- Search collapses whenever it loses focus, including clicks on empty panel space, while retaining the current query until cleared.
- Light-theme selected navigation surfaces use a white material with a subtle outline.
- Restore gold favorite-star and blue pin icon colors.
- Use bright orange (#FF9500) for selected-card and focused-control outlines.
- Preserve Simplified Chinese as the first-run default and preserve an existing explicit language preference.

## Hotkey and focus reliability
- Register the Daste global shortcut directly on the Daste main-frame HWND and route WM_HOTKEY through the existing native message handler.
- Keep a bounded retry timer when another process owns the shortcut.
- Improve foreground activation by attaching the UI thread input queue to the previous foreground thread before activating the panel.
- Refresh the tracked external target before hotkey activation so paste returns to the original application and caret.
- Windows acceptance covers actual global hotkey activation, panel reuse, focus dismissal, and pasting into the original caret.

## Display pipeline
- The current UI renderer remains SDR (8-bit BGRA). Windows HDR desktops can display Daste through Windows SDR composition, but Daste does not yet output true HDR/scRGB or wide-gamut HDR values.
- True HDR support would require an FP16/scRGB composition surface, explicit DXGI color-space negotiation, and per-monitor advanced-color handling.

## Update and data safety
- Alpha 28 installations can discover Alpha 29 through the stable `ui/native-release.txt` channel.
- The updater replaces managed application files in the existing portable directory. It does not replace `Daste.db`, `Ditto.db`, `Daste.Settings`, `Ditto.Settings`, or clipboard records.
- The release includes the complete Windows x64 application package and SHA-256 checksums.
