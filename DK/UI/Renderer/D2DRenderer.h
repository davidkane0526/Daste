#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <string_view>
#include <string>
#include <deque>
#include <vector>
#include <cmath>
#include <algorithm>
#include <utility>
#include "DibThumbnail.h"
#include "PreviewContent.h"
#include "AcrylicLayer.h"
#include "FirstFrame.h"
#include "HaloCache.h"
#include "WindowsDisplayCapability.h"
#include "../Layout/VisualMetrics.h"
#include "../Layout/UiStyle.h"
#include "../Layout/ButtonSpacing.h"
namespace dk {
class D2DRenderer {
    using Factory=Microsoft::WRL::ComPtr<ID2D1Factory>;
    Factory factory_;
    Microsoft::WRL::ComPtr<IDWriteFactory> write_;
    Microsoft::WRL::ComPtr<ID2D1RenderTarget> target_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> hwndTarget_;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> glassLight_;
    AcrylicLayer acrylic_;bool wantsAcrylic_=false,dark_=false,acrylicFailed_=false;
    float tint_=0.42f;int materialMode_=3;
    display::HdrPolicy hdrPolicy_;
    bool hdrDirty_=true,creatingTarget_=false,releasingTarget_=false,resizingTarget_=false;
    UINT_PTR targetGeneration_=0,resizeCalls_=0,resizeSkipped_=0,dpiCalls_=0,dpiSkipped_=0;
    struct TargetGuard{bool& flag;explicit TargetGuard(bool& f):flag(f){flag=true;}~TargetGuard(){flag=false;}};
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> text_,label_,heading_,code_,medium_,caption_;
    struct ActionIcon {
        Microsoft::WRL::ComPtr<ID2D1PathGeometry> shape;
        InkBounds ink{};bool inkKnown=false;
    };
    InkBounds warningInk{};bool warningInkKnown=false;
    ActionIcon actionIcons_[2];
    Microsoft::WRL::ComPtr<ID2D1PathGeometry> warningIcon_;
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle> roundStroke_;
    struct CachedBitmap {std::int64_t key;int channel;std::size_t bytes;Microsoft::WRL::ComPtr<ID2D1Bitmap> bitmap;};
    std::vector<CachedBitmap> bitmaps_;
    std::size_t bitmapBytes_=0;
    std::size_t bitmapBudget=4*1024*1024;
    struct HeaderLayout {std::wstring text;float width;bool bottom;DWRITE_OVERHANG_METRICS ink;Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;};
    HaloCache halos_;
    std::deque<HeaderLayout> headerLayouts_;
    static constexpr std::size_t headerBudget_=128;
    UINT_PTR headerHits_=0,headerMisses_=0;
    struct BodyLayout {std::wstring text;float width,height;Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;};
    // Measured-ink layouts for buttons/badges/pills/tabs/labels. The ink
    // rectangle comes from DirectWrite overhang metrics of the real text
    // (plus the line baseline), never from a representative glyph.
    enum class TextRole {label,medium,caption,heading};
    struct InkLayout {TextRole role;std::wstring text;float width,height,baseline;InkBounds ink;Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;};
    std::deque<InkLayout> inkLayouts_;
    static constexpr std::size_t inkBudget_=128;
    std::deque<BodyLayout> bodyLayouts_;
    static constexpr std::size_t bodyBudget_=64;
    UINT_PTR bodyHits_=0,bodyMisses_=0;

    // Everything that belongs to the current target.
    void dropDrawing(){glassLight_.Reset();for(auto& icon:actionIcons_)icon={};warningIcon_.Reset();roundStroke_.Reset();clearBitmaps();brush_.Reset();target_.Reset();hwndTarget_.Reset();}
public:
    bool initialize() {
        if(FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.ReleaseAndGetAddressOf()))) return false;
        if(FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
             reinterpret_cast<IUnknown**>(write_.ReleaseAndGetAddressOf())))) return false;
        return typography(false);
    }
    bool typography(bool chinese,const UiStyle& style=UiStyle{}){
        const wchar_t* family=L"Microsoft YaHei";
        const wchar_t* locale=chinese?L"zh-CN":L"en-US";
        Microsoft::WRL::ComPtr<IDWriteFontCollection> fonts;
        if(SUCCEEDED(write_->GetSystemFontCollection(fonts.GetAddressOf()))){UINT32 index=0;BOOL exists=FALSE;if(FAILED(fonts->FindFamilyName(family,&index,&exists))||!exists)family=L"Microsoft YaHei UI";}
        Microsoft::WRL::ComPtr<IDWriteTextFormat> body,label,heading,medium,code,caption;
        auto make=[&](float size,DWRITE_FONT_WEIGHT weight,Microsoft::WRL::ComPtr<IDWriteTextFormat>& fmt){
          return SUCCEEDED(write_->CreateTextFormat(family,nullptr,weight,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,locale,fmt.GetAddressOf()));
        };
        if(!make(static_cast<float>(style.bodyFont),DWRITE_FONT_WEIGHT_SEMI_BOLD,body)||!make(static_cast<float>(style.labelFont),DWRITE_FONT_WEIGHT_SEMI_BOLD,label)||!make(static_cast<float>(style.headingFont),DWRITE_FONT_WEIGHT_SEMI_BOLD,heading)||!make(static_cast<float>(style.mediumFont),DWRITE_FONT_WEIGHT_SEMI_BOLD,medium))return false;
        if(!make(11.f,DWRITE_FONT_WEIGHT_SEMI_BOLD,caption))return false;
        caption->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        caption->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR); // ink layer centres
        body->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM,static_cast<float>(style.bodyFont+(chinese?9:7)),static_cast<float>(style.bodyFont+(chinese?3:2)));
        if(FAILED(write_->CreateTextFormat(family,nullptr,DWRITE_FONT_WEIGHT_SEMI_BOLD,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,static_cast<float>(style.codeFont),L"en-US",code.GetAddressOf())))code=body;
        for(auto* format:{label.Get(),heading.Get(),medium.Get()}){
          format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
          DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
          Microsoft::WRL::ComPtr<IDWriteInlineObject> sign;
          if(SUCCEEDED(write_->CreateEllipsisTrimmingSign(format,sign.GetAddressOf())))format->SetTrimming(&trim,sign.Get());
        }
        headerLayouts_.clear();bodyLayouts_.clear();inkLayouts_.clear();
        text_=std::move(body);label_=std::move(label);heading_=std::move(heading);medium_=std::move(medium);code_=std::move(code);caption_=std::move(caption);
        return true;
    }
    void clearBitmaps(){halos_.clear();bitmaps_.clear();bitmapBytes_=0;headerLayouts_.clear();bodyLayouts_.clear();inkLayouts_.clear();acrylic_.clearHdrImage();}
    UINT_PTR headerCacheHits()const noexcept{return headerHits_;}
    UINT_PTR headerCacheMisses()const noexcept{return headerMisses_;}
    std::size_t headerCacheSize()const noexcept{return headerLayouts_.size();}
    UINT_PTR bodyCacheHits()const noexcept{return bodyHits_;}
    UINT_PTR bodyCacheMisses()const noexcept{return bodyMisses_;}
    std::size_t bodyCacheSize()const noexcept{return bodyLayouts_.size();}
    std::size_t bitmapCacheBytes()const noexcept{return bitmapBytes_;}
    std::size_t bitmapCacheCount()const noexcept{return bitmaps_.size();}
    void cacheBudget(unsigned mib){bitmapBudget=std::size_t(mib)*1024*1024;clearBitmaps();}
    bool targetTransitionActive()const noexcept{return creatingTarget_||releasingTarget_||resizingTarget_;}
    UINT_PTR targetGeneration()const noexcept{return targetGeneration_;}
    UINT_PTR resizeCalls()const noexcept{return resizeCalls_;}
    UINT_PTR resizeSkipped()const noexcept{return resizeSkipped_;}
    UINT_PTR dpiCalls()const noexcept{return dpiCalls_;}
    UINT_PTR dpiSkipped()const noexcept{return dpiSkipped_;}
    void discard() { if(releasingTarget_)return;TargetGuard guard(releasingTarget_);dropDrawing();acrylic_.reset(); }
    // For a hidden window: the glass stays, ensure() makes the target again on the next show.
    void releaseHidden(){
        if(targetTransitionActive()||!target_)return;
        TargetGuard guard(releasingTarget_);dropDrawing();acrylic_.releaseSurface();
    }
    bool hasTarget()const noexcept{return target_!=nullptr;}
    void material(bool enabled,bool dark,int mode=3){
        if(wantsAcrylic_==enabled&&dark_==dark&&materialMode_==mode)return;
        const bool sameMode=materialMode_==mode;
        if(!sameMode||wantsAcrylic_!=enabled)hdrDirty_=true;
        wantsAcrylic_=enabled;dark_=dark;materialMode_=mode;acrylicFailed_=false;
        // Each surface needs the window styles and DWM state configured for its material.
        if(enabled&&sameMode&&acrylicActive()&&acrylic_.backdrop(dark,mode))return;
        discard();
    }
    void resetMaterial(){discard();acrylicFailed_=false;}
    void retryMaterialIfNeeded(){if(wantsAcrylic_&&acrylicFailed_){discard();acrylicFailed_=false;}}
    bool acrylicActive()const{return acrylic_.context()!=nullptr;}
    bool softwareDrawn()const noexcept{return acrylicActive()?acrylic_.softwareDevice():display::legacyTargetType()==D2D1_RENDER_TARGET_TYPE_SOFTWARE;}
    bool hdrActive()const noexcept{return acrylic_.hdrActive();}
    bool hdrRequested()const noexcept{return hdrPolicy_.requested();}
    bool hdrBlocked()const noexcept{return hdrPolicy_.blocked();}
    std::uint32_t hdrWhiteLevel()const noexcept{return acrylic_.hdrWhiteLevel();}
    display::HdrSignal hdrSignal()const noexcept{
        return hdrRequested()&&wantsAcrylic_&&display::hdrMaterial(materialMode_)&&!hdrDirty_?hdrPolicy_.signal():display::HdrSignal::Unknown;
    }
    void invalidateHdrDisplay()noexcept{hdrDirty_=true;}
    void resetHdrDisplay()noexcept{hdrPolicy_.displayReset();invalidateHdrDisplay();}
    void syncBackdrop(){acrylic_.syncBackdrop();}
    // The choice of drawing device changed: the next frame makes a new target.
    void renderDeviceChanged(){discard();acrylicFailed_=false;}
    void requestHdr(bool enabled){
        if(!hdrPolicy_.request(enabled))return;
        hdrDirty_=true;
        if(hdrActive()||(enabled&&wantsAcrylic_&&display::hdrMaterial(materialMode_))){discard();acrylicFailed_=false;}
    }
    bool nativeAcrylicActive()const{return acrylic_.nativeAcrylicActive();}
    void glassStyle(GlassStyleSetting style,UINT32 accentRgb){acrylic_.glassStyle(style,accentRgb);}
    void acrylicParameters(UINT32 rgb,int tint,int luminosity){if(!acrylic_.nativeParameters(rgb,tint,luminosity))resetMaterial();}
    bool materialRetryPending()const{return wantsAcrylic_&&acrylicFailed_;}
    void visible(bool value){acrylic_.visible(value);}
    bool ensure(HWND hwnd) {
        if(targetTransitionActive())return false;
        TargetGuard guard(creatingTarget_);
        if(hdrPolicy_.requested()&&wantsAcrylic_&&display::hdrMaterial(materialMode_)){
          auto monitor=MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST);
          const auto key=reinterpret_cast<std::uintptr_t>(monitor);
          if(hdrDirty_||key!=hdrPolicy_.monitor()){
            hdrDirty_=false;
            const auto changed=hdrPolicy_.update(key,display::query(monitor).capability);
            const auto white=hdrPolicy_.desired(wantsAcrylic_,materialMode_);
            if(changed&&white)acrylicFailed_=false;
            if(target_&&(white!=hdrWhiteLevel()||(changed&&white))){discard();acrylicFailed_=false;}
          }
        }else if(hdrActive()){discard();acrylicFailed_=false;}
        if(target_&&acrylicActive()&&hdrPolicy_.desired(wantsAcrylic_,materialMode_)!=hdrWhiteLevel()){
          discard();acrylicFailed_=false;
        }
        if(target_) return true;
        RECT rc{}; GetClientRect(hwnd,&rc);
        if(rc.right<=0 || rc.bottom<=0) return false;
        const auto dpi=static_cast<float>(GetDpiForWindow(hwnd));
        if(wantsAcrylic_&&!acrylicFailed_){
          const auto white=hdrPolicy_.desired(wantsAcrylic_,materialMode_);
          if(white){
            if(acrylic_.start(hwnd,rc.right,rc.bottom,dpi,dark_,materialMode_,false,true,white))target_=acrylic_.context();
            else hdrPolicy_.fail();
          }
          if(!target_){
            if(acrylic_.start(hwnd,rc.right,rc.bottom,dpi,dark_,materialMode_,false,true))target_=acrylic_.context();
            else acrylicFailed_=true;
          }
        }
        if(!target_){
          if(FAILED(factory_->CreateHwndRenderTarget(D2D1::RenderTargetProperties(display::legacyTargetType()),
             D2D1::HwndRenderTargetProperties(hwnd,D2D1::SizeU(rc.right,rc.bottom)),hwndTarget_.ReleaseAndGetAddressOf())))return false;
          target_=hwndTarget_.Get();
        }
        target_->SetDpi(dpi,dpi);
        if(FAILED(target_->CreateSolidColorBrush(D2D1::ColorF(0xffffff),brush_.ReleaseAndGetAddressOf()))) {
            if(hdrActive())hdrPolicy_.fail();
            discard(); return false;
        }
        ++targetGeneration_;
        return true;
    }
    void resize(UINT width,UINT height) {
        if(targetTransitionActive()||!target_||!width||!height)return;
        // Compare the live target's physical pixel size, not a cached
        // WM_SIZE or DIP size. Theme/device recovery may replace the target.
        const auto pixels=target_->GetPixelSize();
        if(pixels.width==width&&pixels.height==height){++resizeSkipped_;return;}
        TargetGuard guard(resizingTarget_);
        ++resizeCalls_;
        if(acrylicActive()){float dx=96.f,dy=96.f;target_->GetDpi(&dx,&dy);const bool wasHdr=hdrActive();if(!acrylic_.resize(width,height,dx)){discard();if(wasHdr){hdrPolicy_.fail();acrylicFailed_=false;}else acrylicFailed_=true;}return;}
        if(hwndTarget_ && FAILED(hwndTarget_->Resize(D2D1::SizeU(width,height)))) discard();
    }
    void dpi(float dpi) {
        if(!target_||!(dpi>0.f))return;
        float x=0.f,y=0.f;target_->GetDpi(&x,&y);
        if(x==dpi&&y==dpi){++dpiSkipped_;return;}
        target_->SetDpi(dpi,dpi);++dpiCalls_;
    }
    float width() const { return target_?target_->GetSize().width:0; }
    float height() const { return target_?target_->GetSize().height:0; }
    void tint(int percent) noexcept {tint_=float(dk::tintPercent(percent))/100.f;}
    // Modes 3 and 8 carry their own surface colour in the glass; painting the panel overlay
    // on top as well would tint it twice. Still used when the compositor refused the style.
    float surfaceTint()const noexcept{return (materialMode_==3||materialMode_==8)&&acrylic_.glassStyleDrawn()?0.f:tint_;}
    float panelRadius()const{
        if(!acrylic_.panelContour()||!target_)return 0.f;
        float dx=96.f,dy=96.f;target_->GetDpi(&dx,&dy);
        return acrylic_.panelRadiusPx()*96.f/(dx>0.f?dx:96.f);
    }
    void begin(UINT32 background=0x17191f) {
        acrylic_.beginHdrImageFrame();target_->BeginDraw();
        target_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        const float r=panelRadius();
        if(r>0.f){
            // The existing opaque interior keeps its exact tint. Only the
            // outer coverage changes; no full-window layer allocation.
            target_->Clear(D2D1::ColorF(0,0.f));
            const auto size=target_->GetSize();
            brush_->SetColor(D2D1::ColorF(background,surfaceTint()));
            target_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(0,0,size.width,size.height),r,r),brush_.Get());
        }else target_->Clear(D2D1::ColorF(background,acrylicActive()?surfaceTint():1.f));
    }
    bool refracting()const{return acrylic_.refracting();}
    bool glassReady()const{return acrylic_.ready();}
    HWND glassWindow()const{return acrylic_.refracting()?acrylic_.backdropWindow():nullptr;}
    void materialRim(float w,float h,bool dark,float lightX){
      if(!acrylicActive()||materialMode_==7||w<24||h<24)return;
      const float radius=panelRadius();
      if(radius>0.f&&materialMode_==8){
        // The live backdrop and tint have the same outer contour. A second
        // bright inset outline would recreate the double rounded edge.
        return;
      }
      if(radius>0.f&&materialMode_==3){
        const auto rim=D2D1::RoundedRect(D2D1::RectF(.5f,.5f,w-.5f,h-.5f),radius,radius);
        brush_->SetColor(D2D1::ColorF(0xffffff,.12f));
        target_->DrawRoundedRectangle(rim,brush_.Get(),1.f);
        return;
      }
      const auto bounds=D2D1::RoundedRect(D2D1::RectF(1,1,w-1,h-1),12,12);
      if(materialMode_==6){
        // Directional reflection, a bright crown and a faint inner shadow.
        // All strokes stay inside the surface. The optical scene underneath
        // supplies the displaced background pixels independently of the UI.
        D2D1_GRADIENT_STOP stops[]={
          {0,D2D1::ColorF(0xc7ebff,.58f)}, {.27f,D2D1::ColorF(0xffffff,.9f)},
          {.52f,D2D1::ColorF(0xffffff,.08f)}, {.78f,D2D1::ColorF(0x829ac6,.3f)},
          {1,D2D1::ColorF(0xffeff7,.67f)}};
        if(!glassLight_){
          Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> collection;
          if(SUCCEEDED(target_->CreateGradientStopCollection(stops,5,collection.GetAddressOf())))
            target_->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(
              D2D1::Point2F(),D2D1::Point2F(w,h)),collection.Get(),glassLight_.GetAddressOf());
        }
        if(glassLight_){
          glassLight_->SetStartPoint(D2D1::Point2F(w*(lightX*.24f-.12f),0));
          glassLight_->SetEndPoint(D2D1::Point2F(w*(.78f+lightX*.22f),h));
          for(int i=0;i<6;++i){
            const float inset=.7f+i*1.18f;
            const float weight=1.f-float(i)/6.f;
            glassLight_->SetOpacity((dark?.68f:.84f)*weight*weight);
            target_->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(inset,inset,w-inset,h-inset),
                (std::max)(0.f,(radius>0.f?radius:14.f)-inset),(std::max)(0.f,(radius>0.f?radius:14.f)-inset)),glassLight_.Get(),i?1.25f:1.f);
          }
        }
        brush_->SetColor(D2D1::ColorF(0x273353,dark?.12f:.09f));
        const float innerRadius=radius>0.f?(std::max)(0.f,radius-6.f):8.f;
        target_->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(6,6,w-6,h-6),innerRadius,innerRadius),brush_.Get(),1.f);
        return;
      }
      brush_->SetColor(D2D1::ColorF(0xffffff,materialMode_==6?.38f:.12f));
      target_->DrawRoundedRectangle(bounds,brush_.Get(),1.f);
    }
    HRESULT end() { if(!target_)return D2DERR_RECREATE_TARGET;auto hr=target_->EndDraw();if(SUCCEEDED(hr)&&acrylicActive())hr=acrylic_.present();if(FAILED(hr)){bool was=acrylicActive(),wasHdr=hdrActive();discard();if(was){if(wasHdr){hdrPolicy_.fail();acrylicFailed_=false;}else acrylicFailed_=true;return D2DERR_RECREATE_TARGET;}}return hr; }
    void card(float x,float y,float w,float h,bool selected) {
        auto r=D2D1::RoundedRect(D2D1::RectF(x,y,x+w,y+h),10,10);
        brush_->SetColor(D2D1::ColorF(selected?0x354a65:0x292c34));
        target_->FillRoundedRectangle(r,brush_.Get());
        if(selected) { brush_->SetColor(D2D1::ColorF(0xff9f0a)); target_->DrawRoundedRectangle(r,brush_.Get(),2); }
    }
    // Scoped affine projection of an entire card (including its text and images).
    // The target transform is restored even if card rendering throws.
    template<class Draw> void projectCard(float scale,float skew,float x,float y,Draw&& draw){
      D2D1_MATRIX_3X2_F old{};target_->GetTransform(&old);
      struct Restore{ID2D1RenderTarget* target;D2D1_MATRIX_3X2_F saved;~Restore(){target->SetTransform(saved);}} restore{target_.Get(),old};
      const D2D1::Matrix3x2F projection(scale,skew,0.f,scale,x,y);
      target_->SetTransform(projection*D2D1::Matrix3x2F(old._11,old._12,old._21,old._22,old._31,old._32));
      draw();
    }
    // Scoped group opacity for a whole card. Opaque content takes no layer,
    // so the resting frame is drawn exactly as before.
    template<class Draw> void withOpacity(float opacity,Draw&& draw){
      if(opacity>=.999f){draw();return;}
      if(opacity<=.004f)return;
      target_->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(),nullptr,D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,D2D1::IdentityMatrix(),opacity),nullptr);
      struct Pop{ID2D1RenderTarget* target;~Pop(){target->PopLayer();}} pop{target_.Get()};
      draw();
    }
    void pushClip(D2D1_RECT_F rect){target_->PushAxisAlignedClip(rect,D2D1_ANTIALIAS_MODE_ALIASED);}
    void popClip(){target_->PopAxisAlignedClip();}
    bool thumbnail(const Thumbnail& image,D2D1_RECT_F rect,std::int64_t key=0,int channel=0,bool trimAlpha=false) {
        if(!image.width||!image.height||image.bgra.size()!=std::size_t(image.width)*image.height*4)return false;
        Microsoft::WRL::ComPtr<ID2D1Bitmap> bmp;
        if(key){
          auto it=std::find_if(bitmaps_.begin(),bitmaps_.end(),[&](const CachedBitmap& b){return b.key==key&&b.channel==channel;});
          if(it!=bitmaps_.end()){bmp=it->bitmap;std::rotate(it,it+1,bitmaps_.end());}
        }
        if(!bmp){
          auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,image.premultiplied?D2D1_ALPHA_MODE_PREMULTIPLIED:D2D1_ALPHA_MODE_IGNORE),96.f,96.f);
          if(FAILED(target_->CreateBitmap(D2D1::SizeU(image.width,image.height),image.bgra.data(),image.width*4,props,bmp.GetAddressOf())))return false;
          auto bytes=image.bgra.size();
          if(key&&bytes<=bitmapBudget){
            while(!bitmaps_.empty()&&(bitmaps_.size()>=32||bitmapBytes_+bytes>bitmapBudget)){bitmapBytes_-=bitmaps_.front().bytes;bitmaps_.erase(bitmaps_.begin());}
            try{bitmaps_.push_back({key,channel,bytes,bmp});bitmapBytes_+=bytes;}catch(...){/* Rendering is still valid without caching. */}
          }
        }
        // Source-app/brand icons: fit the alpha-trimmed ink, not the
        // transparent border the icon resource happened to carry. Card
        // images keep the full frame (trimAlpha=false).
        InkBounds ink{0.f,0.f,float(image.width),float(image.height)};
        if(trimAlpha){
          const auto trimmed=alphaInkBounds(int(image.width),int(image.height),[&](int x,int y){
            return int(image.bgra[(std::size_t(y)*image.width+x)*4+3]);});
          if(!trimmed.empty())ink=trimmed;
        }
        auto fit=aspectFit({rect.left,rect.top,rect.right,rect.bottom},
                           unsigned((std::max)(1.f,ink.width())),unsigned((std::max)(1.f,ink.height())));
        if(fit.right<=fit.left||fit.bottom<=fit.top)return false;
        const auto source=D2D1::RectF(ink.left,ink.top,ink.right,ink.bottom);
        target_->DrawBitmap(bmp.Get(),D2D1::RectF(fit.left,fit.top,fit.right,fit.bottom),1.f,
                            D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,&source);
        return true;
    }
    // Fully visible non-overlapping card/detail images can be drawn after SDR conversion.
    bool hdrPreview(const Thumbnail& image,D2D1_RECT_F rect,std::int64_t key,bool allowNative=true){
      if(!thumbnail(image,rect,key)||!allowNative)return false;
      auto fit=aspectFit({rect.left,rect.top,rect.right,rect.bottom},image.width,image.height);
      return acrylic_.queueHdrImage(image,D2D1::RectF(fit.left,fit.top,fit.right,fit.bottom));
    }
    bool hdrImagePresented()const noexcept{return acrylic_.hdrImagePresented();}
    void gradient(D2D1_RECT_F rect,float radius,UINT32 top,UINT32 bottom){
      D2D1_GRADIENT_STOP stops[]={{0,D2D1::ColorF(top)},{1,D2D1::ColorF(bottom)}};
      Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> collection;Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> gradient;
      if(SUCCEEDED(target_->CreateGradientStopCollection(stops,2,collection.GetAddressOf()))&&SUCCEEDED(target_->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(D2D1::Point2F(rect.left,rect.top),D2D1::Point2F(rect.right,rect.bottom)),collection.Get(),gradient.GetAddressOf())))target_->FillRoundedRectangle(D2D1::RoundedRect(rect,radius,radius),gradient.Get());
      else rounded(rect,radius,bottom);
    }
    void fill(D2D1_RECT_F rect,UINT32 rgb){brush_->SetColor(D2D1::ColorF(rgb));target_->FillRectangle(rect,brush_.Get());}
    void rounded(D2D1_RECT_F rect,float radius,UINT32 rgb,float alpha=1.f){brush_->SetColor(D2D1::ColorF(rgb,alpha));target_->FillRoundedRectangle(D2D1::RoundedRect(rect,radius,radius),brush_.Get());}
    // Rounded top corners only; the lower edge is a straight seam.
    void topRounded(D2D1_RECT_F rect,float radius,UINT32 rgb){if(rect.right<=rect.left||rect.bottom<=rect.top)return;radius=(std::min)(radius,(std::min)((rect.right-rect.left)/2,(rect.bottom-rect.top)/2));rounded(rect,radius,rgb);fill(D2D1::RectF(rect.left,rect.top+radius,rect.right,rect.bottom),rgb);}
    // Rounded bottom corners only; the upper edge is a straight seam.
    void bottomRounded(D2D1_RECT_F rect,float radius,UINT32 rgb){if(rect.right<=rect.left||rect.bottom<=rect.top)return;radius=(std::min)(radius,(std::min)((rect.right-rect.left)/2,(rect.bottom-rect.top)/2));rounded(rect,radius,rgb);fill(D2D1::RectF(rect.left,rect.top,rect.right,rect.bottom-radius),rgb);}
    void outline(D2D1_RECT_F rect,float radius,UINT32 rgb,float stroke){brush_->SetColor(D2D1::ColorF(rgb));target_->DrawRoundedRectangle(D2D1::RoundedRect(rect,radius,radius),brush_.Get(),stroke);}
    // HDR output keeps drawing each layer directly in its own number format.
    template<class Layers> void halo(D2D1_RECT_F rect,float radius,float extent,unsigned long long key,float opacity,bool middle,Layers&& layers){
        if(hdrActive())layers(target_.Get(),rect,opacity);
        else halos_.draw(target_.Get(),rect,radius,extent,key,opacity,middle,layers);
    }
    void layer(ID2D1RenderTarget* on,D2D1_RECT_F rect,float radius,UINT32 rgb,float alpha){
        brush_->SetColor(D2D1::ColorF(rgb,(std::min)(1.f,alpha)));
        on->FillRoundedRectangle(D2D1::RoundedRect(rect,radius,radius),brush_.Get());
    }
    void hoverGlow(D2D1_RECT_F rect,float radius,UINT32 rgb,float strength,bool dark){
        if(strength<=0.f)return;
        // Up to full strength the kept picture is faded; a stronger glow is its own picture.
        const float gain=(std::max)(1.f,strength),peak=(dark?.065f:.048f)*gain;
        halo(rect,radius,5*.75f,HaloCache::key(1,radius,rgb,dark,gain),(std::min)(1.f,strength),false,[&](ID2D1RenderTarget* on,D2D1_RECT_F r,float opacity){
            for(int i=5;i>=1;--i){
                const float spread=float(i)*.75f,t=float(6-i)/5.f;
                layer(on,D2D1::RectF(r.left-spread,r.top-spread,r.right+spread,r.bottom+spread),radius+spread,rgb,peak*t*t*opacity);
            }
        });
    }
    void insetOutline(D2D1_RECT_F rect,float radius,UINT32 rgb,float stroke){
      float half=stroke*.5f;rect.left+=half;rect.top+=half;rect.right-=half;rect.bottom-=half;
      if(rect.right>rect.left&&rect.bottom>rect.top)outline(rect,(std::max)(0.f,radius-half),rgb,stroke);
    }
    void shadow(D2D1_RECT_F rect,float radius,bool dark){
      halo(rect,radius,3*.65f*1.3f,HaloCache::key(2,radius,0,dark),1.f,false,[&](ID2D1RenderTarget* on,D2D1_RECT_F r,float){
        for(int i=3;i>=1;--i){const float d=float(i)*.65f;layer(on,D2D1::RectF(r.left-d,r.top+d*.35f,r.right+d,r.bottom+d*1.3f),radius+d,0x000000,dark?.012f:.008f);}
      });
    }
    // Contact shadow of a card in the pinned stack; `depth` is constant at rest.
    void contactShadow(D2D1_RECT_F rect,float radius,bool dark,float depth){
      const float reach=.45f+.35f*depth,alpha=(dark?.022f:.013f)*(.65f+.55f*depth);
      halo(rect,radius,5*reach,HaloCache::key(3,radius,static_cast<UINT32>(std::lround(depth*4096.f)),dark),1.f,true,[&](ID2D1RenderTarget* on,D2D1_RECT_F r,float){
        for(int j=5;j>=1;--j){const float spread=j*reach;layer(on,D2D1::RectF(r.left-spread,r.top+spread*.18f,r.right+spread,r.bottom+spread),radius+spread,0x000000,alpha);}
      });
    }
    void line(float x,float y,float x2,float y2,UINT32 rgb,float stroke=1.f){brush_->SetColor(D2D1::ColorF(rgb));target_->DrawLine(D2D1::Point2F(x,y),D2D1::Point2F(x2,y2),brush_.Get(),stroke);}
    void chevron(float x,float y,bool down,UINT32 rgb){const float dy=down?3.f:-3.f;line(x-5,y-dy,x,y+dy,rgb,1.7f);line(x,y+dy,x+5,y-dy,rgb,1.7f);}
    // --- Measured-ink text -------------------------------------------------
    // One correction, applied here and nowhere else: the layout is created
    // leading/near, its real ink rectangle is read from overhang metrics
    // (ink left = -overhang.left, ink top = -overhang.top, ink right =
    // layout width + overhang.right, ink bottom = layout height +
    // overhang.bottom; the line baseline is recorded with it), and the
    // origin is shifted so the ink -- not the line box -- is centred /
    // edge-aligned in the plate, then snapped once to the physical pixel
    // grid at the target's effective DPI (window DPI x UI scale).
    IDWriteTextFormat* textFormat(TextRole role){
      switch(role){case TextRole::medium:return medium_.Get();case TextRole::caption:return caption_.Get();
                   case TextRole::heading:return heading_.Get();default:return label_.Get();}
    }
    const InkLayout* measureInk(TextRole role,std::wstring_view value,float width,float height){
      if(!write_||value.empty()||width<=0.f||height<=0.f)return nullptr;
      for(const auto& entry:inkLayouts_)
        if(entry.role==role&&entry.width==width&&entry.height==height&&std::wstring_view(entry.text)==value)
          return &entry;
      InkLayout entry{role,std::wstring(value),width,height,0.f,{},{}};
      auto* format=textFormat(role);if(!format)return nullptr;
      if(FAILED(write_->CreateTextLayout(value.data(),static_cast<UINT32>(value.size()),format,
          width,height,entry.layout.GetAddressOf())))return nullptr;
      entry.layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
      entry.layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
      DWRITE_OVERHANG_METRICS overhang{};
      if(FAILED(entry.layout->GetOverhangMetrics(&overhang)))return nullptr;
      entry.ink={-overhang.left,-overhang.top,width+overhang.right,height+overhang.bottom};
      DWRITE_LINE_METRICS line{};UINT32 lineCount=0;
      if(SUCCEEDED(entry.layout->GetLineMetrics(&line,1,&lineCount))&&lineCount)entry.baseline=line.baseline;
      if(value.size()>256){ // measure-only, never cache long/user text
        inkLayouts_.push_back(std::move(entry));return &inkLayouts_.back();
      }
      if(inkLayouts_.size()>=inkBudget_)inkLayouts_.pop_front();
      inkLayouts_.push_back(std::move(entry));
      return &inkLayouts_.back();
    }
    void drawInk(TextRole role,std::wstring_view value,D2D1_RECT_F rect,UINT32 rgb,int alignX,int alignY){
      if(value.empty()||rect.right<=rect.left||rect.bottom<=rect.top)return;
      const float w=rect.right-rect.left,h=rect.bottom-rect.top;
      const InkLayout* measured=measureInk(role,value,w,h);
      brush_->SetColor(D2D1::ColorF(rgb));
      if(!measured){ // fall back to line-box drawing, never to a model
        target_->DrawText(value.data(),static_cast<UINT32>(value.size()),textFormat(role),rect,
                          brush_.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);return;
      }
      const auto origin=inkOrigin(w,h,measured->ink,alignX,alignY);
      float dx=96.f,dy=96.f;target_->GetDpi(&dx,&dy);
      const float scale=(dx>0.f?dx:96.f)/96.f;
      const float x=snapToPixelGrid(rect.left+origin.x,scale);
      const float y=snapToPixelGrid(rect.top+origin.y,scale);
      pushClip(rect);
      target_->DrawTextLayout(D2D1::Point2F(x,y),measured->layout.Get(),brush_.Get(),
                              D2D1_DRAW_TEXT_OPTIONS_CLIP);
      popClip();
    }
    float inkWidth(TextRole role,std::wstring_view value){
      const InkLayout* measured=measureInk(role,value,4096.f,64.f);
      return measured?measured->ink.width():0.f;
    }
    void centered(std::wstring_view value,D2D1_RECT_F rect,UINT32 rgb,bool heading=false){
      drawInk(heading?TextRole::heading:TextRole::label,value,rect,rgb,0,0);
    }
    float mediumFontSize()const{return medium_?medium_->GetFontSize():0.f;}
    float labelFontSize()const{return label_?label_->GetFontSize():0.f;}
    float mediumWidth(std::wstring_view value){return inkWidth(TextRole::medium,value);}
    float labelWidth(std::wstring_view value){return inkWidth(TextRole::label,value);}
    void mediumCentered(std::wstring_view value,D2D1_RECT_F rect,UINT32 rgb){
      drawInk(TextRole::medium,value,rect,rgb,0,0);
    }
    void cardHeaderText(std::wstring_view value,D2D1_RECT_F bounds,UINT32 rgb,bool bottom){
        if(value.empty()||bounds.right<=bounds.left)return;
        constexpr float layoutHeight=64.f;
        const float width=bounds.right-bounds.left;
        auto draw=[&](const HeaderLayout& entry){
            const float y=bottom?bounds.bottom-layoutHeight-entry.ink.bottom:bounds.top+entry.ink.top;
            brush_->SetColor(D2D1::ColorF(rgb));
            target_->DrawTextLayout(D2D1::Point2F(bounds.left,y),entry.layout.Get(),brush_.Get());
        };
        for(const auto& entry:headerLayouts_){
            if(entry.bottom==bottom&&entry.width==width&&std::wstring_view(entry.text)==value){
                ++headerHits_;draw(entry);return;
            }
        }
        ++headerMisses_;
        HeaderLayout entry{std::wstring(value),width,bottom,{},{}};
        auto* format=bottom?label_.Get():medium_.Get();
        if(FAILED(write_->CreateTextLayout(value.data(),static_cast<UINT32>(value.size()),format,width,layoutHeight,entry.layout.GetAddressOf())))return;
        entry.layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        if(FAILED(entry.layout->GetOverhangMetrics(&entry.ink)))return;
        draw(entry);
        // Cache only bounded titles/metadata, never clipboard bodies or disk.
        // FIFO avoids allocating/moving the collection on animation hits.
        if(value.size()<=256){
            if(headerLayouts_.size()>=headerBudget_)headerLayouts_.pop_front();
            headerLayouts_.push_back(std::move(entry));
        }
    }
    float mediumInkTop(std::wstring_view value,D2D1_RECT_F bounds,bool centered){
      const InkLayout* measured=measureInk(TextRole::medium,value,
          bounds.right-bounds.left,bounds.bottom-bounds.top);
      if(!measured)return bounds.top;
      const auto origin=inkOrigin(bounds.right-bounds.left,bounds.bottom-bounds.top,
                                  measured->ink,-1,centered?0:-1);
      return bounds.top+origin.y+measured->ink.top;
    }
    float captionWidth(std::wstring_view value){return inkWidth(TextRole::caption,value);}
    // alignX: -1 leading, 0 centred in the badge/pill plate, +1 trailing.
    void caption(std::wstring_view value,D2D1_RECT_F rect,UINT32 rgb,int alignX=0){
      drawInk(TextRole::caption,value,rect,rgb,alignX,0);
    }
    void middle(std::wstring_view value,D2D1_RECT_F rect,UINT32 rgb){
      drawInk(TextRole::medium,value,rect,rgb,-1,0);
    }
    void medium(std::wstring_view value,D2D1_RECT_F rect,UINT32 rgb){brush_->SetColor(D2D1::ColorF(rgb));target_->DrawText(value.data(),static_cast<UINT32>(value.size()),medium_.Get(),rect,brush_.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);}
    // Compact vector pictograms: history, grid, star, filter, settings, search, close, text, image, link, file, rich, code, clipboard.
    void actionGlyph(int type,float x,float y,float size,UINT32 ink,bool filled,bool monochrome){
      const bool star=type==2;
      auto& icon=actionIcons_[star?0:1];
      if(!icon.shape){
        Microsoft::WRL::ComPtr<ID2D1Factory> factory;target_->GetFactory(factory.GetAddressOf());
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        if(FAILED(factory->CreatePathGeometry(icon.shape.GetAddressOf()))||FAILED(icon.shape->Open(sink.GetAddressOf()))){icon.shape.Reset();glyph(type,x,y,size,ink);return;}
        if(star){
          // Upright, symmetric five-point star with gently rounded corners.
          static constexpr D2D1_POINT_2F points[]={{12,2},{15.1f,8.65f},{22.1f,9.55f},{17,14.5f},{18.25f,21.4f},{12,18.1f},{5.75f,21.4f},{7,14.5f},{1.9f,9.55f},{8.9f,8.65f}};
          auto nearPoint=[](D2D1_POINT_2F a,D2D1_POINT_2F b){return D2D1::Point2F(a.x+.11f*(b.x-a.x),a.y+.11f*(b.y-a.y));};
          constexpr int count=_countof(points);
          sink->BeginFigure(nearPoint(points[0],points[count-1]),D2D1_FIGURE_BEGIN_FILLED);
          for(int i=0;i<count;++i){
            const int next=(i+1)%count;
            sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(points[i],nearPoint(points[i],points[next])));
            sink->AddLine(nearPoint(points[next],points[i]));
          }
        }else{
          // Flat, vertical pushpin: one mirrored outline and a straight stem.
          // Bezier curves form the rounded cap, concave waist and wide base.
          auto curve=[&](float ax,float ay,float bx,float by,float cx,float cy){
            sink->AddBezier(D2D1::BezierSegment(D2D1::Point2F(ax,ay),D2D1::Point2F(bx,by),D2D1::Point2F(cx,cy)));
          };
          sink->BeginFigure(D2D1::Point2F(7.4f,2.1f),D2D1_FIGURE_BEGIN_FILLED);
          sink->AddLine(D2D1::Point2F(16.6f,2.1f));
          curve(18.7f,2.1f,19.2f,4.1f,17.8f,5.6f);
          curve(15.3f,8.1f,16.2f,12.1f,19.2f,14.0f);
          curve(21.2f,15.4f,20.6f,17.2f,18.7f,17.2f);
          sink->AddLine(D2D1::Point2F(5.3f,17.2f));
          curve(3.4f,17.2f,2.8f,15.4f,4.8f,14.0f);
          curve(7.8f,12.1f,8.7f,8.1f,6.2f,5.6f);
          curve(4.8f,4.1f,5.3f,2.1f,7.4f,2.1f);
        }
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        if(FAILED(sink->Close())){icon.shape.Reset();glyph(type,x,y,size,ink);return;}
      }
      // No rotation, gradients, facets or shadows. State changes only the
      // outline/fill color; the caller provides neutral gray when inactive.
      constexpr float stroke=1.45f;
      // Centre the measured ink (widened path bounds incl. stroke, plus
      // the pin stem) in the caller's box, once.
      if(!icon.inkKnown){
        D2D1_RECT_F bounds{};
        if(SUCCEEDED(icon.shape->GetWidenedBounds(stroke,nullptr,D2D1::IdentityMatrix(),&bounds))){
          icon.ink={bounds.left,bounds.top,bounds.right,bounds.bottom};
          if(!star){icon.ink.left=(std::min)(icon.ink.left,12.f-stroke/2);
                    icon.ink.right=(std::max)(icon.ink.right,12.f+stroke/2);
                    icon.ink.bottom=(std::max)(icon.ink.bottom,23.f);}
          icon.inkKnown=true;
        }
      }
      float shiftX=0.f,shiftY=0.f;
      if(icon.inkKnown){shiftX=size/2-(icon.ink.left+icon.ink.right)/2*size/24;
                        shiftY=size/2-(icon.ink.top+icon.ink.bottom)/2*size/24;}
      D2D1::Matrix3x2F old;target_->GetTransform(&old);
      target_->SetTransform(D2D1::Matrix3x2F::Scale(size/24,size/24)*D2D1::Matrix3x2F::Translation(x+shiftX,y+shiftY)*old);
      if(!star){
        brush_->SetColor(D2D1::ColorF(ink));
        target_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(12-stroke/2,17.2f,12+stroke/2,23.f),stroke/2,stroke/2),brush_.Get());
      }
      const float fillAlpha=monochrome?(filled?1.f:0.f):(filled?.17f:.09f);
      if(fillAlpha>0.f){brush_->SetColor(D2D1::ColorF(ink,fillAlpha));target_->FillGeometry(icon.shape.Get(),brush_.Get());}
      brush_->SetColor(D2D1::ColorF(ink));
      target_->DrawGeometry(icon.shape.Get(),brush_.Get(),stroke);
      target_->SetTransform(old);
    }
    void warningGlyph(float x,float y,float size,UINT32 rgb){
      if(!target_)return;
      if(!warningIcon_||!roundStroke_){
        Microsoft::WRL::ComPtr<ID2D1Factory> factory;target_->GetFactory(factory.GetAddressOf());
        if(!factory)return;
        if(!roundStroke_){
          const auto sp=D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND,D2D1_CAP_STYLE_ROUND,D2D1_CAP_STYLE_ROUND,D2D1_LINE_JOIN_ROUND);
          factory->CreateStrokeStyle(&sp,nullptr,0,roundStroke_.ReleaseAndGetAddressOf());
        }
        if(!warningIcon_){
          Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
          if(SUCCEEDED(factory->CreatePathGeometry(warningIcon_.ReleaseAndGetAddressOf()))&&SUCCEEDED(warningIcon_->Open(sink.GetAddressOf()))){
            static constexpr D2D1_POINT_2F pts[]={{12.f,3.0f},{21.2f,19.5f},{2.8f,19.5f}};
            auto nearPoint=[](D2D1_POINT_2F a,D2D1_POINT_2F b){return D2D1::Point2F(a.x+.10f*(b.x-a.x),a.y+.10f*(b.y-a.y));};
            sink->BeginFigure(nearPoint(pts[0],pts[2]),D2D1_FIGURE_BEGIN_FILLED);
            for(int i=0;i<3;++i){
              const int next=(i+1)%3;
              sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(pts[i],nearPoint(pts[i],pts[next])));
              sink->AddLine(nearPoint(pts[next],pts[i]));
            }
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            if(FAILED(sink->Close()))warningIcon_.Reset();
          }else warningIcon_.Reset();
        }
      }
      if(!warningIcon_){glyph(0,x,y,size,rgb);return;}
      constexpr float stroke=1.9f;
      if(!warningInkKnown){
        D2D1_RECT_F bounds{};
        if(SUCCEEDED(warningIcon_->GetWidenedBounds(stroke,roundStroke_.Get(),D2D1::IdentityMatrix(),&bounds))){
          warningInk={bounds.left,bounds.top,bounds.right,bounds.bottom};warningInkKnown=true;
        }
      }
      float shiftX=0.f,shiftY=0.f;
      if(warningInkKnown){shiftX=size/2-(warningInk.left+warningInk.right)/2*size/24;
                           shiftY=size/2-(warningInk.top+warningInk.bottom)/2*size/24;}
      D2D1::Matrix3x2F old{};target_->GetTransform(&old);
      target_->SetTransform(D2D1::Matrix3x2F::Scale(size/24.f,size/24.f)*D2D1::Matrix3x2F::Translation(x+shiftX,y+shiftY)*old);
      brush_->SetColor(D2D1::ColorF(rgb));
      target_->DrawGeometry(warningIcon_.Get(),brush_.Get(),stroke,roundStroke_.Get());
      target_->DrawLine(D2D1::Point2F(12.f,9.2f),D2D1::Point2F(12.f,13.8f),brush_.Get(),stroke,roundStroke_.Get());
      target_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(12.f,16.9f),1.05f,1.05f),brush_.Get());
      target_->SetTransform(old);
    }
    // Exact ink bounds of the hand-drawn 24-grid pictograms: the min/max
    // of the path coordinates drawn below, widened by half the stroke.
    // Exposed so icon+text layout can measure the icon ink instead of
    // assuming the full box is ink.
    InkBounds glyphInkBounds(int type,float size)const{
      InkBounds geometry{4,4,20,20};
      switch(type){
       case 0:geometry={4,4,20,20};break;
       case 1:geometry={4,4,20,20};break;
       case 2:geometry={3,3,21,20.5f};break;
       case 3:geometry={4,6,20,18};break;
       case 4:geometry={1,1,23,23};break;
       case 5:geometry={4,4,20,20};break;
       case 6:geometry={6,6,18,18};break;
       case 7:geometry={5,6,19,19};break;
       case 8:geometry={3,4,21,20};break;
       case 9:geometry={5,5,19,19};break;
       case 10:geometry={5,3,19,21};break;
       case 11:geometry={4,3,20,21};break;
       case 12:geometry={3,4,21,20};break;
       case 13:geometry={5,2,19,21};break;
       case 14:geometry={6,4,18,22};break;
       default:break;
      }
      const float strokeGrid=(std::max)(1.f,size/15)*24.f/(size>0.f?size:24.f);
      const auto widened=widenInkBounds(geometry,strokeGrid);
      const float scale=size/24.f;
      return {widened.left*scale,widened.top*scale,widened.right*scale,widened.bottom*scale};
    }
    void glyph(int type,float x,float y,float size,UINT32 rgb){
      // Centre the measured ink in the caller's box, once; callers keep
      // positioning boxes, not ink.
      const auto ink=glyphInkBounds(type,size);
      x+=size/2-(ink.left+ink.right)/2;y+=size/2-(ink.top+ink.bottom)/2;
      auto X=[&](float v){return x+v*size/24;};auto Y=[&](float v){return y+v*size/24;};float stroke=(std::max)(1.f,size/15);
      auto seg=[&](float a,float b,float c,float d){line(X(a),Y(b),X(c),Y(d),rgb,stroke);};
      auto box=[&](float a,float b,float c,float d){outline(D2D1::RectF(X(a),Y(b),X(c),Y(d)),2*size/24,rgb,stroke);};
      auto circle=[&](float a,float b,float rad){brush_->SetColor(D2D1::ColorF(rgb));target_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(X(a),Y(b)),rad*size/24,rad*size/24),brush_.Get(),stroke);};
      switch(type){
       case 0:circle(12,12,8);seg(12,7,12,12);seg(12,12,16,14);break;
       case 1:box(4,4,10,10);box(14,4,20,10);box(4,14,10,20);box(14,14,20,20);break;
       case 2:{constexpr float pts[10][2]={{12,3},{14.8f,9},{21,9.6f},{16.3f,14},{17.7f,20.5f},{12,17.2f},{6.3f,20.5f},{7.7f,14},{3,9.6f},{9.2f,9}};for(int i=0;i<10;++i)seg(pts[i][0],pts[i][1],pts[(i+1)%10][0],pts[(i+1)%10][1]);break;}
       case 3:seg(4,6,20,6);seg(7,12,17,12);seg(10,18,14,18);break;
       case 4:circle(12,12,3);circle(12,12,8);seg(12,1,12,4);seg(12,20,12,23);seg(1,12,4,12);seg(20,12,23,12);break;
       case 5:circle(10,10,6);seg(14.5f,14.5f,20,20);break;
       case 6:seg(6,6,18,18);seg(18,6,6,18);break;
       case 7:seg(5,6,19,6);seg(12,6,12,19);seg(8,19,16,19);break;
       case 8:box(3,4,21,20);circle(8,9,1.4f);seg(4,18,10,12);seg(10,12,14,16);seg(14,16,17,13);seg(17,13,20,17);break;
       case 9:seg(8,14,14,8);seg(11,5,17,5);seg(17,5,19,7);seg(19,7,19,12);seg(13,19,7,19);seg(7,19,5,17);seg(5,17,5,12);break;
       case 10:seg(5,3,14,3);seg(14,3,19,8);seg(19,8,19,21);seg(19,21,5,21);seg(5,21,5,3);seg(14,3,14,8);seg(14,8,19,8);break;
       case 11:box(4,3,20,21);seg(8,8,16,8);seg(8,12,16,12);seg(8,16,13,16);break;
       case 12:seg(8,6,3,12);seg(3,12,8,18);seg(16,6,21,12);seg(21,12,16,18);seg(14,4,10,20);break;
       case 13:box(5,5,19,21);box(9,2,15,7);seg(9,12,15,12);seg(9,16,15,16);break;
       case 14:seg(8,4,16,4);seg(9,4,9,10);seg(15,4,15,10);seg(9,10,6,14);seg(15,10,18,14);seg(6,14,18,14);seg(12,14,12,22);break;
      }
    }
    void labelRight(std::wstring_view value,D2D1_RECT_F rect,UINT32 rgb){drawInk(TextRole::label,value,rect,rgb,1,0);}
    void labelMiddle(std::wstring_view value,D2D1_RECT_F rect,UINT32 rgb){drawInk(TextRole::label,value,rect,rgb,-1,0);}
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
    Microsoft::WRL::ComPtr<IDWriteTextLayout> searchLayout(std::wstring_view value){
      Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
      if(!write_||!text_||FAILED(write_->CreateTextLayout(value.data(),static_cast<UINT32>(value.size()),text_.Get(),65536.f,80.f,layout.GetAddressOf())))return {};
      layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);return layout;
    }
    DWORD searchHit(std::wstring_view value,float x){
      if(value.empty()||x<=0)return 0;
      auto layout=searchLayout(value);if(!layout)return static_cast<DWORD>(value.size());
      BOOL trailing=FALSE,inside=FALSE;DWRITE_HIT_TEST_METRICS m{};
      if(FAILED(layout->HitTestPoint(x,8,&trailing,&inside,&m)))return static_cast<DWORD>(value.size());
      // Win32 DWORD is unsigned long; DirectWrite UINT32 is unsigned int.
      // Keep both arguments of std::min in a single type.
      return static_cast<DWORD>(dk::searchHitPosition(static_cast<UINT32>(value.size()),m.textPosition,m.length,trailing!=FALSE));
    }
    void searchLine(std::wstring_view value,std::wstring_view placeholder,D2D1_RECT_F rect,UINT32 ink,UINT32 muted,UINT32 accent,bool focused,DWORD first,DWORD last,DWORD caret,DWORD compStart,DWORD compLength,float& offset){
      if(rect.right<=rect.left)return;
      auto layout=searchLayout(value.empty()?placeholder:value);if(!layout)return;
      DWRITE_TEXT_METRICS metrics{};if(FAILED(layout->GetMetrics(&metrics)))return;
      const float width=rect.right-rect.left,y=(rect.top+rect.bottom-metrics.height)/2;
      float cx=0,cy=0;DWRITE_HIT_TEST_METRICS caretMetrics{};
      if(!value.empty())layout->HitTestTextPosition((std::min)(caret,static_cast<DWORD>(value.size())),FALSE,&cx,&cy,&caretMetrics);
      if(!focused||value.empty())offset=0;
      else{if(cx-offset>width-2)offset=cx-width+2;if(cx<offset)offset=cx;offset=(std::max)(0.f,(std::min)(offset,(std::max)(0.f,metrics.widthIncludingTrailingWhitespace-width+2)));}
      const float x=rect.left-offset;pushClip(rect);
      if(focused&&first<last&&!value.empty()){
        DWRITE_HIT_TEST_METRICS hit[1025]{};UINT32 count=0;
        if(SUCCEEDED(layout->HitTestTextRange(first,last-first,x,y,hit,1025,&count))){
          for(UINT32 i=0;i<count;++i)line(hit[i].left,hit[i].top+hit[i].height-1,hit[i].left+hit[i].width,hit[i].top+hit[i].height-1,accent,1.5f);
        }
      }
      brush_->SetColor(D2D1::ColorF(value.empty()?muted:ink));target_->DrawTextLayout(D2D1::Point2F(x,y),layout.Get(),brush_.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
      if(compLength){DWRITE_HIT_TEST_METRICS hit[1025]{};UINT32 count=0;if(SUCCEEDED(layout->HitTestTextRange(compStart,compLength,x,y,hit,1025,&count)))for(UINT32 i=0;i<count;++i)line(hit[i].left,hit[i].top+hit[i].height-1,hit[i].left+hit[i].width,hit[i].top+hit[i].height-1,accent,1.f);}
      if(focused)line(x+cx,y+2,x+cx,y+metrics.height-2,ink,1.f);
      popClip();
    }
    void previewText(std::wstring_view value,D2D1_RECT_F rect,UINT32 ink,float& scroll){
      if(rect.right<=rect.left||rect.bottom<=rect.top||value.empty())return;
      Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
      if(FAILED(write_->CreateTextLayout(value.data(),static_cast<UINT32>(value.size()),text_.Get(),rect.right-rect.left,1000000.f,layout.GetAddressOf())))return;
      DWRITE_TEXT_METRICS m{};if(FAILED(layout->GetMetrics(&m)))return;
      scroll=(std::max)(0.f,(std::min)(scroll,(std::max)(0.f,m.height-(rect.bottom-rect.top))));
      pushClip(rect);brush_->SetColor(D2D1::ColorF(ink));target_->DrawTextLayout(D2D1::Point2F(rect.left,rect.top-scroll),layout.Get(),brush_.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);popClip();
    }
    // Only bounded on-screen card summaries; no full preview or disk cache.
    // Position and color are independent of the DirectWrite layout.
    void cardBodyText(std::wstring_view value,D2D1_RECT_F rect,UINT32 rgb){
      const float width=rect.right-rect.left,height=rect.bottom-rect.top;
      if(value.empty()||width<=0.f||height<=0.f)return;
      if(value.size()>1024){text(value,rect,rgb);return;}
      auto draw=[&](IDWriteTextLayout* layout){
        brush_->SetColor(D2D1::ColorF(rgb));
        target_->DrawTextLayout(D2D1::Point2F(rect.left,rect.top),layout,brush_.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
      };
      for(const auto& entry:bodyLayouts_){
        if(entry.width==width&&entry.height==height&&std::wstring_view(entry.text)==value){++bodyHits_;draw(entry.layout.Get());return;}
      }
      ++bodyMisses_;
      BodyLayout entry{std::wstring(value),width,height,{}};
      if(FAILED(write_->CreateTextLayout(value.data(),static_cast<UINT32>(value.size()),text_.Get(),width,height,entry.layout.GetAddressOf()))){text(value,rect,rgb);return;}
      draw(entry.layout.Get());
      if(bodyLayouts_.size()>=bodyBudget_)bodyLayouts_.pop_front();
      try{bodyLayouts_.push_back(std::move(entry));}catch(...){/* Optional cache only. */}
    }
    void text(std::wstring_view value,D2D1_RECT_F rect,UINT32 rgb=0xe5e7eb) {
        brush_->SetColor(D2D1::ColorF(rgb));
        target_->DrawText(value.data(),static_cast<UINT32>(value.size()),text_.Get(),rect,brush_.Get(),
                          D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
};
}
