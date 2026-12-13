# Ditto baseline

Retired: the vendor/Ditto submodule, build-upstream.ps1 and the comparison CI jobs were removed after the [license audit](LICENSE_AUDIT.md). This page is kept as a historical record; the commands below no longer work on main.

Pinned source: [Ditto a80fd3536bc407cac8cce43b5682022282ace983](https://github.com/sabrogden/Ditto/commit/a80fd3536bc407cac8cce43b5682022282ace983) (2026-10-01). The upstream history is retained through the Git submodule at vendor/Ditto; initialize it to obtain the full source. No upstream files are edited. This layout is an implementation adjustment to the originally proposed root-level import, avoiding history rewriting; integration patches must be versioned in Daste before production.

## Build inputs inspected

- CP_Main_10.sln, Release|x64; CP_Main.vcxproj uses Windows SDK 10.0, dynamic MFC and v143/v145 toolsets; install the required tools for each project configuration.
- Visual Studio C++ desktop workload, matching MFC/ATL components, Windows SDK, NuGet CLI and Git.
- packages.config: libpng-msvc-x64/x86 1.6.33.8807; zlib-msvc-x64/x86 1.2.11.8900.
- GPL-3.0 license retained; upstream source copyright notices remain in submodule.

From a Visual Studio developer PowerShell with nuget.exe on PATH:

```powershell
 git clone --recurse-submodules https://github.com/davidkane0526/Daste.git
 cd Daste
 .\scripts\build-upstream.ps1
````

## Results

- SHA and build-file inspection: done through GitHub.
- Local source checkout, MSBuild, original capture/paste and performance: NOT RUN. Current execution host is Linux, lacks Windows/MFC and cannot resolve github.com for a local Git clone. Do not treat the script as tested.
