#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <string_view>
#include <vector>
#include <utility>
#include "DibThumbnail.h"
#include "PreviewContent.h"
#include "AcrylicLayer.h"
namespace dk {
class D2DRenderer {
    using Factory=Microsoft::WRL::ComPtr<ID2D1Factory>;
    Factory factory_;
    Microsoft::WRL::ComPtr<IDWriteFactory> write_;
    Microsoft::WRL::ComPtr<ID2D1RenderTarget> target_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> hwndTarget_;
    AcrylicLayer acrylic_;bool wantsAcrylic_=false,dark_=false,acrylicFailed_=false;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> text_,label_,heading_,code_;
    struct CachedBitmap {std::int64_t key;int channel;std::size_t bytes;Microsoft::WRL::ComPtr<ID2D1Bitmap> bitmap;};
    std::vector<CachedBitmap> bitmaps_;
    std::size_t bitmapBytes_=0;
    std::size_t bitmapBudget=4*1024*1024;

public:
    bool initialize() {
        if(FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.ReleaseAndGetAddressOf()))) return false;
        if(FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
             reinterpret_cast<IUnknown**>(write_.ReleaseAndGetAddressOf())))) return false;
        auto make=[&](float size,DWRITE_FONT_WEIGHT weight,Microsoft::WRL::ComPtr<IDWriteTextFormat>& fmt){
          return SUCCEEDED(write_->CreateTextFormat(L"Segoe UI",nullptr,weight,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,L"en-US",fmt.ReleaseAndGetAddressOf()));
        };
        if(!make(15,DWRITE_FONT_WEIGHT_NORMAL,text_)||!make(12,DWRITE_FONT_WEIGHT_NORMAL,label_)||!make(17,DWRITE_FONT_WEIGHT_SEMI_BOLD,heading_))return false;
        if(FAILED(write_->CreateTextFormat(L"Consolas",nullptr,DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,14,L"en-US",code_.ReleaseAndGetAddressOf())))code_=text_;
        for(auto* format:{label_.Get(),heading_.Get()}){
          format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
          DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
          Microsoft::WRL::ComPtr<IDWriteInlineObject> sign;
          if(SUCCEEDED(write_->CreateEllipsisTrimmingSign(format,sign.GetAddressOf())))format->SetTrimming(&trim,sign.Get());
        }
        return true;
    }
    void clearBitmaps(){bitmaps_.clear();bitmapBytes_=0;}
    void cacheBudget(unsigned mib){bitmapBudget=std::size_t(mib)*1024*1024;clearBitmaps();}
    void discard() { clearBitmaps();brush_.Reset();target_.Reset();hwndTarget_.Reset();acrylic_.reset(); }
    void material(bool enabled,bool dark){if(wantsAcrylic_!=enabled||dark_!=dark){discard();wantsAcrylic_=enabled;dark_=dark;acrylicFailed_=false;}}
    void resetMaterial(){discard();acrylicFailed_=false;}
    bool acrylicActive()const{return acrylic_.context()!=nullptr;}
    bool ensure(HWND hwnd) {
        if(target_) return true;
        RECT rc{}; GetClientRect(hwnd,&rc);
        if(rc.right<=0 || rc.bottom<=0) return false;
        const auto dpi=static_cast<float>(GetDpiForWindow(hwnd));
        if(wantsAcrylic_&&!acrylicFailed_){
          if(acrylic_.start(hwnd,rc.right,rc.bottom,dpi,dark_))target_=acrylic_.context();
          else acrylicFailed_=true;
        }
        if(!target_){
          if(FAILED(factory_->CreateHwndRenderTarget(D2D1::RenderTargetProperties(),
             D2D1::HwndRenderTargetProperties(hwnd,D2D1::SizeU(rc.right,rc.bottom)),hwndTarget_.ReleaseAndGetAddressOf())))return false;
          target_=hwndTarget_.Get();
        }
        target_->SetDpi(dpi,dpi);
        if(FAILED(target_->CreateSolidColorBrush(D2D1::ColorF(0xffffff),brush_.ReleaseAndGetAddressOf()))) {
            discard(); return false;
        }
        return true;
    }
    void resize(UINT width,UINT height) {
        if(acrylicActive()){discard();return;}
        if(hwndTarget_ && width && height && FAILED(hwndTarget_->Resize(D2D1::SizeU(width,height)))) discard();
    }
    void dpi(float dpi) { if(target_) target_->SetDpi(dpi,dpi); }
    float width() const { return target_?target_->GetSize().width:0; }
    float height() const { return target_?target_->GetSize().height:0; }
    void begin(UINT32 background=0x17191f) { target_->BeginDraw(); target_->Clear(D2D1::ColorF(background,acrylicActive()?0.20f:1.f)); }
    HRESULT end() { auto hr=target_->EndDraw();if(SUCCEEDED(hr)&&acrylicActive())hr=acrylic_.present();if(FAILED(hr)){bool was=acrylicActive();discard();if(was){acrylicFailed_=true;return D2DERR_RECREATE_TARGET;}}return hr; }
    void card(float x,float y,float w,float h,bool selected) {
        auto r=D2D1::RoundedRect(D2D1::RectF(x,y,x+w,y+h),10,10);
        brush_->SetColor(D2D1::ColorF(selected?0x354a65:0x292c34));
        target_->FillRoundedRectangle(r,brush_.Get());
        if(selected) { brush_->SetColor(D2D1::ColorF(0x80b6ff)); target_->DrawRoundedRectangle(r,brush_.Get(),2); }
    }
    void pushClip(D2D1_RECT_F rect){target_->PushAxisAlignedClip(rect,D2D1_ANTIALIAS_MODE_ALIASED);}
    void popClip(){target_->PopAxisAlignedClip();}
    bool thumbnail(const Thumbnail& image,D2D1_RECT_F rect,std::int64_t key=0,int channel=0) {
        if(!image.width||!image.height||image.bgra.size()!=std::size_t(image.width)*image.height*4)return false;
        Microsoft::WRL::ComPtr<ID2D1Bitmap> bmp;
        if(key){
          auto it=std::find_if(bitmaps_.begin(),bitmaps_.end(),[&](const CachedBitmap& b){return b.key==key&&b.channel==channel;});
          if(it!=bitmaps_.end()){bmp=it->bitmap;std::rotate(it,it+1,bitmaps_.end());}
        }
        if(!bmp){
          auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96.f,96.f);
          if(FAILED(target_->CreateBitmap(D2D1::SizeU(image.width,image.height),image.bgra.data(),image.width*4,props,bmp.GetAddressOf())))return false;
          auto bytes=image.bgra.size();
          if(key&&bytes<=bitmapBudget){
            while(!bitmaps_.empty()&&(bitmaps_.size()>=32||bitmapBytes_+bytes>bitmapBudget)){bitmapBytes_-=bitmaps_.front().bytes;bitmaps_.erase(bitmaps_.begin());}
            try{bitmaps_.push_back({key,channel,bytes,bmp});bitmapBytes_+=bytes;}catch(...){/* Rendering is still valid without caching. */}
          }
        }
        float scale=(std::min)((rect.right-rect.left)/image.width,(rect.bottom-rect.top)/image.height);
        float w=image.width*scale,h=image.height*scale;
        float x=(rect.left+rect.right-w)/2,y=(rect.top+rect.bottom-h)/2;
        target_->DrawBitmap(bmp.Get(),D2D1::RectF(x,y,x+w,y+h),1.f,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        return true;
    }
    void gradient(D2D1_RECT_F rect,float radius,UINT32 top,UINT32 bottom){
      D2D1_GRADIENT_STOP stops[]={{0,D2D1::ColorF(top)},{1,D2D1::ColorF(bottom)}};
      Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> collection;Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> gradient;
      if(SUCCEEDED(target_->CreateGradientStopCollection(stops,2,collection.GetAddressOf()))&&SUCCEEDED(target_->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(rect.left,rect.top),D2D1::Point2F(rect.right,rect.bottom)),collection.Get(),gradient.GetAddressOf())))target_->FillRoundedRectangle(D2D1::RoundedRect(rect,radius,radius),gradient.Get());
      else rounded(rect,radius,bottom);
    }
    void fill(D2D1_RECT_F rect,UINT32 rgb){brush_->SetColor(D2D1::ColorF(rgb));target_->FillRectangle(rect,brush_.Get());}
    void rounded(D2D1_RECT_F rect,float radius,UINT32 rgb){brush_->SetColor(D2D1::ColorF(rgb));target_->FillRoundedRectangle(D2D1::RoundedRect(rect,radius,radius),brush_.Get());}
    void outline(D2D1_RECT_F rect,float radius,UINT32 rgb,float stroke){brush_->SetColor(D2D1::ColorF(rgb));target_->DrawRoundedRectangle(D2D1::RoundedRect(rect,radius,radius),brush_.Get(),stroke);}
    void label(std::wstring_view value,D2D1_RECT_F rect,UINT32 rgb,bool heading=false){brush_->SetColor(D2D1::ColorF(rgb));target_->DrawText(value.data(),static_cast<UINT32>(value.size()),heading?heading_.Get():label_.Get(),rect,brush_.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);}
    void code(std::wstring_view value,D2D1_RECT_F rect,UINT32 ink){
        if(value.empty())return;
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
        if(FAILED(write_->CreateTextLayout(value.data(),static_cast<UINT32>(value.size()),code_.Get(),(std::max)(1.f,rect.right-rect.left),(std::max)(1.f,rect.bottom-rect.top),layout.GetAddressOf()))){text(value,rect,ink);return;}
        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> keyword,comment;
        if(SUCCEEDED(target_->CreateSolidColorBrush(D2D1::ColorF(0x315eb1),keyword.GetAddressOf()))&&SUCCEEDED(target_->CreateSolidColorBrush(D2D1::ColorF(0x527459),comment.GetAddressOf()))){
          for(auto span:codeSpans(value))layout->SetDrawingEffect(span.comment?comment.Get():keyword.Get(),DWRITE_TEXT_RANGE{span.start,span.length});
        }
        brush_->SetColor(D2D1::ColorF(ink));
        target_->DrawTextLayout(D2D1::Point2F(rect.left,rect.top),layout.Get(),brush_.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    void text(std::wstring_view value,D2D1_RECT_F rect,UINT32 rgb=0xe5e7eb) {
        brush_->SetColor(D2D1::ColorF(rgb));
        target_->DrawText(value.data(),static_cast<UINT32>(value.size()),text_.Get(),rect,brush_.Get(),
                          D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
};
}
