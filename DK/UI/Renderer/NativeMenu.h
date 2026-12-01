#pragma once
#include <windows.h>
#include <algorithm>
#include <utility>
#include <vector>
#include <string>
#include "PanelTheme.h"
namespace dk {
// System-managed menu loop, focus, scrolling and command IDs. Owner drawing only.
// Original string menu remains available for high contrast and construction failures.
class NativeMenu {
 struct Entry {std::wstring label;UINT id=0,state=0;bool separator=false;};
 std::vector<Entry> entries_;
 HFONT font_=nullptr;HBRUSH background_=nullptr;HMENU menu_=nullptr;
 UINT dpi_=96;int maxWidth_=320;PanelTheme theme_{};
 static COLORREF rgb(UINT32 v){return RGB((v>>16)&255,(v>>8)&255,v&255);}
 int px(int v)const{return MulDiv(v,dpi_,96);}
 Entry* entry(ULONG_PTR value){
   for(auto& item:entries_)if(reinterpret_cast<ULONG_PTR>(&item)==value)return &item;
   return nullptr;
 }
 void fill(HDC dc,const RECT& r,UINT32 color){SetDCBrushColor(dc,rgb(color));FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));}
public:
 NativeMenu()=default;NativeMenu(const NativeMenu&)=delete;NativeMenu& operator=(const NativeMenu&)=delete;
 ~NativeMenu(){if(menu_)DestroyMenu(menu_);if(font_)DeleteObject(font_);if(background_)DeleteObject(background_);}
 bool prepare(HWND owner,HMENU original,const PanelTheme& theme,bool chinese=false){
   theme_=theme;dpi_=GetDpiForWindow(owner);if(!dpi_)dpi_=96;
   MONITORINFO mi{};mi.cbSize=sizeof(mi);if(GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&mi))
     maxWidth_=(std::max)(px(160),(std::min)(px(410),int(mi.rcWork.right-mi.rcWork.left)-px(16)));
   else maxWidth_=px(320);
   int count=GetMenuItemCount(original);if(count<=0||count>128)return false;
   entries_.reserve(count);
   for(int i=0;i<count;++i){
     MENUITEMINFOW info{};info.cbSize=sizeof(info);info.fMask=MIIM_ID|MIIM_STATE|MIIM_FTYPE|MIIM_SUBMENU;
     if(!GetMenuItemInfoW(original,i,TRUE,&info)||info.hSubMenu||(info.fType&MFT_OWNERDRAW))return false;
     Entry item;item.id=info.wID;item.state=info.fState;item.separator=(info.fType&MFT_SEPARATOR)!=0;
     if(!item.separator){wchar_t label[512]{};if(!GetMenuStringW(original,i,label,512,MF_BYPOSITION))return false;item.label=label;}
     entries_.push_back(std::move(item));
   }
   font_=CreateFontW(-px(13),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,chinese?L"Microsoft YaHei UI":L"Segoe UI");
   background_=CreateSolidBrush(rgb(theme_.card));menu_=CreatePopupMenu();
   if(!font_||!background_||!menu_)return false;
   MENUINFO mi2{};mi2.cbSize=sizeof(mi2);mi2.fMask=MIM_BACKGROUND;mi2.hbrBack=background_;SetMenuInfo(menu_,&mi2);
   for(UINT i=0;i<entries_.size();++i){
     auto& item=entries_[i];MENUITEMINFOW info{};info.cbSize=sizeof(info);info.fMask=MIIM_FTYPE|MIIM_STATE|MIIM_ID|MIIM_DATA;
     info.fType=MFT_OWNERDRAW|(item.separator?MFT_SEPARATOR:0);info.fState=item.state;info.wID=item.id;info.dwItemData=reinterpret_cast<ULONG_PTR>(&item);
     if(!InsertMenuItemW(menu_,i,TRUE,&info))return false;
   }
   return true;
 }
 UINT track(HWND owner,UINT flags,int x,int y){return TrackPopupMenu(menu_,flags,x,y,0,owner,nullptr);}
 bool measure(HWND owner,MEASUREITEMSTRUCT* m){
   if(!m||m->CtlType!=ODT_MENU)return false;auto* item=entry(m->itemData);if(!item)return false;
   m->itemHeight=px(item->separator?9:32);m->itemWidth=px(210);
   if(!item->separator){
     HDC dc=GetDC(owner);if(dc){auto old=SelectObject(dc,font_);SIZE size{};GetTextExtentPoint32W(dc,item->label.c_str(),static_cast<int>(item->label.size()),&size);if(old)SelectObject(dc,old);ReleaseDC(owner,dc);
       m->itemWidth=(std::min)(maxWidth_,(std::max)(px(200),static_cast<int>(size.cx)+px(66)));}
   }
   return true;
 }
 bool draw(DRAWITEMSTRUCT* d){
   if(!d||d->CtlType!=ODT_MENU)return false;auto* item=entry(d->itemData);if(!item)return false;
   HDC dc=d->hDC;RECT r=d->rcItem;int saved=SaveDC(dc);if(!saved)return false;
   fill(dc,r,theme_.card);
   if(item->separator){RECT line{r.left+px(12),(r.top+r.bottom)/2,r.right-px(12),(r.top+r.bottom)/2+1};fill(dc,line,theme_.line);}
   else{
     bool disabled=(d->itemState&(ODS_DISABLED|ODS_GRAYED))!=0;
     bool selected=(d->itemState&ODS_SELECTED)!=0&&!disabled;
     if(selected){RECT hl{r.left+px(4),r.top+px(2),r.right-px(4),r.bottom-px(2)};SetDCBrushColor(dc,rgb(theme_.active));SelectObject(dc,GetStockObject(DC_BRUSH));SelectObject(dc,GetStockObject(NULL_PEN));RoundRect(dc,hl.left,hl.top,hl.right,hl.bottom,px(8),px(8));}
     SelectObject(dc,font_);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,rgb(disabled?theme_.cardMuted:theme_.ink));
     RECT label{r.left+px(38),r.top,r.right-px(14),r.bottom};
     DrawTextW(dc,item->label.c_str(),static_cast<int>(item->label.size()),&label,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
     if((d->itemState&ODS_CHECKED)||(item->state&MFS_CHECKED)){
       SetDCPenColor(dc,rgb(theme_.selection));SelectObject(dc,GetStockObject(DC_PEN));int y=(r.top+r.bottom)/2;MoveToEx(dc,r.left+px(12),y,nullptr);LineTo(dc,r.left+px(16),y+px(4));LineTo(dc,r.left+px(23),y-px(5));
     }else{
       SetDCPenColor(dc,rgb(disabled?theme_.line:theme_.cardMuted));SelectObject(dc,GetStockObject(DC_PEN));SelectObject(dc,GetStockObject(NULL_BRUSH));
       int x=r.left+px(12),y=(r.top+r.bottom)/2;
       if(item->id==5){MoveToEx(dc,x,y-px(5),nullptr);LineTo(dc,x+px(12),y-px(5));MoveToEx(dc,x+px(2),y-px(3),nullptr);LineTo(dc,x+px(3),y+px(6));LineTo(dc,x+px(9),y+px(6));LineTo(dc,x+px(10),y-px(3));}
       else if(item->id==3){RoundRect(dc,x,y-px(4),x+px(10),y+px(7),px(3),px(3));MoveToEx(dc,x+px(4),y-px(6),nullptr);LineTo(dc,x+px(13),y-px(6));LineTo(dc,x+px(13),y+px(3));}
       else if(item->id==1||item->id==2){RoundRect(dc,x,y-px(6),x+px(12),y+px(6),px(3),px(3));MoveToEx(dc,x+px(3),y,nullptr);LineTo(dc,x+px(9),y);}
       else if(item->id==4){Ellipse(dc,x,y-px(5),x+px(13),y+px(5));Ellipse(dc,x+px(5),y-px(2),x+px(9),y+px(2));}
       else if(item->id==8){MoveToEx(dc,x,y+px(5),nullptr);LineTo(dc,x+px(11),y-px(6));LineTo(dc,x+px(13),y-px(4));LineTo(dc,x+px(2),y+px(7));LineTo(dc,x,y+px(5));}
       else {RoundRect(dc,x+px(1),y-px(5),x+px(12),y+px(5),px(4),px(4));}
     }
   }
   RestoreDC(dc,saved);return true;
 }
};
}
