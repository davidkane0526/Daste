#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "LiquidGlass.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <DispatcherQueue.h>
#include <windows.ui.composition.interop.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Composition.Desktop.h>

#pragma comment(lib,"windowsapp.lib")
#pragma comment(lib,"CoreMessaging.lib")

namespace dk {
namespace comp = winrt::Windows::UI::Composition;
namespace sys = winrt::Windows::System;
namespace abiDesktop = ABI::Windows::UI::Composition::Desktop;

namespace {
constexpr wchar_t kBackdropHostClass[] = L"Daste.LiquidGlassBackdropHost";
LRESULT CALLBACK BackdropHostWndProc(HWND hwnd,UINT message,WPARAM wParam,LPARAM lParam) {
    if(message==WM_NCHITTEST)return HTTRANSPARENT;
    if(message==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
    return DefWindowProcW(hwnd,message,wParam,lParam);
}
void registerBackdropHostClass() {
    static bool registered=false;
    if(registered)return;
    WNDCLASSEXW wc{};
    wc.cbSize=sizeof(wc);
    wc.lpfnWndProc=BackdropHostWndProc;
    wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpszClassName=kBackdropHostClass;
    if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
        winrt::check_hresult(HRESULT_FROM_WIN32(GetLastError()));
    registered=true;
}
}

struct LiquidGlass::Scene {
    HWND hwnd=nullptr;
    HWND host=nullptr;
    bool visible=false;
    bool shown=false;
    RECT lastRect{};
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
    void stage(int value){if(hwnd)SetPropW(hwnd,L"Daste.LensStage",reinterpret_cast<HANDLE>(INT_PTR(value)));}
    void sync() noexcept {
        if(!visible||!host||!IsWindow(hwnd)||!IsWindow(host))return;
        RECT wr{};
        if(!GetWindowRect(hwnd,&wr))return;
        if(!shown||std::memcmp(&wr,&lastRect,sizeof(RECT))!=0||GetWindow(hwnd,GW_HWNDNEXT)!=host){
            if(SetWindowPos(host,hwnd,wr.left,wr.top,wr.right-wr.left,wr.bottom-wr.top,
                SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_SHOWWINDOW)){
                lastRect=wr;
                shown=true;
            }
        }
    }
    void setVisible(bool value) noexcept {
        visible=value;
        if(!host)return;
        if(!value){ShowWindow(host,SW_HIDE);shown=false;return;}
        sync();
    }
    void build(){
        stage(1);
        if(!sys::DispatcherQueue::GetForCurrentThread()){
            static thread_local sys::DispatcherQueueController controller{nullptr};
            DispatcherQueueOptions options{sizeof(options),DQTYPE_THREAD_CURRENT,DQTAT_COM_STA};
            winrt::check_hresult(CreateDispatcherQueueController(options,
                reinterpret_cast<ABI::Windows::System::IDispatcherQueueController**>(winrt::put_abi(controller))));
        }
        stage(2);
        registerBackdropHostClass();
        RECT wr{};
        if(!GetWindowRect(hwnd,&wr))winrt::check_hresult(HRESULT_FROM_WIN32(GetLastError()));
        host=CreateWindowExW(
            WS_EX_NOREDIRECTIONBITMAP|WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TRANSPARENT,
            kBackdropHostClass,L"Daste Liquid Glass Backdrop",WS_POPUP,
            wr.left,wr.top,(std::max)(1L,wr.right-wr.left),(std::max)(1L,wr.bottom-wr.top),
            nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!host)winrt::check_hresult(HRESULT_FROM_WIN32(GetLastError()));
        if(!SetLayeredWindowAttributes(host,0,255,LWA_ALPHA))
            winrt::check_hresult(HRESULT_FROM_WIN32(GetLastError()));
        stage(3);
        compositor=comp::Compositor();
        // A separate click-through window is kept immediately beneath Daste.
        // CompositionBackdropBrush samples real windows at that z-position;
        // HostBackdropBrush can be limited to the wallpaper layer on newer builds.
        winrt::check_hresult(compositor.as<abiDesktop::ICompositorDesktopInterop>()->CreateDesktopWindowTarget(
            host,TRUE,reinterpret_cast<abiDesktop::IDesktopWindowTarget**>(winrt::put_abi(target))));
        stage(4);
        root=compositor.CreateContainerVisual();
        stage(5);
        for(size_t i=0;i<bands.size();++i){
            auto& band=bands[i];
            const int diagnosticBase=60+static_cast<int>(i)*8;
            stage(diagnosticBase+0);
            band.sample=compositor.CreateBackdropBrush();
            stage(diagnosticBase+1);
            band.visual=compositor.CreateSpriteVisual();
            stage(diagnosticBase+2);
            band.visual.Brush(band.sample);
            stage(diagnosticBase+3);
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
        sync();
    }
    void layout(float w,float h,float scale){
        stage(8);
        const float bevel=(std::min)({12.f*scale,w*.22f,h*.22f});
        const float radius=(std::min)({14.f*scale,w*.5f,h*.5f});
        for(size_t i=0;i<bands.size();++i){
            const float u=float(i)/float(bands.size()-1);
            const float inset=u*bevel;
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
        sync();
    }
    ~Scene(){
        setVisible(false);
        try{if(target){target.Root(nullptr);target.Close();}}catch(...){}
        if(host&&IsWindow(host))DestroyWindow(host);
        host=nullptr;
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
    }catch(...){
        SetPropW(hwnd,L"Daste.LensError",reinterpret_cast<HANDLE>(UINT_PTR(static_cast<UINT>(winrt::to_hresult()))));
        reset();
    }
}
void LiquidGlass::resize(UINT width,UINT height,float dpi) noexcept {
    if(scene_&&width&&height){
        try{scene_->layout(float(width),float(height),dpi/96.f);}
        catch(...){
            SetPropW(scene_->hwnd,L"Daste.LensError",reinterpret_cast<HANDLE>(UINT_PTR(static_cast<UINT>(winrt::to_hresult()))));
            reset();
        }
    }
}
void LiquidGlass::visible(bool value) noexcept {if(scene_)scene_->setVisible(value);}
void LiquidGlass::sync() noexcept {if(scene_)scene_->sync();}
}
