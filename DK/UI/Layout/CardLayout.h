#pragma once
#include <algorithm>
#include <cstddef>
namespace dk {
struct CardLayout {
    static constexpr float width=220, gap=12, step=width+gap, inset=16;
    std::size_t count=0, first=0, selected=0;
    float cardWidth=width,cardGap=gap,outerInset=inset;
    float stride() const noexcept{return cardWidth+cardGap;}
    std::size_t visible(float viewport) const noexcept {
        if (viewport <= 2*outerInset) return 0;
        return (std::max<std::size_t>)(1, static_cast<std::size_t>((viewport-2*outerInset+cardGap)/stride()));
    }
    void normalize(float viewport) noexcept {
        if (!count) { first=selected=0; return; }
        selected=(std::min)(selected,count-1);
        const auto n=(std::max<std::size_t>)(1,visible(viewport));
        first=(std::min)(first,count>n?count-n:0);
        if (selected<first) first=selected;
        if (selected-first>=n) first=selected-n+1;
    }
    void move(int direction,float viewport) noexcept {
        if(count && direction<0 && selected) --selected;
        if(count && direction>0 && selected<count-1) ++selected;
        normalize(viewport);
    }
    float x(std::size_t index) const noexcept { return outerInset+(static_cast<float>(index)-static_cast<float>(first))*stride(); }
};
}
