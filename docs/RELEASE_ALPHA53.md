# Alpha 53 — UI 2.0 phase 1

The actual tray right-click callback now uses the Daste modern popup renderer. Existing localized command IDs and MFC menu state updates are retained; high contrast, screen reader, unsupported popup and legacy diagnostic cases keep the original Windows menu. The same DPI-aware button, font and DWM corner helpers are used by name/value, shortcut and Acrylic parameter editors. Native edit, hotkey and trackbar controls remain intact for keyboard, IME, and accessibility. No changes to the SDK activation or packaging paths, clipboard database, or synchronization.

The real shell callback is exercised in the integrated smoke test and must show a painted modern menu and dismiss on Escape. Existing private/shared SDK controller and all UI regressions remain required. Full visual acceptance, remaining confirmation and file dialogs, complete settings coverage audit, and stacked pinned-card motion are subsequent work. Native system file pickers are intentionally preserved at this stage.


Follow-up: the actual upstream tray resource has 21 rows, so the existing arbitrary 20-row custom-popup limit prevented the new menu from opening. Remove the count restriction while preserving the measured monitor work-area guard and bounded 128-entry input limit. Expose fallback-stage diagnostics; the integrated test now also checks all 21 rows. No change to Acrylic or packaging.
