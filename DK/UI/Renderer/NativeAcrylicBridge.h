#pragma once
#include <windows.h>
#include <string>
namespace dk {
class NativeAcrylicBridge {
 using Create=void*(WINAPI*)(HWND,UINT32,int,int);
 using Update=BOOL(WINAPI*)(void*,UINT32,int,int);
 using Destroy=void(WINAPI*)(void*);
 struct Api{HMODULE module=nullptr;Create create=nullptr;Update update=nullptr;Destroy destroy=nullptr;};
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
    a.module=LoadLibraryExW(privateDll.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
   }
   if(!a.module){
    full+=L"DasteAcrylicBridge.dll";
    a.module=LoadLibraryExW(full.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
   }
   if(!a.module)return a;
   a.create=reinterpret_cast<Create>(GetProcAddress(a.module,"DasteAcrylicCreate"));
   a.update=reinterpret_cast<Update>(GetProcAddress(a.module,"DasteAcrylicUpdate"));
   a.destroy=reinterpret_cast<Destroy>(GetProcAddress(a.module,"DasteAcrylicDestroy"));
   if(!a.create||!a.update||!a.destroy){FreeLibrary(a.module);return Api{};}
   return a;
  }();return result;
 }
 void* scene_=nullptr;
public:
 NativeAcrylicBridge()=default;
 NativeAcrylicBridge(const NativeAcrylicBridge&)=delete;
 NativeAcrylicBridge& operator=(const NativeAcrylicBridge&)=delete;
 ~NativeAcrylicBridge(){reset();}
 bool active()const{return scene_!=nullptr;}
 void reset(){if(scene_){api().destroy(scene_);scene_=nullptr;}}
 bool start(HWND hwnd,UINT32 rgb,int tint,int lum){reset();const auto& a=api();if(a.create)scene_=a.create(hwnd,rgb,tint,lum);else SetPropW(hwnd,L"Daste.AcrylicError",reinterpret_cast<HANDLE>(UINT_PTR(static_cast<UINT>(HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND)))));return active();}
 bool update(UINT32 rgb,int tint,int lum){return active()&&api().update(scene_,rgb,tint,lum);}
};
}
