#pragma once
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <dwrite.h>
#pragma comment(lib,"dwmapi.lib")
#pragma comment(lib,"dwrite.lib")
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>
#include <memory>
#include <string>
#include "PanelTheme.h"
#include "PopupMaterialPolicy.h"
#include "../Localization.h"
#include "AcrylicLayer.h"
#include "FirstFrame.h"
#include "WindowsDisplayCapability.h"
#include "../Motion/FrameClock.h"
#include "../Layout/ButtonSpacing.h"
namespace dk {
// System-managed menu loop, focus, scrolling and command IDs. Owner drawing only.
// Original string menu remains available for high contrast and construction failures.
class NativeMenu {
 struct Entry {std::wstring label;UINT id=0,state=0;bool separator=false;std::vector<Entry> children;ULONG_PTR style=0;};
 std::vector<Entry> entries_;
 std::unique_ptr<NativeMenu> child_;
 NativeMenu* parent_=nullptr;NativeMenu* pendingPane_=nullptr;NativeMenu* pressedPane_=nullptr;
 int childIndex_=-1,pendingRow_=-1;
 POINT lastPointer_{};bool pointerSeen_=false; // root only: last pointer position over the menu
 static constexpr UINT_PTR hoverTimer_=0xDA5E;
 // Short entrance fade of the menu contents over the material. Off unless
 // the owner opts in (panel animations on), never on the GDI fallback.
 static constexpr UINT revealMessage_=WM_APP+176;static constexpr UINT_PTR revealTimer_=0xDA5F;
 bool entrance_=false;dk::motion::Tween reveal_;dk::motion::FrameClock revealClock_;
 void revealFrame(HWND hwnd){revealClock_.acknowledge();reveal_.value(dk::motion::nowMs());if(!reveal_.active())revealClock_.disarm();InvalidateRect(hwnd,nullptr,FALSE);}
 // The tray menu is as wide as its longest label; card and settings menus keep
 // the wider common minimum.
 bool fitLabels_=false;
 // Longest time a menu stays hidden for its glass; then it opens without it.
 static constexpr DWORD glassWaitMs_=300;
 static constexpr int fitMinimum_=168;
 HMENU original_=nullptr;bool nested_=false,hdrRequested_=false,scrollable_=false;int first_=0;
 // Last actual paint in this process (UI thread only); 0 not yet painted,
 // 1 SDR, 2 FP16. Root and descendant reports are independent.
 inline static int lastRootOutput_=0,lastChildOutput_=0;
 HFONT font_=nullptr;HBRUSH background_=nullptr;HMENU menu_=nullptr;
 UINT dpi_=96;int maxWidth_=320;PanelTheme theme_{};int rowHeight_=32,fontSize_=13,radius_=8,highlightRadius_=4;
 HWND popup_=nullptr,owner_=nullptr;int hover_=-1,pressed_=-1,popupWidth_=0,popupHeight_=0;bool finished_=false;UINT chosen_=0;
 std::vector<RECT> rows_;
 AcrylicLayer acrylic_;bool wantsMaterial_=false,dark_=false;int materialMode_=3;unsigned overlayAlpha_=196;
 // On the material path labels and the hover plate are drawn with
 // Direct2D/DirectWrite over the glass: grayscale antialiasing with real
 // per-pixel alpha. GDI ClearType text there left colour fringes and an
 // opaque halo of the surface colour around every glyph, and GDI hinting
 // flattened the CJK glyphs. The GDI path keeps drawing everything itself.
 bool gdiLabels_=true;
 Microsoft::WRL::ComPtr<IDWriteFactory> write_;Microsoft::WRL::ComPtr<IDWriteTextFormat> labelFormat_,iconFormat_;
 const wchar_t* iconFamily_=nullptr;bool iconFamilyKnown_=false;
 bool writeFactory(){return write_||SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(write_.GetAddressOf())));}
 // Windows' own icon font; the older name covers Windows 10. Null leaves the column empty.
 const wchar_t* iconFamily(){
   if(iconFamilyKnown_)return iconFamily_;
   if(!writeFactory())return nullptr;
   iconFamilyKnown_=true;Microsoft::WRL::ComPtr<IDWriteFontCollection> fonts;
   if(SUCCEEDED(write_->GetSystemFontCollection(fonts.GetAddressOf())))for(auto* name:{L"Segoe Fluent Icons",L"Segoe MDL2 Assets"}){
    UINT32 index=0;BOOL exists=FALSE;if(SUCCEEDED(fonts->FindFamilyName(name,&index,&exists))&&exists){iconFamily_=name;break;}
   }
   return iconFamily_;
 }
 bool iconFormat(){
   if(iconFormat_)return true;
   const auto* family=iconFamily();
   if(!family||FAILED(write_->CreateTextFormat(family,nullptr,DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,static_cast<float>(iconSize_),L"",iconFormat_.GetAddressOf())))return false;
   iconFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);iconFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);return true;
 }
 static constexpr int iconSize_=14;
 RECT iconRect(const RECT& r)const{return {r.left+px(8),r.top,r.left+px(28),r.bottom};}
 // Derived from the spacing layer: label ink starts one icon gap after
 // the icon column, right visual padding is the compact padX.
 int labelLeftDip()const{return 28+static_cast<int>(std::ceil(
   buttonSpacing(static_cast<float>(fontSize_),ButtonDensity::compact).iconGap));}
 int rightPadDip()const{return static_cast<int>(std::ceil(
   buttonSpacing(static_cast<float>(fontSize_),ButtonDensity::compact).padX));}
 // A checked row shows the check mark in place of its icon, like the card menu.
 static wchar_t iconGlyph(const Entry& item){return (item.state&MFS_CHECKED)?wchar_t(0xE73E):static_cast<wchar_t>(item.style&0xffff);}
 UINT32 iconColor(const Entry& item,bool disabled)const{
   return disabled?theme_.line:(item.state&MFS_CHECKED)?theme_.selection:dangerous(item)?labelColor(item,false):theme_.cardMuted;
 }
 // Without item data this is a card menu, where command 5 is Delete.
 static bool dangerous(const Entry& item){return item.style?(item.style&destructive)!=0:item.id==5;}
 bool labelFormat(){
   if(labelFormat_)return true;
   if(!writeFactory())return false;
   const wchar_t* family=L"Microsoft YaHei";
   Microsoft::WRL::ComPtr<IDWriteFontCollection> fonts;
   if(SUCCEEDED(write_->GetSystemFontCollection(fonts.GetAddressOf()))){UINT32 index=0;BOOL exists=FALSE;if(FAILED(fonts->FindFamilyName(family,&index,&exists))||!exists)family=L"Microsoft YaHei UI";}
   if(FAILED(write_->CreateTextFormat(family,nullptr,DWRITE_FONT_WEIGHT_SEMI_BOLD,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,static_cast<float>(fontSize_),L"zh-CN",labelFormat_.GetAddressOf())))return false;
   labelFormat_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
   labelFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR); // ink layer centres
   DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};Microsoft::WRL::ComPtr<IDWriteInlineObject> sign;
   if(SUCCEEDED(write_->CreateEllipsisTrimmingSign(labelFormat_.Get(),sign.GetAddressOf())))labelFormat_->SetTrimming(&trim,sign.Get());
   return true;
 }
 // Menu strings carry Win32 mnemonics: "&&" is a literal ampersand and a
 // single "&" only marks the access key, which DrawText hides.
 static std::wstring visibleLabel(const std::wstring& label){
   std::wstring out;out.reserve(label.size());
   for(size_t i=0;i<label.size();++i){if(label[i]==L'&'){if(i+1<label.size()&&label[i+1]==L'&'){out+=L'&';++i;}continue;}out+=label[i];}
   return out;
 }
 UINT32 labelColor(const Entry& item,bool disabled)const{
   return disabled?theme_.cardMuted:dangerous(item)?(theme_.card==darkPanel.card?0xffb347:theme_.card==lightPanel.card?0xa34400:theme_.selection):theme_.ink;
 }
 RECT labelRect(const Entry& item,const RECT& r)const{RECT label{r.left+px(labelLeftDip()),r.top,r.right-px(rightPadDip()),r.bottom};if(!item.children.empty())label.right-=px(16);return label;}
 // The hover plate lies under the icons: the card menu's icons come from the
 // DIB, and a plate drawn after them would hide the icon of the selected row.
 void drawHighlight(ID2D1DeviceContext* target,float opacity){
   if(!enabled(hover_)||hover_>=static_cast<int>(rows_.size()))return;
   const auto& r=rows_[hover_];if(r.bottom<=r.top)return;
   // Light surfaces are white, so the plate is a soft shade of the ink.
   Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
   if(FAILED(target->CreateSolidColorBrush(D2D1::ColorF(dark_?theme_.active:theme_.ink,(dark_?.9f:.075f)*opacity),brush.GetAddressOf())))return;
   const float scale=96.f/static_cast<float>(dpi_),radius=static_cast<float>(highlightRadius_);
   const auto plate=D2D1::RectF((r.left+px(4))*scale,(r.top+px(2))*scale,(r.right-px(4))*scale,(r.bottom-px(2))*scale);
   target->FillRoundedRectangle(D2D1::RoundedRect(plate,radius,radius),brush.Get());
 }
 // Measured ink of a menu string/glyph in DIP, relative to a layout box
 // of w x h DIP created leading/near. False when DirectWrite is absent.
 bool inkLayout(IDWriteTextFormat* format,const std::wstring& text,float w,float h,
                InkBounds& ink,Microsoft::WRL::ComPtr<IDWriteTextLayout>& layout){
   if(!format||FAILED(write_->CreateTextLayout(text.c_str(),static_cast<UINT32>(text.size()),
       format,w,h,layout.GetAddressOf())))return false;
   layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
   layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
   DWRITE_OVERHANG_METRICS overhang{};
   if(FAILED(layout->GetOverhangMetrics(&overhang)))return false;
   ink={-overhang.left,-overhang.top,w+overhang.right,h+overhang.bottom};
   return true;
 }
 void drawOverlay(ID2D1DeviceContext* target,float opacity){
   Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush;
   if(FAILED(target->CreateSolidColorBrush(D2D1::ColorF(0,0.f),brush.GetAddressOf())))return;
   const float scale=96.f/static_cast<float>(dpi_);
   auto dip=[&](const RECT& r){return D2D1::RectF(r.left*scale,r.top*scale,r.right*scale,r.bottom*scale);};
   auto color=[&](UINT32 rgb,float alpha){brush->SetColor(D2D1::ColorF(rgb,alpha*opacity));};
   target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
   for(int i=0;i<static_cast<int>(entries_.size())&&i<static_cast<int>(rows_.size());++i){
     const auto& r=rows_[i];const auto& e=entries_[i];if(r.bottom<=r.top||e.separator)continue;
     const bool disabled=(e.state&(MFS_DISABLED|MFS_GRAYED))!=0;
     color(labelColor(e,disabled),1.f);
     const auto text=visibleLabel(e.label);
     // One ink correction per element: label ink left-aligned and
     // vertically centred in the row, Segoe glyph ink centred in its
     // column, submenu arrow ink centred in its box. Origins snapped
     // once to the physical pixel grid at the effective DPI.
     auto drawInk=[&](IDWriteTextFormat* format,const std::wstring& value,RECT box,int alignX){
       const auto rect=dip(box);const float w=rect.right-rect.left,h=rect.bottom-rect.top;
       InkBounds ink{};Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
       if(!inkLayout(format,value,w,h,ink,layout)){
         target->DrawText(value.c_str(),static_cast<UINT32>(value.size()),format,rect,brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);return;
       }
       const auto origin=inkOrigin(w,h,ink,alignX,0);
       const float scale=static_cast<float>(dpi_)/96.f;
       target->PushAxisAlignedClip(rect,D2D1_ANTIALIAS_MODE_ALIASED);
       target->DrawTextLayout(D2D1::Point2F(snapToPixelGrid(rect.left+origin.x,scale),
                                            snapToPixelGrid(rect.top+origin.y,scale)),
                              layout.Get(),brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
       target->PopAxisAlignedClip();
     };
     drawInk(labelFormat_.Get(),text,labelRect(e,r),-1);
     if(const wchar_t glyph=e.style?iconGlyph(e):0;glyph&&iconFormat()){
       color(iconColor(e,disabled),1.f);
       drawInk(iconFormat_.Get(),std::wstring(1,glyph),iconRect(r),0);
     }
     if(!e.children.empty()){color(theme_.ink,1.f);RECT arrow{r.right-px(26),r.top,r.right-px(8),r.bottom};drawInk(labelFormat_.Get(),L"\u203a",arrow,0);}
   }
   if(scrollable_){
     color(theme_.cardMuted,1.f);
     RECT up{0,0,popupWidth_,px(20)},down{0,popupHeight_-px(20),popupWidth_,popupHeight_};
     auto arrow=[&](const wchar_t* glyph,RECT box){
       const auto rect=dip(box);const float w=rect.right-rect.left,h=rect.bottom-rect.top;
       InkBounds ink{};Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
       if(inkLayout(labelFormat_.Get(),glyph,w,h,ink,layout)){
         const auto origin=inkOrigin(w,h,ink,0,0);
         target->DrawTextLayout(D2D1::Point2F(rect.left+origin.x,rect.top+origin.y),layout.Get(),brush.Get());
       }
     };
     if(first_>0)arrow(L"\u25b2",up);
     if(!rows_.empty()&&rows_.back().bottom<=rows_.back().top)arrow(L"\u25bc",down);
   }
 }
 static COLORREF rgb(UINT32 v){return RGB((v>>16)&255,(v>>8)&255,v&255);}
 int px(int v)const{return MulDiv(v,dpi_,96);}
 Entry* entry(ULONG_PTR value){
   for(auto& item:entries_)if(reinterpret_cast<ULONG_PTR>(&item)==value)return &item;
   return nullptr;
 }
 void fill(HDC dc,const RECT& r,UINT32 color){SetDCBrushColor(dc,rgb(color));FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));}
 bool enabled(int i)const noexcept{return i>=0&&i<static_cast<int>(entries_.size())&&!entries_[i].separator&&!(entries_[i].state&(MFS_DISABLED|MFS_GRAYED));}
 int rowAt(int x,int y)const noexcept{
   for(int i=0;i<static_cast<int>(rows_.size());++i){auto r=rows_[i];if(x>=r.left&&x<r.right&&y>=r.top&&y<r.bottom&&enabled(i))return i;}return -1;
 }
 void setHover(int i){if(i!=hover_){hover_=i;if(popup_)InvalidateRect(popup_,nullptr,FALSE);}}
 void layoutRows(){
   rows_.assign(entries_.size(),RECT{});int top=px(scrollable_?20:6);
   for(int i=first_;i<static_cast<int>(entries_.size());++i){
     int h=px(entries_[i].separator?9:rowHeight_);if(top+h>popupHeight_-px(scrollable_?20:6))break;
     rows_[i]={px(6),top,popupWidth_-px(6),top+h};top+=h;
   }
 }
 void scroll(int delta){
   int n=static_cast<int>(entries_.size());if(!n)return;
   if(!scrollable_)return;
   int last=n-1,h=0,space=popupHeight_-2*px(20);
   for(int i=n-1;i>=0;--i){int row=px(entries_[i].separator?9:rowHeight_);if(h+row>space)break;h+=row;last=i;}
   int next=(std::max)(0,(std::min)(last,first_+delta));
   if(next!=first_){closeChild();first_=next;hover_=pressed_=-1;layoutRows();InvalidateRect(popup_,nullptr,FALSE);}
 }
 void ensureVisible(int i){
   if(i<0||i>=static_cast<int>(entries_.size()))return;
   if(i<first_){first_=i;layoutRows();}
   while(rows_[i].bottom<=rows_[i].top&&first_<i){++first_;layoutRows();}
 }
 HWND glassWindow()const{return acrylic_.refracting()?acrylic_.backdropWindow():nullptr;}
 void startMaterial(bool allowHdr=true){
   acrylic_.reset();if(!wantsMaterial_||!popup_)return;
   acrylic_.nativeParameters(theme_.bg,12,65);
   acrylic_.configureMenuSurface(static_cast<float>(radius_));
   auto white=hdrRequested_&&allowHdr?display::calibratedWhite(display::query(MonitorFromWindow(popup_,MONITOR_DEFAULTTONEAREST)).capability):0u;
   if(white&&acrylic_.start(popup_,popupWidth_,popupHeight_,static_cast<float>(dpi_),dark_,materialMode_,true,false,white))return;
   acrylic_.start(popup_,popupWidth_,popupHeight_,static_cast<float>(dpi_),dark_,materialMode_);
 }
 void applySolidCorner(HWND hwnd)const noexcept{
   if(!hwnd)return;
   SetWindowRgn(hwnd,nullptr,FALSE);
   DWMNCRENDERINGPOLICY policy=DWMNCRP_USEWINDOWSTYLE;
   DwmSetWindowAttribute(hwnd,DWMWA_NCRENDERING_POLICY,&policy,sizeof(policy));
   DWORD corner=2;
   if(FAILED(DwmSetWindowAttribute(hwnd,33,&corner,sizeof(corner)))){
     HRGN region=CreateRoundRectRgn(0,0,popupWidth_+1,popupHeight_+1,px(2*radius_),px(2*radius_));
     if(region&&!SetWindowRgn(hwnd,region,FALSE))DeleteObject(region);
   }
 }
 NativeMenu& root(){return parent_?parent_->root():*this;}
 NativeMenu* deepest(){return child_?child_->deepest():this;}
 void cancelHover(){
   auto& r=root();if(r.popup_)KillTimer(r.popup_,hoverTimer_);r.pendingPane_=nullptr;r.pendingRow_=-1;
 }
 void closeChild(){
   cancelHover();
   if(child_){auto& r=root();for(auto* p=child_.get();p;p=p->child_.get())if(r.pressedPane_==p)r.pressedPane_=nullptr;
    child_.reset();childIndex_=-1;if(popup_){RemovePropW(popup_,L"Daste.MenuChild");InvalidateRect(popup_,nullptr,FALSE);}}
 }
 void openChild(int i,bool keyboard=false){
   if(!enabled(i)||entries_[i].children.empty())return;
   cancelHover();
   if(child_&&childIndex_==i){if(keyboard&&child_->hover_<0)child_->step(1);return;}
   closeChild();ensureVisible(i);
   RECT anchor=rows_[i];POINT pt{anchor.right,anchor.top};ClientToScreen(popup_,&pt);
   auto next=std::make_unique<NativeMenu>();next->parent_=this;next->entries_=entries_[i].children;
   next->dpi_=dpi_;next->maxWidth_=maxWidth_;next->theme_=theme_;next->rowHeight_=rowHeight_;next->fontSize_=fontSize_;next->radius_=radius_;next->highlightRadius_=highlightRadius_;
   next->wantsMaterial_=wantsMaterial_;next->dark_=dark_;next->materialMode_=materialMode_;next->overlayAlpha_=overlayAlpha_;next->hdrRequested_=hdrRequested_;next->entrance_=entrance_;
   next->font_=CreateFontW(-px(fontSize_),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei");
   if(!next->font_||!next->openPopup(owner_,pt.x,pt.y))return;
   childIndex_=i;child_=std::move(next);SetPropW(popup_,L"Daste.MenuChild",reinterpret_cast<HANDLE>(child_->popup_));
   if(keyboard)child_->step(1);
 }
 NativeMenu* hitPane(POINT screen){
   if(child_)if(auto* hit=child_->hitPane(screen))return hit;
   RECT r{};if(popup_&&GetWindowRect(popup_,&r)&&PtInRect(&r,screen))return this;
   return nullptr;
 }
 // The side margins belong to the row beside them, so crossing them on the
 // way to a submenu never counts as leaving its row.
 int rowNear(int x,int y)const noexcept{return rowAt((std::max)(px(6),(std::min)(x,popupWidth_-px(6)-1)),y);}
 int screenRow(POINT screen){ScreenToClient(popup_,&screen);return rowNear(screen.x,screen.y);}
 // True while the pointer moves from `from` to `to` inside the triangle
 // between `from` and the near edge of the open submenu, i.e. toward it.
 bool headingToChild(POINT from,POINT to){
   RECT c{},mine{};if(!child_||!GetWindowRect(child_->popup_,&c)||!GetWindowRect(popup_,&mine))return false;
   if(from.x==to.x&&from.y==to.y)return false;
   const LONG edge=c.left>=(mine.left+mine.right)/2?c.left:c.right;
   const POINT a=from,b{edge,c.top-px(4)},d{edge,c.bottom+px(4)};
   auto side=[](POINT p,POINT q,POINT r){return (long long)(q.x-p.x)*(r.y-p.y)-(long long)(q.y-p.y)*(r.x-p.x);};
   const auto s1=side(a,b,to),s2=side(b,d,to),s3=side(d,a,to);
   return (s1>=0&&s2>=0&&s3>=0)||(s1<=0&&s2<=0&&s3<=0);
 }
 void armHover(NativeMenu* pane,int row){
   auto& r=root();if(r.pendingPane_==pane&&r.pendingRow_==row)return;
   r.cancelHover();r.pendingPane_=pane;r.pendingRow_=row;
   UINT delay=400;SystemParametersInfoW(SPI_GETMENUSHOWDELAY,0,&delay,0);
   SetTimer(r.popup_,hoverTimer_,(std::max)(100u,(std::min)(delay,800u)),nullptr);
 }
 // Like Windows menus: a submenu opens after a short pause on its row and
 // stays open while the pointer crosses other rows on the way to it; it
 // closes only once the pointer rests on another row.
 void hoverAt(POINT screen){
   auto& r=root();const POINT from=r.lastPointer_;const bool moved=r.pointerSeen_;
   r.lastPointer_=screen;r.pointerSeen_=true;
   auto* pane=r.hitPane(screen);
   if(!pane){r.cancelHover();return;}
   int i=pane->screenRow(screen);
   // Inside a submenu: its parent rows stay on the item that opened it.
   for(auto* p=pane;p->parent_;p=p->parent_)p->parent_->setHover(p->parent_->childIndex_);
   if(r.pendingPane_&&r.pendingPane_!=pane)for(auto* p=pane->parent_;p;p=p->parent_)if(p==r.pendingPane_){r.cancelHover();break;}
   if(pane->child_){
     if(i==pane->childIndex_){if(r.pendingPane_==pane)r.cancelHover();pane->setHover(i);return;}
     if(!(moved&&pane->headingToChild(from,screen)))pane->setHover(i);
     armHover(pane,i);
     return;
   }
   if(i!=pane->hover_){if(r.pendingPane_==pane)r.cancelHover();pane->setHover(i);}
   // Leaving and re-entering the same row must re-arm the hover timer.
   if(pane->enabled(i)&&!pane->entries_[i].children.empty())armHover(pane,i);
 }
 // The pointer rested: settle on the row under it.
 void hoverElapsed(){
   auto* pane=pendingPane_;int row=pendingRow_;cancelHover();if(!pane)return;
   if(!pointerSeen_||hitPane(lastPointer_)!=pane||pane->screenRow(lastPointer_)!=row)return;
   if(pane->child_&&pane->childIndex_!=row)pane->closeChild();
   pane->setHover(row);
   if(pane->enabled(row)&&!pane->entries_[row].children.empty())pane->openChild(row);
 }
 void activate(int i,bool keyboard=false){
   if(!enabled(i))return;
   if(entries_[i].children.empty()){root().finish(entries_[i].id);return;}
   openChild(i,keyboard);
 }
 void pointerDown(POINT screen){
   auto& r=root();r.cancelHover();auto* pane=r.hitPane(screen);
   if(!pane){r.finish();return;}
   POINT local=screen;ScreenToClient(pane->popup_,&local);
   if(pane->scrollable_&&(local.y<pane->px(20)||local.y>=pane->popupHeight_-pane->px(20))){
    pane->scroll(local.y<pane->px(20)?-1:1);r.pressedPane_=nullptr;return;
   }
   pane->pressed_=pane->rowNear(local.x,local.y);r.pressedPane_=pane;
 }
 void pointerUp(POINT screen){
   auto& r=root();auto* pane=r.hitPane(screen);auto* pressed=r.pressedPane_;r.pressedPane_=nullptr;
   if(!pressed)return;int before=pressed->pressed_;pressed->pressed_=-1;
   if(pane==pressed&&before>=0&&pane->screenRow(screen)==before)pane->activate(before);
 }
 void key(WPARAM vk){
   auto& r=root();r.cancelHover();auto* pane=r.deepest();
   if(vk==VK_ESCAPE||vk==VK_LEFT){if(pane->parent_)pane->parent_->closeChild();else if(vk==VK_ESCAPE)r.finish();return;}
   if(vk==VK_RIGHT){if(pane->enabled(pane->hover_)&&!pane->entries_[pane->hover_].children.empty())pane->activate(pane->hover_,true);return;}
   if(vk==VK_DOWN||vk==VK_UP){pane->step(vk==VK_DOWN?1:-1);return;}
   if(vk==VK_HOME||vk==VK_END){pane->hover_=-1;pane->step(vk==VK_HOME?1:-1);return;}
   if(vk==VK_RETURN||vk==VK_SPACE)pane->activate(pane->hover_,true);
 }
 void step(int delta){
   if(entries_.empty())return;int n=static_cast<int>(entries_.size()),i=hover_;
   if(i<0)i=delta>0?-1:0;
   for(int k=0;k<n;++k){i=(i+delta+n)%n;if(enabled(i)){ensureVisible(i);setHover(i);return;}}
 }
 void finish(UINT result=0){if(parent_){root().finish(result);return;}if(finished_)return;cancelHover();finished_=true;chosen_=result;if(popup_&&GetCapture()==popup_)ReleaseCapture();}
 // One paint implementation for live display and Win32 window capture.
 void paintPopup(HWND hwnd,HDC dc){
   if(!dc)return;
   RECT bounds{};GetClientRect(hwnd,&bounds);fill(dc,bounds,theme_.card);
   for(int i=0;i<static_cast<int>(entries_.size())&&i<static_cast<int>(rows_.size());++i){
     if(rows_[i].bottom<=rows_[i].top)continue;auto& e=entries_[i];DRAWITEMSTRUCT d{};d.CtlType=ODT_MENU;d.itemID=e.id;d.hDC=dc;d.rcItem=rows_[i];d.itemData=reinterpret_cast<ULONG_PTR>(&e);
     if(i==hover_)d.itemState|=ODS_SELECTED;if(e.state&(MFS_DISABLED|MFS_GRAYED))d.itemState|=ODS_DISABLED;if(e.state&MFS_CHECKED)d.itemState|=ODS_CHECKED;
     draw(&d);
   }
   if(scrollable_&&gdiLabels_){int saved=SaveDC(dc);SelectObject(dc,font_);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,rgb(theme_.cardMuted));
    RECT up{0,0,popupWidth_,px(20)},down{0,popupHeight_-px(20),popupWidth_,popupHeight_};
    if(first_>0)DrawTextW(dc,L"▲",1,&up,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    if(!rows_.empty()&&rows_.back().bottom<=rows_.back().top)DrawTextW(dc,L"▼",1,&down,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    if(saved)RestoreDC(dc,saved);
   }
 }
 // Paint real menu contents into a bounded DIB, then composite onto
 // the actual DWM Acrylic surface. Solid PrintWindow path stays deterministic.
 bool paintMaterial(HWND hwnd,HDC reference){
   auto* target=acrylic_.context();if(!target||popupWidth_<=0||popupHeight_<=0||popupWidth_>1600||popupHeight_>2400)return false;
   HDC dc=CreateCompatibleDC(reference);if(!dc)return false;
   BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=popupWidth_;info.bmiHeader.biHeight=-popupHeight_;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
   void* raw=nullptr;HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&raw,nullptr,0);
   if(!bitmap||!raw){if(bitmap)DeleteObject(bitmap);DeleteDC(dc);return false;}
   auto previous=SelectObject(dc,bitmap);if(!previous||previous==HGDI_ERROR){DeleteObject(bitmap);DeleteDC(dc);return false;}
   gdiLabels_=!labelFormat();paintPopup(hwnd,dc);GdiFlush();
   auto* pixels=static_cast<unsigned char*>(raw);const auto count=static_cast<size_t>(popupWidth_)*popupHeight_;
   // Only icons and separators remain in the DIB; the rounded card tint and
   // border are drawn natively by Direct2D so corners stay single-layer and AA.
   for(size_t i=0;i<count;++i){auto* px=pixels+4*i;auto rgb=(UINT32(px[2])<<16)|(UINT32(px[1])<<8)|px[0];if(rgb==theme_.card){px[0]=px[1]=px[2]=px[3]=0;}else{px[3]=255u;}}
   Microsoft::WRL::ComPtr<ID2D1Bitmap> image;
   auto properties=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),static_cast<float>(dpi_),static_cast<float>(dpi_));
   auto hr=static_cast<ID2D1RenderTarget*>(target)->CreateBitmap(D2D1::SizeU(popupWidth_,popupHeight_),raw,popupWidth_*4,properties,image.GetAddressOf());
   SelectObject(dc,previous);DeleteObject(bitmap);DeleteDC(dc);
   if(FAILED(hr))return false;
   target->BeginDraw();target->Clear(D2D1::ColorF(0,0.f));
   target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
   auto size=target->GetSize();const float opacity=reveal_.active()?.4f+.6f*reveal_.value(dk::motion::nowMs()):1.f;
   const float corner=(std::min)({static_cast<float>(radius_),size.width*.5f,size.height*.5f});
   // The elevation outline lies on the outermost pixels of the glass: the tint starts
   // inside it and the menu's own hairline, which would cover it, is left out.
   const float outline=std::floor(acrylic_.outlineDip()*dpi_/96.f+.5f)*96.f/dpi_;
   const float inner=(std::max)(0.f,corner-outline);
   Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> bgBrush;
   const bool styled=acrylic_.glassStyleDrawn()&&!gdiLabels_;
   const auto veil=styled&&dark_?theme_.bg:theme_.card;
   const auto veilAlpha=static_cast<float>(styled?popupStyledOverlayAlpha:overlayAlpha_)/255.f;
   if(SUCCEEDED(target->CreateSolidColorBrush(D2D1::ColorF(veil,veilAlpha*opacity),bgBrush.GetAddressOf()))){
    target->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(outline,outline,size.width-outline,size.height-outline),inner,inner),bgBrush.Get());
   }
   if(!gdiLabels_)drawHighlight(target,opacity);
   static_cast<ID2D1RenderTarget*>(target)->DrawBitmap(image.Get(),D2D1::RectF(0,0,size.width,size.height),opacity,D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
   if(!gdiLabels_)drawOverlay(target,opacity);
   if(bgBrush&&corner>0.f&&outline<=0.f){
    bgBrush->SetColor(D2D1::ColorF(dark_?0xffffffu:0x000000u,(dark_?.12f:.10f)*opacity));
    const float strokeR=(std::max)(0.f,corner-.5f);
    target->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(.5f,.5f,size.width-.5f,size.height-.5f),strokeR,strokeR),bgBrush.Get(),1.f);
   }
   gdiLabels_=true;
   if(FAILED(target->EndDraw())||FAILED(acrylic_.present()))return false;
   return true;
 }
 static LRESULT CALLBACK popupProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
   auto* self=reinterpret_cast<NativeMenu*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
   if(msg==WM_NCCREATE){self=static_cast<NativeMenu*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
   if(!self)return DefWindowProcW(hwnd,msg,wp,lp);
   switch(msg){
   case WM_ERASEBKGND:
     if(GetPropW(hwnd,L"Daste.LensAlphaEnabled")){RECT r{};GetClientRect(hwnd,&r);PatBlt(reinterpret_cast<HDC>(wp),0,0,r.right,r.bottom,BLACKNESS);}
     return 1;
   case WM_PAINT:{
     PAINTSTRUCT ps{};HDC dc=BeginPaint(hwnd,&ps);const bool wasHdr=self->acrylic_.hdrActive();bool material=self->paintMaterial(hwnd,dc);if(!material&&wasHdr){self->startMaterial(false);material=self->paintMaterial(hwnd,dc);}if(!material){self->acrylic_.reset();self->applySolidCorner(hwnd);self->paintPopup(hwnd,dc);}SetPropW(hwnd,L"Daste.MenuMaterial",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(material?2:1)));const int actualOutput=material&&self->acrylic_.hdrActive()?2:1;
     SetPropW(hwnd,L"Daste.MenuHdrOutput",reinterpret_cast<HANDLE>(INT_PTR(actualOutput)));
     if(self->parent_)lastChildOutput_=actualOutput;else lastRootOutput_=actualOutput;if(material)SetPropW(hwnd,L"Daste.MenuBackdrop",reinterpret_cast<HANDLE>(INT_PTR(self->materialMode_)));else RemovePropW(hwnd,L"Daste.MenuBackdrop");
     EndPaint(hwnd,&ps);if(self->owner_)SetPropW(self->owner_,L"Daste.MenuPainted",reinterpret_cast<HANDLE>(1));return 0;
   }
   case WM_PRINT:case WM_PRINTCLIENT:
     self->paintPopup(hwnd,reinterpret_cast<HDC>(wp));return 0;
   case WM_MOUSEMOVE:{
     // Windows also sends this without any movement, e.g. when the popup
     // appears under the pointer. That must not undo a keyboard selection.
     POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(hwnd,&pt);auto& r=self->root();
     if(r.pointerSeen_&&pt.x==r.lastPointer_.x&&pt.y==r.lastPointer_.y)return 0;
     r.hoverAt(pt);return 0;}
   case WM_MOUSEWHEEL:{POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};if(auto* pane=self->root().hitPane(pt))pane->scroll(GET_WHEEL_DELTA_WPARAM(wp)>0?-3:3);return 0;}
   case WM_LBUTTONDOWN:case WM_RBUTTONDOWN:{POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(hwnd,&pt);self->root().pointerDown(pt);return 0;}
   case WM_LBUTTONUP:case WM_RBUTTONUP:{POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(hwnd,&pt);self->root().pointerUp(pt);return 0;}
   case revealMessage_:self->revealFrame(hwnd);return 0;
   case WM_DESTROY:self->revealClock_.release();break;
   case WM_TIMER:if(self->revealClock_.isFallback(wp)){self->revealFrame(hwnd);return 0;}if(!self->parent_&&wp==hoverTimer_){self->hoverElapsed();return 0;}break;
   case WM_KEYDOWN:self->root().key(wp);return 0;
   case WM_MOUSEACTIVATE:if(self->parent_)return MA_NOACTIVATE;break;
   case WM_ACTIVATE:if(!self->parent_&&LOWORD(wp)==WA_INACTIVE){self->finish();return 0;}break;
   case WM_CANCELMODE:case WM_CAPTURECHANGED:if(!self->parent_)self->finish();return 0;
   // A transient popup must not retain the previous display's swap chain
   // or execute a selection against stale monitor coordinates.
   case WM_POWERBROADCAST:
     if(wp!=PBT_APMRESUMEAUTOMATIC)break;
     self->finish();return TRUE;
   case WM_DISPLAYCHANGE:case WM_CLOSE:self->finish();return 0;
   }
   return DefWindowProcW(hwnd,msg,wp,lp);
 }
 bool openPopup(HWND owner,int x,int y){
   // Use the measured work-area bounds, not an arbitrary row count.
   // The real tray resource has 21 rows (14 commands and 7 separators).
   // The prepare() limit of 128 entries still bounds allocation and measurement.
   if(!parent_){RemovePropW(owner,L"Daste.MenuFallbackReason");lastRootOutput_=lastChildOutput_=0;}
   auto fallback=[&](int reason){if(!parent_)SetPropW(owner,L"Daste.MenuFallbackReason",reinterpret_cast<HANDLE>(INT_PTR(reason)));return false;};
   BOOL reader=FALSE;if(SystemParametersInfoW(SPI_GETSCREENREADER,0,&reader,0)&&reader)return fallback(1);
   MONITORINFO mi{};mi.cbSize=sizeof(mi);POINT pt{x,y};
   if(!GetMonitorInfoW(MonitorFromPoint(pt,MONITOR_DEFAULTTONEAREST),&mi))return fallback(2);
   popupWidth_=px(fitLabels_?fitMinimum_:240);
   // Both margins round up at 125 % and 175 %; px(12) is then a pixel short
   // and layoutRows() drops the last row.
   popupHeight_=2*px(6);rows_.clear();
   for(auto& e:entries_){
     MEASUREITEMSTRUCT a{};a.CtlType=ODT_MENU;a.itemData=reinterpret_cast<ULONG_PTR>(&e);if(!measure(owner,&a))return fallback(3);
     popupWidth_=(std::max)(popupWidth_,static_cast<int>(a.itemWidth)+px(12));popupHeight_+=static_cast<int>(a.itemHeight);
   }
   int avail=int(mi.rcWork.bottom-mi.rcWork.top);scrollable_=popupHeight_>avail;
   if(avail<px(rowHeight_+(scrollable_?40:12))||popupWidth_>mi.rcWork.right-mi.rcWork.left)return fallback(4);
   popupHeight_=(std::min)(popupHeight_,avail);first_=0;layoutRows();
   WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.lpfnWndProc=popupProc;cls.lpszClassName=L"DasteModernMenu";cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.style=0;
   if(!RegisterClassW(&cls)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return fallback(5);
   if(parent_){RECT parentBounds{};GetWindowRect(parent_->popup_,&parentBounds);
     x=parentBounds.right-1;if(x+popupWidth_>mi.rcWork.right)x=parentBounds.left-popupWidth_+1;
   }else if(y+popupHeight_>mi.rcWork.bottom)y-=popupHeight_;
   x=(std::max)(int(mi.rcWork.left),(std::min)(x,int(mi.rcWork.right)-popupWidth_));
   y=(std::max)(int(mi.rcWork.top),(std::min)(y,int(mi.rcWork.bottom)-popupHeight_));
   owner_=owner;popup_=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST|(parent_?WS_EX_NOACTIVATE:0),cls.lpszClassName,L"Daste menu",WS_POPUP,x,y,popupWidth_,popupHeight_,parent_?parent_->popup_:owner,nullptr,cls.hInstance,this);
   if(!popup_)return fallback(6);
   SetPropW(popup_,L"Daste.MenuRowCount",reinterpret_cast<HANDLE>(INT_PTR(entries_.size())));
   startMaterial();
   if(!acrylic_.refracting())applySolidCorner(popup_);
   reveal_.reset();
   if(entrance_&&wantsMaterial_&&dk::motion::systemAnimationsEnabled()){reveal_.begin(dk::motion::nowMs(),true,parent_?90:120,dk::motion::decelerate);revealClock_.bind(popup_,revealMessage_,revealTimer_);if(!revealClock_.arm())reveal_.reset();}
   finished_=false;chosen_=0;pressed_=hover_=-1;
   if(!parent_)pointerSeen_=GetCursorPos(&lastPointer_)!=FALSE;
   FirstFrame first;first.hide(popup_,glassWindow());
   if(parent_)ShowWindow(popup_,SW_SHOWNOACTIVATE);
   else{
    ShowWindow(popup_,SW_SHOW);SetActiveWindow(popup_);SetFocus(popup_);SetCapture(popup_);
    if(GetCapture()!=popup_){acrylic_.reset();DestroyWindow(popup_);popup_=nullptr;return fallback(7);}
   }
   UpdateWindow(popup_);
   first.wait([&]{return acrylic_.ready();},[&]{return !root().finished_&&IsWindow(popup_);},glassWaitMs_);
   first.reveal();return true;
 }
public:
 // Item data of menus that bring their own icons: a code point of the system
 // icon font in the low word plus these flags. Item data 0 keeps the drawn
 // icons in draw(), which belong to the card menu's command IDs.
 static constexpr ULONG_PTR ownIcon=0x10000,destructive=0x20000;
 static int lastRootOutput()noexcept{return lastRootOutput_;}
 static int lastChildOutput()noexcept{return lastChildOutput_;}
 static void recordSystemFallback()noexcept{lastRootOutput_=1;lastChildOutput_=0;}
 void cancel(){if(popup_)finish();}
 // Opt in to the short content fade when the owner allows animations.
 void entranceMotion(bool on)noexcept{entrance_=on;}
 NativeMenu()=default;NativeMenu(const NativeMenu&)=delete;NativeMenu& operator=(const NativeMenu&)=delete;
 ~NativeMenu(){child_.reset();FirstFrame::vanish(popup_,glassWindow());acrylic_.reset();if(popup_&&IsWindow(popup_))DestroyWindow(popup_);if(menu_)DestroyMenu(menu_);if(font_)DeleteObject(font_);if(background_)DeleteObject(background_);}
 bool prepare(HWND owner,HMENU original,const PanelTheme& theme,bool chinese=false,int fontSize=13,int rowHeight=32,int radius=8,int highlightRadius=4,bool material=false,bool dark=false,int mode=3,int opacity=77,bool hdrRequested=false,int uiScalePercent=100){
   original_=original;hdrRequested_=hdrRequested;
   materialMode_=popupMaterialMode(material,mode);wantsMaterial_=materialMode_!=0;dark_=dark;overlayAlpha_=popupOverlayAlpha(opacity,dark);
   fontSize_=fontSize;rowHeight_=rowHeight;radius_=radius;highlightRadius_=highlightRadius;
   theme_=theme;
   // Effective DPI = window DPI x UI scale, like the panel; menus used
   // to ignore the 80-125% UI scale and disagreed with it.
   const UINT windowDpi=GetDpiForWindow(owner);
   dpi_=static_cast<UINT>((std::max)(1,MulDiv(int(windowDpi?windowDpi:96),
     (std::max)(80,(std::min)(125,uiScalePercent)),100)));
   MONITORINFO mi{};mi.cbSize=sizeof(mi);if(GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&mi))
     maxWidth_=(std::max)(px(160),(std::min)(px(410),int(mi.rcWork.right-mi.rcWork.left)-px(16)));
   else maxWidth_=px(320);
   int total=0;
   auto read=[&](auto&& self,HMENU source,std::vector<Entry>& out,int depth)->bool{
     int count=GetMenuItemCount(source);if(count<=0||count>128||depth>8||total+count>512)return false;
     total+=count;out.reserve(count);
     for(int i=0;i<count;++i){
       MENUITEMINFOW info{};info.cbSize=sizeof(info);info.fMask=MIIM_ID|MIIM_STATE|MIIM_FTYPE|MIIM_SUBMENU|MIIM_DATA;
       if(!GetMenuItemInfoW(source,i,TRUE,&info)||(info.fType&MFT_OWNERDRAW))return false;
       Entry item;item.id=info.wID;item.state=info.fState;item.style=info.dwItemData;item.separator=(info.fType&MFT_SEPARATOR)!=0;
       if(!item.separator){wchar_t label[512]{};if(!GetMenuStringW(source,i,label,512,MF_BYPOSITION))return false;item.label=chinese?dk::translate(label,true):label;}
       if(info.hSubMenu){nested_=true;if(!self(self,info.hSubMenu,item.children,depth+1))return false;}
       out.push_back(std::move(item));
     }
     return true;
   };
   if(!read(read,original,entries_,0))return false;
   font_=CreateFontW(-px(fontSize_),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei");
   background_=CreateSolidBrush(rgb(theme_.card));menu_=CreatePopupMenu();
   if(!font_||!background_||!menu_)return false;
   if(nested_)return true; // original hierarchy is retained for accessibility fallback.
   MENUINFO mi2{};mi2.cbSize=sizeof(mi2);mi2.fMask=MIM_BACKGROUND;mi2.hbrBack=background_;SetMenuInfo(menu_,&mi2);
   for(UINT i=0;i<entries_.size();++i){
     auto& item=entries_[i];MENUITEMINFOW info{};info.cbSize=sizeof(info);info.fMask=MIIM_FTYPE|MIIM_STATE|MIIM_ID|MIIM_DATA;
     info.fType=MFT_OWNERDRAW|(item.separator?MFT_SEPARATOR:0);info.fState=item.state;info.wID=item.id;info.dwItemData=reinterpret_cast<ULONG_PTR>(&item);
     if(!InsertMenuItemW(menu_,i,TRUE,&info))return false;
   }
   return true;
 }
 // Tray owners do not have the panel's WM_DRAWITEM handlers. Use the
 // original system menu if our custom window cannot be shown.
 bool trackTray(HWND owner,int x,int y,UINT& result){
   fitLabels_=true;
   if(!openPopup(owner,x,y))return false;
   result=runPopup(owner,false);return true;
 }
 UINT track(HWND owner,UINT flags,int x,int y){
   if(!openPopup(owner,x,y)){recordSystemFallback();return TrackPopupMenu(nested_?original_:menu_,flags,x,y,0,owner,nullptr);}
   return runPopup(owner,true);
 }
 // Disposable package smoke: synthetic root/child/grandchild, real windows,
 // root-owned capture, keyboard navigation and unchanged command IDs.
 bool hierarchySelfTest(HWND owner,int x,int y,UINT expected){
   if(!nested_||!openPopup(owner,x,y))return false;
   auto send=[&](WPARAM vk){SendMessageW(popup_,WM_KEYDOWN,vk,0);};
   send(VK_HOME);send(VK_DOWN);send(VK_RIGHT);
   bool ok=child_&&IsWindow(child_->popup_)&&GetCapture()==popup_&&GetPropW(child_->popup_,L"Daste.MenuMaterial");
   // Pointer path to the open submenu: across the row's side margin and,
   // heading toward it, across a neighbouring row. It must stay open.
   if(ok){
     const int open=childIndex_;RECT row=rows_[open],mine{},sub{};GetWindowRect(popup_,&mine);GetWindowRect(child_->popup_,&sub);
     const bool right=sub.left>=(mine.left+mine.right)/2;
     POINT a{(row.left+row.right)/2,(row.top+row.bottom)/2};ClientToScreen(popup_,&a);
     hoverAt(a);ok=child_&&childIndex_==open&&hover_==open;
     POINT margin{right?mine.right-px(3):mine.left+px(3),a.y};
     if(ok){hoverAt(margin);ok=child_&&childIndex_==open&&hover_==open;}
     if(ok&&open+1<static_cast<int>(rows_.size())&&enabled(open+1)){
       RECT next=rows_[open+1];POINT b{right?next.right-px(1):next.left+px(1),next.top+px(2)};ClientToScreen(popup_,&b);
       hoverAt(a);hoverAt(b);ok=child_&&childIndex_==open;
     }
     const int target=child_?child_->hover_:-1;
     if(ok&&target>=0){
       RECT in=child_->rows_[target];POINT c{(in.left+in.right)/2,(in.top+in.bottom)/2};ClientToScreen(child_->popup_,&c);
       hoverAt(c);ok=child_&&childIndex_==open&&hover_==open&&child_->hover_==target&&pendingPane_!=this;
     }
     cancelHover();
   }
   if(ok){send(VK_RIGHT);ok=child_&&child_->child_&&IsWindow(child_->child_->popup_)&&GetCapture()==popup_;}
   if(ok){send(VK_LEFT);ok=child_&&!child_->child_;}
   if(ok){send(VK_RIGHT);ok=child_&&child_->child_;}
   if(ok)send(VK_RETURN);
   if(!finished_){ok=false;finish();}
   return runPopup(owner,true)==expected&&ok;
 }
private:
 UINT runPopup(HWND owner,bool restoreOwner){
   MSG msg{};while(!finished_){int code=GetMessageW(&msg,nullptr,0,0);if(code<=0){if(code==0)PostQuitMessage(static_cast<int>(msg.wParam));finish();break;}TranslateMessage(&msg);DispatchMessageW(&msg);}
   bool restore=GetActiveWindow()==popup_||GetActiveWindow()==owner;closeChild();FirstFrame::vanish(popup_,glassWindow());acrylic_.reset();DestroyWindow(popup_);popup_=nullptr;
   if(restoreOwner&&restore&&IsWindow(owner)){SetActiveWindow(owner);SetFocus(owner);}return chosen_;
 }
public:
 // Width of a label as drawOverlay() draws it, in pixels; 0 when unavailable.
 int layoutWidth(const Entry& item){
   if(!labelFormat())return 0;
   const auto text=visibleLabel(item.label);Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;DWRITE_TEXT_METRICS metrics{};
   if(FAILED(write_->CreateTextLayout(text.c_str(),static_cast<UINT32>(text.size()),labelFormat_.Get(),4096.f,64.f,layout.GetAddressOf()))||FAILED(layout->GetMetrics(&metrics)))return 0;
   DWRITE_OVERHANG_METRICS overhang{};
   const float ink=SUCCEEDED(layout->GetOverhangMetrics(&overhang))
     ?4096.f+overhang.right+overhang.left:metrics.widthIncludingTrailingWhitespace;
   return static_cast<int>((std::max)(ink,metrics.width)*static_cast<float>(dpi_)/96.f+.999f);
 }
 bool measure(HWND owner,MEASUREITEMSTRUCT* m){
   if(!m||m->CtlType!=ODT_MENU)return false;auto* item=entry(m->itemData);if(!item)return false;
   m->itemHeight=px(item->separator?9:rowHeight_);m->itemWidth=fitLabels_?0:px(210);
   if(!item->separator){
     HDC dc=GetDC(owner);if(dc){auto old=SelectObject(dc,font_);SIZE size{};GetTextExtentPoint32W(dc,item->label.c_str(),static_cast<int>(item->label.size()),&size);if(old)SelectObject(dc,old);ReleaseDC(owner,dc);
       // GDI and DirectWrite measure the same label differently; take the
       // wider of the two so neither path truncates. Extra width is the
       // derived geometry: row margins + label-left inset + right pad
       // (+ submenu arrow room), not a magic constant.
       const int textWidth=(std::max)(static_cast<int>(size.cx),layoutWidth(*item));
       const int extra=px(12+labelLeftDip()+rightPadDip()+(item->children.empty()?0:16));
       m->itemWidth=(std::min)(maxWidth_,fitLabels_?textWidth+extra:(std::max)(px(200),textWidth+extra));}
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
     if(selected&&gdiLabels_){RECT hl{r.left+px(4),r.top+px(2),r.right-px(4),r.bottom-px(2)};SetDCBrushColor(dc,rgb(theme_.active));SelectObject(dc,GetStockObject(DC_BRUSH));SelectObject(dc,GetStockObject(NULL_PEN));RoundRect(dc,hl.left,hl.top,hl.right,hl.bottom,px(2*highlightRadius_),px(2*highlightRadius_));}
     // GDI fallback: shift the DrawText box by the same measured-ink
     // correction the DirectWrite path applies, so both paths centre the
     // ink, not the line box. Falls back to DT_VCENTER without DW.
     auto inkShift=[&](IDWriteTextFormat* format,const std::wstring& value,RECT box,int alignX){
       const float scale=96.f/static_cast<float>(dpi_);
       const float w=(box.right-box.left)*scale,h=(box.bottom-box.top)*scale;
       InkBounds ink{};Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
       if(!format||!inkLayout(format,value,w,h,ink,layout))return box;
       const auto origin=inkOrigin(w,h,ink,alignX,0);
       const int dx=static_cast<int>(std::lround(origin.x/scale));
       const int dy=static_cast<int>(std::lround(origin.y/scale));
       return RECT{box.left+dx,box.top+dy,box.right+dx,box.bottom+dy};
     };
     if(gdiLabels_){
      SelectObject(dc,font_);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,rgb(labelColor(*item,disabled)));
      RECT label=inkShift(labelFormat() ? labelFormat_.Get() : nullptr,visibleLabel(item->label),labelRect(*item,r),-1);
      DrawTextW(dc,item->label.c_str(),static_cast<int>(item->label.size()),&label,DT_SINGLELINE|DT_TOP|DT_END_ELLIPSIS);
      if(!item->children.empty()){RECT arrow=inkShift(labelFormat_.Get(),L"\u203a",RECT{r.right-px(26),r.top,r.right-px(8),r.bottom},0);DrawTextW(dc,L"›",1,&arrow,DT_SINGLELINE|DT_TOP);}
     }
     if(item->style){
      const wchar_t glyph=iconGlyph(*item);
      // On the material path drawOverlay() draws the icon with the label.
      if(const auto* family=gdiLabels_&&glyph?iconFamily():nullptr)if(HFONT icons=CreateFontW(-px(iconSize_),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,family)){
       auto previous=SelectObject(dc,icons);SetTextColor(dc,rgb(iconColor(*item,disabled)));
       RECT box=inkShift(iconFormat()?iconFormat_.Get():nullptr,std::wstring(1,glyph),iconRect(r),0);
       DrawTextW(dc,&glyph,1,&box,DT_SINGLELINE|DT_TOP|DT_NOPREFIX);SelectObject(dc,previous);DeleteObject(icons);
      }
     }else if((d->itemState&ODS_CHECKED)||(item->state&MFS_CHECKED)){
       SetDCPenColor(dc,rgb(theme_.selection));SelectObject(dc,GetStockObject(DC_PEN));int y=(r.top+r.bottom)/2;MoveToEx(dc,r.left+px(12),y,nullptr);LineTo(dc,r.left+px(16),y+px(4));LineTo(dc,r.left+px(23),y-px(5));
     }else if(item->id<1000||item->id>=1007){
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
