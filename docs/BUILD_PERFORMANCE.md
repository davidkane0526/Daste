# Build performance: development vs verified release

The normal Windows configuration returns from CMake at DASTE_NATIVE_ONLY=ON before the full test matrix. BUILD_TESTING=ON there registers the package smoke test only. The expensive full matrix uses DASTE_NATIVE_ONLY=OFF. Keep release gates intact.

From x64 Visual Studio Developer PowerShell:

    # Existing behavior: verified Release package, including acrylic and smoke test
    ./scripts/build-native.ps1
    # Fast incremental application: Debug, no packaging, no acrylic rebuild
    ./scripts/build-native.ps1 -BuildOnly
    # Debug application with the actual acrylic bridge
    ./scripts/build-native.ps1 -BuildOnly -WithAcrylic
    # Release-like development without packaging
    ./scripts/build-native.ps1 -BuildOnly -Config RelWithDebInfo
    # Selected test only (full matrix configured, only requested target built)
    ./scripts/build-native.ps1 -BuildOnly -Target sync_channel_failover_test -TestRegex '^sync_channel_failover$'
    # Alternate generator, separate build directory
    ./scripts/build-native.ps1 -BuildOnly -Generator Ninja
    # Independent cache experiment (CMake >=3.25, sccache installed)
    ./scripts/build-native.ps1 -BuildOnly -Generator Ninja -Sccache
    # Independent PCH experiment
    ./scripts/build-native.ps1 -BuildOnly -Pch
    # MSVC compile profiling, no production flag changes
    ./scripts/build-native.ps1 -BuildOnly -Config Release -ProfileCompile

Use -Jobs N to override the automatic CPU/memory bound. -RefreshDependencies forces vcpkg installation checks. -WithAcrylic makes the dev bridge incremental; -RebuildAcrylic forces rebuild. Production package default remains Release and retains the existing standalone smoke test. Full Windows CI retains every registered test and real clipboard/installer/upgrade gates.

## Measure, do not estimate

Compare the same commit, config, compiler/toolchain, CPU and input paths; repeat at least three times. Record cold build, warm no-op, one-source edit and one-header edit. For cache hits, remove the build outputs (not the cache) or force a real rebuild with unchanged inputs; a no-op second build cannot exercise sccache. Record compiler-launcher statistics, elapsed times, peak memory, and failures. Keep PCH and cache experiments separate. No performance improvement is claimed until measured.

## Architecture

Localization.h now declares the function only; Localization.cpp owns the unchanged table. Do not mechanically move EmbeddedHistory fragments into independent TUs: they share internal state and include-order dependencies. First introduce explicit state/services boundaries and migrate one module at a time. Shared PCH across test executables requires identical flags and definitions; independent test processes are intentionally retained (clipboard, COM, SQLite fixtures, child-process tests). CI generator/cache migration is a separate experiment, not a change to the release gate.

MSVC /Z7 retains object debug information for sccache; the linker continues to emit the existing PDB. This path and optional PCH need Windows verification before adoption.
