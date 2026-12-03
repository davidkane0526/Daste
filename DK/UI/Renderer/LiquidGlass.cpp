#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "LiquidGlass.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <dwmapi.h>
#include <DispatcherQueue.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <windows.ui.composition.interop.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Composition.Desktop.h>

#pragma comment(lib,"windowsapp.lib")
#pragma comment(lib,"CoreMessaging.lib")
#pragma comment(lib,"dwmapi.lib")

namespace dk {
namespace comp = winrt::Windows::UI::Composition;
namespace sys = winrt::Windows::System;
namespace abiDesktop = ABI::Windows::UI::Composition::Desktop;

struct LiquidGlass::Scene {
    HWND hwnd;
    comp::Compositor compositor{nullptr};
    comp::Desktop::DesktopWindowTarget target{nullptr};
    comp::ContainerVisual root{nullptr};
    struct Band {
        comp::ContainerVisual mask{nullptr};
        comp::SpriteVisual visual{nullptr};
        comp::CompositionRoundedRectangleGeometry contour{nullptr};
        comp::CompositionGeometricClip clip{nullptr};
        comp::CompositionBackdropBrush sample{nullptr};
    };
    std::array<Band,9> bands;
    explicit Scene(HWND window):hwnd(window) {}
    void stage(int value){SetPropW(hwnd,L"Daste.LensStage",reinterpret_cast<HANDLE>(INT_PTR(value)));}
    void build(){
        stage(1);
        // MFC owns the STA and its message loop. Reuse its thread queue, or
        // create one once for all subsequent material changes on this thread.
        if(!sys::DispatcherQueue::GetForCurrentThread()){
            static thread_local sys::DispatcherQueueController controller{nullptr};
            DispatcherQueueOptions options{sizeof(options),DQTYPE_THREAD_CURRENT,DQTAT_COM_STA};
            winrt::check_hresult(CreateDispatcherQueueController(options,
                reinterpret_cast<ABI::Windows::System::IDispatcherQueueController**>(winrt::put_abi(controller))));
        }
        stage(2);
        // Host backdrop sampling must be explicitly enabled for this HWND.
        BOOL on=TRUE;winrt::check_hresult(DwmSetWindowAttribute(hwnd,17,&on,sizeof(on)));
        stage(3);
        compositor=comp::Compositor();
        winrt::check_hresult(compositor.as<abiDesktop::ICompositorDesktopInterop>()->CreateDesktopWindowTarget(
            hwnd,FALSE,reinterpret_cast<abiDesktop::IDesktopWindowTarget**>(winrt::put_abi(target))));
        stage(4);
        root=compositor.CreateContainerVisual();
        stage(5);
        for(size_t i=0;i<bands.size();++i){
            auto& band=bands[i];
            const int diagnosticBase=60+static_cast<int>(i)*8;
            stage(diagnosticBase+0);
            // A CompositionBackdropBrush is valid as a SpriteVisual brush.
            // Keep it direct: routing it through D2D1AffineTransform causes
            // SetSourceParameter(E_INVALIDARG) on the desktop compositor.
            band.sample=compositor.CreateHostBackdropBrush();
            stage(diagnosticBase+1);
            band.visual=compositor.CreateSpriteVisual();
            stage(diagnosticBase+2);
            band.visual.Brush(band.sample);
            stage(diagnosticBase+3);
            // The parent owns a fixed clip; the child can magnify the sampled
            // desktop independently without scaling the visible glass contour.
            band.mask=compositor.CreateContainerVisual();
            stage(diagnosticBase+4);
            band.contour=compositor.CreateRoundedRectangleGeometry();
            stage(diagnosticBase+5);
            band.clip=compositor.CreateGeometricClip(band.contour);
            stage(diagnosticBase+6);
            band.mask.Clip(band.clip);
            stage(diagnosticBase+7);
            band.mask.Children().InsertAtTop(band.visual);
            root.Children().InsertAtTop(band.mask);
        }
        stage(7);
        target.Root(root);
    }
    void layout(float w,float h,float scale){
        stage(8);
        const float bevel=(std::min)({12.f*scale,w*.22f,h*.22f});
        const float radius=(std::min)({14.f*scale,w*.5f,h*.5f});
        for(size_t i=0;i<bands.size();++i){
            const float u=float(i)/float(bands.size()-1);
            const float inset=u*bevel;
            // Snell's law with glass IOR 1.48 determines the per-band
            // magnification. Nested fixed clips expose a smooth bevel profile.
            const float incidence=std::asin(.93f*(1.f-u));
            const float offset=bevel*.82f*std::tan(incidence-std::asin(std::sin(incidence)/1.48f));
            const float sx=1.f+2.f*offset/w;
            const float sy=1.f+2.f*offset/h;
            auto& band=bands[i];
            band.mask.Size({w,h});
            band.visual.Size({w,h});
            band.visual.CenterPoint({w*.5f,h*.5f,0.f});
            band.visual.Scale({sx,sy,1.f});
            band.visual.Offset({0.f,0.f,0.f});
            band.contour.Offset({inset,inset});
            band.contour.Size({w-2*inset,h-2*inset});
            band.contour.CornerRadius({radius-inset,radius-inset});
        }
    }
    ~Scene(){
        try {if(target){target.Root(nullptr);target.Close();}}catch(...){}
        BOOL off=FALSE;DwmSetWindowAttribute(hwnd,17,&off,sizeof(off));
    }
};
LiquidGlass::LiquidGlass()=default;
LiquidGlass::~LiquidGlass()=default;
void LiquidGlass::reset() noexcept {scene_.reset();}
void LiquidGlass::attach(HWND hwnd) noexcept {
    if(scene_)return;
    try{
        auto scene=std::make_unique<Scene>(hwnd);
        scene->build();
        RECT rc{};GetClientRect(hwnd,&rc);
        scene->layout(float((std::max)(1L,rc.right)),float((std::max)(1L,rc.bottom)),GetDpiForWindow(hwnd)/96.f);
        RemovePropW(hwnd,L"Daste.LensError");
        scene_=std::move(scene);
    }catch(...){SetPropW(hwnd,L"Daste.LensError",reinterpret_cast<HANDLE>(UINT_PTR(static_cast<UINT>(winrt::to_hresult()))));reset();}
}
void LiquidGlass::resize(UINT width,UINT height,float dpi) noexcept {
    if(scene_&&width&&height){try{scene_->layout(float(width),float(height),dpi/96.f);}catch(...){SetPropW(scene_->hwnd,L"Daste.LensError",reinterpret_cast<HANDLE>(UINT_PTR(static_cast<UINT>(winrt::to_hresult()))));reset();}}
}
}
