#pragma once
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "gdi32.lib")
// Included once by staged Ditto MainFrm.cpp, after its PCH and before DEBUG_NEW.
#include "../UI/Renderer/D2DRenderer.h"
#include "../UI/Layout/CardLayout.h"
#include <windowsx.h>
#define DASTE_EMBEDDED_SQLITE 1
#include "../Adapters/HistoryReader.h"
#undef DASTE_EMBEDDED_SQLITE
#include "../Adapters/DittoOperations.h"
#include "../Services/LatestQuery.h"
#include <shellapi.h>
#include <string>
#include <vector>
#include <memory>
#include <stdexcept>
#include <iterator>
#include <ctime>
#include <commctrl.h>
namespace dk_native {
dk::D2DRenderer renderer;
dk::CardLayout layout;
struct ViewRow { std::int64_t id; std::wstring summary; int kind; std::wstring time; dk::Thumbnail preview; };
struct ViewPage { std::vector<ViewRow> rows; bool more=false; };
struct Request { std::string query; std::int64_t before=0; int kind=0; };
using Worker=dk::LatestQuery<Request,ViewPage>;
std::unique_ptr<Worker> worker;
ViewPage page;
std::string query;
std::vector<std::int64_t> cursors{0};
bool loading=false;
int filter=0;
HFONT searchFont=nullptr;
HBRUSH searchBrush=nullptr;
constexpr float cardTop=66,cardBottom=310,footerTop=326;
constexpr const wchar_t* kinds[]={L"All",L"Text",L"Image",L"Link",L"File",L"Rich text"};
constexpr UINT32 accents[]={0x64748b,0x3867c8,0x9059c4,0x158d85,0xb97633,0x536d9e};
constexpr int tabWidth=83;
std::wstring timeLabel(std::int64_t seconds){
 if(seconds<=0)return L"Unknown time";
 __time64_t value=seconds;tm t{};wchar_t buf[48]{};
 if(_localtime64_s(&t,&value)!=0||!wcsftime(buf,std::size(buf),L"%b %d, %H:%M",&t))return L"Unknown time";
 return buf;
}
std::uint64_t activeGeneration=0;
std::string path;
std::wstring status=L"Loading...";
HWND searchBox=nullptr;
HWND panel=nullptr;
HWND target=nullptr, targetFocus=nullptr;
DWORD targetPid=0, targetTid=0;
bool busy=false, legacy=false;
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
 try { activeGeneration=worker->submit(Request{query,cursors.back(),filter}); }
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
 int w=(std::max)(1,(std::min)(MulDiv(280,dpi,96),static_cast<int>(rc.right)-MulDiv(32,dpi,96)));
 MoveWindow(searchBox,(std::max)(0,static_cast<int>(rc.right)-w-MulDiv(16,dpi,96)),MulDiv(13,dpi,96),w,MulDiv(34,dpi,96),TRUE);
}
float clientWidth(HWND hwnd) {
 RECT r{}; GetClientRect(hwnd,&r);
 return (r.right-r.left)*96.f/GetDpiForWindow(hwnd);
}
void action(HWND hwnd, int command, bool plain=false) {
 if(busy || loading || layout.selected>=page.rows.size()) return;
 const auto id=page.rows[layout.selected].id;
 try {
   auto current=CGetSetOptions::GetDBPath();
   if(path!=utf8(std::wstring_view(current.GetString(),current.GetLength()))) {
     status=L"Database changed; reopen panel"; InvalidateRect(hwnd,nullptr,FALSE); return;
   }
 } catch(...) { status=L"Database unavailable"; InvalidateRect(hwnd,nullptr,FALSE); return; }
 busy=true;
 if(command==2) {
   if(MessageBoxW(hwnd,L"Delete this history entry from this device?",L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES) {
     if(dk::ditto::remove(id)) requestPage(hwnd);
     else status=L"Delete failed";
   }
 } else if(command==1) {
   status=dk::ditto::copy(id,plain)?L"Ditto reported clipboard load":L"Copy failed";
 } else {
   if(!dk::ditto::validTarget(target,targetFocus,targetPid,targetTid)) {
     status=L"Original target unavailable; use Ctrl+C";
   } else if(!dk::ditto::copy(id,plain)) {
     status=L"Cannot load clip";
   } else {
     ShowWindow(hwnd,SW_HIDE);
     SetForegroundWindow(target);
     if(dk::ditto::focusedTarget(target,targetFocus,targetPid,targetTid)) {
       theApp.m_activeWnd.SendPaste(false,target,targetFocus);
       busy=false; DestroyWindow(hwnd); return;
     }
     ShowWindow(hwnd,SW_SHOW);
     status=L"Target focus not restored; clip copied only";
   }
 }
 busy=false; InvalidateRect(hwnd,nullptr,FALSE);
}
LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
 switch(msg) {
 case WM_CREATE:
   if(!renderer.initialize()) return -1;
   try {
     searchBox=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,
        0,0,1,1,hwnd,reinterpret_cast<HMENU>(static_cast<INT_PTR>(searchId)),GetModuleHandleW(nullptr),nullptr);
     if(!searchBox) return -1;
     SendMessageW(searchBox,EM_SETLIMITTEXT,1024,0);
     SendMessageW(searchBox,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(L"Search clipboard history"));
     searchFont=CreateFontW(-MulDiv(15,GetDpiForWindow(hwnd),96),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
     if(searchFont) SendMessageW(searchBox,WM_SETFONT,reinterpret_cast<WPARAM>(searchFont),TRUE);
     searchBrush=CreateSolidBrush(RGB(42,48,58));
     worker=std::make_unique<Worker>([dbPath=path](const Request& q){
       dk::HistoryReader reader(dbPath);
       auto result=reader.queryPanel(q.query,q.before,48,q.kind);
       ViewPage out; out.more=result.more;
       for(auto& row:result.rows) out.rows.push_back({row.id,wide(row.summary),row.kind,timeLabel(row.date),std::move(row.preview)});
       return out;
     },[hwnd]() noexcept { PostMessageW(hwnd,queryDone,0,0); });
     submit(hwnd);
   } catch(...) { return -1; }
   return 0;
 case WM_CTLCOLOREDIT:
   if(reinterpret_cast<HWND>(lp)==searchBox && searchBrush){auto dc=reinterpret_cast<HDC>(wp);SetTextColor(dc,RGB(236,240,248));SetBkColor(dc,RGB(42,48,58));return reinterpret_cast<LRESULT>(searchBrush);}break;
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
   case VK_ESCAPE: if(!busy) DestroyWindow(hwnd); return 0;
   case VK_F12: if(!busy) { legacy=true; DestroyWindow(hwnd); } return 0;
   case VK_RETURN: action(hwnd,0,(GetKeyState(VK_SHIFT)&0x8000)!=0); return 0;
   case VK_DELETE: action(hwnd,2); return 0;
   case 'C': if(GetKeyState(VK_CONTROL)&0x8000) { action(hwnd,1); return 0; } break;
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
 case WM_LBUTTONDBLCLK:
 case WM_LBUTTONDOWN: {
   float scale=96.f/GetDpiForWindow(hwnd),x=GET_X_LPARAM(lp)*scale,y=GET_Y_LPARAM(lp)*scale;
   if(y>=14 && y<=48 && x>=112 && x<112+6*tabWidth && x<clientWidth(hwnd)-310) {
     filter=static_cast<int>((x-112)/tabWidth);cursors.assign(1,0);requestPage(hwnd);return 0;
   }
   if(y>=cardTop && y<=cardBottom && x>=dk::CardLayout::inset) {
     auto pos=x-dk::CardLayout::inset;
     auto offset=static_cast<std::size_t>(pos/dk::CardLayout::step);
     auto i=layout.first+offset;
     if(i<page.rows.size() && pos-offset*dk::CardLayout::step<dk::CardLayout::width) {
       SetFocus(hwnd); layout.selected=i; layout.normalize(clientWidth(hwnd)); InvalidateRect(hwnd,nullptr,FALSE);
       if(msg==WM_LBUTTONDBLCLK) action(hwnd,0);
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
     renderer.label(L"Daste",D2D1::RectF(20,12,105,46),0xffffff,true);
     for(int k=0;k<6;++k){
       float x=112.f+k*tabWidth;if(x+tabWidth>w-310)break;
       if(k==filter)renderer.rounded(D2D1::RectF(x,12,x+tabWidth-5,46),8,0x39485e);
       renderer.label(kinds[k],D2D1::RectF(x+9,17,x+tabWidth-6,44),k==filter?0xffffff:0xc0c8d4);
     }
     renderer.rounded(D2D1::RectF(16,55,w-16,56),0,0x39404a);
     for(auto i=layout.first;i<page.rows.size() && layout.x(i)<w;i++) {
       const auto& row=page.rows[i];float x=layout.x(i),right=x+dk::CardLayout::width;
       int k=row.kind>=1&&row.kind<=5?row.kind:1;
       renderer.rounded(D2D1::RectF(x,cardTop,right,cardBottom),12,0xf3f5f8);
       renderer.rounded(D2D1::RectF(x,cardTop,right,cardTop+56),12,accents[k]);
       renderer.fill(D2D1::RectF(x,cardTop+43,right,cardTop+56),accents[k]);
       renderer.label(kinds[k],D2D1::RectF(x+14,cardTop+8,right-12,cardTop+31),0xffffff,true);
       renderer.label(row.time,D2D1::RectF(x+14,cardTop+32,right-12,cardTop+54),0xf0f4ff);
       if(k==2){
         renderer.rounded(D2D1::RectF(x+12,cardTop+69,right-12,cardBottom-37),8,0xe2e8f0);
         if(!renderer.thumbnail(row.preview,D2D1::RectF(x+16,cardTop+73,right-16,cardBottom-41)))
           renderer.label(L"Preview unavailable",D2D1::RectF(x+22,cardTop+111,right-22,cardBottom-40),0x5b6471);
         renderer.label(row.summary,D2D1::RectF(x+12,cardBottom-31,right-12,cardBottom-7),0x536174);
       }else{
         renderer.text(row.summary.empty()?L"(No text summary)":row.summary,D2D1::RectF(x+14,cardTop+69,right-14,cardBottom-36),0x202735);
         renderer.label(L"Clipboard history",D2D1::RectF(x+14,cardBottom-29,right-12,cardBottom-6),0x637083);
       }
       if(i==layout.selected)renderer.outline(D2D1::RectF(x-2,cardTop-2,right+2,cardBottom+2),13,0x75a9ff,3);
     }
     if(page.rows.empty())renderer.text(loading?L"Loading clipboard history...":L"No clips match. Copy something or change the filter.",D2D1::RectF(22,145,w-22,230),0xc0c8d4);
     renderer.label(status,D2D1::RectF(20,footerTop,w-20,footerTop+24),0xb7c2d0);
     renderer.label(L"Enter  Paste    Shift+Enter  Plain text    Ctrl+C  Copy    Esc  Close    F12  Legacy",D2D1::RectF(20,footerTop+24,w-20,footerTop+48),0x8899ad);
     const auto hr=renderer.end();
     if(hr==D2DERR_RECREATE_TARGET) InvalidateRect(hwnd,nullptr,FALSE);
   } else {
     FillRect(ps.hdc,&ps.rcPaint,GetSysColorBrush(COLOR_WINDOW));
     const wchar_t msgText[]=L"Direct2D unavailable";
     TextOutW(ps.hdc,16,16,msgText,static_cast<int>(std::size(msgText)-1));
   }
   EndPaint(hwnd,&ps); return 0;
 }
 case WM_CLOSE: if(!busy) DestroyWindow(hwnd); return 0;
 case WM_DESTROY: worker.reset(); renderer.discard(); if(searchFont){DeleteObject(searchFont);searchFont=nullptr;} if(searchBrush){DeleteObject(searchBrush);searchBrush=nullptr;} panel=nullptr; searchBox=nullptr; page={}; layout={}; return 0;
 default: break;
 }
 return DefWindowProc(hwnd,msg,wp,lp);
}

bool show(HWND owner) {
 if(legacy) return false;
 wchar_t value[8]{};
 if(GetEnvironmentVariableW(L"DASTE_NATIVE_PANEL",value,8)==1 && value[0]==L'0') return false;
 if(panel && IsWindow(panel)) { if(!busy) DestroyWindow(panel); return true; }
 try {
   target=GetForegroundWindow(); targetPid=0; targetTid=GetWindowThreadProcessId(target,&targetPid);
   GUITHREADINFO info{}; info.cbSize=sizeof(info);
   targetFocus=targetTid && GetGUIThreadInfo(targetTid,&info)?info.hwndFocus:nullptr;
   // Browsing does not require a paste target. Keep paste guard in action().
   if(!dk::ditto::validTarget(target,targetFocus,targetPid,targetTid)) { targetFocus=nullptr; }
   auto dbPath=CGetSetOptions::GetDBPath();
   path=utf8(std::wstring_view(dbPath.GetString(),dbPath.GetLength()));
   if(path.empty()) { MessageBoxW(owner,L"Daste history database is unavailable.",L"Daste preview",MB_OK|MB_ICONWARNING); return false; }
   filter=0; cursors.assign(1,0); query.clear(); page={}; layout={}; activeGeneration=0; loading=false;
   HINSTANCE instance=GetModuleHandleW(nullptr);
   WNDCLASSW cls{}; cls.hInstance=instance; cls.lpfnWndProc=proc; cls.lpszClassName=L"DasteEmbeddedHistory";
   cls.hCursor=LoadCursor(nullptr,IDC_ARROW); cls.style=CS_DBLCLKS;
   if(!RegisterClassW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) return false;
   MONITORINFO mi{}; mi.cbSize=sizeof(mi);
   if(!GetMonitorInfoW(MonitorFromWindow(target,MONITOR_DEFAULTTONEAREST),&mi)) return false;
   auto rc=mi.rcWork;
   panel=CreateWindowExW(WS_EX_TOOLWINDOW,cls.lpszClassName,L"Daste history",WS_POPUP|WS_CLIPCHILDREN,
     rc.left,rc.top,1,1,owner,nullptr,instance,nullptr);
   if(!panel) { worker.reset(); MessageBoxW(owner,L"Daste card panel could not be created. Fallback to legacy history.",L"Daste preview",MB_OK|MB_ICONWARNING); return false; }
   int w=(rc.right-rc.left)*98/100, h=MulDiv(386,GetDpiForWindow(panel),96);
   SetWindowPos(panel,HWND_TOPMOST,rc.left+(rc.right-rc.left-w)/2,rc.bottom-h,w,h,SWP_SHOWWINDOW);
   SetForegroundWindow(panel); SetFocus(panel); UpdateWindow(panel);
   return true;
 } catch(...) { if(panel) DestroyWindow(panel); MessageBoxW(owner,L"Daste panel failed to initialize. Legacy history will open instead.",L"Daste preview",MB_OK|MB_ICONWARNING); return false; }
}
void close() { if(panel && IsWindow(panel)) DestroyWindow(panel); }
}
