#include "../UI/Renderer/D2DRenderer.h"
#include "../UI/Layout/CardLayout.h"
#include <windowsx.h>
#include "../Adapters/DittoHistoryRepository.h"
#include "../Services/LatestQuery.h"
#include <shellapi.h>
#include <string>
#include <vector>
#include <memory>
#include <stdexcept>
#include <iterator>
namespace {
dk::D2DRenderer renderer;
dk::CardLayout layout;
struct ViewRow { std::int64_t id; std::wstring summary; };
struct ViewPage { std::vector<ViewRow> rows; bool more=false; };
struct Request { std::string query; std::int64_t before=0; };
using Worker=dk::LatestQuery<Request,ViewPage>;
std::unique_ptr<Worker> worker;
ViewPage page;
std::string query;
std::vector<std::int64_t> cursors{0};
bool loading=false;
std::uint64_t activeGeneration=0;
std::string path;
std::wstring status=L"Loading...";
HWND searchBox=nullptr;
constexpr UINT queryDone=WM_APP+1;
constexpr int searchId=100;
std::string utf8(std::wstring_view s) {
 if(s.empty()) return {};
 int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0,nullptr,nullptr);
 if(n<=0) throw std::runtime_error("Invalid UTF-16");
 std::string out(n,'\0');
 if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),out.data(),n,nullptr,nullptr)) throw std::runtime_error("Conversion failed");
 return out;
}
std::wstring wide(std::string_view s) {
 if(s.empty()) return {};
 int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0);
 if(n<=0) return L"[Invalid UTF-8 summary]";
 std::wstring out(n,L'\0');
 if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),out.data(),n)) return L"[Invalid UTF-8 summary]";
 return out;
}
void requestPage(HWND hwnd) {
 if(!worker) return;
 loading=true;
 page={}; layout.count=layout.first=layout.selected=0; status=L"Searching...";
 try { activeGeneration=worker->submit(Request{query,cursors.back()}); }
 catch(...) { activeGeneration=0; loading=false; status=L"Cannot submit query"; }
 InvalidateRect(hwnd,nullptr,FALSE);
}
void submit(HWND hwnd) {
 if(!worker || !searchBox) return;
 try {
   wchar_t buffer[1025]{};
   GetWindowTextW(searchBox,buffer,static_cast<int>(std::size(buffer)));
   query=utf8(buffer); cursors.assign(1,0); requestPage(hwnd);
 } catch(...) {
   activeGeneration=0; loading=false; page={}; layout.count=0; status=L"Invalid search";
   InvalidateRect(hwnd,nullptr,FALSE);
 }
}
void navigatePage(HWND hwnd,bool next) {
 if(loading) return;
 if(next) {
   if(!page.more || page.rows.empty() || cursors.size()>=10000) return;
   cursors.push_back(page.rows.back().id);
 } else {
   if(cursors.size()<=1) return;
   cursors.pop_back();
 }
 requestPage(hwnd);
}
void placeSearch(HWND hwnd) {
 if(!searchBox) return;
 RECT rc{}; GetClientRect(hwnd,&rc);
 int dpi=GetDpiForWindow(hwnd);
 int w=std::max(1,std::min(MulDiv(320,dpi,96),static_cast<int>(rc.right)-MulDiv(32,dpi,96)));
 MoveWindow(searchBox,std::max(0,static_cast<int>(rc.right)-w-MulDiv(16,dpi,96)),MulDiv(8,dpi,96),w,MulDiv(30,dpi,96),TRUE);
}
float clientWidth(HWND hwnd) {
 RECT r{}; GetClientRect(hwnd,&r);
 return (r.right-r.left)*96.f/GetDpiForWindow(hwnd);
}
LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
 switch(msg) {
 case WM_CREATE:
   if(!renderer.initialize()) return -1;
   try {
     searchBox=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,
        0,0,1,1,hwnd,reinterpret_cast<HMENU>(static_cast<INT_PTR>(searchId)),GetModuleHandleW(nullptr),nullptr);
     if(!searchBox) return -1;
     SendMessageW(searchBox,EM_SETLIMITTEXT,1024,0);
     worker=std::make_unique<Worker>([dbPath=path](const Request& q,const std::atomic<bool>& cancelled){
       dk::DittoHistoryRepository repository(dbPath,&cancelled);
       auto result=repository.query({q.query,q.before,100});
       ViewPage out; out.more=result.hasMore;
       for(const auto& row:result.records) out.rows.push_back({row.id,wide(row.summary)});
       return out;
     },[hwnd]() noexcept { PostMessageW(hwnd,queryDone,0,0); });
     submit(hwnd);
   } catch(...) { return -1; }
   return 0;
 case WM_COMMAND:
   if(LOWORD(wp)==searchId && HIWORD(wp)==EN_CHANGE) { submit(hwnd); return 0; }
   break;
 case queryDone:
   if(worker) {
     auto done=worker->take();
     if(done && done->generation==activeGeneration) {
       loading=false;
       if(done->value) {
         page=std::move(*done->value); layout.count=page.rows.size();
         status=L"Page "+std::to_wstring(cursors.size())+L" | "+std::to_wstring(page.rows.size())+L" records | PgUp/PgDn";
         if(page.rows.empty()) status+=L" | No results";
         if(page.more && cursors.size()>=10000) status+=L" | Page limit; refine search";
       } else { page={}; layout.count=0; status=L"Cannot read database"; }
       layout.normalize(clientWidth(hwnd)); InvalidateRect(hwnd,nullptr,FALSE);
     }
   }
   return 0;
 case WM_ERASEBKGND: return 1;
 case WM_SIZE:
   placeSearch(hwnd); renderer.resize(LOWORD(lp),HIWORD(lp)); layout.normalize(clientWidth(hwnd)); InvalidateRect(hwnd,nullptr,FALSE); return 0;
 case WM_DPICHANGED: {
   renderer.dpi(static_cast<float>(HIWORD(wp)));
   auto* r=reinterpret_cast<RECT*>(lp);
   SetWindowPos(hwnd,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
   InvalidateRect(hwnd,nullptr,FALSE); return 0;
 }
 case WM_KEYDOWN:
   switch(wp) {
   case VK_ESCAPE: DestroyWindow(hwnd); return 0;
   case 'F': if(GetKeyState(VK_CONTROL)&0x8000) { SetFocus(searchBox); return 0; } break;
   case VK_PRIOR: navigatePage(hwnd,false); return 0;
   case VK_NEXT: navigatePage(hwnd,true); return 0;
   case VK_LEFT: layout.move(-1,clientWidth(hwnd)); break;
   case VK_RIGHT: layout.move(1,clientWidth(hwnd)); break;
   case VK_HOME: layout.selected=0; layout.normalize(clientWidth(hwnd)); break;
   case VK_END: layout.selected=page.rows.empty()?0:page.rows.size()-1; layout.normalize(clientWidth(hwnd)); break;
   default: return DefWindowProc(hwnd,msg,wp,lp);
   }
   InvalidateRect(hwnd,nullptr,FALSE); return 0;
 case WM_MOUSEWHEEL:
   layout.move(GET_WHEEL_DELTA_WPARAM(wp)>0?-1:1,clientWidth(hwnd));
   InvalidateRect(hwnd,nullptr,FALSE); return 0;
 case WM_LBUTTONDOWN: {
   float scale=96.f/GetDpiForWindow(hwnd),x=GET_X_LPARAM(lp)*scale,y=GET_Y_LPARAM(lp)*scale;
   if(y>=48 && y<=268 && x>=dk::CardLayout::inset) {
     auto pos=x-dk::CardLayout::inset;
     auto offset=static_cast<std::size_t>(pos/dk::CardLayout::step);
     auto i=layout.first+offset;
     if(i<page.rows.size() && pos-offset*dk::CardLayout::step<dk::CardLayout::width) {
       SetFocus(hwnd); layout.selected=i; layout.normalize(clientWidth(hwnd)); InvalidateRect(hwnd,nullptr,FALSE);
     }
   }
   return 0;
 }
 case WM_PAINT: {
   PAINTSTRUCT ps{}; BeginPaint(hwnd,&ps);
   if(renderer.ensure(hwnd)) {
     renderer.begin();
     const float w=renderer.width();
     layout.normalize(w);
     renderer.text(L"Daste | History (read only)",D2D1::RectF(16,10,std::max(16.f,w-350.f),42));
     for(auto i=layout.first;i<page.rows.size() && layout.x(i)<w;i++) {
       float x=layout.x(i);
       renderer.card(x,48,220,220,i==layout.selected);
       renderer.text(page.rows[i].summary,D2D1::RectF(x+14,64,x+206,246));
     }
     renderer.text(status,D2D1::RectF(16,278,w,300),0xaab0bd);
     const auto hr=renderer.end();
     if(hr==D2DERR_RECREATE_TARGET) InvalidateRect(hwnd,nullptr,FALSE);
   } else {
     FillRect(ps.hdc,&ps.rcPaint,GetSysColorBrush(COLOR_WINDOW));
     const wchar_t msgText[]=L"Direct2D unavailable";
     TextOutW(ps.hdc,16,16,msgText,static_cast<int>(std::size(msgText)-1));
   }
   EndPaint(hwnd,&ps); return 0;
 }
 case WM_DESTROY: worker.reset(); renderer.discard(); PostQuitMessage(0); return 0;
 default: break;
 }
 return DefWindowProc(hwnd,msg,wp,lp);
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show) {
 int argc=0;
 auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);
 if(!argv || argc!=2) {
   if(argv) LocalFree(argv);
   MessageBoxW(nullptr,L"Usage: DasteHistoryProbe.exe <Ditto database path>",L"Daste",MB_OK|MB_ICONINFORMATION);
   return 1;
 }
 try { path=utf8(argv[1]); } catch(...) { LocalFree(argv); return 1; }
 LocalFree(argv);
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
 WNDCLASSW cls{}; cls.hInstance=instance; cls.lpfnWndProc=proc; cls.lpszClassName=L"DasteHistoryProbe";
 cls.hCursor=LoadCursor(nullptr,IDC_ARROW);
 if(!RegisterClassW(&cls)) return 1;
 POINT pt{}; GetCursorPos(&pt);
 MONITORINFO mi{}; mi.cbSize=sizeof(mi);
 if(!GetMonitorInfoW(MonitorFromPoint(pt,MONITOR_DEFAULTTONEAREST),&mi)) return 1;
 auto rc=mi.rcWork;
 auto hwnd=CreateWindowExW(WS_EX_TOOLWINDOW,cls.lpszClassName,L"Daste history probe",WS_POPUP|WS_CLIPCHILDREN,
   rc.left,rc.top,1,1,nullptr,nullptr,instance,nullptr);
 if(!hwnd) return 1;
 int w=(rc.right-rc.left)*98/100, h=MulDiv(310,GetDpiForWindow(hwnd),96);
 SetWindowPos(hwnd,nullptr,rc.left+(rc.right-rc.left-w)/2,rc.bottom-h,w,h,SWP_NOZORDER|SWP_NOACTIVATE);
 ShowWindow(hwnd,show); UpdateWindow(hwnd);
 MSG m{}; int result;
 while((result=GetMessageW(&m,nullptr,0,0))>0) { TranslateMessage(&m); DispatchMessageW(&m); }
 return result<0?1:static_cast<int>(m.wParam);
}
