# Native settings migration

Standalone settings are typed rows in the independent SQLite profile. The old portable profile copy (DasteProfileMigration.h) belonged to the retired Ditto compatibility build and has been removed.

## Explicit portable preferences import

Use **Settings > System > Database management > Import Ditto or legacy Daste preferences** and select an existing Daste.Settings or Ditto.Settings file (or INI). The Daste section is preferred; Ditto is used when Daste is absent. The source is read only. The confirmation explicitly limits the scope. The import is one transaction with INSERT OR IGNORE: existing native settings win, including values of a different type. Restart the application to apply appearance values. Invalid values are counted, not clamped silently. No identity, trust, capture authorization, passwords, DB location, autostart, updater state, global hotkeys, scripts or automatic retention settings migrate.

| Pinned Ditto Options.cpp key | Native key |
|---|---|
| RestoreClipboardDelay | DasteNativeRestoreClipboardDelay |
| FirstTenHotKeysStart | DasteNativeFirstPosition |
| MultiPasteReverse | DasteNativeReverseMultiPaste |
| SaveMultiPaste | DasteNativeSaveMultiPaste |
| MultiPasteSeparator | DasteNativeMultiPasteSeparator |
| SendPasteMessageAfterSelection | DasteNativePasteAfterSelection |
| UpdateTimeOnPaste | DasteNativeUpdateOrderOnPaste |
| UpdateClipOrderOnCtrlC | DasteNativeUpdateOrderOnCopy |
| HideDittoOnHotKeyIfAlreadyShown | DasteNativeHideOnActivation |
| AllowDuplicates | DasteNativeAllowDuplicates |

Selected existing Daste appearance, layout and native paste keys also migrate verbatim within current bounds. Full table is in NativeSettingsStore::importLegacyPreferences. NativeHistoryStoreTest exercises existing-value protection, range rejection, alias precedence, repeated import, identity/consent/hotkey/retention exclusion and history preservation. File chooser and actual INI parsing still require desktop acceptance. Installed legacy registry preferences are not silently imported. The same explicit portable import now offers opt-in shortcut migration: source keys DittoHotKey, DittoHotKey2/3, Position1–10, CopyBufferCopy/Paste/CutHotKey_0–4, TextOnlyPaste and SaveClipboard map to native settings. Native names win; existing keys including disabled zero remain unchanged. In-profile duplicate chords and invalid packed flags are rejected; actual OS registration happens on restart and is shown in Global hotkeys. No live rebind or automatic registry import. Per-clip, group and CopyAndSaveClipboard shortcuts are not implemented. Native history backup recovery retains history/buffer references and never restores settings or trust automatically.


## Installed legacy profiles

The same explicit import now offers a choice between portable INI and installed registry configuration, then selects exactly HKCU\\Software\\Daste or HKCU\\Software\\Ditto (verified staged Options.h and pinned Ditto Options.h). The reader opens with KEY_QUERY_VALUE, asks only for the existing importer whitelist, accepts REG_DWORD and bounded literal REG_SZ, and does not enumerate, modify or export the registry. The same collision and existing-setting protection applies. The installed self-test creates a uniquely named volatile fixture registry key outside both production roots, reads it through the actual read-only adapter, verifies excluded settings and deletes only its own key. GUI source chooser itself is still untested interactively.
