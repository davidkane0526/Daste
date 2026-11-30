# Daste v0.1.0-alpha.2 — experimental Windows x64 preview

This is an unsigned, pre-release engineering build of the native Daste panel integrated with the pinned Ditto core. It is not a production clipboard manager or a fully implemented multi-device sync release.

**Download:** Daste-v0.1.0-alpha.2-win-x64.zip. Extract the entire archive. SHA256SUMS.txt contains hashes of the binary and source archives. The executable retains the upstream name Ditto.exe in this preview.

**Use only in an isolated Windows test user or VM with non-sensitive sample clipboard data.** Do not reuse your normal Ditto history database or run this side-by-side with your existing Ditto instance. Close Ditto first. Start-Daste-preview.cmd opens the new card panel at startup; the usual activation hotkey, tray Show and command-line Open also route to the panel. F12 on the focused panel reverts to the legacy interface for the session. The card panel is the default; DASTE_NATIVE_PANEL=0 explicitly selects legacy. Without a valid external focus target, history browsing and copy still work; automatic paste is blocked. Do not enable the legacy Ditto network features. The new Daste sync engine is not connected to the running app.

- Preview scope: native Direct2D light content cards with type-colored headers, real format filters, timestamps, search and page navigation, experimental copy/paste/delete integration, legacy UI fallback.
- Publication requires successful integrated and upstream Release x64 MSBuild jobs and registered native CTest tests on the same commit. It does **not** require or imply that interactive clipboard, GUI, focus restoration, DPI/IME, real mutual TLS or multi-device acceptance tests have passed.
- Image cards show bounded thumbnails for supported uncompressed 24/32-bit DIB; unsupported formats display Preview unavailable. Pinboards, source app icons, acrylic, animation, code-specific presentation, PNG/complex bitmap support and full-size preview are still pending. No installer, production migrations, automatic update, complete branding, or production synchronization is included. No memory or performance claims are made.
- Test only with a backup or disposable profile. Any paste target race or data incompatibility should be reported before normal use.

## Source and license

GPL-3.0; upstream copyrights and licensing remain intact. The corresponding Daste source archive and pinned Ditto source archive accompany this release; the repository tag identifies the exact Daste revision, with its gitlink identifying Ditto commit a80fd3536bc407cac8cce43b5682022282ace983. The full sources, build scripts, staging patches and build instructions are also available through:

    git clone --recurse-submodules --branch v0.1.0-alpha.2 https://github.com/davidkane0526/Daste.git
    cd Daste
    # In a Visual Studio Developer PowerShell with required MFC, NuGet and Python:
    .\scripts\build-daste.ps1

The Windows runtime prerequisites follow the pinned upstream build. A fresh machine may require the Microsoft Visual C++ redistributable. This preview is not a signed installer.
