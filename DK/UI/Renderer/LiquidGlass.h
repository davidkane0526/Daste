#pragma once
#include <windows.h>
#include <memory>
#include <cstddef>
#include "PersistentGlassParameters.h"
#include "PopupGlassEdge.h"
#include "GlassStyleSetting.h"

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
    // Menus and dialogs stand off the desktop with DKMaterial's measured Windows menu
    // outline and shadow, which follow the theme. Off gives the look before it back.
    static void setPopupElevation(bool on) noexcept;
    static bool popupElevation() noexcept;
    // Width of the outline this surface shows, which the content must leave free; 0 = none.
    float outlineDip() const noexcept;
    // Glass thickness for menus and dialogs without elevation (never the main panel).
    // Applied to every live popup glass on this thread and to the ones created later.
    static void setPopupEdge(PopupGlassEdge edge) noexcept;
    // The current appearance: sets DKMaterial's dark flag on persistent glass (mode 8).
    static void setDarkTheme(bool dark) noexcept;
    // DKMaterial glass style for persistent glass (mode 8, menus and dialogs).
    static void setGlassStyle(GlassStyleSetting style, UINT32 accentRgb) noexcept;
    void resize(UINT width, UINT height, float dpi) noexcept;
    void reset() noexcept;
    void visible(bool value) noexcept;
    void sync() noexcept;
    // False while Windows still compiles the glass effects; until then nothing is drawn.
    bool ready() const noexcept;
    // The companion window that carries the glass, or null.
    HWND host() const noexcept;
    struct ControlShape {RECT bounds;float radius;COLORREF color;};
    bool paintControl(HWND child,const ControlShape* shapes,std::size_t count) noexcept;
    void removeControl(HWND child) noexcept;
    bool refracting() const noexcept { return scene_ != nullptr; }
};
}
