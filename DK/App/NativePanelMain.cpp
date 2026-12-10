// Native candidate uses the SAME card panel, not UiProbe/sample data.
#include <winsock2.h>
#include <windows.h>
#include <sqlite3.h>
#include <shellapi.h>
#include <commdlg.h>
#include "Win32NativeAppHost.h"
#include "../Adapters/Win32NativeStartupChoice.h"
#include "PanelHostServices.h"
#include "EmbeddedHistory.h"
namespace {
class NativePanelFrontend final:public dk::app::INativeApplicationUi,public dk::panel::IPanelHostServices{
 dk::IApplicationBackend* backend_=nullptr;
 HWND owner_=nullptr,lastRoot_=nullptr,lastFocus_=nullptr;
 DWORD lastPid_=0,lastTid_=0;
 HWINEVENTHOOK foreground_=nullptr;
 inline static NativePanelFrontend* instance_=nullptr;
 static bool external(HWND hwnd)noexcept{
  DWORD pid=0;if(!hwnd||!IsWindow(hwnd)||!GetWindowThreadProcessId(hwnd,&pid)||pid==GetCurrentProcessId())return false;
  wchar_t name[128]{};GetClassNameW(hwnd,name,128);
  return _wcsicmp(name,L"Shell_TrayWnd")&&_wcsicmp(name,L"Shell_SecondaryTrayWnd")&&_wcsicmp(name,L"Progman")&&_wcsicmp(name,L"WorkerW");
 }
 void remember(HWND root)noexcept{
  if(!external(root))return;
  DWORD pid=0;const DWORD tid=GetWindowThreadProcessId(root,&pid);
  GUITHREADINFO info{sizeof(info)};
  HWND focus=tid&&GetGUIThreadInfo(tid,&info)?info.hwndFocus:nullptr;
  if(!focus||GetAncestor(focus,GA_ROOT)!=root)focus=root;
  lastRoot_=root;lastFocus_=focus;lastPid_=pid;lastTid_=tid;
 }
 static void CALLBACK foregroundEvent(HWINEVENTHOOK,DWORD,HWND hwnd,LONG,LONG,DWORD,DWORD)noexcept{if(instance_)instance_->remember(hwnd);}
 static LRESULT CALLBACK ownerProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
  if(msg==WM_CLOSE){PostQuitMessage(0);return 0;}
  return DefWindowProcW(hwnd,msg,wp,lp);
 }
public:
 bool open(dk::IApplicationBackend& backend)override{
  if(backend_||instance_)return false;
  backend_=&backend;
  if(!dk::panel::bindHost(*this)){backend_=nullptr;return false;}
  WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.lpfnWndProc=ownerProc;cls.lpszClassName=L"Daste.NativePanel.Owner.1";
  if(!RegisterClassW(&cls)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
  owner_=CreateWindowExW(WS_EX_TOOLWINDOW,cls.lpszClassName,L"Daste native host",WS_OVERLAPPED,0,0,1,1,nullptr,nullptr,cls.hInstance,nullptr);
  if(!owner_)return false;
  remember(GetForegroundWindow());instance_=this;
  foreground_=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,foregroundEvent,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
  return true;
 }
 void activate(bool menu)noexcept override{
  if(!owner_||!backend_)return;
  try{
   if(!menu){dk_native::show(owner_);return;}
   HMENU popup=CreatePopupMenu();if(!popup)return;
   const bool chinese=backend_->settings().integer(u"DasteLanguage",1)==1;
   AppendMenuW(popup,MF_STRING,1,chinese?L"打开 Daste":L"Open Daste");
   AppendMenuW(popup,MF_STRING,2,chinese?L"设置":L"Settings");
   AppendMenuW(popup,MF_SEPARATOR,0,nullptr);
   AppendMenuW(popup,MF_STRING,3,chinese?L"退出原生核心":L"Exit native core");
   POINT pt{};GetCursorPos(&pt);SetForegroundWindow(owner_);
   auto cmd=TrackPopupMenu(popup,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,owner_,nullptr);
   DestroyMenu(popup);PostMessageW(owner_,WM_NULL,0,0);
   if(cmd==1)dk_native::show(owner_,false);else if(cmd==2)dk_native::showSettings(owner_);else if(cmd==3)PostQuitMessage(0);
  }catch(...){MessageBoxW(owner_,L"Native panel operation failed.",L"Daste",MB_OK|MB_ICONWARNING);}
 }
 void close()noexcept override{
  if(foreground_){UnhookWinEvent(foreground_);foreground_=nullptr;}if(instance_==this)instance_=nullptr;
  if(backend_){try{dk_native::shutdownSyncService();dk_native::close();}catch(...){}dk::panel::unbindHost(*this);}
  if(owner_){DestroyWindow(owner_);owner_=nullptr;}backend_=nullptr;lastRoot_=lastFocus_=nullptr;
 }
 dk::IApplicationBackend& backend()noexcept override{return *backend_;}
 dk::app::ILegacyPanelOptions* legacy()noexcept override{return nullptr;}
 void resolvePasteTarget(HWND& root,HWND& child,DWORD)noexcept override{
  if(external(root)){remember(root);if(!child||GetAncestor(child,GA_ROOT)!=root)child=lastFocus_;return;}
  DWORD pid=0;
  if(external(lastRoot_)&&GetWindowThreadProcessId(lastRoot_,&pid)==lastTid_&&pid==lastPid_&&IsWindow(lastFocus_)&&GetAncestor(lastFocus_,GA_ROOT)==lastRoot_){root=lastRoot_;child=lastFocus_;}
  else root=child=nullptr;
 }
 void notifyHistoryDeleted(std::int64_t)noexcept override{}
 void requestLegacyEdit(HWND,std::int64_t)noexcept override{}
 void openLegacySettings(HWND)noexcept override{}
 void reopenDatabase(HWND)noexcept override{}
 bool darkSystem()noexcept override{
  DWORD value=1,bytes=sizeof(value);return RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&value,&bytes)==ERROR_SUCCESS&&value==0;
 }
 HICON windowIcon()noexcept override{return LoadIconW(nullptr,IDI_APPLICATION);}
 HICON ownedBrandIcon()noexcept override{return CopyIcon(windowIcon());}
 void discardException()noexcept override{}
 void stopHotkeys()noexcept override{} // Win32NativeAppHost owns shell shutdown.
 bool hotkeyBound()noexcept override{try{return backend_->shortcuts().binding({}).report.bound();}catch(...){return false;}}
 bool hotkeyRegistered()noexcept override{try{return backend_->shortcuts().binding({}).report.state==dk::ShortcutState::registered;}catch(...){return false;}}
 DWORD hotkeyError()noexcept override{try{return backend_->shortcuts().binding({}).report.nativeError;}catch(...){return 0;}}
};
std::wstring chooseSource(){
 std::wstring path(32768,L'\0');OPENFILENAMEW ofn{};ofn.lStructSize=sizeof(ofn);ofn.lpstrFile=path.data();ofn.nMaxFile=static_cast<DWORD>(path.size());
 ofn.lpstrFilter=L"Daste history (*.db)\0*.db\0All files\0*.*\0";ofn.lpstrTitle=L"Select the original Daste database with its prepared native archive";ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
 if(!GetOpenFileNameW(&ofn))return {};path.resize(wcslen(path.c_str()));return path;
}
int warning(const wchar_t* text){MessageBoxW(nullptr,text,L"Daste native candidate",MB_OK|MB_ICONWARNING);return 1;}
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int){
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
 try{
  int argc=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);if(!argv)return 1;
  struct Guard{LPWSTR* argv;~Guard(){LocalFree(argv);}} args{argv};
  if(argc==2&&std::wstring_view(argv[1])==L"--forget"){
   // Remove the discovery pointer first; no silent native auto-start remains.
   const auto saved=dk::win32::loadReviewLaunch();
   if(!dk::win32::clearReviewLaunch())return warning(L"Could not clear native startup selection.");
   if(saved){
    try{dk::sync::win::HistoryFile source(saved->source),candidate(saved->source+L".native-trial.db");if(source&&candidate&&source.identity()!=candidate.identity()){
     dk::NativeTrialJournal journal(candidate.path(),source.identity());
     dk::NativeSettingsStore settings(candidate.path());dk::app::NativeStartupSelection(settings).clearReview();
    }}catch(...){}
   }
   MessageBoxW(nullptr,L"Native startup selection cleared. History is retained.",L"Daste",MB_OK);return 0;
  }
  if(dk::win32::nativeHostPresent()||dk::win32::otherClipboardHostRunning())return warning(L"Close other Daste and Ditto instances before starting the native candidate.");
  dk::win32::NativeReviewLaunch launch;bool restored=false;
  if(argc==1){if(auto saved=dk::win32::loadReviewLaunch()){launch=*saved;restored=true;}}
  if(!restored){
   launch.allowed=L"notepad.exe;explorer.exe";
   for(int i=1;i<argc;++i){
    std::wstring_view arg(argv[i]);
    if(arg==L"--source"&&i+1<argc)launch.source=argv[++i];
    else if(arg==L"--allow"&&i+1<argc)launch.allowed=argv[++i];
    else if(arg==L"--images")launch.images=true;
    else return warning(L"Usage: DasteNativeCandidate [--source <Daste.db>] [--allow <exe;exe>] [--images] or --forget.");
   }
   if(launch.source.empty())launch.source=chooseSource();
   if(launch.source.empty())return 0;
  }
  if(!dk::win32::validReviewLaunch(launch))return warning(L"Invalid native profile or capture allowlist.");
  dk::sync::AutoCapturePolicy raw{launch.allowed,{},launch.images};if(!dk::sync::autoPolicyValid(raw))return warning(L"Invalid capture allowlist.");
  const auto policy=dk::sync::windowsCapturePolicy(raw);
  bool remember=false;
  if(!restored){
   const auto message=std::wstring(L"Start the independent native review using a prepared archive?\nOriginal history is preserved; unsupported formats may not paste. Legacy capture and legacy sync will not run.\n\nSource: ")+launch.source+L"\nNative archive: "+launch.source+L".native-trial.db\n\nAllowed applications: "+launch.allowed+(launch.images?L"\nImages enabled":L"\nText only")+L"\n\nYes: run and remember this exact native profile for future launches.\nNo: run once.\nCancel: do not start.";
   int answer=MessageBoxW(nullptr,message.c_str(),L"Daste native candidate",MB_YESNOCANCEL|MB_DEFBUTTON3|MB_ICONWARNING);
   if(answer==IDCANCEL)return 0;if(answer!=IDYES&&answer!=IDNO)return 1;remember=answer==IDYES;
  }
  // Permanent acceptance remains separate: this is a scoped prepared-archive
  // review, never a claim of unsupported-format or physical-device parity.
  dk::BackendTrialGates gates{true,true,true,true,true,true,false};
  NativePanelFrontend ui;
  dk::app::Win32NativeAppHost host(launch.source,launch.source+L".native-trial.db",ui,ui.windowIcon(),policy);
  if(!host.startReview(gates,true,!restored))return warning(L"Native startup denied. Check the prepared archive, source identity, saved policy and other running clipboard hosts. No legacy fallback was started.");
  if(remember&&(!host.rememberReview(gates,true)||!dk::win32::saveReviewLaunch(launch))){host.forgetReview();warning(L"Native profile could not be remembered. This run is not a persisted startup selection.");}
  ui.activate(false);
  const auto result=host.run();
  if(result)warning(L"Native host stopped safely after capture failure or a competing clipboard host was detected.");
  return result;
 }catch(...){return warning(L"Native startup failed; original history was not switched or deleted.");}
}
