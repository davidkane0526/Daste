# Daste v0.1.0-alpha.6 — experimental Windows x64 preview

This is an unsigned, pre-release engineering build of the native Daste panel integrated with the pinned Ditto core. It is not a production clipboard manager or a fully implemented multi-device sync release.

**Download:** Daste-v0.1.0-alpha.6-win-x64.zip. Extract the entire archive. SHA256SUMS.txt contains hashes of the binary and source archives. The executable retains the upstream name Ditto.exe in this preview.

**Use only in an isolated Windows test user or VM with non-sensitive sample clipboard data.** The supplied portable marker selects a separate local Ditto.Settings/database; extract to a new writable folder, not over the old version. Existing history is not migrated automatically. Do not run side-by-side with your existing Ditto instance. Close Ditto first. Start-Daste-preview.cmd opens the new card panel at startup; the usual activation hotkey, tray Show and command-line Open also route to the panel. F12 on the focused panel reverts to the legacy interface for the session. The card panel is the default; DASTE_NATIVE_PANEL=0 explicitly selects legacy. Without a valid external focus target, history browsing and copy still work; automatic paste is blocked. Do not enable the legacy Ditto network features. The new Daste sync engine is not connected to the running app.

- Preview scope: native Direct2D light content cards with type-colored headers, real format filters, timestamps, search and page navigation, experimental copy/paste/delete integration, legacy UI fallback.
- Publication requires successful integrated and upstream Release x64 MSBuild jobs and registered native CTest tests on the same commit, plus an actual integrated visible-window startup smoke check in a disposable portable profile. It does **not** require or imply that interactive clipboard, GUI, focus restoration, DPI/IME, real mutual TLS or multi-device acceptance tests have passed.
- Image cards show bounded PNG and supported uncompressed DIB thumbnails. Space opens a larger image or selectable stored Unicode-text preview (64 KiB text bound, image edge 640). Right-click offers Paste, plain paste, Copy, Preview and Delete. Pinboards browses up to 100 existing Ditto groups, creates a named group using the upstream dialog, and moves clips via the Ditto group API. Favorites protect clips from automatic cleanup (the same Ditto flag); unstar allows automatic cleanup again. Settings now opens an in-panel page with keyboard and mouse controls for light/dark/system appearance, animation preference and existing core settings. Card hover, page controls, Windows 11 corner hint, responsive two-row toolbar on narrow viewports and smooth horizontal card scrolling are included. System animation preferences are respected; opening/closing uses a short 160/120 ms positional transition, and paste still closes immediately. Source icons, actual acrylic transparency, source-app capture, code-specific presentation and complex bitmap support are still pending. No installer, production migrations, automatic update, complete branding, or production synchronization is included. No memory or performance claims are made.
- Test only with a backup or disposable profile. Any paste target race or data incompatibility should be reported before normal use.

## Source and license

GPL-3.0; upstream copyrights and licensing remain intact. The corresponding Daste source archive and pinned Ditto source archive accompany this release; the repository tag identifies the exact Daste revision, with its gitlink identifying Ditto commit a80fd3536bc407cac8cce43b5682022282ace983. The full sources, build scripts, staging patches and build instructions are also available through:

    git clone --recurse-submodules --branch v0.1.0-alpha.6 https://github.com/davidkane0526/Daste.git
    cd Daste
    # In a Visual Studio Developer PowerShell with required MFC, NuGet and Python:
    .\scripts\build-daste.ps1

The Windows runtime prerequisites follow the pinned upstream build. A fresh machine may require the Microsoft Visual C++ redistributable. This preview is not a signed installer.

Multi-selection is page-local: Ctrl-click toggles, Shift-click selects a range, Ctrl+A selects the current page (up to 48). Copy uses Ditto's existing multi-clip clipboard operation (not sequential paste); Ctrl+D sets all selected clips as favorites unless all are already favorites, in which case it removes protection. Move to pinboard works on selected clips and reports successes/total; batch writes are not atomic. Paste/preview/delete require a single selection. Ctrl+1–9 pastes numbered fully visible cards when scrolling is settled and the original target remains valid. Actual action and GUI acceptance are still required.
