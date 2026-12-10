# Daste Native Alpha 174 — capture and visual regression hotfix

- Retry transient clipboard observations after a bounded interval; preserve new notifications during reentrant COM callbacks.
- Recover supported companion formats when an optional medium or virtual-file group cannot be obtained. Direct Win32 fallback for known byte-backed formats when OLE fails; reduced data stays local only.
- Preserve raw data when the portable envelope cannot be encoded. Existing privacy-marker and known-sensitive-app exclusions remain mandatory.
- Repeat copies refresh time and rank by default on standalone profiles unless the user configured another preference. Pinned order is preserved.
- Capture actual application icons from the source HWND/executable, cache premultiplied pixels by source, read them back across restarts, remove internal source prefixes and use local App Paths fallback for older entries. No generic icon is mislabeled as a captured application icon.
- Restore the material-aware tray menu with working settings, history, hotkeys, pause, database management, import, sync, update and exit commands. Accessibility fallback uses the system menu.

New tests cover source icon persistence, cross-process icon capture, temporary lock and direct recovery, tray command state and previous-version install. No claim that every real application or rapidly replaced clipboard generation is recoverable: protected/unknown owners and unsupported formats remain excluded as appropriate. Physical Office, actual application icons and tray rendering require desktop acceptance. Publication is gated on the existing Windows Acrylic and cross-platform tests.

Follow-up: keep the real icon assertion; use a normal fixture window class with a registered icon and retry executable extraction if a returned window icon cannot be rendered. Local-history permission marker is interpreted by value, cloud-upload veto no longer suppresses local history, automatic sync remains restricted. Added real clipboard marker regression cases.
