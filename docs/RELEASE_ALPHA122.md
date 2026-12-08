# Daste Alpha 122 — clipboard capture boundary (Windows x64)

Prerelease v0.1.0-alpha.122; native update protocol 122. This is not stable V1.0.

## What changed

- Added a platform-neutral multi-format clipboard payload model with stable format IDs, source encoding metadata and a 16 MiB aggregate snapshot limit.
- Added the versioned DCP1 binary envelope and strict encode/decode validation.
- Added Win32 format mapping, bounded HGLOBAL/IStream readers and IDataObject enumeration with explicit COM/STGMEDIUM ownership.
- Integrated the optional portable snapshot into the real CopyThread path. Daste derives it from formats already loaded into Ditto's CClip; it does not read the system clipboard a second time.
- The original Ditto CClip remains authoritative for the local database and paste behavior. Custom formats are not filtered or replaced.
- ANSI source code pages come from CF_LOCALE when available. If the source locale is absent, the code page remains unknown (0); Daste does not guess the host ACP.

## Validation

GitHub Actions #273 passed all jobs:

- Windows native tests: 59/59.
- Linux and macOS portable-core tests.
- Ditto upstream and Daste Windows Release x64 builds.
- Actual native panel startup and live clipboard/history/Pinboards interaction.
- Real paste and focus-restoration checks.

## Important limits

- The portable payload is currently an in-memory snapshot attached to CClip; it is not persisted in a new database table and is not sent to another device.
- No live sync transport is enabled. Pairing, trust, TLS session and production outbox integration remain separate gates.
- No database schema migration is performed.
- The 16 MiB limit applies to the optional portable snapshot, not to Ditto's original native clipboard formats.
- No macOS or Android clipboard frontend is included.

## Upgrade and test

Back up the Daste profile/database before upgrading. Close Daste before replacing files. Use the Windows x64 ZIP or installer, compare the downloaded package with SHA256SUMS.txt, then test ordinary text, Unicode, HTML/RTF, images, repeated rapid copies, history, pins and paste into the original application.

This prerelease passed the automated Windows fixture. Testing on the target PC is still recommended, especially with delayed-rendering applications and large/custom clipboard formats.
