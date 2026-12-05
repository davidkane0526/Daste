# Alpha 55 — UI 2.0: popup backdrop materials

- Shared popup material policy: Mica and Mica Alt keep their system variants; Acrylic, Aero, Liquid Glass and transparent panel choices use the transient Acrylic preset on popups. Solid/off and unavailable modes remain solid.
- Native input, shortcut, Acrylic parameter and confirmation dialogs apply the documented DWM system backdrop and full-client frame. Passive text and button corners expose the backdrop; native editing and slider controls retain their own surfaces. No SDK initialization or main-panel rendering changes.
- Tray and panel menus use the same mode policy and Direct2D composition, with a bounded menu tint opacity for contrast.
- High contrast, screen readers, disabled Windows transparency, unsupported Windows versions and DWM failure retain safe solid/system fallbacks. System pickers and old engine windows remain unchanged.
- Unit tests validate mode mapping and tint bounds; actual Windows tests verify tray composition and DWM attribute readback for input and confirmation dialogs, plus solid fallback and safe cancellation. Desktop captures are evidence for visual inspection, not a guarantee of blur fidelity.
- Popup Acrylic is a DWM preset; the main panel's independent SDK Tint/Luminosity sliders are not claimed to control this preset. No popup liquid refraction yet.

