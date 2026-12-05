# Alpha 71 — antialiased popup contour

- Remove binary rounded HWND regions from the persistent glass popup and its companion. The color-key foreground preserves native controls and transparent margins; the compositor's single rounded geometry clips blur, tint and brightness as one group.
- Round the radius once in physical pixels; retain synchronized window bounds and suppress independent DWM corner, border and non-client effects. Native solid and accessibility fallback chrome is restored.
- Windows startup verifies absence of hard regions and a real compositor radius; the UI fixture samples fractional corner coverage on two uniform contrasting desktop backgrounds while checking outside-tip leakage. Existing opacity, edit, hotkey and other runtime tests remain. Physical display visual acceptance is still required.
