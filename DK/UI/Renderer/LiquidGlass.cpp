#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "LiquidGlass.h"
#include "LiveGaussianBlur.h"
#include <winrt/Windows.UI.h>
#include <algorithm>
#include <array>
#include <map>
#include <vector>
#include <cmath>
#include <commctrl.h>
#include <dwmapi.h>
#pragma comment(lib,"dwmapi.lib")
#pragma comment(lib,"comctl32.lib")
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
    bool tracking=false,syncing=false,popupChrome=false,layingOut=false;
    float layoutWidth=0.f,layoutHeight=0.f,layoutScale=0.f;
    static constexpr UINT_PTR trackingId=0xD4582;
    UINT_PTR generation=0;
    float blurAmount=0.f;UINT32 tintRgb=0;int tintPercent=0;
    bool persistent=false,popup=false,mainPanel=false;
    inline static thread_local PersistentGlassParameters parameters{};
    inline static thread_local Scene* first=nullptr;
    Scene* next=nullptr;
    bool linked=false;
    comp::SpriteVisual lightVisual{nullptr};
    comp::CompositionColorBrush tintBrush{nullptr},lightBrush{nullptr};
    comp::CompositionEffectBrush blurBrush{nullptr};
    comp::SpriteVisual tintVisual{nullptr};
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
    struct ControlDrawing {
        comp::ShapeVisual visual{nullptr};
        struct Piece {comp::CompositionRoundedRectangleGeometry geometry{nullptr};comp::CompositionColorBrush brush{nullptr};};
        std::vector<Piece> pieces;
    };
    std::map<HWND,ControlDrawing> controls;
    void removeControl(HWND child){
        auto it=controls.find(child);if(it==controls.end())return;
        if(it->second.visual)bands[0].mask.Children().Remove(it->second.visual);
        controls.erase(it);
    }
    bool paintControl(HWND child,const LiquidGlass::ControlShape* shapes,std::size_t count){
        if(!popup||!persistent||!bands[0].mask||!child||!shapes||!count)return false;
        RECT wr{},cr{};POINT origin{};
        if(!GetWindowRect(hwnd,&wr)||!GetClientRect(child,&cr)||!ClientToScreen(child,&origin))return false;
        const float w=float(cr.right-cr.left),h=float(cr.bottom-cr.top);
        if(w<=0||h<=0)return false;
        auto& control=controls[child];
        if(!control.visual){control.visual=compositor.CreateShapeVisual();bands[0].mask.Children().InsertAtTop(control.visual);}
        control.visual.Offset({float(origin.x-wr.left),float(origin.y-wr.top),0});
        control.visual.Size({w,h});
        if(control.pieces.size()!=count){
            control.visual.Shapes().Clear();control.pieces.clear();
            for(std::size_t i=0;i<count;++i){
                auto geometry=compositor.CreateRoundedRectangleGeometry();
                auto brush=compositor.CreateColorBrush();
                auto shape=compositor.CreateSpriteShape(geometry);
                shape.FillBrush(brush);control.visual.Shapes().Append(shape);
                control.pieces.push_back({geometry,brush});
            }
        }
        for(std::size_t i=0;i<count;++i){
            const auto& p=shapes[i];auto& v=control.pieces[i];
            const float width=float((std::max)(0L,p.bounds.right-p.bounds.left)),height=float((std::max)(0L,p.bounds.bottom-p.bounds.top));
            const float radius=(std::min)({p.radius,width*.5f,height*.5f});
            v.geometry.Offset({float(p.bounds.left),float(p.bounds.top)});
            v.geometry.Size({width,height});v.geometry.CornerRadius({radius,radius});
            v.brush.Color({static_cast<BYTE>(width>0&&height>0?255:0),GetRValue(p.color),GetGValue(p.color),GetBValue(p.color)});
        }
        SetPropW(child,L"Daste.SmoothControl",reinterpret_cast<HANDLE>(INT_PTR(1)));
        return true;
    }
    explicit Scene(HWND window,float blur,UINT32 rgb,int tint,bool isPopup,bool isMainPanel):hwnd(window),blurAmount(blur),tintRgb(rgb),tintPercent((std::max)(0,(std::min)(100,tint))),persistent(blur>0),popup(isPopup),mainPanel(isMainPanel) {}
    void updateParameters(){
        if(!persistent||!blurBrush||!tintBrush||!lightBrush)return;
        auto p=parameters;
        blurBrush.Properties().InsertScalar(L"Blur.BlurAmount",float(p.blur));
        blurBrush.Properties().InsertScalar(L"Saturation.Saturation",float(p.saturation)/100.f);
        const float light=float(p.brightness-100)/100.f;
        const BYTE value=light>=0?255:0;
        lightBrush.Color({255,value,value,value});lightVisual.Opacity(std::abs(light));
        const UINT32 rgb=p.color<0?tintRgb:static_cast<UINT32>(p.color);
        // Dialogs keep a modest tint floor for contrast. Menus apply their
        // own overlay floor in the D2D path, main panel keeps exact overlay.
        const int overlay=popup?(std::max)(30,p.overlay):0;
        const int effective=100-(100-p.tint)*(100-overlay)/100;
        tintBrush.Color({static_cast<BYTE>((effective*255+50)/100),static_cast<BYTE>(rgb>>16),
                         static_cast<BYTE>(rgb>>8),static_cast<BYTE>(rgb)});
        SetPropW(hwnd,L"Daste.LiveBlurAmount",reinterpret_cast<HANDLE>(INT_PTR(p.blur)));
        SetPropW(hwnd,L"Daste.LiveBlurValue",reinterpret_cast<HANDLE>(INT_PTR(p.blur+1)));
        SetPropW(hwnd,L"Daste.LiveTintValue",reinterpret_cast<HANDLE>(INT_PTR(p.tint+1)));
        SetPropW(hwnd,L"Daste.LiveSaturationValue",reinterpret_cast<HANDLE>(INT_PTR(p.saturation+1)));
        SetPropW(hwnd,L"Daste.LiveBrightnessValue",reinterpret_cast<HANDLE>(INT_PTR(p.brightness+1)));
        SetPropW(hwnd,L"Daste.LiveOverlayValue",reinterpret_cast<HANDLE>(INT_PTR(p.overlay+1)));
        RemovePropW(hwnd,L"Daste.LiveParameterError");
    }
    void link(){if(persistent&&!linked){next=first;first=this;linked=true;}}
    void unlink(){if(!linked)return;for(Scene** p=&first;*p;p=&(*p)->next){if(*p==this){*p=next;break;}}linked=false;}

    void stage(int value){if(hwnd)SetPropW(hwnd,L"Daste.LensStage",reinterpret_cast<HANDLE>(INT_PTR(value)));}
    // Track the foreground HWND even when its D2D swap chain does not repaint.
    static LRESULT CALLBACK trackWindow(HWND window,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR ref){
        auto* self=reinterpret_cast<Scene*>(ref);
        if(msg==WM_NCDESTROY){
            RemoveWindowSubclass(window,trackWindow,id);self->tracking=false;
            self->setVisible(false);
        }else if(msg==WM_SHOWWINDOW&&!wp){
            self->setVisible(false);
        }else if(msg==WM_WINDOWPOSCHANGED||msg==WM_ACTIVATE||msg==WM_ACTIVATEAPP){
            // Reconcile the same companion HWND after z-order/focus changes.
            self->sync();
        }
        return DefSubclassProc(window,msg,wp,lp);
    }
    void sync() noexcept {
        if(syncing||layingOut||!visible||!host||!IsWindow(hwnd)||!IsWindow(host))return;
        if(!IsWindowVisible(hwnd)||IsIconic(hwnd)){if(shown){ShowWindow(host,SW_HIDE);shown=false;}return;}
        struct Guard {bool& flag;explicit Guard(bool& f):flag(f){flag=true;}~Guard(){flag=false;}} guard(syncing);
        RECT wr{},rc{};
        if(!GetWindowRect(hwnd,&wr)||!GetClientRect(hwnd,&rc)||wr.right<=wr.left||wr.bottom<=wr.top)return;
        // Update the effect geometry before exposing or resizing the companion.
        // Persistent mode covers the entire outer HWND, including dialog frames.
        try{
            const UINT dpi=GetDpiForWindow(hwnd);
            layout(float((std::max)(1L,rc.right-rc.left)),float((std::max)(1L,rc.bottom-rc.top)),float(dpi?dpi:96)/96.f);
        }catch(...){
            SetPropW(hwnd,L"Daste.LensError",reinterpret_cast<HANDLE>(UINT_PTR(static_cast<UINT>(winrt::to_hresult()))));
            return;
        }
        // Keep the host on the same topmost band as its owner. Do not raise
        // a background modal dialog or the panel above unrelated windows.
        const bool topmost=(GetWindowLongPtrW(hwnd,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0;
        if(topmost!=((GetWindowLongPtrW(host,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0))
          SetWindowPos(host,topmost?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
        RECT actual{};
        if(!shown||!IsWindowVisible(host)||!GetWindowRect(host,&actual)||!EqualRect(&wr,&actual)||GetWindow(hwnd,GW_HWNDNEXT)!=host){
            if(SetWindowPos(host,hwnd,wr.left,wr.top,wr.right-wr.left,wr.bottom-wr.top,
                SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_SHOWWINDOW)){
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
            WS_EX_NOREDIRECTIONBITMAP|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TRANSPARENT|
            ((GetWindowLongPtrW(hwnd,GWL_EXSTYLE)&WS_EX_TOPMOST)?WS_EX_TOPMOST:0),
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
        const size_t count=persistent?1:bands.size();
        for(size_t i=0;i<count;++i){
            auto& band=bands[i];
            const int diagnosticBase=60+static_cast<int>(i)*8;
            stage(diagnosticBase+0);
            band.sample=compositor.CreateBackdropBrush();
            stage(diagnosticBase+1);
            band.visual=compositor.CreateSpriteVisual();
            stage(diagnosticBase+2);
            if(persistent){
                auto effect=liveGlassDetail::makeBlur(comp::CompositionEffectSourceParameter(L"Backdrop"),float(parameters.blur));
                auto saturated=liveGlassDetail::makeSaturation(effect.as<winrt::Windows::Graphics::Effects::IGraphicsEffectSource>(),float(parameters.saturation)/100.f);
                const auto animated=winrt::single_threaded_vector<winrt::hstring>({L"Blur.BlurAmount",L"Saturation.Saturation"});
                blurBrush=compositor.CreateEffectFactory(saturated,animated).CreateBrush();
                blurBrush.SetSourceParameter(L"Backdrop",band.sample);
                band.visual.Brush(blurBrush);
            }else band.visual.Brush(band.sample);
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
            if(persistent){
                lightVisual=compositor.CreateSpriteVisual();lightBrush=compositor.CreateColorBrush();
                lightVisual.Brush(lightBrush);band.mask.Children().InsertAtTop(lightVisual);
                tintVisual=compositor.CreateSpriteVisual();tintBrush=compositor.CreateColorBrush();
                tintVisual.Brush(tintBrush);band.mask.Children().InsertAtTop(tintVisual);
            }
            root.Children().InsertAtTop(band.mask);
        }
        stage(7);
        target.Root(root);
        static UINT_PTR nextGeneration=0;generation=++nextGeneration;
        SetPropW(hwnd,L"Daste.LiveGlassGeneration",reinterpret_cast<HANDLE>(generation));
        SetPropW(hwnd,L"Daste.LiveGlassHost",host);
        if(persistent){updateParameters();link();}
        RECT rc{};GetClientRect(hwnd,&rc);
        const UINT dpi=GetDpiForWindow(hwnd);
        layout(float((std::max)(1L,rc.right)),float((std::max)(1L,rc.bottom)),float(dpi?dpi:96)/96.f);
        if(!SetWindowSubclass(hwnd,trackWindow,trackingId,reinterpret_cast<DWORD_PTR>(this)))winrt::throw_hresult(E_FAIL);
        tracking=true;
    }
    void configureGlassChrome(){
        if(popupChrome)return;
        // The foreground is already color-keyed; its empty corners are
        // transparent. Leave both HWNDs rectangular and let the compositor
        // render the ONE visible antialiased contour for glass, tint and light.
        // HRGNs are binary masks and would cut off fractional edge coverage.
        DWORD noCorner=1,border=0xfffffffeu;
        DwmSetWindowAttribute(hwnd,33,&noCorner,sizeof(noCorner));
        DwmSetWindowAttribute(host,33,&noCorner,sizeof(noCorner));
        DwmSetWindowAttribute(hwnd,34,&border,sizeof(border));
        DwmSetWindowAttribute(host,34,&border,sizeof(border));
        DWMNCRENDERINGPOLICY policy=DWMNCRP_DISABLED;
        // Keep the main window's per-pixel DWM redirection policy intact.
        if(popup)DwmSetWindowAttribute(hwnd,DWMWA_NCRENDERING_POLICY,&policy,sizeof(policy));
        DwmSetWindowAttribute(host,DWMWA_NCRENDERING_POLICY,&policy,sizeof(policy));
        popupChrome=true;
    }
    void layout(float w,float h,float scale){
        if(persistent){
            // The host covers the full outer HWND, including a native dialog frame.
            RECT wr{};if(GetWindowRect(hwnd,&wr)){w=float((std::max)(1L,wr.right-wr.left));h=float((std::max)(1L,wr.bottom-wr.top));}
        }
        if(layingOut||(w==layoutWidth&&h==layoutHeight&&scale==layoutScale))return;
        // DWM chrome changes can synchronously dispatch position messages.
        // Guard the entire layout, not only the move-driven sync path.
        struct LayoutGuard {bool& flag;explicit LayoutGuard(bool& f):flag(f){flag=true;}~LayoutGuard(){flag=false;}} guard(layingOut);
        stage(8);
        if(popup||mainPanel)configureGlassChrome();
        const float panelRadius=mainPanel?float(mainPanelCornerPx(hwnd)):14.f*scale;
        if(mainPanel)SetPropW(hwnd,L"Daste.PanelContourRadius",reinterpret_cast<HANDLE>(INT_PTR(panelRadius)));
        if(persistent){
            const float radius=(std::min)({popup?std::floor(16.f*scale+.5f):panelRadius,w*.5f,h*.5f});
            auto& band=bands[0];band.mask.Size({w,h});band.visual.Size({w,h});
            band.contour.Offset({0,0});band.contour.Size({w,h});band.contour.CornerRadius({radius,radius});
            if(popup)SetPropW(hwnd,L"Daste.PopupSmoothRadius",reinterpret_cast<HANDLE>(INT_PTR(radius)));
            if(tintVisual)tintVisual.Size({w,h});
            if(lightVisual)lightVisual.Size({w,h});
            layoutWidth=w;layoutHeight=h;layoutScale=scale;return;
        }
        const float radius=(std::min)({panelRadius,w*.5f,h*.5f});
        const float bevel=(std::min)({12.f*scale,w*.22f,h*.22f,(std::max)(0.f,radius-1.f)});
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
        layoutWidth=w;layoutHeight=h;layoutScale=scale;
    }
    ~Scene(){
        if(tracking&&IsWindow(hwnd))RemoveWindowSubclass(hwnd,trackWindow,trackingId);
        tracking=false;unlink();setVisible(false);
        if(popupChrome&&IsWindow(hwnd)){
            RemovePropW(hwnd,L"Daste.PopupSmoothRadius");
            RemovePropW(hwnd,L"Daste.PanelContourRadius");
            if(popup){
                DWMNCRENDERINGPOLICY policy=DWMNCRP_USEWINDOWSTYLE;
                DwmSetWindowAttribute(hwnd,DWMWA_NCRENDERING_POLICY,&policy,sizeof(policy));
            }
            if(mainPanel){DWORD corner=2,border=0xffffffffu;DwmSetWindowAttribute(hwnd,33,&corner,sizeof(corner));DwmSetWindowAttribute(hwnd,34,&border,sizeof(border));}
        }
        popupChrome=false;
        if(hwnd){for(auto key:{L"Daste.LiveBlurAmount",L"Daste.LiveBlurValue",L"Daste.LiveTintValue",L"Daste.LiveSaturationValue",L"Daste.LiveBrightnessValue",L"Daste.LiveOverlayValue",L"Daste.LiveParameterError",L"Daste.LiveGlassHost",L"Daste.LiveGlassGeneration"})RemovePropW(hwnd,key);}
        try{if(target){target.Root(nullptr);target.Close();}}catch(...){}
        if(host&&IsWindow(host))DestroyWindow(host);
        host=nullptr;
    }
};
LiquidGlass::LiquidGlass()=default;
LiquidGlass::~LiquidGlass()=default;
void LiquidGlass::reset() noexcept {scene_.reset();}
void LiquidGlass::setPersistentParameters(PersistentGlassParameters p) noexcept {
    p.normalize();if(p==Scene::parameters)return;Scene::parameters=p;
    for(auto* scene=Scene::first;scene;scene=scene->next){
        try{scene->updateParameters();}
        catch(...){SetPropW(scene->hwnd,L"Daste.LiveParameterError",reinterpret_cast<HANDLE>(UINT_PTR(static_cast<UINT>(winrt::to_hresult()))));}
    }
}
PersistentGlassParameters LiquidGlass::persistentParameters() noexcept{return Scene::parameters;}
void LiquidGlass::attach(HWND hwnd,float blur,UINT32 rgb,int tint,bool popup,bool mainPanel) noexcept {
    if(scene_)return;
    try{
        auto scene=std::make_unique<Scene>(hwnd,blur,rgb,tint,popup,mainPanel);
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
        try{scene_->layout(float(width),float(height),dpi/96.f);scene_->sync();}
        catch(...){
            SetPropW(scene_->hwnd,L"Daste.LensError",reinterpret_cast<HANDLE>(UINT_PTR(static_cast<UINT>(winrt::to_hresult()))));
            reset();
        }
    }
}
void LiquidGlass::visible(bool value) noexcept {if(scene_)scene_->setVisible(value);}
void LiquidGlass::sync() noexcept {if(scene_)scene_->sync();}
bool LiquidGlass::paintControl(HWND child,const ControlShape* shapes,std::size_t count) noexcept {
    if(!scene_)return false;
    try{return scene_->paintControl(child,shapes,count);}catch(...){
        try{scene_->removeControl(child);}catch(...){}
        RemovePropW(child,L"Daste.SmoothControl");return false;
    }
}
void LiquidGlass::removeControl(HWND child) noexcept {
    RemovePropW(child,L"Daste.SmoothControl");
    if(scene_)try{scene_->removeControl(child);}catch(...){}
}
}
