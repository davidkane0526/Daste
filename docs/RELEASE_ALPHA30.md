# Daste Alpha 30

Windows x64 preview release. This release builds on Alpha 29 and addresses the reported visual and activation defects.

## Visual system
- Replace the similar light/dark palette with clearly separated white/ice and charcoal/navy surfaces.
- Light navigation selection uses a white material rather than purple-tinted fill.
- Add six user-selectable accent colors. Bright orange (#FF9500) is the default and drives selected-card and focused-control outlines.
- Favorite and pin icons stay neutral when inactive and use the accent only when active.
- Search collapses on focus loss and on clicks in blank panel space; the compact search trigger has no focus ring.
- Reduce the DirectComposition Acrylic tint and rim overlay to expose more of the desktop backdrop.

## Hotkey and focus
- Reuse the existing hidden panel HWND and renderer on subsequent hotkey activations.
- Bring the persistent panel to the foreground and explicitly focus the native search edit.
- Expose the actual RegisterHotKey status and Win32 error code.
- Windows acceptance verifies that the same HWND is reused, the shortcut is registered, the panel becomes foreground, search receives focus, and paste returns to the original external caret.

## HDR
- This release remains SDR 8-bit BGRA. HDR-enabled Windows desktops can show the app via Windows SDR composition, but Daste does not yet output true HDR/scRGB or wide-gamut values.
- True HDR requires an FP16/scRGB composition surface, DXGI color-space negotiation, and per-monitor validation; it is not advertised as supported in this release.

## Data and update safety
- Alpha 29 installations can discover Alpha 30 after its immutable release is published.
- The updater replaces managed application files in the existing portable directory and preserves Daste/Ditto databases, settings, and clipboard records.
- The release includes the Windows x64 package and SHA-256 checksums.
