#pragma once
#include <windows.h>
#include <memory>

namespace dk {
// The backdrop stays in the compositor. The UI swap chain above it contains
// only tint, surface lighting and controls.
class LiquidGlass {
    struct Scene;
    std::unique_ptr<Scene> scene_;
public:
    LiquidGlass();
    ~LiquidGlass();
    void attach(HWND hwnd) noexcept;
    void resize(UINT width, UINT height, float dpi) noexcept;
    void reset() noexcept;
    bool refracting() const noexcept { return scene_ != nullptr; }
};
}
