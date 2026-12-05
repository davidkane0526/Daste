#pragma once
#include <windows.h>
#include <memory>
#include <cstddef>
#include "PersistentGlassParameters.h"

namespace dk {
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
    void attach(HWND hwnd,float blur=0.f,UINT32 rgb=0,int tint=0,bool popup=false) noexcept;
    static void setPersistentParameters(PersistentGlassParameters parameters) noexcept;
    static PersistentGlassParameters persistentParameters() noexcept;
    void resize(UINT width, UINT height, float dpi) noexcept;
    void reset() noexcept;
    void visible(bool value) noexcept;
    void sync() noexcept;
    struct ControlShape {RECT bounds;float radius;COLORREF color;};
    bool paintControl(HWND child,const ControlShape* shapes,std::size_t count) noexcept;
    void removeControl(HWND child) noexcept;
    bool refracting() const noexcept { return scene_ != nullptr; }
};
}
