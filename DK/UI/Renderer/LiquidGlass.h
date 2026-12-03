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
    void attach(HWND hwnd) noexcept;
    void resize(UINT width, UINT height, float dpi) noexcept;
    void reset() noexcept;
    void visible(bool value) noexcept;
    void sync() noexcept;
    bool refracting() const noexcept { return scene_ != nullptr; }
};
}
