# Daste v0.1.0-alpha.1 — experimental Windows x64 preview

This is an unsigned, pre-release engineering build of the native Daste panel integrated with the pinned Ditto core. It is not a production clipboard manager or a fully implemented multi-device sync release.

**Download:** Daste-v0.1.0-alpha.1-win-x64.zip. Extract the entire archive. SHA256SUMS.txt contains hashes of the binary and source archives. The executable retains the upstream name Ditto.exe in this preview.

**Use only in an isolated Windows test user or VM with non-sensitive sample clipboard data.** Do not reuse your normal Ditto history database or run this side-by-side with your existing Ditto instance. Close Ditto first. Start-Daste-preview.cmd enables the experimental panel for the new process; use the usual Ditto activation hotkey (configure it in Ditto if necessary). F12 on the focused panel reverts to the legacy interface for the session. Normal Ditto.exe starts with the experimental panel off unless the environment variable is set. Do not enable the legacy Ditto network features. The new Daste sync engine is not connected to the running app.

- Preview scope: native Direct2D cards, history queries and search, page navigation, experimental copy/paste/delete integration, legacy UI fallback.
- Publication requires successful integrated and upstream Release x64 MSBuild jobs and registered native CTest tests on the same commit. It does **not** require or imply that interactive clipboard, GUI, focus restoration, DPI/IME, real mutual TLS or multi-device acceptance tests have passed.
- No installer, production migrations, automatic update, complete branding, or production synchronization is included. No memory or performance claims are made.
- Test only with a backup or disposable profile. Any paste target race or data incompatibility should be reported before normal use.

## Source and license

GPL-3.0; upstream copyrights and licensing remain intact. The corresponding Daste source archive and pinned Ditto source archive accompany this release; the repository tag identifies the exact Daste revision, with its gitlink identifying Ditto commit a80fd3536bc407cac8cce43b5682022282ace983. The full sources, build scripts, staging patches and build instructions are also available through:

    git clone --recurse-submodules --branch v0.1.0-alpha.1 https://github.com/davidkane0526/Daste.git
    cd Daste
    # In a Visual Studio Developer PowerShell with required MFC, NuGet and Python:
    .\scripts\build-daste.ps1

The Windows runtime prerequisites follow the pinned upstream build. A fresh machine may require the Microsoft Visual C++ redistributable. This preview is not a signed installer.
