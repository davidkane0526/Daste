#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <algorithm>
#include <condition_variable>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include "DasteStore.h"
#include "Win32Clipboard.h"
namespace {
constexpr UINT WM_DASTE_CAPTURED=WM_APP+20;
constexpr UINT ID_HOTKEY=1,ID_SEARCH=101,ID_LIST=102;
const wchar_t* MainClass=L"Daste.Standalone.Main.1";
const wchar_t* CaptureClass=L"Daste.Standalone.Capture.1";
std::string wideToUtf8(std::wstring_view value){
 if(value.empty())return {};
 const int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0,nullptr,nullptr);
 if(n<=0)return {};
 std::string out(static_cast<std::size_t>(n),'\0');
 if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),out.data(),n,nullptr,nullptr))return {};
 return out;
}
std::wstring utf8ToWide(std::string_view value){
 if(value.empty())return {};
 const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0);
 if(n<=0)return L"[Unsupported text]";
 std::wstring out(static_cast<std::size_t>(n),L'\0');
 if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),out.data(),n))return L"[Unsupported text]";
 return out;
}
std::wstring databasePath(){
 PWSTR base=nullptr;
 if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,KF_FLAG_CREATE,nullptr,&base)))return {};
 std::wstring folder=base;CoTaskMemFree(base);folder+=L"\\Daste";
 const int status=SHCreateDirectoryExW(nullptr,folder.c_str(),nullptr);
 if(status!=ERROR_SUCCESS&&status!=ERROR_ALREADY_EXISTS&&status!=ERROR_FILE_EXISTS)return {};
 return folder+L"\\history-v1.db";
}
class App;
class ClipboardListener{
 App& app_;std::thread thread_;std::mutex mutex_;std::condition_variable readyCv_;
 HWND hwnd_=nullptr;bool ready_=false,started_=false;
 static LRESULT CALLBACK windowProc(HWND,UINT,WPARAM,LPARAM);
 void run();
public:
 explicit ClipboardListener(App& app):app_(app){}
 ~ClipboardListener(){stop();}
 bool start();void stop();
};
class App{
public:
 dk::standalone::DasteStore store;
 HWND hwnd=nullptr,search=nullptr,list=nullptr;
 HFONT font=nullptr;HBRUSH background=nullptr,fieldBrush=nullptr;
 HWND target=nullptr;std::unique_ptr<ClipboardListener> listener;bool hotkey=false;
 bool initialize(HWND window){
  hwnd=window;
  font=CreateFontW(-17,0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_DONTCARE,L"Microsoft YaHei UI");
  background=CreateSolidBrush(RGB(25,27,31));fieldBrush=CreateSolidBrush(RGB(39,42,48));
  HWND title=CreateWindowExW(0,L"STATIC",L"Daste",WS_CHILD|WS_VISIBLE,18,14,404,28,hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
  search=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,18,54,404,36,hwnd,reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_SEARCH)),GetModuleHandleW(nullptr),nullptr);
  list=CreateWindowExW(WS_EX_CLIENTEDGE,L"LISTBOX",L"",WS_CHILD|WS_VISIBLE|WS_VSCROLL|LBS_NOTIFY|LBS_HASSTRINGS|LBS_NOINTEGRALHEIGHT,18,102,404,460,hwnd,reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_LIST)),GetModuleHandleW(nullptr),nullptr);
  if(!title||!search||!list)return false;
  SendMessageW(title,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
  SendMessageW(search,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
  SendMessageW(list,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
  SetWindowSubclass(list,listProc,1,reinterpret_cast<DWORD_PTR>(this));
  SetWindowSubclass(search,editProc,2,reinterpret_cast<DWORD_PTR>(this));
  hotkey=RegisterHotKey(hwnd,ID_HOTKEY,MOD_CONTROL|MOD_SHIFT,'V')!=FALSE;
  listener=std::make_unique<ClipboardListener>(*this);
  if(!listener->start())return false;
  SetFocus(search);return true;
 }
 void shutdown(){
  if(listener){listener->stop();listener.reset();}
  if(hotkey){UnregisterHotKey(hwnd,ID_HOTKEY);hotkey=false;}
  if(font){DeleteObject(font);font=nullptr;}
  if(background){DeleteObject(background);background=nullptr;}
  if(fieldBrush){DeleteObject(fieldBrush);fieldBrush=nullptr;}
 }
 void refresh(){
  if(!list||!search)return;
  const int length=(std::max)(0,GetWindowTextLengthW(search));
  std::wstring q(static_cast<std::size_t>(length)+1,L'\0');
  if(length)GetWindowTextW(search,q.data(),length+1);
  q.resize(static_cast<std::size_t>(length));
  auto rows=store.list(wideToUtf8(q),150);
  SendMessageW(list,LB_RESETCONTENT,0,0);
  for(const auto& row:rows){
   std::wstring label;
   if(row.pinned)label+=L"[PIN] ";
   if(row.favorite)label+=L"[STAR] ";
   label+=utf8ToWide(row.preview);
   const auto index=SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
   if(index!=LB_ERR&&index!=LB_ERRSPACE)SendMessageW(list,LB_SETITEMDATA,index,static_cast<LPARAM>(row.id));
  }
  if(SendMessageW(list,LB_GETCOUNT,0,0)>0)SendMessageW(list,LB_SETCURSEL,0,0);
 }
 void show(){
  if(!IsWindowVisible(hwnd)){
   HWND foreground=GetForegroundWindow();
   if(foreground&&foreground!=hwnd){
    DWORD pid=0;GetWindowThreadProcessId(foreground,&pid);
    if(pid!=GetCurrentProcessId())target=foreground;
   }
  }
  refresh();
  POINT point{};GetCursorPos(&point);
  HMONITOR monitor=MonitorFromPoint(point,MONITOR_DEFAULTTONEAREST);
  MONITORINFO info{};info.cbSize=sizeof(info);GetMonitorInfoW(monitor,&info);
  const int width=460,height=620;
  int x=(std::min)(point.x,info.rcWork.right-width),y=(std::min)(point.y,info.rcWork.bottom-height);
  x=(std::max)(x,static_cast<int>(info.rcWork.left));y=(std::max)(y,static_cast<int>(info.rcWork.top));
  SetWindowPos(hwnd,HWND_TOPMOST,x,y,width,height,SWP_SHOWWINDOW);
  SetForegroundWindow(hwnd);SetFocus(search);
 }
 void hide(){ShowWindow(hwnd,SW_HIDE);}
 void pasteSelected(){
  const auto index=SendMessageW(list,LB_GETCURSEL,0,0);if(index==LB_ERR)return;
  const auto id=static_cast<std::int64_t>(SendMessageW(list,LB_GETITEMDATA,index,0));if(id<=0)return;
  auto payload=store.load(id);if(!payload)return;
  hide();
  if(!dk::standalone::Win32Clipboard::restore(hwnd,*payload))return;
  const DWORD sequence=GetClipboardSequenceNumber();
  HWND destination=target;if(!IsWindow(destination))return;
  HWND root=GetAncestor(destination,GA_ROOT);if(!root)root=destination;
  const DWORD targetThread=GetWindowThreadProcessId(root,nullptr),currentThread=GetCurrentThreadId();
  const bool attached=targetThread&&targetThread!=currentThread&&AttachThreadInput(currentThread,targetThread,TRUE);
  SetForegroundWindow(root);if(attached)SetFocus(destination);
  Sleep(40);
  const bool foreground=GetForegroundWindow()==root&&GetClipboardSequenceNumber()==sequence;
  if(attached)AttachThreadInput(currentThread,targetThread,FALSE);
  if(!foreground)return;
  INPUT input[4]{};
  input[0].type=INPUT_KEYBOARD;input[0].ki.wVk=VK_CONTROL;
  input[1].type=INPUT_KEYBOARD;input[1].ki.wVk='V';
  input[2].type=INPUT_KEYBOARD;input[2].ki.wVk='V';input[2].ki.dwFlags=KEYEVENTF_KEYUP;
  input[3].type=INPUT_KEYBOARD;input[3].ki.wVk=VK_CONTROL;input[3].ki.dwFlags=KEYEVENTF_KEYUP;
  if(SendInput(4,input,sizeof(INPUT))!=4){
   INPUT release{};release.type=INPUT_KEYBOARD;release.ki.wVk=VK_CONTROL;release.ki.dwFlags=KEYEVENTF_KEYUP;SendInput(1,&release,sizeof(INPUT));
  }
 }
 static LRESULT CALLBACK listProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
  auto* self=reinterpret_cast<App*>(data);
  if(self&&m==WM_KEYDOWN){if(w==VK_RETURN){self->pasteSelected();return 0;}if(w==VK_ESCAPE){self->hide();return 0;}}
  return DefSubclassProc(h,m,w,l);
 }
 static LRESULT CALLBACK editProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
  auto* self=reinterpret_cast<App*>(data);
  if(self&&m==WM_KEYDOWN){if(w==VK_ESCAPE){self->hide();return 0;}if(w==VK_DOWN){SetFocus(self->list);return 0;}}
  return DefSubclassProc(h,m,w,l);
 }
 static LRESULT CALLBACK windowProc(HWND h,UINT m,WPARAM w,LPARAM l){
  App* self=reinterpret_cast<App*>(GetWindowLongPtrW(h,GWLP_USERDATA));
  if(m==WM_NCCREATE){
   auto* cs=reinterpret_cast<CREATESTRUCTW*>(l);self=static_cast<App*>(cs->lpCreateParams);
   SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));self->hwnd=h;
  }
  if(!self)return DefWindowProcW(h,m,w,l);
  switch(m){
  case WM_CREATE:if(!self->initialize(h)){self->shutdown();return -1;}return 0;
  case WM_SIZE:{
   const int width=LOWORD(l),height=HIWORD(l);
   if(self->search)MoveWindow(self->search,18,54,width-36,36,TRUE);
   if(self->list)MoveWindow(self->list,18,102,width-36,height-120,TRUE);
   return 0;
  }
  case WM_HOTKEY:if(w==ID_HOTKEY){if(IsWindowVisible(h))self->hide();else self->show();}return 0;
  case WM_COMMAND:
   if(LOWORD(w)==ID_SEARCH&&HIWORD(w)==EN_CHANGE)self->refresh();
   if(LOWORD(w)==ID_LIST&&HIWORD(w)==LBN_DBLCLK)self->pasteSelected();
   return 0;
  case WM_DASTE_CAPTURED:if(IsWindowVisible(h))self->refresh();return 0;
  case WM_CTLCOLORSTATIC:case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:{
   HDC dc=reinterpret_cast<HDC>(w);SetTextColor(dc,RGB(238,240,244));SetBkColor(dc,RGB(39,42,48));
   return reinterpret_cast<LRESULT>(self->fieldBrush);
  }
  case WM_ERASEBKGND:{RECT r{};GetClientRect(h,&r);FillRect(reinterpret_cast<HDC>(w),&r,self->background);return 1;}
  case WM_CLOSE:DestroyWindow(h);return 0;
  case WM_DESTROY:self->shutdown();PostQuitMessage(0);return 0;
  }
  return DefWindowProcW(h,m,w,l);
 }
};
LRESULT CALLBACK ClipboardListener::windowProc(HWND hwnd,UINT message,WPARAM w,LPARAM l){
 auto* self=reinterpret_cast<ClipboardListener*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
 if(message==WM_NCCREATE){
  auto* cs=reinterpret_cast<CREATESTRUCTW*>(l);self=static_cast<ClipboardListener*>(cs->lpCreateParams);
  SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
 }
 if(!self)return DefWindowProcW(hwnd,message,w,l);
 if(message==WM_CREATE){AddClipboardFormatListener(hwnd);return 0;}
 if(message==WM_CLIPBOARDUPDATE){
  dk::ClipboardPayload payload;std::string source;
  if(dk::standalone::Win32Clipboard::capture(hwnd,payload,source))
   if(self->app_.store.save(payload,source))PostMessageW(self->app_.hwnd,WM_DASTE_CAPTURED,0,0);
  return 0;
 }
 if(message==WM_CLOSE){DestroyWindow(hwnd);return 0;}
 if(message==WM_DESTROY){RemoveClipboardFormatListener(hwnd);PostQuitMessage(0);return 0;}
 return DefWindowProcW(hwnd,message,w,l);
}
void ClipboardListener::run(){
 WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=windowProc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=CaptureClass;
 RegisterClassExW(&wc);
 MSG queued{};PeekMessageW(&queued,nullptr,WM_USER,WM_USER,PM_NOREMOVE);
 HWND window=CreateWindowExW(0,CaptureClass,L"",0,0,0,0,0,nullptr,nullptr,wc.hInstance,this);
 {std::lock_guard<std::mutex> lock(mutex_);hwnd_=window;ready_=true;}
 readyCv_.notify_all();if(!window)return;
 MSG message;while(GetMessageW(&message,nullptr,0,0)>0){TranslateMessage(&message);DispatchMessageW(&message);}
}
bool ClipboardListener::start(){
 if(started_)return hwnd_!=nullptr;
 started_=true;thread_=std::thread([this]{run();});
 std::unique_lock<std::mutex> lock(mutex_);readyCv_.wait(lock,[&]{return ready_;});return hwnd_!=nullptr;
}
void ClipboardListener::stop(){
 if(!started_)return;HWND window=nullptr;
 {std::lock_guard<std::mutex> lock(mutex_);window=hwnd_;}
 if(window)PostMessageW(window,WM_CLOSE,0,0);
 if(thread_.joinable())thread_.join();started_=false;hwnd_=nullptr;
}
std::wstring getDatabasePath(){
 PWSTR base=nullptr;if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,KF_FLAG_CREATE,nullptr,&base)))return {};
 std::wstring folder=base;CoTaskMemFree(base);folder+=L"\\Daste";
 const int status=SHCreateDirectoryExW(nullptr,folder.c_str(),nullptr);
 if(status!=ERROR_SUCCESS&&status!=ERROR_ALREADY_EXISTS&&status!=ERROR_FILE_EXISTS)return {};
 return folder+L"\\history-v1.db";
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR,int){
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
 HANDLE mutex=CreateMutexW(nullptr,TRUE,L"Local\\Daste.Standalone.Instance");
 if(!mutex||GetLastError()==ERROR_ALREADY_EXISTS){if(mutex)CloseHandle(mutex);return 0;}
 INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_STANDARD_CLASSES};InitCommonControlsEx(&controls);
 App app;app.target=GetForegroundWindow();const auto dbPath=getDatabasePath();
 if(dbPath.empty()||!app.store.open(wideToUtf8(dbPath))){
  MessageBoxW(nullptr,L"Daste could not open its own history database.",L"Daste",MB_ICONERROR|MB_OK);CloseHandle(mutex);return 1;
 }
 WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.lpfnWndProc=App::windowProc;wc.hInstance=instance;
 wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=nullptr;wc.lpszClassName=MainClass;
 if(!RegisterClassExW(&wc)){CloseHandle(mutex);return 1;}
 HWND hwnd=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,MainClass,L"Daste",WS_POPUP|WS_BORDER,
  CW_USEDEFAULT,CW_USEDEFAULT,460,620,nullptr,nullptr,instance,&app);
 if(!hwnd){CloseHandle(mutex);return 1;}
 ShowWindow(hwnd,SW_SHOW);SetForegroundWindow(hwnd);SetFocus(app.search);app.refresh();
 MSG message;while(GetMessageW(&message,nullptr,0,0)>0){TranslateMessage(&message);DispatchMessageW(&message);}
 app.store.close();CloseHandle(mutex);return static_cast<int>(message.wParam);
}
