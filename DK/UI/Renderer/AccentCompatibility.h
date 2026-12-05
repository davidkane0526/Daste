#pragma once
#include <windows.h>
#include <dwmapi.h>
#pragma comment(lib,"dwmapi.lib")
namespace dk::accentCompatibility {
// Undocumented compatibility API. Resolve dynamically, fail closed.
// GradientColor is AABBGGRR, not RGBA or ARGB.
struct Policy{int state,flags;DWORD color;int animation;};
struct Data{int attribute;void* data;SIZE_T size;};
inline bool apply(HWND hwnd,int state,DWORD color){
 using Fn=BOOL(WINAPI*)(HWND,Data*);
 static const auto fn=reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetWindowCompositionAttribute"));
 Policy p{state,0,color,0};Data d{19,&p,sizeof(p)};
 return fn&&fn(hwnd,&d);
}
inline constexpr DWORD colorOf(UINT32 rgb,unsigned alpha)noexcept{
 return (alpha<<24)|((rgb&0xffu)<<16)|(rgb&0xff00u)|((rgb>>16)&0xffu);
}
inline bool active(HWND hwnd){return GetPropW(hwnd,L"Daste.AccentCompatibility")!=nullptr;}
inline void resetPolicy(HWND hwnd){
 apply(hwnd,0,0);
 DWM_BLURBEHIND blur{};blur.dwFlags=DWM_BB_ENABLE;blur.fEnable=FALSE;
 DwmEnableBlurBehindWindow(hwnd,&blur);
 MARGINS margins{};DwmExtendFrameIntoClientArea(hwnd,&margins);
 RemovePropW(hwnd,L"Daste.AccentCompatibility");RemovePropW(hwnd,L"Daste.AccentGradient");RemovePropW(hwnd,L"Daste.AccentRefresh");
}
inline void clear(HWND hwnd){if(active(hwnd))resetPolicy(hwnd);}
inline bool erase(HWND hwnd,HDC dc){
 RECT r{};return active(hwnd)&&GetClientRect(hwnd,&r)&&PatBlt(dc,0,0,r.right,r.bottom,BLACKNESS)!=FALSE;
}
inline bool refresh(HWND hwnd){
 if(!active(hwnd))return false;
 const auto color=static_cast<DWORD>(reinterpret_cast<UINT_PTR>(GetPropW(hwnd,L"Daste.AccentGradient")));
 const bool ok=apply(hwnd,4,color);
 SetPropW(hwnd,L"Daste.AccentRefresh",reinterpret_cast<HANDLE>(INT_PTR(ok?1:2)));
 return ok;
}
inline bool enable(HWND hwnd,UINT32 rgb,bool dark){
 clear(hwnd);
 DWORD none=1;DwmSetWindowAttribute(hwnd,38,&none,sizeof(none));
 MARGINS frame{-1,-1,-1,-1};
 HRGN region=CreateRectRgn(0,0,-1,-1);
 if(!region)return false;
 DWM_BLURBEHIND blur{};blur.dwFlags=DWM_BB_ENABLE|DWM_BB_BLURREGION;
 blur.fEnable=TRUE;blur.hRgnBlur=region;
 const HRESULT hr=DwmEnableBlurBehindWindow(hwnd,&blur);DeleteObject(region);
 const HRESULT extended=DwmExtendFrameIntoClientArea(hwnd,&frame);
 const DWORD color=colorOf(rgb,dark?0x66u:0x99u);
 if(FAILED(hr)||FAILED(extended)||!apply(hwnd,4,color)){resetPolicy(hwnd);return false;}
 if(!SetPropW(hwnd,L"Daste.AccentGradient",reinterpret_cast<HANDLE>(UINT_PTR(color)))||
    !SetPropW(hwnd,L"Daste.AccentCompatibility",reinterpret_cast<HANDLE>(INT_PTR(1)))){resetPolicy(hwnd);return false;}
 HDC dc=GetDC(hwnd);if(dc){erase(hwnd,dc);ReleaseDC(hwnd,dc);}
 InvalidateRect(hwnd,nullptr,TRUE);return true;
}
}
