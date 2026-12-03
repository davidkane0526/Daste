#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#include <DispatcherQueue.h>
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
bool runtimeAvailable(){
#ifdef DASTE_SELF_CONTAINED
 // The SDK reg-free initializer loads the private framework before activation.
 return true;
#else
 // Explicit initialization; absence of the optional runtime is nonfatal.
 static const bool available=[]{
  PACKAGE_VERSION minimum{};
  return SUCCEEDED(MddBootstrapInitialize2(0x00010008,L"",minimum,MddBootstrapInitializeOptions_None));
 }();return available;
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
 explicit Scene(HWND h):hwnd(h){}
 ~Scene(){
  try{if(controller)controller.Close();}catch(...){}
  controller=nullptr;
  try{if(target)target.Root(nullptr);}catch(...){}
  target=nullptr;compositor=nullptr;
  BOOL no=FALSE;if(IsWindow(hwnd))DwmSetWindowAttribute(hwnd,17,&no,sizeof(no));
 }
 void parameters(UINT32 rgb,int tint,int lum){
  const winrt::Windows::UI::Color c{255,static_cast<BYTE>(rgb>>16),static_cast<BYTE>(rgb>>8),static_cast<BYTE>(rgb)};
  controller.TintColor(c);controller.FallbackColor(c);
  controller.TintOpacity(float(std::clamp(tint,0,100))/100.f);
  controller.LuminosityOpacity(float(std::clamp(lum,0,100))/100.f);
 }
 bool start(UINT32 rgb,int tint,int lum){
  if(!back::DesktopAcrylicController::IsSupported())return false;
  BOOL yes=TRUE;winrt::check_hresult(DwmSetWindowAttribute(hwnd,17,&yes,sizeof(yes)));
  compositor=comp::Compositor();
  // Reserve bottom target for backdrop; retain existing top D2D target.
  winrt::check_hresult(compositor.as<abi::ICompositorDesktopInterop>()->CreateDesktopWindowTarget(
   hwnd,FALSE,reinterpret_cast<abi::IDesktopWindowTarget**>(winrt::put_abi(target))));
  target.Root(compositor.CreateContainerVisual());
  controller=back::DesktopAcrylicController();
  if(!controller.SetTarget(winrt::Microsoft::UI::WindowId{reinterpret_cast<UINT64>(hwnd)},target))return false;
  parameters(rgb,tint,lum);return true;
 }
};
}
extern "C" __declspec(dllexport) void* WINAPI DasteAcrylicCreate(HWND hwnd,UINT32 rgb,int tint,int lum) noexcept{
 try{if(!runtimeAvailable())return nullptr;ensureQueue();auto scene=std::make_unique<Scene>(hwnd);
  if(!scene->start(rgb,tint,lum))return nullptr;return scene.release();}catch(...){return nullptr;}
}
extern "C" __declspec(dllexport) BOOL WINAPI DasteAcrylicUpdate(void* p,UINT32 rgb,int tint,int lum) noexcept{
 try{if(!p)return FALSE;static_cast<Scene*>(p)->parameters(rgb,tint,lum);return TRUE;}catch(...){return FALSE;}
}
extern "C" __declspec(dllexport) void WINAPI DasteAcrylicDestroy(void* p) noexcept{delete static_cast<Scene*>(p);}
