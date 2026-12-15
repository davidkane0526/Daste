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

Localization.h now declares the function only; Localization.cpp owns the unchanged table. NativePanelMain.cpp uses the host/panel API; EmbeddedHistory.cpp owns the existing panel state and implementation in its original order. This first translation-unit boundary avoids recompiling the panel implementation for host-only edits. The API temporarily exposes existing UI-thread state to preserve behavior; moving those fields behind narrower operations is a subsequent step. Do not mechanically move EmbeddedHistory fragments into independent TUs: they share internal state and include-order dependencies. First introduce explicit state/services boundaries and migrate one module at a time. Shared PCH across test executables requires identical flags and definitions; independent test processes are intentionally retained (clipboard, COM, SQLite fixtures, child-process tests). CI generator/cache migration is a separate experiment, not a change to the release gate.

MSVC /Z7 retains object debug information for sccache; the linker continues to emit the existing PDB. This path and optional PCH need Windows verification before adoption.

## CI duplicate work removal

The full Windows matrix now configures with DASTE_TEST_MATRIX_ONLY=ON, which keeps the complete regression targets and both compatibility probes but omits the standalone Daste target and its duplicate package smoke. The independent standalone build still compiles Daste and runs the actual package/desktop smoke, binary replay, installer, Office/browser, symbol and release gates. Shared icon generation remains available to the OLE test. The two CTest invocations together retain the former test coverage, without building Daste twice. Per-stage build seconds are uploaded with native-test-logs.

## Bounded source parallelism and shared test PCH

Visual Studio builds use /MP2 for independent Daste source files (not Ninja or PCH/profile mode); -Jobs 1 limits it to one. The test PCH experiment uses STL only and groups single-source test executables by the final compilation environment. It retains independent test processes. Enable with -Pch on a selected test target, or -DDASTE_ENABLE_TEST_PCH=ON on the full matrix. A selected target may build its group's PCH host as a dependency. It remains opt-in pending complete Windows verification.

## Reproducible benchmark

In x64 Developer PowerShell after installing SQLite, run ./scripts/benchmark-native-build.ps1 -Repeats 3 -Jobs 4 -IncludeTestMatrix (add -IncludeSccache if installed). It creates fresh directories and writes a CSV after each stage. It compares VS, Ninja, Ninja+PCH, and optionally Ninja+sccache, recording fresh-tree build, no-op build, and real warm-cache rebuild separately. Cache statistics are cumulative; use the before/after delta. The existing cache is not cleared. The isolated GitHub performance workflow runs one trial including both full Ninja regression matrices, without publishing or modifying the update channel.

## Incremental work and MCP boundary

The MCP settings implementation now compiles independently; the existing owner thread, confirmation checks, token lifetime, private clipboard timer and close handling are unchanged. The benchmark can invalidate one source or header with -MeasureIncremental (timestamps only, restored in finally). Run it in an isolated checkout with no competing build process. The CI experiment installs the pinned sccache 0.12.0 Windows binary, verifies SHA-256, and records real compiler cache hits separately from no-op rebuilds. Development builds auto-select Ninja+STL PCH only in a prepared x64 VS developer shell; explicit -Generator and -Pch:$false are available. Formal package defaults and the release channel are unchanged. Other UI fragments still share their original state and are not yet independently compiled.
