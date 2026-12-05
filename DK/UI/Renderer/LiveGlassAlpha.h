#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <algorithm>
#pragma comment(lib,"dwmapi.lib")
namespace dk::liveGlassAlpha {
// Same per-pixel DWM redirection contract as the proven Liquid Glass path.
// Keep native Win32 child HWNDs, and expose zero-alpha client background.
inline bool enable(HWND hwnd){
 HRGN region=CreateRectRgn(0,0,-1,-1);
 if(!region)return false;
 DWM_BLURBEHIND blur{};blur.dwFlags=DWM_BB_ENABLE|DWM_BB_BLURREGION;
 blur.fEnable=TRUE;blur.hRgnBlur=region;
 const HRESULT hr=DwmEnableBlurBehindWindow(hwnd,&blur);DeleteObject(region);
 SetPropW(hwnd,L"Daste.LensAlphaComposition",reinterpret_cast<HANDLE>(UINT_PTR(static_cast<UINT>(hr))));
 if(FAILED(hr))return false;
 SetPropW(hwnd,L"Daste.LensAlphaEnabled",reinterpret_cast<HANDLE>(UINT_PTR(1)));
 RECT client{};if(GetClientRect(hwnd,&client)){
   HDC dc=GetDC(hwnd);if(dc){PatBlt(dc,0,0,client.right,client.bottom,BLACKNESS);ReleaseDC(hwnd,dc);}
 }
 InvalidateRect(hwnd,nullptr,TRUE);return true;
}
inline void disable(HWND hwnd){
 if(!GetPropW(hwnd,L"Daste.LensAlphaEnabled"))return;
 DWM_BLURBEHIND blur{};blur.dwFlags=DWM_BB_ENABLE;blur.fEnable=FALSE;
 DwmEnableBlurBehindWindow(hwnd,&blur);
 RemovePropW(hwnd,L"Daste.LensAlphaEnabled");RemovePropW(hwnd,L"Daste.LensAlphaComposition");
}
inline float radiusFor(int mode){return mode==4?14.f:mode==1||mode==2?40.f:26.f;}
inline int tintFor(int mode,bool dark,int tint=12,int lum=65){
 // Focus-independent approximation, not an exact SDK Mica/Acrylic recipe.
 if(mode==1||mode==2)return dark?48:42;
 if(mode==4)return dark?22:16;
 return (std::max)(8,(std::min)(60,tint+lum/5));
}
}
