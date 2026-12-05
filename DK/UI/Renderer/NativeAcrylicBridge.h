#pragma once
#include <windows.h>
#include <appmodel.h>
#include <roapi.h>
#pragma comment(lib,"runtimeobject.lib")
#include <string>
namespace dk {
class NativeAcrylicBridge {
 using Create=void*(WINAPI*)(HWND,UINT32,int,int);
 using Update=BOOL(WINAPI*)(void*,UINT32,int,int);
 using Destroy=void(WINAPI*)(void*);
 using BackdropCreate=void*(WINAPI*)(HWND,UINT32,int,int,int,BOOL);
 using BackdropUpdate=BOOL(WINAPI*)(void*,UINT32,int,int,BOOL);
 struct Api{HMODULE module=nullptr;Create create=nullptr;Update update=nullptr;Destroy destroy=nullptr;BackdropCreate backdropCreate=nullptr;BackdropUpdate backdropUpdate=nullptr;HANDLE context=INVALID_HANDLE_VALUE;bool privateRuntime=false;DWORD error=0;HRESULT bootstrapError=S_OK;};
 // The SDK embeds its generated WinRT class manifest in the bridge DLL.
 // Calling an export from the legacy executable does not automatically activate
 // that DLL's context. Keep its context active across every bridge operation.
 struct Activation {
  ULONG_PTR cookie=0;bool active=false;bool ok=true;DWORD error=0;
  explicit Activation(const Api& a){
   if(!a.privateRuntime)return;
   if(a.context==INVALID_HANDLE_VALUE){ok=false;error=a.error;return;}
   active=ActivateActCtx(a.context,&cookie)!=FALSE;ok=active;
   if(!active)error=GetLastError();
  }
  ~Activation(){if(active)DeactivateActCtx(0,cookie);}
  Activation(const Activation&)=delete;
  Activation& operator=(const Activation&)=delete;
 };
 static void fail(HWND hwnd,DWORD error){
  SetPropW(hwnd,L"Daste.AcrylicError",reinterpret_cast<HANDLE>(UINT_PTR(static_cast<UINT>(HRESULT_FROM_WIN32(error?error:ERROR_MOD_NOT_FOUND)))));
 }
 // MFC initializes COM for OLE, but WinRT needs an initialized apartment as
 // well. Hold a balanced STA WinRT initialization for the UI thread's lifetime.
 struct Apartment {
  HRESULT hr=RoInitialize(RO_INIT_SINGLETHREADED);
  ~Apartment(){if(SUCCEEDED(hr))RoUninitialize();}
 };
 static HRESULT ensureApartment(){static thread_local Apartment apartment;return apartment.hr;}
 static HRESULT ensureSharedFramework(const std::wstring& directory){
  static bool initialized=false;
  if(initialized)return S_OK;
  const auto bootstrap=directory+L"Microsoft.WindowsAppRuntime.Bootstrap.dll";
  HMODULE module=LoadLibraryExW(bootstrap.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
  if(!module)return HRESULT_FROM_WIN32(GetLastError());
  using Initialize=HRESULT(WINAPI*)(UINT32,PCWSTR,PACKAGE_VERSION,UINT32);
  auto initialize=reinterpret_cast<Initialize>(GetProcAddress(module,"MddBootstrapInitialize2"));
  if(!initialize){FreeLibrary(module);return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);}
  PACKAGE_VERSION minimum{};
  const HRESULT hr=initialize(0x00010008,L"",minimum,0);
  if(FAILED(hr)){FreeLibrary(module);return hr;}
  // The SDK framework dependency must remain in the package graph for the
  // lifetime of the process and all WinRT objects.
  initialized=true;return S_OK;
 }
 static const Api& api(){
  static Api result{};
  if(result.module)return result;
  result=[]{
   Api a;wchar_t path[32768]{};DWORD n=GetModuleFileNameW(nullptr,path,32768);
   if(!n||n>=32768)return a;
   std::wstring full(path,n);auto slash=full.find_last_of(L"\\/");
   if(slash==std::wstring::npos)return a;
   full.resize(slash+1);
   const auto privateDir=full+L"AcrylicRuntime";
   const auto privateDll=privateDir+L"\\DasteAcrylicBridge.dll";
   const auto privateRuntime=privateDir+L"\\Microsoft.WindowsAppRuntime.dll";
   if(GetFileAttributesW(privateDll.c_str())!=INVALID_FILE_ATTRIBUTES&&GetFileAttributesW(privateRuntime.c_str())!=INVALID_FILE_ATTRIBUTES){
    SetEnvironmentVariableW(L"MICROSOFT_WINDOWSAPPRUNTIME_BASE_DIRECTORY",privateDir.c_str());
    a.privateRuntime=true;
    // WindowsAppSDK #4403: SetDefaultDllDirectories conflicts with the
    // runtime's reg-free WinRT loader, which uses LOAD_WITH_ALTERED_SEARCH_PATH
    // with a relative filename. This produces ERROR_INVALID_PARAMETER (87).
    // Keep that process policy untouched. SetDllDirectory with an absolute
    // application-owned path removes the current directory from the standard
    // search order and lets the SDK's delayed class-server loads find its files.
    // Retain the explicit secure flags for our own bridge load; AddDllDirectory
    // supplies this path to those flagged loads without changing defaults.
    static DLL_DIRECTORY_COOKIE sdkDirectory=nullptr;
    if(!sdkDirectory){
     if(!SetDllDirectoryW(privateDir.c_str())){a.error=GetLastError();return a;}
     sdkDirectory=AddDllDirectory(privateDir.c_str());
     if(!sdkDirectory){a.error=GetLastError();return a;}
    }
    ACTCTXW ctx{};ctx.cbSize=sizeof(ctx);ctx.dwFlags=ACTCTX_FLAG_RESOURCE_NAME_VALID|ACTCTX_FLAG_ASSEMBLY_DIRECTORY_VALID;
    ctx.lpSource=privateDll.c_str();ctx.lpAssemblyDirectory=privateDir.c_str();
    ctx.lpResourceName=MAKEINTRESOURCEW(2);
    a.context=CreateActCtxW(&ctx);
    if(a.context==INVALID_HANDLE_VALUE){
     ctx.lpResourceName=MAKEINTRESOURCEW(1);a.context=CreateActCtxW(&ctx);
    }
    if(a.context==INVALID_HANDLE_VALUE){a.error=GetLastError();return a;}
    Activation activation(a);
    if(!activation.ok){a.error=activation.error;ReleaseActCtx(a.context);a.context=INVALID_HANDLE_VALUE;return a;}
    a.module=LoadLibraryExW(privateDll.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if(!a.module){a.error=GetLastError();}
    // Do not mix private and shared SDK DLLs in the same process.
   }
   if(!a.privateRuntime&&!a.module){
    a.bootstrapError=ensureSharedFramework(full);
    if(FAILED(a.bootstrapError))return a;
    full+=L"DasteAcrylicBridge.dll";
    a.module=LoadLibraryExW(full.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
   }
   if(!a.module){if(!a.error)a.error=GetLastError();if(a.context!=INVALID_HANDLE_VALUE){ReleaseActCtx(a.context);a.context=INVALID_HANDLE_VALUE;}return a;}
   a.create=reinterpret_cast<Create>(GetProcAddress(a.module,"DasteAcrylicCreate"));
   a.update=reinterpret_cast<Update>(GetProcAddress(a.module,"DasteAcrylicUpdate"));
   a.destroy=reinterpret_cast<Destroy>(GetProcAddress(a.module,"DasteAcrylicDestroy"));
   a.backdropCreate=reinterpret_cast<BackdropCreate>(GetProcAddress(a.module,"DasteBackdropCreate"));
   a.backdropUpdate=reinterpret_cast<BackdropUpdate>(GetProcAddress(a.module,"DasteBackdropUpdate"));
   if(!a.create||!a.update||!a.destroy){FreeLibrary(a.module);if(a.context!=INVALID_HANDLE_VALUE)ReleaseActCtx(a.context);a=Api{};a.error=ERROR_PROC_NOT_FOUND;return a;}
   return a;
  }();return result;
 }
 void* scene_=nullptr;int mode_=0;bool dark_=false;
public:
 NativeAcrylicBridge()=default;
 NativeAcrylicBridge(const NativeAcrylicBridge&)=delete;
 NativeAcrylicBridge& operator=(const NativeAcrylicBridge&)=delete;
 ~NativeAcrylicBridge(){reset();}
 bool active()const{return scene_!=nullptr;}
 int mode()const{return active()?mode_:0;}
 void reset(){if(scene_){const auto& a=api();Activation activation(a);a.destroy(scene_);scene_=nullptr;}mode_=0;}
 bool start(HWND hwnd,UINT32 rgb,int tint,int lum,int mode=3,bool dark=false){
  reset();
  const HRESULT apartment=ensureApartment();
  if(FAILED(apartment)){
   SetPropW(hwnd,L"Daste.AcrylicStage",reinterpret_cast<HANDLE>(INT_PTR(12)));
   SetPropW(hwnd,L"Daste.AcrylicError",reinterpret_cast<HANDLE>(UINT_PTR(static_cast<UINT>(apartment))));
   return false;
  }
  const auto& a=api();
  SetPropW(hwnd,L"Daste.AcrylicRuntimePath",reinterpret_cast<HANDLE>(INT_PTR(a.privateRuntime?2:1)));
  SetPropW(hwnd,L"Daste.AcrylicStage",reinterpret_cast<HANDLE>(INT_PTR(1)));
  if(FAILED(a.bootstrapError)){
   SetPropW(hwnd,L"Daste.AcrylicStage",reinterpret_cast<HANDLE>(INT_PTR(2)));
   SetPropW(hwnd,L"Daste.AcrylicError",reinterpret_cast<HANDLE>(UINT_PTR(static_cast<UINT>(a.bootstrapError))));
   return false;
  }
  if(!a.create){fail(hwnd,a.error);return false;}
  Activation activation(a);
  if(!activation.ok){fail(hwnd,activation.error);return false;}
  if(a.backdropCreate&&a.backdropUpdate)scene_=a.backdropCreate(hwnd,rgb,tint,lum,mode,dark?TRUE:FALSE);
  else if(mode==3)scene_=a.create(hwnd,rgb,tint,lum);
  if(active()){mode_=mode;dark_=dark;}
  return active();
 }
 bool update(UINT32 rgb,int tint,int lum,bool dark){
  if(!active())return false;const auto& a=api();Activation activation(a);if(!activation.ok)return false;
  const bool ok=a.backdropUpdate?a.backdropUpdate(scene_,rgb,tint,lum,dark?TRUE:FALSE)!=FALSE:a.update(scene_,rgb,tint,lum)!=FALSE;
  if(ok)dark_=dark;return ok;
 }
 bool update(UINT32 rgb,int tint,int lum){return update(rgb,tint,lum,dark_);}
};
}
