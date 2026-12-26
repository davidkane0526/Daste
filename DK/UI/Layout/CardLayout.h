#pragma once
#include <algorithm>
#include <cstddef>
#include "PinnedStack.h"
namespace dk {
struct CardLayout {
    static constexpr float width=220, gap=12, step=width+gap, inset=16;
    std::size_t count=0, first=0, selected=0, pinned=0;
    float cardWidth=width,cardGap=gap,outerInset=inset;
    bool stackPins=true;
    bool favoritesView=false;
    // Docked side panel: the same one-dimensional layout runs downwards.
    // cardWidth is then the card height and pinned clips are short rows.
    bool vertical=false;
    static constexpr float pinRow=40;
    static constexpr std::size_t maxPinRows=4;
    // Favorites always use full-width tiles without changing the saved global preference.
    bool depthStack() const noexcept{return stackPins&&!favoritesView&&!vertical;}
    float stride() const noexcept{return cardWidth+cardGap;}
    std::size_t fullSlots(float viewport) const noexcept {
        if (viewport <= 2*outerInset) return 0;
        return (std::max<std::size_t>)(1, static_cast<std::size_t>((viewport-2*outerInset+cardGap)/stride()));
    }
    std::size_t fixedVisible(float viewport)const noexcept {
        if(vertical){
            auto n=(std::min)(maxPinRows,(std::min)(pinned,count));
            // Always leave room for at least two history cards.
            const float reserve=count>pinned?2*stride():0.f;
            while(n&&2*outerInset+float(n)*pinRow+reserve>viewport)--n;
            return n;
        }
        auto slots=fullSlots(viewport);if(count>pinned&&slots)--slots;
        return (std::min)(maxVisiblePins,(std::min)((std::min)(pinned,count),slots));
    }
    float fixedSpan(float viewport)const noexcept{
        const auto n=fixedVisible(viewport);return !n?0.f:vertical?float(n)*pinRow:depthStack()?pinSpan(n,cardWidth):float(n)*stride()-cardGap;
    }
    float ordinaryLeft(float viewport)const noexcept{
        const auto n=fixedVisible(viewport);return outerInset+(n?fixedSpan(viewport)+cardGap:0.f);
    }
    std::size_t ordinaryVisible(float viewport)const noexcept{
        const float available=viewport-outerInset-ordinaryLeft(viewport);
        if(available<=0)return 0;
        return (std::max<std::size_t>)(1,static_cast<std::size_t>((available+cardGap)/stride()));
    }
    std::size_t visible(float viewport)const noexcept{return fixedVisible(viewport)+ordinaryVisible(viewport);}
    float fixedX(std::size_t i)const noexcept{return outerInset+float(i)*(vertical?pinRow:depthStack()?pinPitch(cardWidth):stride());}
    std::size_t newest()const noexcept{return count>pinned?pinned:0;}
    std::size_t home(float viewport)const noexcept{return fixedVisible(viewport)?0:(std::min)(pinned,count?count-1:0);}
    std::size_t slotIndex(std::size_t slot,float viewport)const noexcept{auto n=fixedVisible(viewport);return slot<n?slot:first+slot-n;}
    std::size_t slotOf(std::size_t index,float viewport)const noexcept{
        auto n=fixedVisible(viewport);if(index<n)return index;
        if(index<pinned||index<first||index-first>=ordinaryVisible(viewport))return std::size_t(-1);
        return n+index-first;
    }
    void normalize(float viewport) noexcept {
        pinned=(std::min)(pinned,count);if (!count) { first=selected=0; return; }
        selected=(std::min)(selected,count-1);
        if(count==pinned){first=pinned;return;}
        const auto n=(std::max<std::size_t>)(1,ordinaryVisible(viewport));
        first=(std::max)(pinned,(std::min)(first,count>n?count-n:0));
        if(selected<pinned)return;
        if (selected<first) first=selected;
        if (selected-first>=n) first=selected-n+1;
    }
    void move(int direction,float viewport) noexcept {
        if(!count||!direction)return;auto fixed=fixedVisible(viewport);
        if(direction<0){if(selected>pinned)--selected;else if(selected==pinned&&fixed)selected=fixed-1;else if(selected<pinned&&selected)selected=(std::min)(selected-1,fixed?fixed-1:0);}
        else if(selected<pinned){if(selected+1<fixed)++selected;else if(pinned<count)selected=first;}else if(selected<count-1)++selected;
        normalize(viewport);
    }
    void moveOrdinary(int direction,float viewport) noexcept{
        if(count<=pinned)return;
        if(selected<pinned)selected=first;else if(direction<0&&selected>pinned)--selected;else if(direction>0&&selected+1<count)++selected;
        normalize(viewport);
    }
    float x(std::size_t index) const noexcept { return outerInset+(static_cast<float>(index)-static_cast<float>(first))*stride(); }
};
}
