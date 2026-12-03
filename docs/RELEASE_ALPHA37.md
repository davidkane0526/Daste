# Daste Alpha 37 — Acrylic and dual deployment

- Desktop Acrylic uses Windows App SDK 1.8.12 with DWM/Accent/solid fallbacks and live tint, luminosity and overlay sliders.
- Windows x64 Setup: per-user install, Start menu, optional desktop shortcut, bundled signed Microsoft Windows App Runtime 1.8.12 installer. No network required by setup. Uninstall retains clipboard data and user settings; shared runtime is not removed.
- Windows x64 ZIP: private self-contained Windows App SDK framework in AcrylicRuntime, no global runtime install required on supported systems. Use Start-Daste.cmd. Framework-dependent bridge retained as fallback if private loader fails.
- Installed updater selects its separate update ZIP; portable ZIP keeps the established filename. The first upgrade from Alpha 36's older updater may omit private runtime subdirectories; manually extract Alpha 37 over a closed existing portable install to obtain the complete private framework (preserve database, settings and customized UI).
- Setup uses a per-user writable directory and the existing portable profile marker for the transactional updater. Install and portable profiles remain separate unless explicitly migrated. Do not install over an unrelated Ditto directory.

## Acceptance limitations

Windows build and existing regression tests must pass before publication. Verify the controller on a clean Windows 11 desktop without a globally installed runtime, and test setup, uninstall, upgrade and sliders on real hardware. Daste setup is unsigned; its bundled Microsoft prerequisite is Authenticode-verified during packaging. Hardware, OS and accessibility settings can cause fallback.
