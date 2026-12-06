# Alpha 78 — shared native text surface

- Extract search/preview owned foreground window implementation into `OwnedTextSurface.h`; common color-key verification, background fill, message forwarding, lifetime and owner-relative geometry synchronization. Keep existing class names, diagnostic properties and real EDIT/RichEdit input semantics. Reuse valid layered attributes instead of resetting them.
- Avoid redundant position/size updates and full native redraw on move-only events. Match owner topmost band; don't raise unrelated windows. Fix preview IME caret fallback to use the actual RichEdit/EDIT type, and update candidate positioning on input-language changes.
- Regression fixture checks both actual shared host/child HWND geometry, panel motion without recreation, text retention and unchanged editor identity when editing. All original release gates remain. No new appearance settings or changes to corner radius.
- Incremental refactoring only: modal controls and the Direct2D/Composition glass pipeline are not replaced. Real-machine IME, DPI and HDR visual acceptance remains pending; Alpha 77 crash recovery and conflict/rollback acceptance remain tracked.
