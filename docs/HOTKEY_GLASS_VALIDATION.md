# Daste: independent activation and cleaner glass (development)
- Primary activation is moved to the Daste.GlobalHotkey message-only HWND, with MOD_NOREPEAT and two-second retry. It uses the migrated primary key and stores changes under DastePrimaryHotkey. Secondary Ditto core hotkeys remain unchanged.
- Settings show actual registration success or the Win32 error. Rebinding is transactional; occupied keys are never forcibly released from other processes.
- Existing database, portable profile file and updater executable naming remain compatible. This is not a full executable or registry migration.
- Glassmorphism attempts the experimental native blur first, then Windows Desktop Acrylic; transparent composition applies a neutral white/dark tint. Card shadows and header tint are reduced. No independent Gaussian radius or saturation is claimed.
- Alpha 25 already parks the panel with SW_HIDE and reuses its renderer on reopening.
- Required Windows checks: legacy key migration; actual Ctrl+backtick opens/toggles the same HWND; occupied key returns 1409; releasing it allows retry; failed rebind restores previous key; disabled hotkey stays disabled; no stale Ditto process; real caret paste; light/dark glass visual check on contrasting desktop. No Windows results are asserted here.
