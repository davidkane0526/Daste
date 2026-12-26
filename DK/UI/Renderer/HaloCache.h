#pragma once
#include <windows.h>
#include <d2d1.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <vector>
namespace dk {
// The halo behind a card (shadow, selection glow) is a stack of translucent
// rounded rectangles. They are drawn once into a small nine-part picture that
// fits every card of any size; later frames only place its parts. The pictures
// take a few KiB each and go with the render target that made them.
class HaloCache {
    using Bitmap=Microsoft::WRL::ComPtr<ID2D1Bitmap>;
    struct Halo {unsigned long long key;Bitmap picture;float corner,pad;};
    std::vector<Halo> halos_;std::vector<unsigned long long> asked_;
    static constexpr std::size_t limit_=24;
    static void remember(std::vector<unsigned long long>& keys,unsigned long long key){if(keys.size()>=limit_)keys.erase(keys.begin());keys.push_back(key);}
public:
    void clear(){halos_.clear();asked_.clear();}
    std::size_t size()const noexcept{return halos_.size();}
    static unsigned long long key(unsigned kind,float radius,UINT32 rgb,bool dark,float gain=1.f)noexcept{
        return (static_cast<unsigned long long>(kind)<<44)|(static_cast<unsigned long long>(dark)<<43)|((static_cast<unsigned long long>(gain*128.f)&0x7ff)<<32)|((static_cast<unsigned long long>(radius*4.f)&0xff)<<24)|(rgb&0xffffff);
    }
    // `layers(target,rect,opacity)` draws the halo itself; it reaches at most
    // `extent` beyond the card. Without `middle` the part that an opaque card
    // covers anyway is left out.
    template<class Layers> void draw(ID2D1RenderTarget* target,D2D1_RECT_F rect,float radius,float extent,unsigned long long key,float opacity,bool middle,Layers&& layers){
        float dx=96.f,dy=96.f;target->GetDpi(&dx,&dy);
        const float pixel=96.f/(dx>0.f?dx:96.f),pad=(std::ceil(extent/pixel)+1.f)*pixel;
        const float corner=pad+std::ceil((radius+extent+1.f)/pixel)*pixel,centre=2.f*pixel;
        key=(key<<16)^static_cast<unsigned long long>(dx*8.f);
        const float w=rect.right-rect.left,h=rect.bottom-rect.top,inside=corner-pad;
        auto found=std::find_if(halos_.begin(),halos_.end(),[&](const Halo& entry){return entry.key==key;});
        // Too small for nine parts, or seen for the first time: a value that
        // changes with every frame of an animation is not worth keeping.
        if(w<inside*2.f+centre||h<inside*2.f+centre){layers(target,rect,opacity);return;}
        if(found==halos_.end()){
            if(std::find(asked_.begin(),asked_.end(),key)==asked_.end()){remember(asked_,key);layers(target,rect,opacity);return;}
            Halo made{key,make(target,corner*2.f+centre,pad,pixel,layers),corner,pad};
            if(!made.picture){layers(target,rect,opacity);return;}
            if(halos_.size()>=limit_)halos_.erase(halos_.begin());
            halos_.push_back(std::move(made));found=halos_.end()-1;
        }
        const float side=corner*2.f+centre,from[]{0.f,corner,corner+centre,side};
        const float x[]{rect.left-pad,rect.left+inside,rect.right-inside,rect.right+pad};
        const float y[]{rect.top-pad,rect.top+inside,rect.bottom-inside,rect.bottom+pad};
        // The parts share their borders exactly; smoothing those would leave seams.
        const auto smoothing=target->GetAntialiasMode();target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
        for(int row=0;row<3;++row)for(int column=0;column<3;++column){
            if(!middle&&row==1&&column==1)continue;
            const auto source=D2D1::RectF(from[column],from[row],from[column+1],from[row+1]);
            target->DrawBitmap(found->picture.Get(),D2D1::RectF(x[column],y[row],x[column+1],y[row+1]),opacity,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,&source);
        }
        target->SetAntialiasMode(smoothing);
    }
private:
    template<class Layers> static Bitmap make(ID2D1RenderTarget* target,float side,float pad,float pixel,Layers&& layers){
        const auto size=D2D1::SizeF(side,side);
        const auto pixels=static_cast<UINT32>(std::lround(side/pixel));const auto count=D2D1::SizeU(pixels,pixels);
        // One layer is about a level of 255, so eight bits would round each one
        // away: add them up in sixteen bits. The kept picture is eight bits
        // again, because WARP samples those several times faster.
        auto paper=[&](DXGI_FORMAT channels,auto&& content){
            const auto format=D2D1::PixelFormat(channels,D2D1_ALPHA_MODE_PREMULTIPLIED);
            Microsoft::WRL::ComPtr<ID2D1BitmapRenderTarget> sheet;Bitmap picture;
            if(FAILED(target->CreateCompatibleRenderTarget(&size,&count,&format,D2D1_COMPATIBLE_RENDER_TARGET_OPTIONS_NONE,sheet.GetAddressOf())))return picture;
            sheet->BeginDraw();sheet->Clear(D2D1::ColorF(0,0.f));content(static_cast<ID2D1RenderTarget*>(sheet.Get()));
            if(FAILED(sheet->EndDraw())||FAILED(sheet->GetBitmap(picture.GetAddressOf())))picture.Reset();
            return picture;
        };
        auto all=[&](ID2D1RenderTarget* on){layers(on,D2D1::RectF(pad,pad,side-pad,side-pad),1.f);};
        const auto fine=paper(DXGI_FORMAT_R16G16B16A16_FLOAT,all);
        return paper(DXGI_FORMAT_B8G8R8A8_UNORM,[&](ID2D1RenderTarget* on){
            if(fine)on->DrawBitmap(fine.Get(),D2D1::RectF(0,0,side,side),1.f,D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);else all(on);
        });
    }
};
}
