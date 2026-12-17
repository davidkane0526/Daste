#include "MaterialABI.h"
#include "MaterialCapabilities.h"
#include "MaterialEngine.h"
#include "MaterialParameters.h"

#include <windows.h>
#include <cassert>
#include <iostream>

using namespace dk::material;

namespace {

HWND createTestWindow() {
    static bool registered = false;
    const wchar_t* clsName = L"DKMaterialUnitTestWindow";
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = clsName;
        RegisterClassExW(&wc);
        registered = true;
    }
    return CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        clsName,
        L"DKMaterial Test",
        WS_POPUP,
        10, 10, 320, 200,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
}

void testParametersAndBlendMath() {
    GlassParamsV1 p{};
    p.rgb = 0xFF112233u;
    p.blur = 150.f;
    p.tint = -5.f;
    p.overlay = 200.f;
    p.saturation = 250.f;
    p.brightness = -10.f;
    p.systemLuminosity = 120.f;
    p.cornerRadiusDip = -4.f;
    p.shadowStrength = 140.f;
    normalizeParams(p);

    assert(p.structSize == sizeof(GlassParamsV1));
    assert(p.abiVersion == 1u);
    assert(p.rgb == 0x00112233u);
    assert(p.blur == 100.f);
    assert(p.tint == 0.f);
    assert(p.overlay == 100.f);
    assert(p.saturation == 200.f);
    assert(p.brightness == 0.f);
    assert(p.systemLuminosity == 100.f);
    assert(p.cornerRadiusDip == 0.f);
    assert(p.shadowStrength == 100.f);

    // Daste multi-layer policy: main panel backdrop keeps overlay = 0, popup floors at 30
    assert(computeEffectiveOverlayPercent(SurfaceRole::MainPanel, BlendPolicy::DasteMultiLayer, 12) == 0);
    assert(computeEffectiveOverlayPercent(SurfaceRole::Dialog, BlendPolicy::DasteMultiLayer, 12) == 30);
    assert(computeEffectiveOverlayPercent(SurfaceRole::Dialog, BlendPolicy::DasteMultiLayer, 55) == 55);

    // DNest single-layer host retains exact overlay
    assert(computeEffectiveOverlayPercent(SurfaceRole::MainPanel, BlendPolicy::SingleLayerHost, 12) == 12);

    // Effective tint alpha math: 100 - (100 - 12)*(100 - 30)/100 = 100 - 61.6 = 39
    assert(computeEffectiveTintPercent(12, 0) == 12);
    assert(computeEffectiveTintPercent(12, 30) == 39);
    assert(computeTintAlphaByte(12, 0) == 31);  // (12*255+50)/100 = 31

    // Popup policy parity
    assert(resolvePopupMaterialKind(false, 3) == MaterialKind::Solid);
    assert(resolvePopupMaterialKind(true, 0) == MaterialKind::Solid);
    assert(resolvePopupMaterialKind(true, 5) == MaterialKind::Solid);
    assert(resolvePopupMaterialKind(true, 9) == MaterialKind::Solid);
    for (std::uint32_t m : {1u, 2u, 3u, 4u, 6u, 7u, 8u}) {
        assert(resolvePopupMaterialKind(true, m) == MaterialKind::PersistentAcrylic);
    }
    assert(resolvePopupOverlayAlpha(12, true) == 77u);
    assert(resolvePopupOverlayAlpha(12, false) == 194u);
}

void testAbiValidationAndLifecycle() {
    GlassParamsV1 badSize{};
    badSize.structSize = 4;
    assert(dkm_attach_v1(0, 0, 8, &badSize) != 0);

    HWND hwnd = createTestWindow();
    assert(hwnd != nullptr);
    const auto hwndVal = reinterpret_cast<std::uintptr_t>(hwnd);

    GlassParamsV1 badVer{};
    badVer.abiVersion = 99;
    assert(dkm_attach_v1(hwndVal, 0, 8, &badVer) == E_INVALIDARG);
    assert(dkm_update_v1(hwndVal, &badVer) == E_INVALIDARG);

    GlassParamsV1 valid{};
    valid.flags = kGlassFlagDark | kGlassFlagPersistent;
    assert(dkm_update_v1(hwndVal, &valid) == E_HANDLE);

    // GaussianBlur (5) must remain disabled
    {
        MaterialSession s;
        assert(!s.attach(hwndVal, SurfaceRole::MainPanel, MaterialKind::GaussianBlur, valid));
    }

    // Attach PersistentAcrylic via C++ API and enforce single-engine-per-HWND rule
    {
        MaterialSession primary;
        const bool ok = primary.attach(hwndVal, SurfaceRole::MainPanel, MaterialKind::PersistentAcrylic, valid);
        if (isMaterialAllowed()) {
            assert(ok);
            assert(primary.active());
            assert(primary.refracting());
            assert(primary.hostHwnd() != 0u);
            assert(primary.queryResult().actual == Backend::CompositionGlass);

            MaterialSession duplicate;
            assert(!duplicate.attach(hwndVal, SurfaceRole::MainPanel, MaterialKind::PersistentAcrylic, valid));

            valid.blur = 18.f;
            valid.shadowStrength = 25.f;
            assert(primary.update(valid));
            assert(primary.setBubbleBeak(8.f, 1));
            primary.setOpacity(0.85f);
            primary.setVisible(true);
            primary.resize(320, 200, 96.f);
            primary.sync();
        }
        primary.detach();
        primary.detach(); // double-detach must be safe
        assert(!primary.active());
    }

    // OpticalGlass (mode 6)
    {
        MaterialSession optical;
        const bool ok = optical.attach(hwndVal, SurfaceRole::MainPanel, MaterialKind::LiquidGlass, valid);
        if (isMaterialAllowed()) {
            assert(ok);
            assert(optical.refracting());
            assert(optical.queryResult().actual == Backend::OpticalGlass);
        }
        optical.detach();
    }

    // C ABI attach/update/query/detach cycle
    {
        valid.shadowStrength = 0.f;
        const HRESULT hr = dkm_attach_v1(
            hwndVal,
            static_cast<std::uint32_t>(SurfaceRole::Dialog),
            static_cast<std::uint32_t>(MaterialKind::PersistentAcrylic),
            &valid);
        if (isMaterialAllowed()) {
            assert(hr == 0);
            MaterialResult res{};
            assert(dkm_query_result_v1(hwndVal, &res) == 0);
            assert(res.actual == Backend::CompositionGlass);
            assert(dkm_set_visible(hwndVal, 1) == 0);
            assert(dkm_set_opacity(hwndVal, 0.9f) == 0);
            assert(dkm_sync(hwndVal) == 0);
        }
        dkm_detach(hwndVal);
        dkm_detach(hwndVal);
    }

    // DWM / SystemBackdrop modes (1, 2, 3)
    const auto caps = queryCapabilities();
    {
        MaterialSession dwmMica;
        EngineOptions opts{};
        opts.acrylicStrategy = DesktopAcrylicStrategy::DwmTransient;
        const bool ok = dwmMica.attach(hwndVal, SurfaceRole::MainPanel, MaterialKind::Mica, valid, opts);
        if (caps.systemBackdropSupported) {
            assert(ok);
            assert(dwmMica.queryResult().actual == Backend::DwmSystem);
        }
        dwmMica.detach();
    }

    DestroyWindow(hwnd);
}

} // namespace

int main() {
    testParametersAndBlendMath();
    testAbiValidationAndLifecycle();
    const auto caps = queryCapabilities();
    std::cout << "DKMaterial test passed | OS build=" << caps.osBuild
              << " backdropAllowed=" << caps.backdropAllowed
              << " systemBackdropSupported=" << caps.systemBackdropSupported << "\n";
    return 0;
}
