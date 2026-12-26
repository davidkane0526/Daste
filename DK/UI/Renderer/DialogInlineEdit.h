#pragma once
#include "DialogChrome.h"
#include <string>
namespace dk::dialogChrome {
// Shared foreground-only input style. Native HWNDs still own edit text,
// selection, IME, undo, clipboard, keyboard navigation and accessibility.
enum class InlineKind { number, text, shortcut };
inline bool inputEditing(HWND hwnd){
 return GetFocus()==hwnd&&GetForegroundWindow()==GetAncestor(hwnd,GA_ROOT)&&IsWindowEnabled(hwnd);
}
inline COLORREF editTone(const PanelTheme& theme){return mix(rgb(theme.bg),rgb(theme.foreground),.055f);}
inline void removeInputEdges(HWND hwnd){
 auto style=GetWindowLongPtrW(hwnd,GWL_STYLE),ex=GetWindowLongPtrW(hwnd,GWL_EXSTYLE);
 auto ns=style&~LONG_PTR(WS_BORDER),ne=ex&~LONG_PTR(WS_EX_CLIENTEDGE|WS_EX_STATICEDGE|WS_EX_DLGMODALFRAME);
 if(ns!=style||ne!=ex){
  SetWindowLongPtrW(hwnd,GWL_STYLE,ns);SetWindowLongPtrW(hwnd,GWL_EXSTYLE,ne);
  SetWindowPos(hwnd,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
 }
}
inline HBRUSH inputBackground(HWND parent,HWND control,HDC dc,const PanelTheme& theme,HBRUSH solid,HBRUSH focusBrush,bool high){
 if(high){SetTextColor(dc,GetSysColor(IsWindowEnabled(control)?COLOR_WINDOWTEXT:COLOR_GRAYTEXT));SetBkColor(dc,GetSysColor(COLOR_WINDOW));return GetSysColorBrush(COLOR_WINDOW);}
 SetBkMode(dc,OPAQUE);SetTextColor(dc,rgb(IsWindowEnabled(control)?theme.foreground:theme.muted));
 // Keep the native caret/selection, but never introduce a focus plate.
 (void)focusBrush;
 if(auto* glass=keyed(parent)){SetBkColor(dc,glass->key);return glass->keyBrush;}
 SetBkColor(dc,rgb(theme.bg));return solid;
}
struct InlineEdit {
 PanelTheme theme{};InlineKind kind=InlineKind::text;bool chinese=false,forceIdle=false;
 static std::wstring shortcutText(HWND hwnd,bool zh){
  auto k=static_cast<WORD>(SendMessageW(hwnd,HKM_GETHOTKEY,0,0));
  if(!LOBYTE(k))return zh?L"\u6309\u4e0b\u5feb\u6377\u952e":L"Press a shortcut";
  std::wstring value;auto mods=HIBYTE(k);
  if(mods&HOTKEYF_CONTROL)value+=L"Ctrl + ";
  if(mods&HOTKEYF_SHIFT)value+=L"Shift + ";
  if(mods&HOTKEYF_ALT)value+=L"Alt + ";
  wchar_t key[64]{};auto scan=MapVirtualKeyW(LOBYTE(k),MAPVK_VK_TO_VSC);
  LONG packed=static_cast<LONG>(scan<<16);if(mods&HOTKEYF_EXT)packed|=1L<<24;
  if(GetKeyNameTextW(packed,key,64)>0)value+=key;else if(LOBYTE(k)>=L'0'&&LOBYTE(k)<=L'Z')value+=wchar_t(LOBYTE(k));else value+=L"VK "+std::to_wstring(LOBYTE(k));
  return value;
 }
 static void paint(HWND hwnd,HDC dc,InlineEdit* s){
  RECT r{};GetClientRect(hwnd,&r);const int saved=SaveDC(dc);
  auto* glass=keyed(GetParent(hwnd));const bool focus=inputEditing(hwnd);
  const bool hotkey=s->kind==InlineKind::shortcut;
  const auto bg=glass?glass->key:rgb(s->theme.bg);
  SetDCBrushColor(dc,bg);FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
  auto font=reinterpret_cast<HFONT>(SendMessageW(hwnd,WM_GETFONT,0,0));if(font)SelectObject(dc,font);
  std::wstring value;
  bool hint=false;
  if(hotkey){value=shortcutText(hwnd,s->chinese);hint=LOBYTE(SendMessageW(hwnd,HKM_GETHOTKEY,0,0))==0;}
  else {
   const auto password=static_cast<wchar_t>(SendMessageW(hwnd,EM_GETPASSWORDCHAR,0,0));
   const int length=GetWindowTextLengthW(hwnd);
   // Never fetch or paint an unmasked password in the custom renderer.
   if(password||(GetWindowLongPtrW(hwnd,GWL_STYLE)&ES_PASSWORD))value.assign(static_cast<size_t>(length),password?password:L'\u2022');
   else {
    value.resize(static_cast<size_t>(length)+1);
    const int count=GetWindowTextW(hwnd,value.data(),length+1);value.resize(static_cast<size_t>(count));
   }
   if(value.empty()&&s->kind!=InlineKind::number){
    wchar_t cue[128]{};
    hint=true;value=SendMessageW(hwnd,EM_GETCUEBANNER,reinterpret_cast<WPARAM>(cue),128)&&cue[0]?cue:s->chinese?L"\u70b9\u51fb\u8f93\u5165":L"Enter text";
   }
  }
  SetBkMode(dc,TRANSPARENT);SetTextColor(dc,rgb(!hint&&IsWindowEnabled(hwnd)?s->theme.foreground:s->theme.muted));
  RECT text=r;const bool number=s->kind==InlineKind::number;
  text.left+=px(hwnd,number?2:4);text.right-=px(hwnd,number?2:4);
  UINT flags=DT_NOPREFIX;
  if(!hotkey&&(GetWindowLongPtrW(hwnd,GWL_STYLE)&ES_MULTILINE)&&!hint){
   const auto first=SendMessageW(hwnd,EM_GETFIRSTVISIBLELINE,0,0);
   if(first>0){auto offset=SendMessageW(hwnd,EM_LINEINDEX,static_cast<WPARAM>(first),0);if(offset>=0&&static_cast<size_t>(offset)<value.size())value.erase(0,static_cast<size_t>(offset));}
   flags|=DT_EDITCONTROL|DT_EXPANDTABS;
   if(!(GetWindowLongPtrW(hwnd,GWL_STYLE)&ES_AUTOHSCROLL))flags|=DT_WORDBREAK;
   text.top+=px(hwnd,2);
  }else flags|=DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS;
  flags|=number?DT_RIGHT:DT_LEFT;
  DrawTextW(dc,value.c_str(),static_cast<int>(value.size()),&text,flags);
  // A thin baseline for text/shortcut fields preserves a visible input
  // affordance even when empty, without a rectangular plate or shadow.
  if(!number){RECT line{r.left,r.bottom-(std::max)(1,px(hwnd,1)),r.right,r.bottom};SetDCBrushColor(dc,rgb(focus?s->theme.selection:s->theme.line));FillRect(dc,&line,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));}
  if(saved)RestoreDC(dc,saved);
 }
 static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR ref){
  auto* self=reinterpret_cast<InlineEdit*>(ref);
  if(msg==WM_NCDESTROY){RemovePropW(hwnd,L"Daste.InlineEdit");RemovePropW(hwnd,L"Daste.InlineNumber");RemoveWindowSubclass(hwnd,proc,id);delete self;return DefSubclassProc(hwnd,msg,wp,lp);}
  if(msg==WM_KILLFOCUS)self->forceIdle=true;
  if(msg==WM_SETFOCUS)self->forceIdle=false;
  if(self->kind==InlineKind::shortcut||self->forceIdle||!inputEditing(hwnd)){
   if(msg==WM_ERASEBKGND)return 1;
   if(msg==WM_PAINT){PAINTSTRUCT ps{};auto dc=BeginPaint(hwnd,&ps);paint(hwnd,dc,self);EndPaint(hwnd,&ps);return 0;}
   if(msg==WM_PRINTCLIENT){paint(hwnd,reinterpret_cast<HDC>(wp),self);return 0;}
  }
  const auto result=DefSubclassProc(hwnd,msg,wp,lp);
  // Native EDIT can leave its last focused backing pixels in the layered
  // dialog surface until a later invalidation. Clear the entire client
  // synchronously with the reserved key after native focus processing.
  if(msg==WM_KILLFOCUS||msg==WM_SETFOCUS){
   RedrawWindow(hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_UPDATENOW);
   return result;
  }
  if(msg==WM_SETTEXT||msg==WM_SETFONT||msg==WM_SETFOCUS||msg==WM_KILLFOCUS||msg==WM_ENABLE||
     msg==EM_SETSEL||msg==HKM_SETHOTKEY||msg==WM_KEYDOWN||msg==WM_KEYUP||msg==WM_SYSKEYDOWN||msg==WM_SYSKEYUP||
     msg==WM_CHAR||msg==WM_VSCROLL||msg==WM_HSCROLL||msg==WM_IME_ENDCOMPOSITION)InvalidateRect(hwnd,nullptr,TRUE);
  return result;
 }
};
inline bool styleInlineEdit(HWND hwnd,const PanelTheme& theme,bool high,InlineKind kind=InlineKind::text,bool chinese=false){
 if(high)return true;
 auto state=std::make_unique<InlineEdit>();state->theme=theme;state->kind=kind;state->chinese=chinese;
 if(!SetWindowSubclass(hwnd,InlineEdit::proc,0xD4588,reinterpret_cast<DWORD_PTR>(state.get())))return false;
 state.release();removeInputEdges(hwnd);
 // Native single-line EDIT lays its glyphs out at the client top. Center
 // the actual native line box in its original row, so active and idle text
 // share the same baseline without fake caret/IME or custom text editing.
 if(kind!=InlineKind::shortcut&&!(GetWindowLongPtrW(hwnd,GWL_STYLE)&ES_MULTILINE)){
  RECT row{};if(GetWindowRect(hwnd,&row)){
   MapWindowPoints(HWND_DESKTOP,GetParent(hwnd),reinterpret_cast<POINT*>(&row),2);
   HDC dc=GetDC(hwnd);
   if(dc){
    auto font=reinterpret_cast<HFONT>(SendMessageW(hwnd,WM_GETFONT,0,0));
    auto previous=font?SelectObject(dc,font):nullptr;TEXTMETRICW tm{};
    if(GetTextMetricsW(dc,&tm)){
     const int height=int(row.bottom-row.top),line=(std::min)(height,int(tm.tmHeight)+px(hwnd,2));
     if(line>0&&line<height)SetWindowPos(hwnd,nullptr,row.left,row.top+(height-line)/2,row.right-row.left,line,SWP_NOZORDER|SWP_NOACTIVATE);
    }
    if(previous)SelectObject(dc,previous);ReleaseDC(hwnd,dc);
   }
  }
 }
 SetPropW(hwnd,L"Daste.InlineEdit",reinterpret_cast<HANDLE>(INT_PTR(1)));
 if(kind==InlineKind::number)SetPropW(hwnd,L"Daste.InlineNumber",reinterpret_cast<HANDLE>(INT_PTR(1)));
 if(kind!=InlineKind::shortcut)SendMessageW(hwnd,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(hwnd,kind==InlineKind::number?2:4),px(hwnd,kind==InlineKind::number?2:4)));
 InvalidateRect(hwnd,nullptr,TRUE);return true;
}
}
