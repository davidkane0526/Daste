#pragma once
#include "DialogChrome.h"
namespace dk::dialogChrome {
// Paint a native trackbar ourselves while retaining its HWND, keyboard,
// TBM_* messages, accessibility and tab order. No opaque rectangular plate.
struct SliderState {
 PanelTheme theme;bool high=false,hot=false,tracking=false;
 float emphasis=0.f;
 static constexpr UINT_PTR animationTimer=0xD4586;
 static bool motionAllowed(){
  BOOL enabled=TRUE;return !SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&enabled,0)||enabled;
 }
 static void animate(HWND hwnd,SliderState* s,bool hot){
  s->hot=hot;if(s->high||!motionAllowed()){s->emphasis=hot?1.f:0.f;InvalidateRect(hwnd,nullptr,FALSE);return;}
  if(!SetTimer(hwnd,animationTimer,16,nullptr)){s->emphasis=hot?1.f:0.f;InvalidateRect(hwnd,nullptr,FALSE);}
 }
 static void paint(HWND hwnd,HDC dc,SliderState* s){
  RECT r{};GetClientRect(hwnd,&r);
  auto* glass=keyed(GetParent(hwnd));const COLORREF bg=s->high?GetSysColor(COLOR_BTNFACE):glass?glass->key:rgb(s->theme.bg);
  int saved=SaveDC(dc);SetDCBrushColor(dc,bg);FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
  RECT channel{},thumb{};SendMessageW(hwnd,TBM_GETCHANNELRECT,0,reinterpret_cast<LPARAM>(&channel));SendMessageW(hwnd,TBM_GETTHUMBRECT,0,reinterpret_cast<LPARAM>(&thumb));
  const int left=(std::max)(px(hwnd,9),int(channel.left)),right=(std::min)(int(r.right)-px(hwnd,9),int(channel.right));
  const int center=(r.top+r.bottom)/2,half=(std::max)(1,px(hwnd,2));
  const int x=(std::max)(left,(std::min)(right,int((thumb.left+thumb.right)/2)));
  const bool enabled=IsWindowEnabled(hwnd)!=FALSE;
  auto track=s->high?GetSysColor(COLOR_GRAYTEXT):rgb(s->theme.line);
  auto accent=s->high?GetSysColor(COLOR_HIGHLIGHT):rgb(enabled?s->theme.selection:s->theme.muted);
  const int radius=px(hwnd,6)+int(px(hwnd,2)*s->emphasis+.5f);
  const auto thumbColor=s->high?GetSysColor(COLOR_WINDOWTEXT):rgb(enabled?s->theme.foreground:s->theme.muted);
  const bool focus=s->tracking||GetFocus()==hwnd;
  const int ring=radius+px(hwnd,2);
  const LiquidGlass::ControlShape shapes[]={
   {{left,center-half,right,center+half},float(half),track},
   {{left,center-half,x,center+half},float(half),accent},
   {focus?RECT{x-ring,center-ring,x+ring+1,center+ring+1}:RECT{},float(ring)+.5f,accent},
   {{x-radius,center-radius,x+radius+1,center+radius+1},float(radius)+.5f,thumbColor}
  };
  const bool composed=!s->high&&smoothShapes(hwnd,shapes,4);
  if(composed&&s->tracking){
   // While dragging the compositor draws the slider alone. A GDI copy would be on screen a
   // frame earlier than the composed shapes: two thumbs. The mouse is captured, so the
   // see-through key colour costs no hit target.
  }else if(composed){
   // Keep native mouse hit targets but exclude the thumb edge from the
   // underlying opaque GDI track. The GPU composites the complete shapes.
   const int outer=focus?ring:radius;
   const int trackSave=SaveDC(dc);
   if(trackSave){
    ExcludeClipRect(dc,x-outer,center-outer,x+outer+1,center+outer+1);
    for(int i=0;i<2;++i){RECT core=shapes[i].bounds;InflateRect(&core,-1,-1);if(core.right>core.left&&core.bottom>core.top)rounded(dc,core,(std::max)(0,2*half-2),shapes[i].color);}
    RestoreDC(dc,trackSave);
   }
   if(focus){
    const int ringSave=SaveDC(dc);if(ringSave){ExcludeClipRect(dc,x-radius,center-radius,x+radius+1,center+radius+1);
     RECT core=shapes[2].bounds;InflateRect(&core,-1,-1);rounded(dc,core,2*ring-1,accent);RestoreDC(dc,ringSave);}
   }
   RECT core=shapes[3].bounds;InflateRect(&core,-1,-1);rounded(dc,core,2*radius-1,thumbColor);
  }else{
   for(const auto& shape:shapes)if(shape.bounds.right>shape.bounds.left&&shape.bounds.bottom>shape.bounds.top){
    if(glass||s->high)rounded(dc,shape.bounds,int(2*shape.radius),shape.color);
    else roundedAA(dc,shape.bounds,int(2*shape.radius),shape.color);
   }
  }
  if(saved)RestoreDC(dc,saved);
 }
 static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR ref){
  auto* s=reinterpret_cast<SliderState*>(ref);
  if(msg==WM_SHOWWINDOW&&!wp)removeShapes(hwnd);
  if(msg==WM_NCDESTROY){removeShapes(hwnd);KillTimer(hwnd,animationTimer);RemoveWindowSubclass(hwnd,proc,id);delete s;return DefSubclassProc(hwnd,msg,wp,lp);}
  if(msg==WM_ERASEBKGND)return 1;
  if(msg==WM_PAINT){PAINTSTRUCT ps{};auto dc=BeginPaint(hwnd,&ps);paint(hwnd,dc,s);EndPaint(hwnd,&ps);return 0;}
  if(msg==WM_PRINTCLIENT){paint(hwnd,reinterpret_cast<HDC>(wp),s);return 0;}
  if(msg==WM_MOUSEMOVE&&!s->hot){TRACKMOUSEEVENT e{sizeof(e),TME_LEAVE,hwnd,0};TrackMouseEvent(&e);animate(hwnd,s,true);}
  if(msg==WM_MOUSELEAVE)animate(hwnd,s,false);
  if(msg==WM_LBUTTONDOWN){s->tracking=true;InvalidateRect(hwnd,nullptr,FALSE);}
  if(msg==WM_LBUTTONUP||msg==WM_CAPTURECHANGED){s->tracking=false;InvalidateRect(hwnd,nullptr,FALSE);}
  if(msg==WM_TIMER&&wp==animationTimer){
   const float target=s->hot?1.f:0.f;
   s->emphasis+=(target-s->emphasis)*.35f;
   if(std::abs(target-s->emphasis)<.03f){s->emphasis=target;KillTimer(hwnd,animationTimer);}
   InvalidateRect(hwnd,nullptr,FALSE);return 0;
  }
  const auto result=DefSubclassProc(hwnd,msg,wp,lp);
  if(msg==TBM_SETPOS||msg==TBM_SETRANGE||msg==WM_KEYDOWN||msg==WM_MOUSEMOVE||msg==WM_ENABLE||msg==WM_SETFOCUS||msg==WM_KILLFOCUS)InvalidateRect(hwnd,nullptr,FALSE);
  return result;
 }
};
inline bool styleSlider(HWND hwnd,const PanelTheme& theme,bool high){
 if(high)return true;
 auto state=std::make_unique<SliderState>();state->theme=theme;state->high=high;
 if(!SetWindowSubclass(hwnd,SliderState::proc,0xD4587,reinterpret_cast<DWORD_PTR>(state.get())))return false;
 state.release();SetPropW(hwnd,L"Daste.CustomSlider",reinterpret_cast<HANDLE>(INT_PTR(1)));return true;
}
}
