#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "LiquidGlass.h"
#include "MaterialEngine.h"
#include "GlassStyleSession.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace dk {

struct LiquidGlass::Scene {
    HWND hwnd = nullptr;
    UINT32 tintRgb = 0;
    int tintPercent = 0;
    bool persistent = false;
    bool popup = false;
    bool mainPanel = false;
    bool menuSurface = false;
    float customCornerDip = 0.f;
    dk::material::MaterialSession session;

    inline static thread_local PersistentGlassParameters parameters{};
    inline static thread_local PopupGlassEdge edge{};
    inline static thread_local bool elevation = true;
    inline static thread_local bool darkTheme = false;
    inline static thread_local GlassStyleSetting style{};
    inline static thread_local UINT32 styleAccent = 0;
    inline static thread_local Scene* first = nullptr;
    Scene* next = nullptr;
    bool linked = false;

    explicit Scene(HWND window, float blur, UINT32 rgb, int tint, bool isPopup, bool isMainPanel,
                   float cornerDip = 0.f, bool isMenuSurface = false)
        : hwnd(window),
          tintRgb(rgb),
          tintPercent((std::max)(0, (std::min)(100, tint))),
          persistent(blur > 0.f),
          popup(isPopup),
          mainPanel(isMainPanel),
          menuSurface(isMenuSurface),
          customCornerDip(cornerDip) {}

    dk::material::GlassParamsV1 makeParams() const noexcept {
        dk::material::GlassParamsV1 gp{};
        gp.rgb = tintRgb;
        gp.blur = static_cast<float>(parameters.blur);
        gp.tint = static_cast<float>(parameters.tint);
        gp.overlay = menuSurface ? 0.f : static_cast<float>(parameters.overlay);
        gp.saturation = static_cast<float>(parameters.saturation);
        gp.brightness = static_cast<float>(parameters.brightness);
        if (parameters.color >= 0) {
            gp.rgb = static_cast<std::uint32_t>(parameters.color);
        }
        gp.cornerRadiusDip = (customCornerDip > 0.f)
            ? customCornerDip
            : (mainPanel ? static_cast<float>(mainPanelCornerDip) : (popup ? 16.f : 14.f));
        gp.shadowStrength = 0.f;
        gp.blendPolicy = menuSurface
            ? dk::material::BlendPolicy::SingleLayerHost
            : dk::material::BlendPolicy::DasteMultiLayer;
        gp.flags = persistent ? dk::material::kGlassFlagPersistent : dk::material::kGlassFlagNone;
        // Mode 8 only: tells DKMaterial which theme the glass is for (style band and
        // edge colours). Mode 6 keeps its light rim as before.
        if (persistent && darkTheme) gp.flags |= dk::material::kGlassFlagDark;
        return gp;
    }

    void writeContourProperties() noexcept {
        if (!hwnd) return;
        const UINT dpi = GetDpiForWindow(hwnd);
        const float scale = static_cast<float>(dpi ? dpi : 96u) / 96.f;
        if (mainPanel) {
            const float panelRadius = static_cast<float>(mainPanelCornerPx(hwnd));
            SetPropW(hwnd, L"Daste.PanelContourRadius", reinterpret_cast<HANDLE>(static_cast<INT_PTR>(panelRadius)));
        }
        if (persistent && popup) {
            RECT wr{};
            const float radiusDip = customCornerDip > 0.f ? customCornerDip : 16.f;
            float radius = std::floor(radiusDip * scale + 0.5f);
            if (GetWindowRect(hwnd, &wr)) {
                const float w = static_cast<float>((std::max)(1L, wr.right - wr.left));
                const float h = static_cast<float>((std::max)(1L, wr.bottom - wr.top));
                radius = (std::min)({radius, w * 0.5f, h * 0.5f});
            }
            SetPropW(hwnd, L"Daste.PopupSmoothRadius", reinterpret_cast<HANDLE>(static_cast<INT_PTR>(radius)));
        }
    }

    void writeParameterProperties() noexcept {
        if (!hwnd || !persistent) return;
        const auto p = parameters;
        SetPropW(hwnd, L"Daste.LiveBlurAmount", reinterpret_cast<HANDLE>(static_cast<INT_PTR>(p.blur)));
        SetPropW(hwnd, L"Daste.LiveBlurValue", reinterpret_cast<HANDLE>(static_cast<INT_PTR>(p.blur + 1)));
        SetPropW(hwnd, L"Daste.LiveTintValue", reinterpret_cast<HANDLE>(static_cast<INT_PTR>(p.tint + 1)));
        SetPropW(hwnd, L"Daste.LiveSaturationValue", reinterpret_cast<HANDLE>(static_cast<INT_PTR>(p.saturation + 1)));
        SetPropW(hwnd, L"Daste.LiveBrightnessValue", reinterpret_cast<HANDLE>(static_cast<INT_PTR>(p.brightness + 1)));
        SetPropW(hwnd, L"Daste.LiveOverlayValue", reinterpret_cast<HANDLE>(static_cast<INT_PTR>(p.overlay + 1)));
        RemovePropW(hwnd, L"Daste.LiveParameterError");
    }

    void updateParameters() {
        if (!persistent || !session.active()) return;
        if (!session.update(makeParams())) {
            SetPropW(hwnd, L"Daste.LiveParameterError",
                     reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(static_cast<UINT>(session.lastHResult()))));
            return;
        }
        writeParameterProperties();
    }

    // Menus and dialogs get the elevation or the popup glass edge; the main panel and
    // other surfaces keep DKMaterial's default for their kind (none in mode 8).
    bool edgeSurface() const noexcept { return !mainPanel && (popup || menuSurface); }

    void applyEdge() noexcept {
        if (!edgeSurface() || !session.active()) return;
        dk::material::GlassEdgeV1 e{};
        // The lit edge works against the elevation: only one of them is drawn.
        const int thickness = elevation ? 0 : edge.thickness;
        e.thicknessDip = static_cast<float>(thickness);
        e.lightAngleDeg = static_cast<float>(edge.light);
        e.intensity = static_cast<float>(edge.intensity);
        if (session.setGlassEdge(e)) {
            SetPropW(hwnd, L"Daste.PopupEdgeThickness", reinterpret_cast<HANDLE>(static_cast<INT_PTR>(thickness + 1)));
        } else {
            RemovePropW(hwnd, L"Daste.PopupEdgeThickness");
        }
    }

    // DKMaterial picks the menu preset for these roles by itself and follows the theme.
    void applyElevation() noexcept {
        if (!edgeSurface()) return;
        if (elevation) session.resetElevation();
        else (void)session.setElevation(dk::material::ElevationV1{});
        if (outlineDip() > 0.f) SetPropW(hwnd, L"Daste.PopupElevation", reinterpret_cast<HANDLE>(static_cast<INT_PTR>(1)));
        else RemovePropW(hwnd, L"Daste.PopupElevation");
    }

    float outlineDip() const noexcept {
        if (!edgeSurface() || !session.active() ||
            (session.paramSpec().supported & dk::material::kParamElevation) == 0u) return 0.f;
        const auto e = session.elevation();
        return e.outlineOpacity > 0.f ? e.outlineDip : 0.f;
    }

    void applyStyle() noexcept {
        if (persistent && session.active()) applyGlassStyle(session, hwnd, style, styleAccent);
    }

    void link() {
        if (persistent && !linked) {
            next = first;
            first = this;
            linked = true;
        }
    }

    void unlink() {
        if (!linked) return;
        for (Scene** p = &first; *p; p = &(*p)->next) {
            if (*p == this) {
                *p = next;
                break;
            }
        }
        linked = false;
    }

    bool build() {
        const auto role = mainPanel
            ? dk::material::SurfaceRole::MainPanel
            : (menuSurface ? dk::material::SurfaceRole::Menu
                           : (popup ? dk::material::SurfaceRole::Dialog : dk::material::SurfaceRole::Other));
        const auto kind = persistent
            ? dk::material::MaterialKind::PersistentAcrylic
            : dk::material::MaterialKind::LiquidGlass;
        applyElevation(); // before the first frame
        const bool ok = session.attach(
            reinterpret_cast<std::uintptr_t>(hwnd),
            role,
            kind,
            makeParams());
        SetPropW(hwnd, L"Daste.LensStage", reinterpret_cast<HANDLE>(static_cast<INT_PTR>(session.lastStage())));
        if (!ok) {
            SetPropW(hwnd, L"Daste.LensError",
                     reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(static_cast<UINT>(session.lastHResult()))));
            return false;
        }
        SetPropW(hwnd, L"Daste.LiveGlassGeneration", reinterpret_cast<HANDLE>(session.generation()));
        SetPropW(hwnd, L"Daste.LiveGlassHost", reinterpret_cast<HANDLE>(session.hostHwnd()));
        writeContourProperties();
        if (persistent) {
            writeParameterProperties();
            link();
        }
        applyElevation();
        applyEdge();
        applyStyle();
        RemovePropW(hwnd, L"Daste.LensError");
        return true;
    }

    ~Scene() {
        unlink();
        session.detach();
        if (hwnd && IsWindow(hwnd)) {
            RemovePropW(hwnd, L"Daste.PopupSmoothRadius");
            RemovePropW(hwnd, L"Daste.PanelContourRadius");
            RemovePropW(hwnd, L"Daste.PopupEdgeThickness");
            RemovePropW(hwnd, L"Daste.PopupElevation");
            RemovePropW(hwnd, L"Daste.GlassStyle");
            for (auto key : {
                     L"Daste.LiveBlurAmount",
                     L"Daste.LiveBlurValue",
                     L"Daste.LiveTintValue",
                     L"Daste.LiveSaturationValue",
                     L"Daste.LiveBrightnessValue",
                     L"Daste.LiveOverlayValue",
                     L"Daste.LiveParameterError",
                     L"Daste.LiveGlassHost",
                     L"Daste.LiveGlassGeneration"}) {
                RemovePropW(hwnd, key);
            }
        }
    }
};

LiquidGlass::LiquidGlass() = default;
LiquidGlass::~LiquidGlass() = default;

void LiquidGlass::reset() noexcept {
    scene_.reset();
}

void LiquidGlass::setPersistentParameters(PersistentGlassParameters p) noexcept {
    p.normalize();
    if (p == Scene::parameters) return;
    Scene::parameters = p;
    for (auto* scene = Scene::first; scene; scene = scene->next) {
        try {
            scene->updateParameters();
        } catch (...) {
            SetPropW(scene->hwnd, L"Daste.LiveParameterError",
                     reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(E_FAIL)));
        }
    }
}

PersistentGlassParameters LiquidGlass::persistentParameters() noexcept {
    return Scene::parameters;
}

void LiquidGlass::setPopupEdge(PopupGlassEdge e) noexcept {
    e.normalize();
    if (e == Scene::edge) return;
    Scene::edge = e;
    for (auto* scene = Scene::first; scene; scene = scene->next) {
        scene->applyEdge();
    }
}

void LiquidGlass::setDarkTheme(bool dark) noexcept {
    if (dark == Scene::darkTheme) return;
    Scene::darkTheme = dark;
    for (auto* scene = Scene::first; scene; scene = scene->next) {
        try {
            scene->updateParameters();
        } catch (...) {
            SetPropW(scene->hwnd, L"Daste.LiveParameterError",
                     reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(E_FAIL)));
        }
    }
}

void LiquidGlass::setGlassStyle(GlassStyleSetting s, UINT32 accentRgb) noexcept {
    s.normalize();
    if (s == Scene::style && accentRgb == Scene::styleAccent) return;
    Scene::style = s;
    Scene::styleAccent = accentRgb;
    for (auto* scene = Scene::first; scene; scene = scene->next) {
        scene->applyStyle();
    }
}

void LiquidGlass::setPopupElevation(bool on) noexcept {
    if (on == Scene::elevation) return;
    Scene::elevation = on;
    for (auto* scene = Scene::first; scene; scene = scene->next) {
        scene->applyElevation();
        scene->applyEdge();
    }
}

bool LiquidGlass::popupElevation() noexcept {
    return Scene::elevation;
}

float LiquidGlass::outlineDip() const noexcept {
    return scene_ ? scene_->outlineDip() : 0.f;
}

void LiquidGlass::attach(HWND hwnd, float blur, UINT32 rgb, int tint, bool popup, bool mainPanel,
                         float cornerRadiusDip, bool menuSurface) noexcept {
    if (scene_) return;
    try {
        auto scene = std::make_unique<Scene>(hwnd, blur, rgb, tint, popup, mainPanel, cornerRadiusDip, menuSurface);
        if (!scene->build()) {
            return;
        }
        scene_ = std::move(scene);
    } catch (...) {
        SetPropW(hwnd, L"Daste.LensError", reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(E_FAIL)));
        reset();
    }
}

void LiquidGlass::resize(UINT width, UINT height, float dpi) noexcept {
    if (scene_ && width && height) {
        scene_->session.resize(width, height, dpi);
        scene_->writeContourProperties();
        scene_->session.sync();
    }
}

void LiquidGlass::visible(bool value) noexcept {
    if (scene_) {
        scene_->session.setVisible(value);
        scene_->writeContourProperties();
    }
}

void LiquidGlass::sync() noexcept {
    if (scene_) {
        scene_->session.sync();
    }
}

bool LiquidGlass::ready() const noexcept {
    return !scene_ || scene_->session.ready();
}

HWND LiquidGlass::host() const noexcept {
    return scene_ ? reinterpret_cast<HWND>(scene_->session.hostHwnd()) : nullptr;
}

bool LiquidGlass::paintControl(HWND child, const ControlShape* shapes, std::size_t count) noexcept {
    if (!scene_ || !shapes || !count) return false;
    try {
        std::vector<dk::material::ControlShapeV1> converted(count);
        for (std::size_t i = 0; i < count; ++i) {
            converted[i].left = shapes[i].bounds.left;
            converted[i].top = shapes[i].bounds.top;
            converted[i].right = shapes[i].bounds.right;
            converted[i].bottom = shapes[i].bounds.bottom;
            converted[i].radius = shapes[i].radius;
            converted[i].colorRef = static_cast<std::uint32_t>(shapes[i].color);
        }
        if (!scene_->session.paintControl(reinterpret_cast<std::uintptr_t>(child), converted.data(), count)) {
            RemovePropW(child, L"Daste.SmoothControl");
            return false;
        }
        SetPropW(child, L"Daste.SmoothControl", reinterpret_cast<HANDLE>(static_cast<INT_PTR>(1)));
        return true;
    } catch (...) {
        RemovePropW(child, L"Daste.SmoothControl");
        return false;
    }
}

void LiquidGlass::removeControl(HWND child) noexcept {
    RemovePropW(child, L"Daste.SmoothControl");
    if (scene_) {
        scene_->session.removeControl(reinterpret_cast<std::uintptr_t>(child));
    }
}

} // namespace dk
