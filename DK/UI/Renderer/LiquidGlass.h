#pragma once
#include <windows.h>
#include <memory>
#include <cstddef>
#include "PersistentGlassParameters.h"

namespace dk {
// Match the compact main-window silhouette, not the larger dialog radius.
inline constexpr int mainPanelCornerDip=8;
inline int mainPanelCornerPx(HWND hwnd) noexcept {const auto dpi=GetDpiForWindow(hwnd);return MulDiv(mainPanelCornerDip,dpi?dpi:96,96);}
// A click-through companion window immediately beneath the panel samples the
// live desktop with CompositionBackdropBrush. The UI swap chain stays above it.
class LiquidGlass {
    struct Scene;
    std::unique_ptr<Scene> scene_;
public:
    LiquidGlass();
    ~LiquidGlass();
    // Positive blur selects a single live blurred backdrop instead of the
    // nine-band refractive lens. The tint is composited by DWM, not captured.
    void attach(HWND hwnd,float blur=0.f,UINT32 rgb=0,int tint=0,bool popup=false,bool mainPanel=false,float cornerRadiusDip=0.f,bool menuSurface=false) noexcept;
    static void setPersistentParameters(PersistentGlassParameters parameters) noexcept;
    static PersistentGlassParameters persistentParameters() noexcept;
    void resize(UINT width, UINT height, float dpi) noexcept;
    void reset() noexcept;
    void visible(bool value) noexcept;
    void sync() noexcept;
    struct ControlShape {RECT bounds;float radius;COLORREF color;};
    bool paintControl(HWND child,const ControlShape* shapes,std::size_t count) noexcept;
    void removeControl(HWND child) noexcept;
    // Glass thickness drawn by DKMaterial inside the live glass (1.2+): band width,
    // stacked strokes, where the light comes from (0 top, clockwise) and strength.
    bool glassEdge(float thicknessDip, unsigned layers, float lightAngleDeg, float intensity) noexcept;
    bool refracting() const noexcept { return scene_ != nullptr; }
};
}
