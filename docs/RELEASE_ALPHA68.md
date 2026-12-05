# Alpha 68 — precise range editors and restrained hover halo

- Background opacity, panel width, display scaling and card width use a shared slider plus editable numeric value; exact values persist within the existing supported range. Opacity previews live and Cancel restores it. Width and scaling apply on confirmation to keep the settings dialog stable.
- Shared native edit fields no longer add a rectangular focus fill. Single-line controls use the real font line height centered within the existing row, preserving native caret, selection and IME; multiline and high-contrast editing retain their native layouts.
- Hovered history cards have a subtle two-stroke accent halo, fading with existing hover animation. Selection outline, pinned stack occlusion and high-contrast policy remain intact.
- Updated real Windows UI interaction tests use the new range editor. Existing mandatory material, input, clipboard and publication tests remain. Hardware visual acceptance is still required.
