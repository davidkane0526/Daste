#pragma once
#include <windows.h>
#include <memory>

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
    void attach(HWND hwnd,float blur=0.f,UINT32 rgb=0,int tint=0) noexcept;
    void resize(UINT width, UINT height, float dpi) noexcept;
    void reset() noexcept;
    void visible(bool value) noexcept;
    void sync() noexcept;
    bool refracting() const noexcept { return scene_ != nullptr; }
};
}
