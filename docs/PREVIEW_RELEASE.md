# Daste v0.1.0-alpha.15 — experimental Windows x64 preview

This is an unsigned, pre-release engineering build of the native Daste panel integrated with the pinned Ditto core. It is not a production clipboard manager or a fully implemented multi-device sync release.

**Download:** Daste-v0.1.0-alpha.15-win-x64.zip. Extract the entire archive. SHA256SUMS.txt contains hashes of the binary and source archives. The executable retains the upstream name Ditto.exe in this preview.

**Use only in an isolated Windows test user or VM with non-sensitive sample clipboard data.** The supplied portable marker selects a separate local Ditto.Settings/database; extract to a new writable folder, not over the old version. Existing history is not migrated automatically. Do not run side-by-side with your existing Ditto instance. Close Ditto first. Start-Daste-preview.cmd opens the new card panel at startup; the usual activation hotkey, tray Show and command-line Open also route to the panel. F12 on the focused panel reverts to the legacy interface for the session. The card panel is the default; DASTE_NATIVE_PANEL=0 explicitly selects legacy. Without a valid external focus target, history browsing and copy still work; automatic paste is blocked. Do not enable the legacy Ditto network features. The new Daste sync engine is not connected to the running app.

- Preview scope: native Direct2D light content cards with type-colored headers, real format filters, timestamps, search and page navigation, experimental copy/paste/delete integration, legacy UI fallback.
- Publication requires successful integrated and upstream Release x64 MSBuild jobs and registered native CTest tests on the same commit, plus an actual integrated visible-window startup smoke check in a disposable portable profile. It does **not** require or imply that interactive clipboard, GUI, focus restoration, DPI/IME, real mutual TLS or multi-device acceptance tests have passed.
- Image cards show bounded PNG and supported uncompressed DIB thumbnails. Space opens a larger image or selectable stored Unicode-text preview (64 KiB text bound, image edge 640). Right-click offers Paste, plain paste, Copy, Preview and Delete. Pinboards browses up to 100 existing Ditto groups, creates a named group using the upstream dialog, and moves clips via the Ditto group API. Favorites protect clips from automatic cleanup (the same Ditto flag); unstar allows automatic cleanup again. Settings now opens an in-panel page with keyboard and mouse controls for light/dark/system appearance, animation preference and existing core settings. Card hover, page controls, Windows 11 corner hint, responsive two-row toolbar on narrow viewports and smooth horizontal card scrolling are included. System animation preferences are respected; opening/closing uses a short 160/120 ms positional transition, and paste still closes immediately. Complex bitmap support and complete format fidelity are still pending. No installer, production migrations, automatic update, complete branding, or production synchronization is included. No memory or performance claims are made.
- Test only with a backup or disposable profile. Any paste target race or data incompatibility should be reported before normal use.

## Source and license

GPL-3.0; upstream copyrights and licensing remain intact. The corresponding Daste source archive and pinned Ditto source archive accompany this release; the repository tag identifies the exact Daste revision, with its gitlink identifying Ditto commit a80fd3536bc407cac8cce43b5682022282ace983. The full sources, build scripts, staging patches and build instructions are also available through:

    git clone --recurse-submodules --branch v0.1.0-alpha.15 https://github.com/davidkane0526/Daste.git
    cd Daste
    # In a Visual Studio Developer PowerShell with required MFC, NuGet and Python:
    .\scripts\build-daste.ps1

The Windows runtime prerequisites follow the pinned upstream build. A fresh machine may require the Microsoft Visual C++ redistributable. This preview is not a signed installer.

Multi-selection is page-local: Ctrl-click toggles, Shift-click selects a range, Ctrl+A selects the current page (up to 48). Copy uses Ditto's existing multi-clip clipboard operation (not sequential paste); Ctrl+D sets all selected clips as favorites unless all are already favorites, in which case it removes protection. Move to pinboard works on selected clips and reports successes/total; batch writes are not atomic. Paste/preview/delete require a single selection. Ctrl+1–9 pastes numbered fully visible cards when scrolling is settled and the original target remains valid. Actual action and GUI acceptance are still required.

New local captures may show the clipboard owner executable basename, if owner HWND/PID and clipboard sequence are stable across the read. This is the owner process, not guaranteed to be the application that authored the content; brokers and old records may be unknown. No full executable paths or titles are saved. The additive local daste_ui_source table is cleaned when its Main row is deleted; duplicates retain their original metadata. New captures may contain a real 32px icon from the observed owner window (no executable file lookup, no path). Old records and unavailable icons retain type glyphs. Drag selected cards onto Favorites to protect them or Pinboards to choose a destination from a menu. This is internal drag only, not an external OLE drop or reorder. Windows action acceptance remains pending.
\nDesktop Acrylic is requested through the Windows 11 transient system backdrop and an alpha-capable DirectComposition swap chain. Settings includes a material toggle. Windows 10, disabled system transparency, high contrast, unavailable hardware or composition errors use the solid Direct2D fallback. Actual visual effect is controlled by Windows and requires visual acceptance; successful API calls alone do not prove blur. Card headers have gradient shading and larger corner radii.\n
Alpha 9 adds F2 editing through Ditto's existing format-aware editor; properties display stored payload bytes and summary characters (not full text length); code cards are heuristic and do not transform original formats. History follows existing sticky and clip order, with group-specific order in Pinboards. In unfiltered single selection, drag to another non-sticky card to exchange positions; compare-and-swap SQL changes only the two rows. It is an exchange, not arbitrary insert/reflow, and stale data is rejected. Source/owner identity remains best effort. Local history status and disabled send-to-device command accurately reflect unavailable production sync. Original Daste icon resources replace normal/paused/no-database icons in staged build; executable filename remains Ditto.exe for compatibility. Start-Daste.cmd is the branded launcher. Windows interactive and visual acceptance still required.

Alpha 10 adds rename and guarded deletion of empty, inactive pinboards only. Windows MSAA client exposes current toolbar, settings, preview back action and card accessible names/roles/states; selecting a card through accessibility never pastes it. This initial MSAA provider has limited multiselect reporting and does not implement a full UI Automation fragment tree; Narrator and accessibility interaction acceptance remain pending.


## Alpha 12 screenshot-feedback preview

Includes bounded shared application-icon dictionary (one 64 px premultiplied BGRA image per ASCII-case-insensitive executable basename, older per-clip icons read-only), improved DIB thumbnail sampling, inset selection borders, neutral toolbar selection, native rounded menu with OS fallback, compact aligned settings, full work-area width, top-edge height drag, RTF preview, and smoother scroll. The old per-clip icon tables are not removed; existing low-resolution icons cannot be reconstructed unless a new shared icon becomes available. Same-named executables may share an icon. Independent format editor, styled HTML, full visual DPI review and production sync remain incomplete. All release gates remain mandatory; the window screenshot does not establish desktop backdrop blur fidelity.


## Alpha 13 visual hot reload

Edit `ui/Daste.ui.json` beside Ditto.exe while the panel is open. A bounded native directory watcher applies validated visual tokens to light/dark palette, card layout and strokes, fonts, settings, menu and animation timings. Save changes locally; no executable download for token-only edits. Ctrl+Shift+F5 is the manual reload shortcut. Invalid snapshots retain last good values; `{}` restores defaults. See `ui/README.md`. No C++ logic hot swap or automatic online updater. Full Windows runtime verification is required before issuing this release.


## Alpha 14 GitHub UI update client

Settings > System settings > Updates: check now, automatic UI update toggle, restore previous UI, or open Releases for full application installation. The client checks the public fixed Daste GitHub channel on panel startup and at 15-minute intervals while the panel remains open; closed panels do not schedule new checks. The UI channel is native-version 14 only; a0000 denotes the packaged baseline. New immutable UI-only releases use `v0.1.0-alpha.15-aNNNN`, with a reviewed manifest pointer published only after asset creation. The client verifies bounded size, SHA-256 and the existing strict visual-token schema, keeps a previous configuration, and rejects older revisions. Full executable replacement is not implemented; use the existing full release ZIP. The remote transport is not an executable signing mechanism. Actual remote delivery requires a later explicit UI-only publication and device acceptance.


## Alpha 15 screenshot and workflow feedback

Actual post-save batch notification refreshes the first history page and preserves the current search/filter; other views defer refresh until history is visible. Original target is captured before panel activation; paste waits for verified foreground and exact focus, with safe copy-only fallback. App icons use window resources, executable icon extraction, and registered local App Paths fallback for older records. Navigation and footer alignment, group typography, adaptive two/three-column settings and native popup Acrylic composition have been revised. System composition can fall back to solid. Real Chrome icon, external caret paste and visible desktop blur require device verification. Alpha 15 has its own UI-only channel; full program replacement remains manual.


## Alpha 16

Core Options now loads the Daste-selected Chinese or English resource before constructing pages. The release explicitly includes language XML files. Supplemental Simplified Chinese labels cover missing preview/privacy controls, copy buffers, font captions, option page titles and generated About labels. The history footer occupies one row, with page count, paste-target state (when space permits) and pagination only; keyboard shortcuts still work. Extra card height uses the space previously occupied by key hints. Alpha 16 uses its own compatible UI channel. Actual remaining third-party labels and complete Windows visual review are pending.


## Alpha 17

Shared navigation across History/Pinboards/Settings, compact board commands, card type accents and softer shadows, explicit dark search paint, arrow page controls, arbitrary integer background opacity. Mica, Mica Alt, Acrylic use documented system backdrops; Glassmorphism uses Acrylic with a stronger glass rim; Aero is an optional undocumented system blur approximation, not original Windows 7 glass. Independent Gaussian blur is disabled until a real implementation exists. Whole-window alpha remains at least 10% visible. Existing DB discovery validates the current schema read-only, opens compatible existing DBs directly, avoids automatic core schema rewrite/rename and disables automatic retention on new adoption. The normal launcher searches installed Ditto DBs; debug launcher skips automatic discovery and disables startup writes. Startup uses a fixed Daste Run value, not Ditto. Focus paste verifies original foreground/focus and clipboard sequence, waits for modifier release, and sends one Ctrl+V input batch. Apps using custom paste shortcuts or elevated targets may require manual paste. Actual real-device UI, caret and database coexistence remain unverified; existing test gates retained.


## Alpha 18

Program update discovery is independent of UI hot reload and includes published native prereleases. The update center opens the verified version's GitHub release page; full executable installation remains manual. Existing Alpha 16/17 clients require one manual upgrade. The panel dismisses after external foreground activation, including Alt+Tab and clicking another app, but preserves owned dialogs, menus and paste transactions. Existing release tags are not overwritten. Windows focus and network acceptance pending.
