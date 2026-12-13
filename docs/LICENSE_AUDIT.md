# Code origin and license audit

Date: 2026-12-13. Baseline: main 72404c1. Upstream compared: [Ditto a80fd353](https://github.com/sabrogden/Ditto/commit/a80fd3536bc407cac8cce43b5682022282ace983).

## Licenses

| Component | License | Where it is used |
|---|---|---|
| Daste (this repository) | GPL-3.0 ([LICENSE](../LICENSE)) | Everything here |
| Ditto, pinned a80fd353 | GPL-3.0 (upstream LICENSE) | Only the compatibility build (vendor/Ditto, scripts/stage_daste.py), removed after this audit |
| SQLite | Public domain | Native history store, linked through vcpkg |
| Windows SDK system libraries | Part of Windows | Native executable imports |
| Windows App SDK 1.8 runtime | Microsoft redistribution terms (not reviewed here) | Optional AcrylicRuntime folder built by build-native-acrylic.ps1 |
| Python 3 | Build time only | Icon generation, packaging and test scripts |

Daste and Ditto use the same license. Code or behavior that Daste took from Ditto therefore stays compatible as long as Daste stays GPL-3.0, and removing the Ditto build does not change Daste's license. The README keeps credit to Ditto.

## What the native build compiles

Method: follow every quoted #include from the sources listed in CMakeLists.txt and cmake/NativeApplication.cmake (81 sources, 326 files reached). No file under vendor/Ditto is reached. These DK files were reached only from the Ditto compatibility build and were removed with it:

- DK/App/DittoBackend.h, DK/App/DittoPanelHost.h
- DK/Adapters/DittoPanelOptions.h, DittoOperations.h, DittoSettingsStore.h, DittoEngineCompatibility.h, DittoShortcutRegistry.h, DittoClipboardLoadPort.h, PreviewSnapshot.h
- DK/Services/DasteProfileMigration.h, Win32NativeTrialCaptureGate.h

DK/Services/IClipboardService.h is not included by any file.

The legacy option port (DK/Services/LegacyPanelOptions.h) and the legacy branches in DK/App/EmbeddedHistory/ were removed after the Ditto build was retired. The panel host interface now has no legacy capability, and every settings page reads and writes the native `DasteNative*` keys only.

Kept on purpose: DittoHistoryRepository.h, DittoSyncHistoryStore.h, ExistingDittoDb.h and DatabaseMergeJob.h. They read and import databases in Ditto's file format. They contain no Ditto source.

## Copied lines

Method: normalize each line (remove whitespace and // comments) and look for lines of 30 or more characters that also appear in Ditto's .c, .cpp and .h files. Searched DK, tests, scripts, installer and cmake.

- scripts/stage_daste.py: 9 lines. These are search anchors for patching Ditto, and the script is retired with the Ditto build.
- DK/Adapters/DittoOperations.h: 2 lines (Ditto API calls). Ditto build only.
- Native files: only `#pragma comment(lib, ...)` and the common-controls manifest pragma, which are standard Windows boilerplate.

Limits: this finds copied lines, not reformatted or rewritten code. Parts of Daste follow Ditto's behavior on purpose (clipboard formats, database schema, shortcut metadata) so it can import old data. Because both projects are GPL-3.0, that does not need a license change.

## Not checked

- The redistribution terms of the Windows App SDK runtime shipped in AcrylicRuntime.
- Licenses of vcpkg ports beyond SQLite (no other port is used by the native target).
