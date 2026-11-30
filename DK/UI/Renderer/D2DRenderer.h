#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <string_view>
namespace dk {
class D2DRenderer {
    using Factory=Microsoft::WRL::ComPtr<ID2D1Factory>;
    Factory factory_;
    Microsoft::WRL::ComPtr<IDWriteFactory> write_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> target_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> text_,label_,heading_;
public:
    bool initialize() {
        if(FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.ReleaseAndGetAddressOf()))) return false;
        if(FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
             reinterpret_cast<IUnknown**>(write_.ReleaseAndGetAddressOf())))) return false;
        auto make=[&](float size,DWRITE_FONT_WEIGHT weight,Microsoft::WRL::ComPtr<IDWriteTextFormat>& fmt){
          return SUCCEEDED(write_->CreateTextFormat(L"Segoe UI",nullptr,weight,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,L"en-US",fmt.ReleaseAndGetAddressOf()));
        };
        return make(15,DWRITE_FONT_WEIGHT_NORMAL,text_)&&make(12,DWRITE_FONT_WEIGHT_NORMAL,label_)&&make(17,DWRITE_FONT_WEIGHT_SEMI_BOLD,heading_);
    }
    void discard() { brush_.Reset(); target_.Reset(); }
    bool ensure(HWND hwnd) {
        if(target_) return true;
        RECT rc{}; GetClientRect(hwnd,&rc);
        if(rc.right<=0 || rc.bottom<=0) return false;
        if(FAILED(factory_->CreateHwndRenderTarget(D2D1::RenderTargetProperties(),
          D2D1::HwndRenderTargetProperties(hwnd,D2D1::SizeU(rc.right,rc.bottom)),
          target_.ReleaseAndGetAddressOf()))) return false;
        const auto dpi=static_cast<float>(GetDpiForWindow(hwnd));
        target_->SetDpi(dpi,dpi);
        if(FAILED(target_->CreateSolidColorBrush(D2D1::ColorF(0xffffff),brush_.ReleaseAndGetAddressOf()))) {
            discard(); return false;
        }
        return true;
    }
    void resize(UINT width,UINT height) {
        if(target_ && width && height && FAILED(target_->Resize(D2D1::SizeU(width,height)))) discard();
    }
    void dpi(float dpi) { if(target_) target_->SetDpi(dpi,dpi); }
    float width() const { return target_?target_->GetSize().width:0; }
    void begin() { target_->BeginDraw(); target_->Clear(D2D1::ColorF(0x17191f)); }
    HRESULT end() { auto hr=target_->EndDraw(); if(FAILED(hr)) discard(); return hr; }
    void card(float x,float y,float w,float h,bool selected) {
        auto r=D2D1::RoundedRect(D2D1::RectF(x,y,x+w,y+h),10,10);
        brush_->SetColor(D2D1::ColorF(selected?0x354a65:0x292c34));
        target_->FillRoundedRectangle(r,brush_.Get());
        if(selected) { brush_->SetColor(D2D1::ColorF(0x80b6ff)); target_->DrawRoundedRectangle(r,brush_.Get(),2); }
    }
    void fill(D2D1_RECT_F rect,UINT32 rgb){brush_->SetColor(D2D1::ColorF(rgb));target_->FillRectangle(rect,brush_.Get());}
    void rounded(D2D1_RECT_F rect,float radius,UINT32 rgb){brush_->SetColor(D2D1::ColorF(rgb));target_->FillRoundedRectangle(D2D1::RoundedRect(rect,radius,radius),brush_.Get());}
    void outline(D2D1_RECT_F rect,float radius,UINT32 rgb,float stroke){brush_->SetColor(D2D1::ColorF(rgb));target_->DrawRoundedRectangle(D2D1::RoundedRect(rect,radius,radius),brush_.Get(),stroke);}
    void label(std::wstring_view value,D2D1_RECT_F rect,UINT32 rgb,bool heading=false){brush_->SetColor(D2D1::ColorF(rgb));target_->DrawText(value.data(),static_cast<UINT32>(value.size()),heading?heading_.Get():label_.Get(),rect,brush_.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);}
    void text(std::wstring_view value,D2D1_RECT_F rect,UINT32 rgb=0xe5e7eb) {
        brush_->SetColor(D2D1::ColorF(rgb));
        target_->DrawText(value.data(),static_cast<UINT32>(value.size()),text_.Get(),rect,brush_.Get(),
                          D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
};
}
