# Alpha 70 — native global hotkey list and matched popup corners

- The real tray Global Hot Keys command opens the Daste diagnostic dialog, keeping registered secondary/clip hotkeys and native activation status, with a scrollable keyboard-accessible list and shared material, theme, header and buttons.
- Persistent dialog foreground and companion use the same DPI-aware rounded HWND region. Disable independent DWM borders and companion non-client rendering, avoiding a double edge; the effect visual uses the region instead of a second rounded mask.
- Windows test drives the real command ID and checks both regions for equality in material-enabled mode. Actual corner pixels on physical hardware still require visual acceptance.
