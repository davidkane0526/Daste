#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#include <DispatcherQueue.h>
#include <roapi.h>
#include <windows.ui.composition.interop.h>
#ifndef DASTE_SELF_CONTAINED
#include <MddBootstrap.h>
#endif
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <winrt/Microsoft.UI.Composition.SystemBackdrops.h>
#include <algorithm>
#include <memory>
#pragma comment(lib,"windowsapp.lib")
#pragma comment(lib,"runtimeobject.lib")
#pragma comment(lib,"CoreMessaging.lib")
#pragma comment(lib,"dwmapi.lib")
#ifndef DASTE_SELF_CONTAINED
#pragma comment(lib,"Microsoft.WindowsAppRuntime.Bootstrap.lib")
#endif
namespace {
namespace comp=winrt::Windows::UI::Composition;
namespace sys=winrt::Windows::System;
namespace back=winrt::Microsoft::UI::Composition::SystemBackdrops;
namespace abi=ABI::Windows::UI::Composition::Desktop;
void stage(HWND hwnd,int value) noexcept{SetPropW(hwnd,L"Daste.AcrylicStage",reinterpret_cast<HANDLE>(INT_PTR(value)));}
void report(HWND hwnd,HRESULT hr) noexcept{
 if(!hwnd)return;
 SetPropW(hwnd,L"Daste.AcrylicError",reinterpret_cast<HANDLE>(UINT_PTR(static_cast<UINT>(hr))));
 wchar_t message[128]{};
 wsprintfW(message,L"Daste Acrylic HRESULT=0x%08X\n",static_cast<UINT>(hr));
 OutputDebugStringW(message);
}
HRESULT runtimeStatus(){
#ifdef DASTE_SELF_CONTAINED
 // The SDK reg-free initializer loads the private framework before activation.
 return S_OK;
#else
 // The host establishes the framework package graph before loading this DLL.
 // Keep initialization out of the bridge so its imported SDK dependencies can
 // be resolved by the loader before any exported function is called.
 return S_OK;
#endif
}
void ensureQueue(){
 if(sys::DispatcherQueue::GetForCurrentThread())return;
 static thread_local sys::DispatcherQueueController queue{nullptr};
 DispatcherQueueOptions options{sizeof(options),DQTYPE_THREAD_CURRENT,DQTAT_COM_NONE};
 winrt::check_hresult(CreateDispatcherQueueController(options,
  reinterpret_cast<ABI::Windows::System::IDispatcherQueueController**>(winrt::put_abi(queue))));
}
struct Scene{
 HWND hwnd;
 comp::Compositor compositor{nullptr};
 comp::Desktop::DesktopWindowTarget target{nullptr};
 back::DesktopAcrylicController controller{nullptr};
 back::MicaController mica{nullptr};
 back::SystemBackdropConfiguration configuration{nullptr};
 winrt::event_token stateToken{};
 bool watching=false;
 int mode=3;
 static void state(HWND hwnd,back::SystemBackdropState value)noexcept{
  SetPropW(hwnd,L"Daste.BackdropState",reinterpret_cast<HANDLE>(INT_PTR(value==back::SystemBackdropState::Active?1:2)));
 }
 void configure(bool dark){
  configuration.Theme(dark?back::SystemBackdropTheme::Dark:back::SystemBackdropTheme::Light);
  configuration.IsInputActive(true);
  SetPropW(hwnd,L"Daste.BackdropInputActive",reinterpret_cast<HANDLE>(INT_PTR(configuration.IsInputActive()?1:2)));
 }
 void watch(){
  auto changed=[h=hwnd](const back::ISystemBackdropControllerWithTargets& sender,const winrt::Windows::Foundation::IInspectable&)noexcept{
   try{state(h,sender.State());}catch(...){}
  };
  if(mica){stateToken=mica.StateChanged(changed);watching=true;state(hwnd,mica.State());}
  else {stateToken=controller.StateChanged(changed);watching=true;state(hwnd,controller.State());}
 }
 explicit Scene(HWND h):hwnd(h){}
 ~Scene(){
  try{if(watching){if(mica)mica.StateChanged(stateToken);else if(controller)controller.StateChanged(stateToken);}}catch(...){}
  try{if(controller)controller.Close();}catch(...){}
  try{if(mica)mica.Close();}catch(...){}
  controller=nullptr;mica=nullptr;configuration=nullptr;
  RemovePropW(hwnd,L"Daste.BackdropState");RemovePropW(hwnd,L"Daste.BackdropInputActive");RemovePropW(hwnd,L"Daste.NativeBackdropMode");
  try{if(target)target.Root(nullptr);}catch(...){}
  target=nullptr;compositor=nullptr;
  RemovePropW(hwnd,L"Daste.AcrylicTintApplied");RemovePropW(hwnd,L"Daste.AcrylicLuminosityApplied");
  BOOL no=FALSE;if(IsWindow(hwnd))DwmSetWindowAttribute(hwnd,17,&no,sizeof(no));
 }
 void parameters(UINT32 rgb,int tint,int lum){
  const winrt::Windows::UI::Color c{255,static_cast<BYTE>(rgb>>16),static_cast<BYTE>(rgb>>8),static_cast<BYTE>(rgb)};
  if(mica)return; // Mica retains its own theme-defined tint and luminosity.
  controller.TintColor(c);controller.FallbackColor(c);
  controller.TintOpacity(float(std::clamp(tint,0,100))/100.f);
  controller.LuminosityOpacity(float(std::clamp(lum,0,100))/100.f);
  SetPropW(hwnd,L"Daste.AcrylicTintApplied",reinterpret_cast<HANDLE>(INT_PTR(1+int(controller.TintOpacity()*100.f+0.5f))));
  SetPropW(hwnd,L"Daste.AcrylicLuminosityApplied",reinterpret_cast<HANDLE>(INT_PTR(1+int(controller.LuminosityOpacity()*100.f+0.5f))));
 }
 bool start(UINT32 rgb,int tint,int lum,int selectedMode=3,bool dark=false){
  mode=selectedMode;
  if(mode!=1&&mode!=2&&mode!=3)return false;
  stage(hwnd,4);
  // Distinguish WinRT class activation from the controller's capability method.
  const winrt::hstring name=mode==3?winrt::hstring{winrt::name_of<back::DesktopAcrylicController>()}:winrt::hstring{winrt::name_of<back::MicaController>()};
  winrt::com_ptr<IActivationFactory> factory;
  const HRESULT factoryHr=RoGetActivationFactory(reinterpret_cast<HSTRING>(winrt::get_abi(name)),__uuidof(IActivationFactory),factory.put_void());
  SetPropW(hwnd,L"Daste.AcrylicFactoryStatus",reinterpret_cast<HANDLE>(UINT_PTR(static_cast<UINT>(factoryHr))));
  stage(hwnd,11);
  try{
   if(!(mode==3?back::DesktopAcrylicController::IsSupported():back::MicaController::IsSupported())){report(hwnd,HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED));return false;}
  }catch(const winrt::hresult_error& error){
   // Some hosts cannot answer the optional capability probe. Record it and
   // attempt the real documented controller creation/SetTarget instead.
   // No success is reported unless the actual controller and parameters work.
   SetPropW(hwnd,L"Daste.AcrylicSupportStatus",reinterpret_cast<HANDLE>(UINT_PTR(static_cast<UINT>(error.code()))));
   OutputDebugStringW(error.message().c_str());
  }
  BOOL yes=TRUE;winrt::check_hresult(DwmSetWindowAttribute(hwnd,17,&yes,sizeof(yes)));
  stage(hwnd,5);compositor=comp::Compositor();
  // Reserve bottom target for backdrop; retain existing top D2D target.
  winrt::check_hresult(compositor.as<abi::ICompositorDesktopInterop>()->CreateDesktopWindowTarget(
   hwnd,FALSE,reinterpret_cast<abi::IDesktopWindowTarget**>(winrt::put_abi(target))));
  target.Root(compositor.CreateContainerVisual());
  stage(hwnd,6);
  if(mode==3)controller=back::DesktopAcrylicController();
  else {mica=back::MicaController();mica.Kind(mode==2?back::MicaKind::BaseAlt:back::MicaKind::Base);}
  stage(hwnd,7);configuration=back::SystemBackdropConfiguration();
  // Material activation is deliberately independent of actual input focus.
  configure(dark);
  if(mica)mica.SetSystemBackdropConfiguration(configuration);else controller.SetSystemBackdropConfiguration(configuration);
  stage(hwnd,8);
  const winrt::Microsoft::UI::WindowId id{reinterpret_cast<UINT64>(hwnd)};
  if(!(mica?mica.SetTarget(id,target):controller.SetTarget(id,target))){report(hwnd,E_FAIL);return false;}
  stage(hwnd,9);parameters(rgb,tint,lum);watch();
  SetPropW(hwnd,L"Daste.NativeBackdropMode",reinterpret_cast<HANDLE>(INT_PTR(mode)));
  stage(hwnd,10);report(hwnd,S_OK);return true;
 }
};
}
extern "C" __declspec(dllexport) void* WINAPI DasteBackdropCreate(HWND hwnd,UINT32 rgb,int tint,int lum,int mode,BOOL dark) noexcept{
 try{stage(hwnd,2);const HRESULT hr=runtimeStatus();if(FAILED(hr)){report(hwnd,hr);return nullptr;}
  stage(hwnd,3);ensureQueue();auto scene=std::make_unique<Scene>(hwnd);
  if(!scene->start(rgb,tint,lum,mode,dark!=FALSE))return nullptr;return scene.release();}
 catch(const winrt::hresult_error& error){OutputDebugStringW(error.message().c_str());report(hwnd,error.code());return nullptr;}
 catch(...){report(hwnd,E_UNEXPECTED);return nullptr;}
}
extern "C" __declspec(dllexport) void* WINAPI DasteAcrylicCreate(HWND hwnd,UINT32 rgb,int tint,int lum) noexcept{
 return DasteBackdropCreate(hwnd,rgb,tint,lum,3,FALSE);
}
extern "C" __declspec(dllexport) BOOL WINAPI DasteBackdropUpdate(void* p,UINT32 rgb,int tint,int lum,BOOL dark) noexcept{
 if(!p)return FALSE;
 auto* scene=static_cast<Scene*>(p);
 try{scene->configure(dark!=FALSE);scene->parameters(rgb,tint,lum);report(scene->hwnd,S_OK);return TRUE;}
 catch(const winrt::hresult_error& error){report(scene->hwnd,error.code());return FALSE;}
 catch(...){report(scene->hwnd,E_UNEXPECTED);return FALSE;}
}
extern "C" __declspec(dllexport) BOOL WINAPI DasteAcrylicUpdate(void* p,UINT32 rgb,int tint,int lum) noexcept{
 if(!p)return FALSE;
 auto* scene=static_cast<Scene*>(p);
 try{scene->parameters(rgb,tint,lum);report(scene->hwnd,S_OK);return TRUE;}
 catch(const winrt::hresult_error& error){report(scene->hwnd,error.code());return FALSE;}
 catch(...){report(scene->hwnd,E_UNEXPECTED);return FALSE;}
}
extern "C" __declspec(dllexport) void WINAPI DasteAcrylicDestroy(void* p) noexcept{delete static_cast<Scene*>(p);}
