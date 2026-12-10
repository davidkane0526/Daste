# Daste Native Alpha 167 — installer candidate

Independent x64 Windows build. Separate installation identity and default directory (%LOCALAPPDATA%\Programs\DasteNative); no vendor checkout, MFC or legacy updater. This installer packages the minimal Win32/Direct2D runtime; optional acrylic SDK bridge is not included in this first installer increment.

The native profile remains %LOCALAPPDATA%\DasteNative\History.db. Setup and uninstall do not install, delete, rename or migrate that directory. Keep legacy installations and original databases for rollback. Close other clipboard hosts before starting native Daste. To migrate an existing legacy database use the native --import command on a closed database; existing native history will not be overwritten. The installer does not downgrade a marked native installation. Reinstall preserves the user UI configuration.

CI tests the installed app, same-version reinstall and uninstall. Alpha 167 candidate is not a formal Release; independent remote-update channel, verified updater and actual upgrade/rollback tests remain in development. Office/Explorer compatibility and two-device physical sync remain open acceptance items.
