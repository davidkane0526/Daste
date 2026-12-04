#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <appmodel.h>
#include <string>

// Match NativeAcrylicBridge's stable 1.8 bootstrap contract. A separate x64
// process avoids loading x64 DLLs into Inno Setup's 32-bit process.
int wmain() {
    wchar_t path[32768]{};
    const DWORD n = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    if (!n || n >= ARRAYSIZE(path)) return 2;
    std::wstring dll(path, n);
    const auto slash = dll.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return 2;
    dll.resize(slash + 1);
    dll += L"DasteRuntimeProbeBootstrap.dll";
    HMODULE module = LoadLibraryExW(dll.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!module) return 3;
    using Init = HRESULT (WINAPI*)(UINT32, PCWSTR, PACKAGE_VERSION, UINT32);
    using Shutdown = void (WINAPI*)();
    const auto init = reinterpret_cast<Init>(GetProcAddress(module, "MddBootstrapInitialize2"));
    const auto shutdown = reinterpret_cast<Shutdown>(GetProcAddress(module, "MddBootstrapShutdown"));
    if (!init || !shutdown) { FreeLibrary(module); return 4; }
    PACKAGE_VERSION minimum{};
    const HRESULT hr = init(0x00010008, L"", minimum, 0);
    if (SUCCEEDED(hr)) shutdown();
    FreeLibrary(module);
    return FAILED(hr) ? static_cast<int>(hr) : 0;
}
