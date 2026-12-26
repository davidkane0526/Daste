# Alpha 130 platform integration contract

## Build boundary

The portable C++20 headers under DK/Core, DK/Services and DK/Sync include device identity, capture/payload policy, durable wire models, authenticated framing, worker ownership, reconnect policy, LIVE/1–3 heartbeat and AutomaticSyncEngine. The engine uses SyncAuthorityPort, AutomaticQueuePort and AutomaticHistoryPort; the native worker supplies the authenticated channel, storage ports and monotonic scheduling. No Win32 or SQLite types appear in these port interfaces. SQLite adapter fixtures are separate from the interface target.

Desktop host validation (Linux/macOS with a C++20 compiler, CMake >=3.20, Threads and SQLite3):
```sh
cmake -S DK/Core -B build/core -DCMAKE_BUILD_TYPE=Release
cmake --build build/core --parallel
ctest --test-dir build/core --output-on-failure
```

## Adapter responsibilities

| Boundary | Windows today | macOS implementation needed | Android implementation needed |
|---|---|---|---|
| Capture/load | CopyThread, Win32 clipboard | NSPasteboard changeCount and native type mapping; opt-in sampling | ClipboardManager within OS-permitted focused UI/IME; no privileged background bypass. This row is about an installed app; the route without an app is described below |
| History | Ditto SQLite adapter | native SQLite schema adapter and immutable source IDs | app-private SQLite/Room bridge with immutable IDs |
| Identity/trust | CNG non-exportable key, pinned Schannel | Keychain/Security framework key and certificate; pin DER SHA-256 | Android Keystore identity, platform TLS provider, exact DER pin verification |
| Transport | Winsock and Schannel | Network.framework or audited TLS transport with verified mutual pinning | platform TLS socket/NDK adapter, verified mutual pinning and lifecycle |
| Encryption | DPAPI | Keychain-managed AEAD key, durable authenticated envelopes | Keystore-backed AEAD, app-private DB |
| Background | MainFrame worker fleet | app lifecycle/launch consent; sleep/wake reconnection | foreground service only where OS permits; user-visible notification, stop and battery policy |
| UI | C++17 Win32 host | SwiftUI/AppKit bridge | Kotlin/Compose, JNI/C++ bridge |

Use identical bounded frame format, exact peer identity, protocol mode, event/object/sequence tuple and durable final Applied ACK semantics. Do not replace mutual TLS authentication with a mere address or shared pairing code. Unknown clipboard owners, unsupported formats or absent consent fail closed. PNG decoding needs a real bounded native decoder; the portable engine delegates it. Trust checks and receipt commits must be atomic with respect to persistent revocation, and received items must not be automatically recaptured. Do not write the system clipboard on receipt. The history port must distinguish definitively missing rows from unavailable/edited rows, and must not acknowledge a failed commit.

Android NDK consumers should set `DASTE_BUILD_CORE_TESTS=OFF` before `add_subdirectory(DK/Core)` and link `Daste::Core` in a separate app adapter target, with a pinned supported NDK, libc++ C++20, arm64-v8a first; use a bundled SQLite or platform bridge, not host FindSQLite3 libraries. A standalone Android toolchain smoke build and real JNI integration are still needed. For macOS, first build the portable test suite on the host, then implement pasteboard and identity/transport adapters and verify real mutually pinned TLS. No new workflow or native mobile app is shipped by this change.

## Android without an app

Separate from the table above, Windows can sync text with one Android 11+ phone through the phone's own wireless debugging (see [ANDROID_WIRELESS.md](ANDROID_WIRELESS.md)). It is not a peer of the device sync protocol and shares none of its trust. Only here a helper runs as the phone's shell user and reads the clipboard in the background, and received text goes to the Windows clipboard, as with the iPhone. It starts only after the user pairs the phone and turns the switch on, checks a per-phone secret in both directions before any text, and can be removed from the phone from the settings page.

## Acceptance gates

Portable failure tests plus existing real Windows TLS integration are necessary but insufficient. Test cross-process restart, physical clipboard capture/paste, simultaneous physical peers, long-duration reconnect and revocation on Windows first. Then run native cross-platform handshake, history receipt replay and permission/lifecycle tests before claiming any new platform support. Keep automatic sync disabled unless expressly authorized.

For embedding the core target without host SQLite or tests: `cmake -S DK/Core -B build/core-interface -DDASTE_BUILD_CORE_TESTS=OFF`. This configures a static library target, not an Android executable. A consuming application must compile the relevant engine headers using its own toolchain and supply the adapters above.


## Alpha 130 closeout

The compiled static Daste::Core target includes CoreBoundary.cpp even when tests are disabled. Configure-time traversal rejects native host headers in its common include closure. Its common closure uses SyncRuntimeTypes, CaptureSourcePolicy, CaptureMailbox, CaptureQueuePump, PersistentSyncEngine, SyncTransportPort, SyncWorkerPorts and PayloadProtector. Native executable names, wide paths and legacy profile DTOs remain host compatibility code. Capture source uses scoped application identities and opaque UTF-8 profile keys; unknown source fails closed. Native storage verifies existing physical bindings and exact history snapshots. Native connection factory owns TLS/socket/credential handles. Windows preserves original Ditto storage and DPAPI envelopes, CNG keys and LIVE/1–3. No data migration. macOS and Android must implement native permissions, history storage, credential and TLS adapters; no native client or NDK build is claimed.
