// Part of EmbeddedHistory.h: docked side panel (left or right screen edge).
// Include only from EmbeddedHistory.h, in the order listed there.
#pragma once
namespace dk_native {
D2D1_POINT_2F cardPaintOffset(std::size_t i,float reveal);
D2D1_RECT_F d2dRect(const dk::PanelRect& r){return D2D1::RectF(r.left,r.top,r.right,r.bottom);}
// Settled layout slot of one clip, without hover, reveal or reflow offsets.
std::wstring searchText();
dk::PanelRect sideCardRect(HWND hwnd,std::size_t i){
 const auto g=geometry(hwnd);
 return i<page.pinned?g.cardSlot(layout.fixedX(i),layout.pinRow):
   g.cardSlot(motion.x(i,layout.ordinaryLeft(layoutExtent(hwnd)),layout.stride()),layout.cardWidth);
}
std::size_t sideCardAt(HWND hwnd,float x,float y){
 constexpr auto none=static_cast<std::size_t>(-1);
 const auto g=geometry(hwnd);
 if(loading||x<g.columnLeft+g.sideInset||x>=g.columnRight-g.sideInset||y<g.cardTop||y>=g.cardBottom)return none;
 const float extent=layoutExtent(hwnd),along=y-g.cardTop;
 if(along<layout.fixedSpan(extent)){
  const auto i=static_cast<std::size_t>(along/layout.pinRow);return i<layout.fixedVisible(extent)?i:none;
 }
 const auto i=motion.hit(along,page.rows.size(),layout.ordinaryLeft(extent),layout.stride(),layout.cardWidth);
 return i>=page.pinned?i:none;
}
bool sideTall(std::size_t i){return i>=page.pinned&&cardDensity==0;}
int sideQuickAction(HWND hwnd,std::size_t i,float x,float y){
 const auto card=sideCardRect(hwnd,i);
 for(int button=1;button<=2;++button)if(dk::sideCardButton(card,button,sideTall(i)).contains(x,y))return button;
 return 0;
}
// True when a drop at (x,y) goes before card i. The bottom panel compares
// along its horizontal axis, the side panel along its vertical one.
bool dropsBefore(HWND hwnd,std::size_t i,float x,float y){
 if(sideDock()){const auto r=sideCardRect(hwnd,i);return y<(r.top+r.bottom)/2;}
 return x<(i<page.pinned?layout.fixedX(i):motion.x(i,layout.ordinaryLeft(clientWidth(hwnd)),layout.stride()))+layout.cardWidth/2;
}
const wchar_t* dockName(int dock){return tr(dock==int(dk::PanelDock::left)?L"Left edge":dock==int(dk::PanelDock::right)?L"Right edge":L"Bottom edge");}
dk::PanelRect dockChoice(const dk::PanelRect& row,int i){
 const float gap=8.f,left=row.left+12,width=(row.right-row.left-24-2*gap)/3;
 return {left+i*(width+gap),row.top+36,left+i*(width+gap)+width,row.bottom-12};
}
void drawDockPicker(const dk::PanelRect& row){
 renderer.middle(tr(L"Panel position"),D2D1::RectF(row.left+14,row.top+6,row.right-14,row.top+32),palette.ink);
 for(int i=0;i<3;++i){
  const auto r=dockChoice(row,i);const auto rect=d2dRect(r);const bool on=i==panelDock;
  renderer.rounded(rect,9,palette.toolbar);
  renderer.insetOutline(rect,9,on?palette.selection:palette.line,on?1.8f:.8f);
  const float cx=(r.left+r.right)/2,w=66,h=34;
  const auto screen=D2D1::RectF(cx-w/2,r.top+9,cx+w/2,r.top+9+h);
  renderer.rounded(screen,4,palette.active);renderer.insetOutline(screen,4,palette.line,.75f);
  auto dock=D2D1::RectF(screen.left+3,screen.top+3,screen.right-3,screen.bottom-3);
  if(i==0)dock.top=dock.bottom-12;else if(i==1)dock.right=dock.left+17;else dock.left=dock.right-17;
  renderer.rounded(dock,2,on?palette.selection:palette.muted);
  renderer.centered(dockName(i),D2D1::RectF(r.left,screen.bottom+2,r.right,r.bottom-2),palette.ink);
 }
}
void drawSideSearch(const dk::PanelRect& r){
 const auto rect=d2dRect(r);const float radius=static_cast<float>(uiStyle.searchRadius);
 const bool focused=searchBox&&GetFocus()==searchBox;
 // Without color-key layering the native editor is opaque, so match it.
 renderer.rounded(rect,radius,focused&&!searchColorKey?searchSurfaceColor():palette.card);
 if(focused)renderer.outline(rect,radius,palette.selection,1.25f);else renderer.insetOutline(rect,radius,palette.line,.75f);
 if(panel){SetPropW(panel,L"Daste.SearchFocused",reinterpret_cast<HANDLE>(INT_PTR(focused?1:0)));SetPropW(panel,L"Daste.SearchWidth",reinterpret_cast<HANDLE>(INT_PTR(r.right-r.left)));}
 renderer.glyph(5,r.left+8,(r.top+r.bottom-16)/2,16,palette.muted);
 const auto text=searchText();const auto bounds=D2D1::RectF(r.left+8+renderer.glyphInkBounds(5,16).right+dk::buttonSpacing(14.f,dk::ButtonDensity::regular).iconGap,r.top,r.right-28,r.bottom);
 if(focused){
  if(!text.empty())renderer.glyph(6,r.right-23,(r.top+r.bottom-15)/2,15,palette.muted);
  else if(!searchImeActive&&!composing(searchBox)&&searchColorKey)renderer.middle(tr(L"Search clipboard history"),bounds,palette.muted);
 }else renderer.middle(text.empty()?std::wstring_view(tr(L"Search clipboard history")):std::wstring_view(text),bounds,text.empty()?palette.muted:palette.foreground);
}
void drawSideNavigation(const dk::PanelGeometry& g){
 if(panel)SetPropW(panel,L"Daste.ToolbarFontDip",reinterpret_cast<HANDLE>(INT_PTR(renderer.mediumFontSize())));
 drawSideSearch(g.search);
 const float radius=static_cast<float>(uiStyle.tabRadius);
 const int primary=settingsOpen?4:(boardsOpen||board)?1:favorites?2:0;
 const float position=(std::min)(3.f,navigationPosition(panel,primary));
 auto highlight=[&](const dk::PanelRect& r){
  const auto rect=d2dRect(r);
  if(highContrast){renderer.outline(rect,radius,palette.selection,1.5f);return;}
  renderer.rounded(rect,radius,darkAppearance?palette.active:palette.card,.76f);
  if(!darkAppearance)renderer.insetOutline(rect,radius,palette.line,.75f);
 };
 if(primary==4)highlight(g.tabs[4]);
 else{auto r=g.tabs[0];const float shift=(g.tabs[1].left-g.tabs[0].left)*position;r.left+=shift;r.right+=shift;highlight(r);}
 std::wstring boardLabel=tr(L"Boards");
 if(board)for(const auto& b:page.boards)if(b.id==board){boardLabel=wide(b.title);break;}
 const std::wstring labels[]={tr(L"History"),boardLabel,tr(L"Stars"),filter?tr(kinds[filter]):tr(L"Filter")};
 for(int i=0;i<5;++i){
  const auto r=g.tabs[i];const auto rect=d2dRect(r);
  const bool drop=(i==1&&dropTarget==dk::CardDrop::boards)||(i==2&&dropTarget==dk::CardDrop::favorites);
  if(i!=primary&&(drop||toolbarHover==i))renderer.rounded(rect,radius,dk::blendRgb(palette.bg,palette.toolbar,highContrast?1.f:hoverStrength),highContrast?1.f:.76f);
  if(drop)renderer.outline(rect,radius,palette.selection,1.5f);
  if(i==4){renderer.glyph(4,(r.left+r.right-18)/2,(r.top+r.bottom-18)/2,18,primary==4?palette.selection:palette.muted);continue;}
  const bool active=i==primary||(i==3&&filter!=0&&!settingsOpen&&!boardsOpen);
  renderer.mediumCentered(labels[i],D2D1::RectF(rect.left+4,rect.top,rect.right-4,rect.bottom),i==3&&active?palette.selection:active?palette.foreground:palette.muted);
 }
}
std::wstring oneLine(std::wstring value){
 if(value.size()>200)value.resize(200);
 for(auto& c:value)if(c==L'\r'||c==L'\n'||c==L'\t')c=L' ';
 return value;
}
void drawSideCard(HWND hwnd,std::size_t i,dk::PanelRect r,float focusReveal,std::uint64_t now,bool nativeSafe){
 const auto& row=page.rows[i];const bool pinned=i<page.pinned,tall=sideTall(i);
 const float hover=cardMotion.hoverWeight(row.id),radius=pinned?8.f:12.f,middle=(r.top+r.bottom)/2;
 const bool selected=selection.contains(i),actions=i==hovered||selected;
 const int k=row.kind>=1&&row.kind<=6?row.kind:1;
 const auto accent=highContrast?palette.ink:accents[k];
 const auto rect=d2dRect(r);
 if(pinned){
  // Pinned rows share one surface, drawn by drawSideCards.
  if(i==hovered&&!highContrast)renderer.rounded(D2D1::RectF(r.left+3,r.top+2,r.right-3,r.bottom-2),radius,palette.active,.6f);
 }else{
  if(!highContrast&&uiStyle.cardShadow)renderer.shadow(rect,radius,darkAppearance);
  if(!highContrast&&glowPercent>0){if(selected)renderer.hoverGlow(rect,radius,palette.selection,glowScale(),darkAppearance);else if(hover>.004f)renderer.hoverGlow(rect,radius,hoverHighlight(),hover*glowScale(),darkAppearance);}
  renderer.rounded(rect,radius,palette.card);
 }
 // Icon
 const float iconSize=pinned?24.f:tall?28.f:30.f,iconTop=tall?r.top+8.f:middle-iconSize/2;
 const auto iconRect=D2D1::RectF(r.left+10,iconTop,r.left+10+iconSize,iconTop+iconSize);
 if(!row.appIcon||!renderer.thumbnail(*row.appIcon,iconRect,static_cast<std::int64_t>(reinterpret_cast<std::intptr_t>(row.appIcon.get())),1,true)){
  renderer.rounded(iconRect,7,highContrast?palette.card:darkAppearance?0x394354:0xeef2f9);
  renderer.glyph(6+k,iconRect.left+(iconSize-18)/2,iconRect.top+(iconSize-18)/2,18,darkAppearance&&!highContrast?dk::blendRgb(accent,0xffffff,.35f):accent);
 }
 // Quick-paste number, at the same place that Ctrl+1..9 counts.
 const auto slot=layout.slotOf(i,layoutExtent(hwnd));
 if((pinned||!motion.active())&&slot<9){
  const float bottom=tall?r.bottom-8.f:middle+10.5f;
  const auto badge=D2D1::RectF(r.right-32,bottom-21,r.right-10,bottom);
  renderer.rounded(badge,6,palette.toolbar);renderer.centered(std::to_wstring(slot+1),badge,palette.muted);
 }
 // Favorite and pin
 const bool showStar=actions||row.favorite,showPin=actions||pinned;
 for(int button=1;button<=2;++button){
  const bool on=button==1?row.favorite:pinned;if(!(button==1?showStar:showPin))continue;
  const auto b=dk::sideCardButton(r,button,tall);const bool hot=i==hovered&&cardActionHover==button;
  const UINT32 active=highContrast?palette.ink:button==1?(darkAppearance?0xffb020:0xffa000):(darkAppearance?0xff5389:0xf23470);
  const float progress=row.id==lastQuickId&&button==lastQuickButton?actionPulse.value(now):1.f;
  const float size=17.f+(hot?.7f*hoverStrength:0.f)+6.4f*progress*(1.f-progress);
  const UINT32 base=on?active:darkAppearance?0xa3a3a3:0x858585;
  if(hot&&!highContrast)renderer.rounded(d2dRect(b),6,active,.075f*hoverStrength);
  renderer.actionGlyph(button==1?2:14,(b.left+b.right-size)/2,(b.top+b.bottom-size)/2,size,highContrast?palette.ink:hot?dk::blendRgb(base,active,.85f*hoverStrength):base,on,highContrast);
 }
 const float buttonsLeft=showStar?dk::sideCardButton(r,1,tall).left:showPin?dk::sideCardButton(r,2,tall).left:tall?r.right-10.f:r.right-38.f;
 const auto owner=_wcsicmp(row.ownerExe.c_str(),L"explorer.exe")==0?std::wstring(language?L"文件资源管理器":L"File Explorer"):row.ownerExe.empty()?std::wstring(tr(kinds[k])):!row.ownerLabel.empty()?row.ownerLabel:dk::displayOwner(row.ownerExe);
 // Without a known source the title already names the kind.
 const auto when=owner==tr(kinds[k])?std::wstring(tr(row.time.c_str())):std::wstring(tr(kinds[k]))+L" \u00b7 "+tr(row.time.c_str());
 const bool image=k==2&&row.preview.width&&row.preview.height;
 const auto dimensions=image?std::to_wstring(row.preview.originalWidth)+L" \u00d7 "+std::to_wstring(row.preview.originalHeight)+L" px":std::wstring(tr(k==2?L"Dimensions unknown":L"(No text summary)"));
 auto thumbnail=[&](dk::PanelRect area){
  auto fit=dk::aspectFit(area,row.preview.width,row.preview.height);
  // Keep pictures against the right edge so the text column stays even.
  const float shift=area.right-fit.right;fit.left+=shift;fit.right+=shift;
  renderer.hdrPreview(row.preview,d2dRect(fit),row.id,nativeSafe);return fit.left;
 };
 const float textLeft=iconRect.right+dk::buttonSpacing(14.f,dk::ButtonDensity::regular).iconGap;
 if(tall){
  const float room=(std::max)(0.f,buttonsLeft-textLeft-4);
  const float name=(std::min)(renderer.mediumWidth(owner)+2.f,room*.55f);
  renderer.middle(owner,D2D1::RectF(textLeft,r.top+8,textLeft+name,r.top+36),palette.ink);
  renderer.labelMiddle(when,D2D1::RectF(textLeft+name+8,r.top+8,buttonsLeft-4,r.top+36),palette.cardMuted);
  float right=r.right-12;
  if(image)right=thumbnail({r.right-154,r.top+40,r.right-40,r.bottom-8})-10;
  const auto body=D2D1::RectF(r.left+12,r.top+40,right,r.top+86);
  if(k==2)renderer.cardBodyText(image?std::wstring_view(dimensions):std::wstring_view(tr(L"Preview unavailable")),body,palette.ink);
  else if(k==6&&!highContrast&&!darkAppearance)renderer.code(row.summary,body,0x263248);
  else renderer.cardBodyText(row.summary.empty()?std::wstring_view(tr(L"(No text summary)")):std::wstring_view(row.summary),body,palette.ink);
  const auto meta=k==2?image&&row.bytes?dk::sizeLabel(row.bytes):std::wstring():k==3?std::wstring(tr(L"Local link preview")):std::to_wstring(row.summaryChars)+tr(L" characters")+L"  \u00b7  "+dk::sizeLabel(row.bytes);
  const float metaRight=(std::min)(right,r.right-(row.partial?60.f:40.f));
  renderer.labelMiddle(meta,D2D1::RectF(r.left+12,r.bottom-27,metaRight,r.bottom-7),palette.cardMuted);
  if(row.partial)renderer.warningGlyph(r.right-52,r.bottom-24,13,palette.cardMuted);
 }else{
  const auto text=k==2?std::wstring(tr(kinds[2]))+L"  "+dimensions:row.summary.empty()?std::wstring(tr(L"(No text summary)")):oneLine(row.summary);
  float right=buttonsLeft-6;
  if(row.partial){renderer.warningGlyph(right-13,middle-6.5f,13,palette.cardMuted);right-=19;}
  if(pinned)renderer.middle(text,D2D1::RectF(textLeft,r.top,right,r.bottom),palette.ink);
  else{
   if(image)right=thumbnail({right-60,r.top+8,right,r.bottom-8})-8;
   renderer.middle(text,D2D1::RectF(textLeft,r.top+7,right,r.top+29),palette.ink);
   renderer.labelMiddle(owner+L" \u00b7 "+when,D2D1::RectF(textLeft,r.top+29,right,r.bottom-7),palette.cardMuted);
  }
 }
 const auto edge=pinned?D2D1::RectF(r.left+2,r.top+2,r.right-2,r.bottom-2):rect;
 if(selected){
  const float progress=highContrast||i!=visualSelection?1.f:focusReveal,stroke=uiStyle.selectionStroke/10.f;
  const bool focus=i==layout.selected;
  renderer.insetOutline(edge,radius,focus?dk::blendRgb(palette.line,palette.selection,.72f+.28f*progress):palette.selection,stroke*(focus?.72f+.28f*progress:.72f));
 }else if(!pinned){
  renderer.insetOutline(edge,radius,dk::blendRgb(palette.line,hoverHighlight(),highContrast?(i==hovered?1.f:0.f):hover*.65f),highContrast?uiStyle.cardStroke/10.f:.8f);
 }
 if(i==reorderTarget){
  const float y=reorderBefore?r.top-(pinned?2.f:6.f):r.bottom+(pinned?-2.f:2.f);
  renderer.rounded(D2D1::RectF(r.left,y,r.right,y+4),2,palette.selection);
 }
}
void drawSideCards(HWND hwnd,const dk::PanelGeometry& g,float reveal,float focusReveal,std::uint64_t now){
 const float extent=layoutExtent(hwnd);const auto fixed=layout.fixedVisible(extent);
 const bool still=!motion.active()&&!drag.active()&&!previewing;
 if(fixed){
  const auto group=d2dRect(g.cardSlot(0,layout.fixedSpan(extent)));
  if(!highContrast&&uiStyle.cardShadow)renderer.shadow(group,12,darkAppearance);
  renderer.rounded(group,12,palette.card);renderer.insetOutline(group,12,palette.line,.8f);
  for(std::size_t i=0;i<fixed&&i<page.rows.size();++i){
   auto r=sideCardRect(hwnd,i);
   if(i)renderer.line(r.left+12,r.top,r.right-12,r.top,palette.line,.75f);
   r.top+=cardMotion.offsetY(page.rows[i].id);r.bottom+=cardMotion.offsetY(page.rows[i].id);
   renderer.withOpacity(cardMotion.opacity(page.rows[i].id),[&]{drawSideCard(hwnd,i,r,focusReveal,now,false);});
  }
 }
 // History scrolls inside its own viewport below the pinned rows.
 const float top=g.cardTop+layout.ordinaryLeft(extent);
 renderer.pushClip(D2D1::RectF(g.columnLeft+2,top-(fixed?4.f:6.f),g.columnRight-2,g.cardBottom));
 const std::size_t slack=cardMotion.active()?2:0;
 const auto first=(std::max)(page.pinned,motion.firstDraw()>slack?motion.firstDraw()-slack:0);
 for(auto i=first;i<page.rows.size();++i){
  auto r=sideCardRect(hwnd,i);if(r.top>=g.cardBottom+layout.stride()*slack)break;
  const auto id=page.rows[i].id;const auto shift=cardPaintOffset(i,reveal);
  r.left+=shift.x;r.right+=shift.x;r.top+=shift.y;r.bottom+=shift.y;
  const bool safe=still&&!cardMotion.moving(id)&&r.top>=top&&r.bottom<=g.cardBottom;
  renderer.withOpacity(cardMotion.opacity(id),[&]{drawSideCard(hwnd,i,r,focusReveal,now,safe);});
 }
 renderer.popClip();
 renderer.line(g.columnLeft,g.footerTop,g.columnRight,g.footerTop,palette.line,.75f);
}
// Switching the edge keeps the current page; only geometry and motion restart.
void setPanelDock(HWND hwnd,int dock){
 if(dock<0||dock>2||dock==panelDock)return;
 if(transition.active())settleTransition(hwnd);
 cancelDrag(hwnd);panelDock=dock;dk::panel::PanelProfile::SetProfileLong(L"DastePanelDock",dock);
 hovered=static_cast<std::size_t>(-1);cardActionHover=0;resetCardMotion();
 applyPanelLayout();placePanel(hwnd);
 layout.normalize(layoutExtent(hwnd));resetMotion(hwnd);resetVisual(hwnd);resetHover(hwnd);
 refreshVisibleMaterial(hwnd);refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);
}
void choosePanelDock(HWND hwnd){
 HMENU menu=CreatePopupMenu();if(!menu)return;
 for(int i=0;i<3;++i)AppendMenuW(menu,MF_STRING|(panelDock==i?MF_CHECKED:0),7270+i,dockName(i));
 RECT r{};GetWindowRect(hwnd,&r);busy=true;
 const auto id=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);
 busy=false;DestroyMenu(menu);
 if(id>=7270&&id<=7272)setPanelDock(hwnd,static_cast<int>(id-7270));
}
void previewSideWidth(HWND hwnd,int value){
 if(sideWidthDip==value)return;
 sideWidthDip=value;placePanel(hwnd);refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);UpdateWindow(hwnd);
}
void chooseSideWidth(HWND hwnd){
 const int value=chooseRange(hwnd,tr(L"Panel width"),sideWidthDip,dk::sideWidthMin,dk::sideWidthMax,L"DIP",previewSideWidth);
 if(value>=0)dk::panel::PanelProfile::SetProfileLong(L"DasteSideWidth",value);
}
void toggleCardDensity(HWND hwnd){
 cardDensity=1-cardDensity;dk::panel::PanelProfile::SetProfileLong(L"DasteCardDensity",cardDensity);
 applyPanelLayout();layout.normalize(layoutExtent(hwnd));resetMotion(hwnd);
}
} // namespace dk_native
