#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "LiquidGlass.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <d2d1effects.h>
#include <dwmapi.h>
#include <DispatcherQueue.h>
#include <windows.graphics.effects.interop.h>
#include <windows.ui.composition.interop.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Graphics.Effects.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Composition.Desktop.h>

#pragma comment(lib,"windowsapp.lib")
#pragma comment(lib,"CoreMessaging.lib")
#pragma comment(lib,"dwmapi.lib")
#pragma comment(lib,"dxguid.lib")

namespace dk {
namespace fx = winrt::Windows::Graphics::Effects;
namespace comp = winrt::Windows::UI::Composition;
namespace sys = winrt::Windows::System;
namespace abiFx = ABI::Windows::Graphics::Effects;
namespace abiDesktop = ABI::Windows::UI::Composition::Desktop;
using winrt::Windows::Foundation::PropertyValue;
using winrt::Windows::Foundation::Numerics::float3x2;

// Describe one affine sample of the live host backdrop. Every bevel band
// reuses the compiled factory and supplies its own optical magnification.
struct BackdropSample : winrt::implements<BackdropSample, fx::IGraphicsEffect,
                                          fx::IGraphicsEffectSource, abiFx::IGraphicsEffectD2D1Interop> {
    winrt::hstring name{L"Lens"};
    // Keep the effect input as the exact interface consumed by the
    // Composition effect-graph compiler. Returning the ABI pointer with
    // copy_to_abi avoids a hand-written QueryInterface path here.
    fx::IGraphicsEffectSource input{comp::CompositionEffectSourceParameter{L"Scene"}};
    winrt::hstring Name() const { return name; }
    void Name(winrt::hstring const& value) { name=value; }
    HRESULT STDMETHODCALLTYPE GetEffectId(GUID* id) noexcept final {
        if(!id)return E_POINTER;
        *id=CLSID_D2D12DAffineTransform;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetSourceCount(UINT* count) noexcept final {
        if(!count)return E_POINTER;
        *count=1;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyCount(UINT* count) noexcept final {
        if(!count)return E_POINTER;
        *count=4;return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetSource(UINT index,abiFx::IGraphicsEffectSource** source) noexcept final {
        if(!source)return E_POINTER;
        *source=nullptr;
        if(index!=0)return E_BOUNDS;
        try{
            winrt::copy_to_abi(input,*reinterpret_cast<void**>(source));
            return *source?S_OK:E_UNEXPECTED;
        }catch(...){return winrt::to_hresult();}
    }
    HRESULT STDMETHODCALLTYPE GetNamedPropertyMapping(LPCWSTR property,UINT* index,abiFx::GRAPHICS_EFFECT_PROPERTY_MAPPING* mapping) noexcept final {
        if(!property||!index||!mapping)return E_POINTER;
        // Composition may query the complete Direct2D effect schema while
        // compiling the graph, not only the animated property path supplied
        // to CreateEffectFactory. Expose every property declared by the
        // affine-transform effect, matching the Win2D Transform2DEffect map.
        const auto equals=[&](LPCWSTR expected) noexcept {
            return CompareStringOrdinal(property,-1,expected,-1,TRUE)==CSTR_EQUAL;
        };
        if(equals(L"InterpolationMode"))*index=D2D1_2DAFFINETRANSFORM_PROP_INTERPOLATION_MODE;
        else if(equals(L"BorderMode"))*index=D2D1_2DAFFINETRANSFORM_PROP_BORDER_MODE;
        else if(equals(L"TransformMatrix"))*index=D2D1_2DAFFINETRANSFORM_PROP_TRANSFORM_MATRIX;
        else if(equals(L"Sharpness"))*index=D2D1_2DAFFINETRANSFORM_PROP_SHARPNESS;
        else return E_INVALIDARG;
        *mapping=abiFx::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetProperty(UINT index,ABI::Windows::Foundation::IPropertyValue** value) noexcept final {
        if(!value)return E_POINTER;
        *value=nullptr;
        try {
            winrt::Windows::Foundation::IInspectable result{nullptr};
            switch(index){
            case D2D1_2DAFFINETRANSFORM_PROP_INTERPOLATION_MODE:result=PropertyValue::CreateUInt32(D2D1_2DAFFINETRANSFORM_INTERPOLATION_MODE_LINEAR);break;
            case D2D1_2DAFFINETRANSFORM_PROP_BORDER_MODE:result=PropertyValue::CreateUInt32(D2D1_BORDER_MODE_HARD);break;
            case D2D1_2DAFFINETRANSFORM_PROP_TRANSFORM_MATRIX:{
                constexpr float identity[]={1,0,0,1,0,0};
                result=PropertyValue::CreateSingleArray(identity);break;}
            case D2D1_2DAFFINETRANSFORM_PROP_SHARPNESS:result=PropertyValue::CreateSingle(0);break;
            default:return E_INVALIDARG;
            }
            return winrt::get_unknown(result)->QueryInterface(IID_PPV_ARGS(value));
        }catch(...){return winrt::to_hresult();}
    }
};

struct LiquidGlass::Scene {
    HWND hwnd;
    comp::Compositor compositor{nullptr};
    comp::Desktop::DesktopWindowTarget target{nullptr};
    comp::ContainerVisual root{nullptr};
    struct Band {
        comp::SpriteVisual visual{nullptr};
        comp::CompositionRoundedRectangleGeometry contour{nullptr};
        comp::CompositionEffectBrush sample{nullptr};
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
        BOOL on=TRUE;winrt::check_hresult(DwmSetWindowAttribute(hwnd,17,&on,sizeof(on)));
        stage(3);
        compositor=comp::Compositor();
        winrt::check_hresult(compositor.as<abiDesktop::ICompositorDesktopInterop>()->CreateDesktopWindowTarget(
            hwnd,FALSE,reinterpret_cast<abiDesktop::IDesktopWindowTarget**>(winrt::put_abi(target))));
        stage(4);
        root=compositor.CreateContainerVisual();
        auto source=compositor.CreateHostBackdropBrush();
        stage(5);
        auto effect=compositor.CreateEffectFactory(winrt::make<BackdropSample>(),{L"Lens.TransformMatrix"});
        stage(6);
        for(size_t i=0;i<bands.size();++i){
            auto& band=bands[i];
            const int diagnosticBase=60+static_cast<int>(i)*8;
            stage(diagnosticBase+0);
            band.sample=effect.CreateBrush();
            stage(diagnosticBase+1);
            try{
                band.sample.SetSourceParameter(L"Scene",source);
            }catch(...){
                const HRESULT hostError=winrt::to_hresult();
                // Distinguish a malformed effect-source graph from a host
                // backdrop brush rejected by this desktop compositor.
                const auto probe=[&](auto const& candidate) noexcept {
                    try{
                        auto test=effect.CreateBrush();
                        test.SetSourceParameter(L"Scene",candidate);
                        return static_cast<UINT>(S_OK);
                    }catch(...){return static_cast<UINT>(winrt::to_hresult());}
                };
                const auto backdropProbe=probe(compositor.CreateBackdropBrush());
                const auto colorProbe=probe(compositor.CreateColorBrush({.08f,.12f,.18f,1.f}));
                SetPropW(hwnd,L"Daste.LensHostProbe",reinterpret_cast<HANDLE>(UINT_PTR(static_cast<UINT>(hostError))));
                SetPropW(hwnd,L"Daste.LensBackdropProbe",reinterpret_cast<HANDLE>(UINT_PTR(backdropProbe?backdropProbe:1)));
                SetPropW(hwnd,L"Daste.LensColorProbe",reinterpret_cast<HANDLE>(UINT_PTR(colorProbe?colorProbe:1)));
                throw;
            }
            stage(diagnosticBase+2);
            band.visual=compositor.CreateSpriteVisual();
            stage(diagnosticBase+3);
            band.visual.Brush(band.sample);
            stage(diagnosticBase+4);
            band.contour=compositor.CreateRoundedRectangleGeometry();
            stage(diagnosticBase+5);
            auto clip=compositor.CreateGeometricClip(band.contour);
            stage(diagnosticBase+6);
            band.visual.Clip(clip);
            stage(diagnosticBase+7);
            root.Children().InsertAtTop(band.visual);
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
            // A quarter-round bevel: the surface normal turns toward the eye
            // in the centre. Snell's law with glass IOR 1.48 gives the shift.
            const float incidence=std::asin(.93f*(1.f-u));
            const float offset=bevel*.82f*std::tan(incidence-std::asin(std::sin(incidence)/1.48f));
            auto& band=bands[i];
            band.visual.Size({w,h});
            band.contour.Offset({inset,inset});
            band.contour.Size({w-2*inset,h-2*inset});
            band.contour.CornerRadius({radius-inset,radius-inset});
            band.sample.Properties().InsertMatrix3x2(L"Lens.TransformMatrix",
                float3x2{1.f+2.f*offset/w,0,0,1.f+2.f*offset/h,-offset,-offset});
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
