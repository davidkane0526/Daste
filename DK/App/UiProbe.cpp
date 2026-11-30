#include "../UI/Renderer/D2DRenderer.h"
#include "../UI/Layout/CardLayout.h"
#include <windowsx.h>
#include <array>
#include <string_view>
namespace {
dk::D2DRenderer renderer;
dk::CardLayout layout;
constexpr std::array<std::wstring_view,10> fixtures{
 L"Text sample",L"Code sample",L"Image placeholder",L"Link sample",L"HTML sample",
 L"RTF sample",L"File placeholder",L"Unicode sample",L"Long text sample",L"Last sample"};
float clientWidth(HWND hwnd) {
 RECT r{}; GetClientRect(hwnd,&r);
 return (r.right-r.left)*96.f/GetDpiForWindow(hwnd);
}
LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
 switch(msg) {
 case WM_CREATE:
   if(!renderer.initialize()) return -1;
   layout.count=fixtures.size(); return 0;
 case WM_ERASEBKGND: return 1;
 case WM_SIZE:
   renderer.resize(LOWORD(lp),HIWORD(lp)); layout.normalize(clientWidth(hwnd)); InvalidateRect(hwnd,nullptr,FALSE); return 0;
 case WM_DPICHANGED: {
   renderer.dpi(static_cast<float>(HIWORD(wp)));
   auto* r=reinterpret_cast<RECT*>(lp);
   SetWindowPos(hwnd,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
   InvalidateRect(hwnd,nullptr,FALSE); return 0;
 }
 case WM_KEYDOWN:
   switch(wp) {
   case VK_ESCAPE: DestroyWindow(hwnd); return 0;
   case VK_LEFT: layout.move(-1,clientWidth(hwnd)); break;
   case VK_RIGHT: layout.move(1,clientWidth(hwnd)); break;
   case VK_HOME: layout.selected=0; layout.normalize(clientWidth(hwnd)); break;
   case VK_END: layout.selected=fixtures.size()-1; layout.normalize(clientWidth(hwnd)); break;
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
     if(i<fixtures.size() && pos-offset*dk::CardLayout::step<dk::CardLayout::width) {
       layout.selected=i; layout.normalize(clientWidth(hwnd)); InvalidateRect(hwnd,nullptr,FALSE);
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
     renderer.text(L"Daste  |  History  |  UI probe (sample data only)",D2D1::RectF(16,10,w,42));
     for(auto i=layout.first;i<fixtures.size() && layout.x(i)<w;i++) {
       float x=layout.x(i);
       renderer.card(x,48,220,220,i==layout.selected);
       renderer.text(fixtures[i],D2D1::RectF(x+14,64,x+206,246));
     }
     renderer.text(L"Left / Right: Navigate    Home / End    Esc: Close",D2D1::RectF(16,278,w,300),0xaab0bd);
     const auto hr=renderer.end();
     if(hr==D2DERR_RECREATE_TARGET) InvalidateRect(hwnd,nullptr,FALSE);
   } else {
     FillRect(ps.hdc,&ps.rcPaint,GetSysColorBrush(COLOR_WINDOW));
     const wchar_t msgText[]=L"Direct2D unavailable";
     TextOutW(ps.hdc,16,16,msgText,static_cast<int>(std::size(msgText)-1));
   }
   EndPaint(hwnd,&ps); return 0;
 }
 case WM_DESTROY: renderer.discard(); PostQuitMessage(0); return 0;
 default: return DefWindowProc(hwnd,msg,wp,lp);
 }
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show) {
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
 WNDCLASSW cls{}; cls.hInstance=instance; cls.lpfnWndProc=proc; cls.lpszClassName=L"DasteUiProbe";
 cls.hCursor=LoadCursor(nullptr,IDC_ARROW);
 if(!RegisterClassW(&cls)) return 1;
 POINT pt{}; GetCursorPos(&pt);
 MONITORINFO mi{}; mi.cbSize=sizeof(mi);
 if(!GetMonitorInfoW(MonitorFromPoint(pt,MONITOR_DEFAULTTONEAREST),&mi)) return 1;
 auto rc=mi.rcWork;
 auto hwnd=CreateWindowExW(WS_EX_TOOLWINDOW,cls.lpszClassName,L"Daste UI probe",WS_POPUP,
   rc.left,rc.top,1,1,nullptr,nullptr,instance,nullptr);
 if(!hwnd) return 1;
 int w=(rc.right-rc.left)*98/100, h=MulDiv(310,GetDpiForWindow(hwnd),96);
 SetWindowPos(hwnd,nullptr,rc.left+(rc.right-rc.left-w)/2,rc.bottom-h,w,h,SWP_NOZORDER|SWP_NOACTIVATE);
 ShowWindow(hwnd,show); UpdateWindow(hwnd);
 MSG m{}; int result;
 while((result=GetMessageW(&m,nullptr,0,0))>0) { TranslateMessage(&m); DispatchMessageW(&m); }
 return result<0?1:static_cast<int>(m.wParam);
}
