# Daste Alpha 28

## Default language
- Fresh installations and profiles without an explicit language preference default to Simplified Chinese in both the native panel and core Options.
- Preserve an existing explicit English or Chinese preference across upgrades; never overwrite a user's saved DasteLanguage value.
- The Windows UI fixture starts without a DasteLanguage key and checks that the first language toggle changes the Chinese default to English, then back to Chinese.

## Critical update-channel repair
- Correct the GitHub owner in the native version manifest, UI manifest, release page and UI-only asset URL. The Alpha 27 client pointed to davidkane0527/Daste, which does not exist; the real repository is davidkane0526/Daste. As a result Alpha 27 could not retrieve the native version pointer and could not discover a newer native release.
- Add regression assertions for both remote manifest paths and release/asset URLs.
- Bump native channel to 28 and use a fresh UI revision high-water setting.
- Keep the native updater download endpoint on the correct repository owner.
- Alpha 27 users must install this release manually once because the broken Alpha 27 client cannot discover Alpha 28. Future native updates use the corrected endpoint.

## Data and install behavior
- Daste.exe and the isolated Daste configuration/database namespaces remain unchanged.
- The updater only replaces managed application files in the same portable folder. It does not replace Daste.db, Ditto.db, Daste.Settings, Ditto.Settings, or user clipboard data.
- Existing portable folder must contain the `portable` marker and matching `Daste-native-version.txt`.
- Previous managed program files are retained under the local `.daste-update-<id>\backup\` directory for recovery.

## Validation
- Require Windows x64 compilation, native unit tests, integrated Daste panel startup, UI interaction checks, packaging integrity and immutable release publication.
- Add a unit regression test that asserts the live manifest endpoints use davidkane0526, not the nonexistent davidkane0527 owner.
