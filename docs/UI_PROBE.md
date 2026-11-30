# Phase 1/2 native probe
A standalone Win32 HWND/Direct2D HWND render target and DirectWrite sample window. No MFC integration, no real clipboard data, no paste operation, no network, no hotkey. Uses event-driven painting; basic DPI handling, resize, visible card drawing, navigation and target discard/recreate path. Direct2D 1.0 HWND target is an initial fallback; D2D 1.1/D3D11/DXGI/WIC/Acrylic and production device-loss verification remain open.

Build on Windows with Visual Studio and CMake:
```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
.\build\Release\DasteUiProbe.exe
```
The executable is a probe, not a release. Windows build and interactive testing NOT RUN.
Portable CardLayout test compiled and ran locally on Linux with C++20, -Wall -Wextra -Werror; assertion checks passed. No UI or Windows test implied.
