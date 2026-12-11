# Native settings migration

Standalone settings are typed rows in the independent SQLite profile. The old portable profile copy in DK/Services/DasteProfileMigration.h is a compatibility-host feature, not a transfer into native SQLite.

## Explicit portable preferences import

Use the native tray **Import legacy preferences** action and select an existing Daste.Settings or Ditto.Settings file (or INI). The Daste section is preferred; Ditto is used when Daste is absent. The source is read only. The confirmation explicitly limits the scope. The import is one transaction with INSERT OR IGNORE: existing native settings win, including values of a different type. Restart the application to apply appearance values. Invalid values are counted, not clamped silently. No identity, trust, capture authorization, passwords, DB location, autostart, updater state, global hotkeys, scripts or automatic retention settings migrate.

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

Selected existing Daste appearance, layout and native paste keys also migrate verbatim within current bounds. Full table is in NativeSettingsStore::importLegacyPreferences. NativeHistoryStoreTest exercises existing-value protection, range rejection, alias precedence, repeated import, identity/consent/hotkey/retention exclusion and history preservation. File chooser and actual INI parsing still require desktop acceptance. Installed legacy registry preferences and copy-buffer shortcut bindings are not silently imported: rebind shortcuts in the native settings page; explicit registry import and collision handling remain open. Native history backup recovery retains history/buffer references and never restores settings or trust automatically.

