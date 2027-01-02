// Part of EmbeddedHistory.h: toolbar, search, navigation and settings drawing.
// Include only from EmbeddedHistory.h, in the order listed there.
#pragma once
namespace dk_native {
std::wstring searchText(){
 wchar_t value[1025]{};if(searchBox)GetWindowTextW(searchBox,value,1025);return value;
}
dk::PanelRect visibleSearch(dk::PanelRect r){return sideDock()?r:dk::searchBounds(r,searchFraction);}
// Shared toolbar icon/text layout. All top-level actions use medium_
// rather than the smaller metadata label font.
void drawToolbarText(const dk::PanelRect& r,int icon,std::wstring_view text,std::uint32_t glyphColor){
 const auto rect=D2D1::RectF(r.left,r.top,r.right,r.bottom);
 constexpr float iconSize=16.f;
 // Icon+text group centred by measured ink: icon ink width from its path
 // bounds, text ink width from DirectWrite, gap derived from font size.
 const float font=renderer.mediumFontSize()>0.f?renderer.mediumFontSize():14.f;
 const float gap=dk::buttonSpacing(font,dk::ButtonDensity::regular).iconGap;
 const auto iconInk=renderer.glyphInkBounds(icon,iconSize);
 if(r.right-r.left<78.f){renderer.mediumCentered(text,rect,palette.foreground);return;}
 const float tw=(std::min)(renderer.mediumWidth(text),r.right-r.left-36.f);
 const float inkLeft=(r.left+r.right-iconInk.width()-gap-tw)/2.f;
 const float start=inkLeft-iconInk.left;
 renderer.glyph(icon,start,(r.top+r.bottom-iconSize)/2.f,iconSize,glyphColor);
 renderer.middle(text,D2D1::RectF(inkLeft+iconInk.width()+gap,r.top,r.right-5.f,r.bottom),palette.foreground);
}
void drawSearch(const dk::PanelRect& full){
 const bool focused=GetFocus()==searchBox;
 // Focus is immediate (typing and IME go straight to the editor, which is
 // already at its final bounds); only the drawn capsule grows into place.
 if(focused){searchExpanded=true;searchFraction=searchFrom+(1.f-searchFrom)*searchGrow.value(dk::motion::nowMs());}
 else{auto progress=searchReveal.value(dk::motion::nowMs());searchFraction=searchFrom*(1.f-progress);}
 auto r=visibleSearch(full);if(panel)SetPropW(panel,L"Daste.SearchWidth",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(r.right-r.left)));
 if(!searchBox)return;
 auto shell=D2D1::RectF(r.left,r.top,r.right,r.bottom);
 const float radius=static_cast<float>(uiStyle.searchRadius);
 if(focused){
   // If color-key layering is unavailable, use one matching shell surface,
   // not a differently colored rectangular insert.
   if(!searchColorKey)renderer.rounded(shell,radius,searchSurfaceColor());
   renderer.outline(shell,radius,palette.selection,1.25f);
 }
 if(panel)SetPropW(panel,L"Daste.SearchFocused",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(focused?1:0)));
 if(!focused){
   // Collapsed: only icon and label, no fill, shadow or native child pixels.
   auto compact=dk::searchBounds(full,0.f);
   drawToolbarText(compact,5,tr(L"Search"),palette.foreground);
   return;
 }
 renderer.glyph(5,r.left+8,(r.top+r.bottom-16.f)/2.f,16,darkAppearance&&!highContrast?0xffffff:palette.muted);
 if(GetWindowTextLengthW(searchBox)>0)renderer.glyph(6,r.right-23,r.top+10,15,palette.muted);
 else if(!searchImeActive&&!composing(searchBox)&&searchColorKey)renderer.middle(tr(L"Search clipboard history"),D2D1::RectF(r.left+8+renderer.glyphInkBounds(5,16).right+dk::buttonSpacing(14.f,dk::ButtonDensity::regular).iconGap,r.top,r.right-28,r.bottom),palette.muted);
}
void drawNavigation(float w,float h){
     if(sideDock()){drawSideNavigation(geometry(panel));return;}
     const dk::PanelGeometry g(w,h);
     if(panel)SetPropW(panel,L"Daste.ToolbarFontDip",reinterpret_cast<HANDLE>(INT_PTR(renderer.mediumFontSize())));
     if(!brandIcon.width){auto icon=dk::panel::services().ownedBrandIcon();if(!icon)icon=dk::executableIcon(GetCurrentProcessId());auto pixels=dk::renderOwnedIcon(icon);if(!pixels.empty())brandIcon=dk::sharedOwnerIcon(pixels.data(),pixels.size());}
     if(!renderer.thumbnail(brandIcon,D2D1::RectF(16,15,42,41),-1,9,true))renderer.glyph(13,20,19,18,palette.foreground);
     renderer.middle(L"Daste",D2D1::RectF(49,12,106,46),palette.foreground);
     if(!boardsOpen&&!settingsOpen&&!previewing)drawSearch(g.search);
     const int primary=settingsOpen?4:(boardsOpen||board)?1:favorites?2:0;
     const float position=navigationPosition(panel,primary);
     const auto first=g.tabs.front(),last=g.tabs.back();
     const float t=position/4.f;
     const auto highlight=D2D1::RectF(first.left+(last.left-first.left)*t,first.top,
                                      first.right+(last.right-first.right)*t,first.bottom);
     if(!highContrast){
       renderer.rounded(highlight,float(uiStyle.tabRadius),darkAppearance?palette.active:palette.card,.76f);
       if(!darkAppearance)renderer.insetOutline(highlight,float(uiStyle.tabRadius),palette.line,.75f);
     }
     auto tab=[&](std::size_t index,std::wstring_view text,bool active){
       auto r=g.tabs[index];bool drop=(index==1&&dropTarget==dk::CardDrop::boards)||(index==2&&dropTarget==dk::CardDrop::favorites);
       auto rect=D2D1::RectF(r.left,r.top,r.right,r.bottom);
       if((highContrast||int(index)!=primary)&&(active||drop||toolbarHover==int(index))){
          const auto fill=(active&&!highContrast)?(darkAppearance?palette.active:palette.card):dk::blendRgb(palette.bg,palette.toolbar,highContrast?1.f:hoverStrength);
          renderer.rounded(rect,static_cast<float>(uiStyle.tabRadius),fill,highContrast?1.f:.76f);
          if(active&&!darkAppearance&&!highContrast)renderer.insetOutline(rect,static_cast<float>(uiStyle.tabRadius),palette.line,.75f);
        }
       if(drop||(active&&highContrast))renderer.outline(rect,static_cast<float>(uiStyle.tabRadius),palette.selection,1.5f);
       drawToolbarText(r,static_cast<int>(index),text,active?palette.selection:palette.muted);
     };
     tab(0,tr(L"History"),!boardsOpen&&!settingsOpen&&board==0&&!favorites);
     std::wstring boardLabel=g.compact&&w<500?tr(L"Boards"):tr(L"Pinboards");
     if(board)for(const auto& b:page.boards)if(b.id==board){boardLabel=wide(b.title);break;}
     tab(1,boardLabel,boardsOpen||(!settingsOpen&&board!=0));
     tab(2,g.compact&&w<500?tr(L"Stars"):tr(L"Favorites"),!boardsOpen&&!settingsOpen&&favorites);
     tab(3,g.compact&&w<500?std::wstring(tr(kinds[filter])):std::wstring(tr(L"Filter: "))+tr(kinds[filter]),!boardsOpen&&!settingsOpen&&filter!=0);
     tab(4,tr(settingsIndexOpen&&settingsOpen?L"Settings":settingsOpen&&!updateView?L"Categories":L"Settings"),settingsOpen);
     
}
void drawUpdate(float w,float h){
 const auto g=updateGeometry(w,h);
 const auto left=g.left,right=g.right;
 renderer.labelMiddle(tr(L"Software update"),D2D1::RectF(left+2,g.top,g.action(6).left-8,g.top+g.header),palette.foreground);
 auto card=D2D1::RectF(left,g.cardTop,right,g.cardBottom);
 renderer.rounded(card,10,palette.card);
 if(highContrast)renderer.insetOutline(card,10,palette.line,1);
 auto detail=nativeStatusText();
 const int phase=nativeUpdate.phase();
 if(phase){
   const wchar_t* states[]={L"",L"Checking package checksum",L"Downloading update",L"Verifying update",L"Restarting Daste",L"Update failed. See DasteUpdate.last-error.txt in the program folder if available.",L"Update installed"};
   detail=tr(states[phase]);
   if(phase==2&&nativeUpdate.total())detail+=L"  "+std::to_wstring(nativeUpdate.percent())+L"%";
   if(phase==5&&!nativeUpdate.error().empty())detail=nativeUpdate.error();
 }else if(remoteStatus==dk::UiRemoteStatus::checking)detail=tr(L"Checking updates");
 // Two lines, centered as a block; a failure message starts higher so it can wrap.
 const float textTop=g.cardTop+(phase==5?4.f:(std::max)(2.f,(g.cardBottom-g.cardTop-44)/2));
 renderer.label(L"Alpha "+std::to_wstring(dk::programVersion),D2D1::RectF(left+g.pad,textTop,g.textRight,textTop+23),palette.ink,true);
 renderer.label(detail,D2D1::RectF(left+g.pad,textTop+24,g.textRight,g.cardBottom-(nativeUpdate.running()?7:2)),palette.cardMuted);
 if(nativeUpdate.running()){
   const float x=left+g.pad,y=g.cardBottom-5,width=right-left-g.pad*2;
   renderer.rounded(D2D1::RectF(x,y,x+width,y+2),1,palette.toolbar);
   const float fraction=phase==2&&nativeUpdate.total()?updateDisplay:phase>=3?1.f:0.f;
   if(fraction>0)renderer.rounded(D2D1::RectF(x,y,x+width*fraction,y+2),1,palette.selection);
   else{
     const float travel=animationsAllowed()?float(GetTickCount64()%1200)/1200.f:0.f;
     const float start=x+width*.75f*travel;
     renderer.rounded(D2D1::RectF(start,y,start+width*.25f,y+2),1,palette.selection);
   }
 }
 const int primary=nativeAvailable>dk::programVersion?2:1;
 for(int i=0;i<updateActionCount;++i){
   const auto r=g.action(i);const auto rect=D2D1::RectF(r.left,r.top,r.right,r.bottom);
   const bool enabled=(!nativeUpdate.running()||(!nativeUpdate.installing()&&(i==0||i==5)))&&(i!=2||nativeAvailable>dk::programVersion);
   const bool emphasized=enabled&&i==primary;
   // Buttons inside the version card need a fill that differs from the card.
   renderer.rounded(rect,8,emphasized?palette.selection:g.wide&&(i==1||i==2)?dk::blendRgb(palette.card,palette.foreground,.1f):palette.card,enabled?1.f:.65f);
   if(highContrast)renderer.insetOutline(rect,8,palette.line,1);
   if(enabled&&i==updateSelection&&(updateKeyboard||highContrast))renderer.insetOutline(rect,8,emphasized?palette.ink:palette.selection,1.f);
   auto title=std::wstring(updateActionName(i));
   if(i==3)title+=std::wstring(language==1?L"\uff1a":L": ")+std::wstring(tr(remoteAuto?L"On":L"Off"));
   renderer.centered(title,rect,emphasized&&!highContrast?0x151619:enabled?palette.foreground:palette.muted);
 }
}
void drawSettings(float w,float h){
 if(panel)SetPropW(panel,L"Daste.SettingsPage",reinterpret_cast<HANDLE>(INT_PTR(settingsPage+1)));
 if(panel)SetPropW(panel,L"Daste.UpdateView",reinterpret_cast<HANDLE>(INT_PTR(updateView?2:1)));
 drawNavigation(w,h);if(updateView){drawUpdate(w,h);return;}
 if(settingsIndexOpen){
   for(int i=0;i<publicSettingsCount;++i){
     auto r=categoryRect(w,h,i);auto rect=D2D1::RectF(r.left,r.top,r.right,r.bottom);
     const bool selected=i==settingsIndexSelection,hot=i==settingHover,active=publicSettingsPages[i]==settingsPage;
     renderer.rounded(rect,10,selected||hot?palette.active:palette.card);
     if(selected||active)renderer.insetOutline(rect,10,palette.selection,selected?1.5f:1.f);
     renderer.centered(tr(settingsTabs[publicSettingsPages[i]]),rect,active?palette.selection:palette.ink);
   }
   if(panel)SetPropW(panel,L"Daste.SettingsIndexPainted",reinterpret_cast<HANDLE>(INT_PTR(1)));
   return;
 }
 if(panel){RemovePropW(panel,L"Daste.SettingsIndex");RemovePropW(panel,L"Daste.SettingsIndexPainted");}
 auto sg=settingsGeometry(w);
 const int icons[]={4,1,0,4};
 auto reveal=settingsReveal.value(dk::motion::nowMs());auto muted=highContrast?palette.foreground:palette.muted;
 for(int i=0;i<settingTabCount();++i){auto r=settingTab(w,i);auto rect=D2D1::RectF(r.left,r.top,r.right,r.bottom);
   bool active=i==activeSettingTab(),hot=i==settingTabHover;
   if(active||hot){renderer.rounded(rect,8,active?(darkAppearance?palette.active:palette.card):dk::blendRgb(palette.bg,palette.toolbar,.35f+.35f*hoverStrength));if(active&&!darkAppearance&&!highContrast)renderer.insetOutline(rect,8,palette.line,.75f);}
   if(active){renderer.rounded(D2D1::RectF(r.left+3,r.top+9,r.left+6,r.bottom-9),1.5f,palette.selection);}
   if(sg.sidebar){renderer.glyph(icons[i],r.left+15,(r.top+r.bottom-16)/2,16,active?palette.selection:muted);renderer.middle(tr(settingsTabs[settingTabPage(i)]),D2D1::RectF(r.left+15+renderer.glyphInkBounds(icons[i],16).right+dk::buttonSpacing(14.f,dk::ButtonDensity::regular).iconGap,r.top,r.right-8,r.bottom),palette.foreground);}
   else renderer.centered(tr(settingsTabs[settingTabPage(i)]),rect,palette.foreground);
 }
 for(int col=0;col<sg.groups();++col){auto r=sg.group(col);auto rect=D2D1::RectF(r.left,r.top,r.right,r.bottom);renderer.rounded(rect,12,highContrast?palette.card:dk::blendRgb(palette.bg,palette.card,.75f+.25f*reveal));if(highContrast)renderer.insetOutline(rect,12,palette.line,1);}
 // Narrow rows put the value under the name; the side layout page fits one line.
 auto oneLineRow=[&](const dk::PanelRect& row){return row.right-row.left>=(sideDock()&&settingsPage!=layoutPage?400.f:300.f)&&(sideDock()||row.right-row.left>=340);};
 auto drawSettingLabel=[&](std::wstring_view text,const dk::PanelRect& row,float left,float right,UINT32 color){
   if(oneLineRow(row))renderer.middle(text,D2D1::RectF(left,row.top,right,row.bottom),color);
   else renderer.medium(text,D2D1::RectF(left,row.top+5,right,row.top+25),color);
 };
 for(int i=0;i<settingCount();++i){auto r=settingRect(w,i);auto rect=D2D1::RectF(r.left+5,r.top+3,r.right-5,r.bottom-3);
   if(sidePickerPage()&&i==panelPositionSetting){drawDockPicker(r);if(settingsSelection==i)renderer.insetOutline(rect,8,palette.selection,1.f);continue;}
   const bool readOnly=nativeSettingReadOnly(i)||syncReadOnly(i)||(settingsPage==historyPage&&i==4)||(settingsPage==layoutPage&&(i==4||(i==5&&sideDock())))||(settingsPage==statsPage&&i<5);
   const bool hot=i==settingHover&&!readOnly,selected=settingsSelection==i;
   if(hot||selected)renderer.rounded(rect,8,dk::blendRgb(palette.card,palette.active,hot?.35f+.35f*hoverStrength:.32f));
   if(selected&&highContrast)renderer.insetOutline(rect,8,palette.ink,1.f);
   bool toggle=(settingsPage==historyPage&&(i==0||i==2))||(settingsPage==systemPage&&(i==0||i==2));
   bool on=false;
   if(toggle&&nativeSettingSupported(i)){
    if(settingsPage==historyPage)on=dk::panel::PanelProfile::GetProfileLong(i==0?L"DasteNativeLimitEnabled":L"DasteNativeExpireEnabled",0)!=0;
    else on=i==0?startupState()==1:dk::panel::backend().captureControl().requested();
   }
   if(settingsPage==layoutPage&&i==5&&!sideDock()){toggle=true;on=layout.stackPins;}
   if(readOnly)toggle=false;
   else if(settingsPage==mcpPage){toggle=i==0||i==6;on=i==0?mcpHttpActive():mcpState()==dk::app::McpSharing::live;}
   else if(settingsPage==iphoneSyncPage)toggle=iphoneSyncToggle(i,on);
   else if(settingsPage==androidSyncPage)toggle=androidSyncToggle(i,on);
   else if(settingsPage>=syncPage)toggle=syncToggle(i,on);else if(settingsPage>=capturePage)toggle=advancedToggle(i,on);
   float middle=r.left+(r.right-r.left)*.52f;
   if(oneLineRow(r)){drawSettingLabel(settingName(i),r,r.left+16,middle,palette.ink);renderer.labelRight(settingValue(i),D2D1::RectF(middle+4,r.top,r.right-(toggle?60:30),r.bottom),palette.cardMuted);}
   else{drawSettingLabel(settingName(i),r,r.left+14,r.right-42,palette.ink);renderer.labelMiddle(settingValue(i),D2D1::RectF(r.left+14,r.top+25,r.right-42,r.bottom-4),palette.cardMuted);}
   if(toggle){float x=r.right-46,y=(r.top+r.bottom-18)/2;renderer.rounded(D2D1::RectF(x,y,x+30,y+18),9,on?palette.selection:palette.toolbar);float knob=x+(on?15.f:2.f);renderer.rounded(D2D1::RectF(knob,y+2,knob+14,y+16),7,on&&!highContrast?0xffffff:palette.ink);}
   else if(!readOnly){float x=r.right-18,y=(r.top+r.bottom)/2;renderer.line(x-3,y-4,x+1,y,muted,1.3f);renderer.line(x+1,y,x-3,y+4,muted,1.3f);}
 }
 if(sg.sidebar){
   const dk::SettingsGeometry systemGrid(w,float(uiStyle.settingsWidth),float(uiStyle.settingsHeight),float(uiStyle.settingsGap),h,4);
   const auto row=systemGrid.tile(6);
   const bool centered=row.right-row.left>=340;
   const auto bounds=D2D1::RectF(row.left+14,row.top+(centered?0.f:5.f),row.right-42,centered?row.bottom:row.top+25);
   const float textTop=renderer.mediumInkTop(tr(L"Import Ditto favorites and pins"),bounds,centered);
   const float dividerY=(std::min)(h-38.f,(std::max)(textTop,sg.tab(3).bottom+5.f));
   const float left=sg.edge+4,right=sg.edge+156,top=dividerY+7.f,bottom=top+22.f;
   const auto version=L"ALPHA "+std::to_wstring(dk::programVersion);
   const float badgeWidth=std::ceil(dk::contentButtonWidth(renderer.captionWidth(version),11.f,dk::ButtonDensity::compact,0.f));
   const auto badge=D2D1::RectF(left,top,left+badgeWidth,bottom);
   const UINT32 divider=highContrast?palette.line:dk::blendRgb(palette.bg,palette.line,.42f);
   const UINT32 bg=highContrast?palette.card:darkAppearance?0x2b3037:palette.toolbar;
   const UINT32 ink=highContrast?palette.foreground:darkAppearance?0x929ba8:palette.muted;
   const UINT32 brand=highContrast?palette.foreground:dk::blendRgb(palette.bg,ink,.75f);
   renderer.line(left,dividerY,right,dividerY,divider,96.f/uiDpi(panel));
   renderer.rounded(badge,5,bg);
   if(highContrast)renderer.insetOutline(badge,5,palette.line,1);
   renderer.caption(version,badge,ink);
   renderer.caption(L"DASTE",D2D1::RectF(badge.right+dk::buttonSpacing(11.f,dk::ButtonDensity::compact).iconGap,top,right,bottom),brand,1);
 }
}
void applyVisualSearch(HWND hwnd,int command,std::string value={}){
 if(!searchBox||busy||settingsOpen||boardsOpen||previewing||transition.closing()||composing(searchBox))return;
 std::string app=std::move(value);
 if(command==3){
  if(loading||layout.selected>=page.rows.size())return;
  app=utf8(page.rows[layout.selected].ownerExe.c_str());
 }
 std::string next;
 const auto input=utf8(searchText().c_str());
 const bool valid=dk::panel::backend().capabilities().searchModes
  ?dk::nativeVisualSearch(input,command,app,next):dk::visualSearchQuery(input,command,app,next);
 if(!valid||wide(next).size()>1024){
  busy=true;prompt(hwnd,language?L"\u8bf7\u5148\u4fee\u6b63\u5f53\u524d\u641c\u7d22\u6761\u4ef6\u3002":L"Correct or shorten the current search before adding filters.",L"Daste",MB_OK|MB_ICONWARNING);busy=false;return;
 }
 auto text=wide(next);
 SetWindowTextW(searchBox,text.c_str());submitChangedSearch(hwnd,true);activateSearch(hwnd);
 SendMessageW(searchBox,EM_SETSEL,text.size(),text.size());
}
void selectFilter(HWND hwnd){
 if(busy)return;
 HMENU menu=CreatePopupMenu();if(!menu)return;
 for(int k=0;k<7;++k)AppendMenuW(menu,MF_STRING|(k==filter?MF_CHECKED:0),1000+k,tr(kinds[k]));
 const bool modes=dk::panel::backend().capabilities().searchModes;
 const auto input=utf8(searchText().c_str());
 const dk::SearchSyntax parsed(input);
 if(modes){
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  AppendMenuW(menu,MF_STRING|(parsed.body?MF_CHECKED:0),1021,language?L"\u641c\u7d22\u6b63\u6587":L"Search full text");
  AppendMenuW(menu,MF_STRING|(parsed.glob?MF_CHECKED:0),1022,language?L"\u901a\u914d\u7b26\u5339\u914d":L"Wildcard match");
  AppendMenuW(menu,MF_STRING|(parsed.regex?MF_CHECKED:0),1023,language?L"\u6b63\u5219\u8868\u8fbe\u5f0f":L"Regular expression");
  AppendMenuW(menu,MF_STRING,1024,language?L"\u666e\u901a\u641c\u7d22":L"Default search");
 }
 {
 const auto advanced=dk::parseAdvancedSearch(modes?parsed.term:std::string_view(input));
 AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 AppendMenuW(menu,MF_STRING|(advanced.favorite?MF_CHECKED:0),1011,language?L"\u4ec5\u6536\u85cf":L"Only favorites");
 AppendMenuW(menu,MF_STRING|(advanced.pinned?MF_CHECKED:0),1012,language?L"\u4ec5\u7f6e\u9876":L"Only pinned");
 const bool source=!loading&&layout.selected<page.rows.size()&&!page.rows[layout.selected].ownerExe.empty();
 std::wstring label=language?L"\u5f53\u524d\u6761\u76ee\u6765\u6e90":L"Selected clip's application";
 if(source){label+=L": ";label+=page.rows[layout.selected].ownerExe;for(auto& c:label)if(c==L'&'||c==L'\t'||c==L'\r'||c==L'\n')c=L' ';}
 AppendMenuW(menu,MF_STRING|(source?0:MF_GRAYED),1013,label.c_str());
 AppendMenuW(menu,MF_STRING|(!advanced.app.empty()?0:MF_GRAYED),1014,language?L"\u79fb\u9664\u6765\u6e90\u7b5b\u9009":L"Remove application filter");
 AppendMenuW(menu,MF_STRING|(advanced.active?0:MF_GRAYED),1015,language?L"\u6e05\u9664\u9ad8\u7ea7\u7b5b\u9009":L"Clear advanced filters");
 // Sync source: this PC, a phone, every paired PC, or one of them.
 if(HMENU sources=CreatePopupMenu()){
  const auto& from=advanced.from;
  AppendMenuW(sources,MF_STRING|(from.empty()?MF_CHECKED:0),1030,language?L"\u5168\u90e8\u6765\u6e90":L"All sources");
  AppendMenuW(sources,MF_STRING|(from=="local"?MF_CHECKED:0),1031,language?L"\u672c\u673a":L"This PC");
  AppendMenuW(sources,MF_STRING|(from=="iphone"?MF_CHECKED:0),1032,L"iPhone");
  AppendMenuW(sources,MF_STRING|(from=="android"?MF_CHECKED:0),1034,language?L"\u5b89\u5353\u624b\u673a":L"Android phone");
  AppendMenuW(sources,MF_STRING|(from=="sync"?MF_CHECKED:0),1033,language?L"\u6240\u6709\u5176\u4ed6\u7535\u8111":L"All other PCs");
  sourceFilterIds.clear();
  for(const auto& peer:syncTrustedPeers){
   if(sourceFilterIds.size()>=16)break;
   std::string id=peer.device.id.substr(0,(std::min)(std::size_t(8),peer.device.id.size()));
   for(auto& c:id)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
   if(id.empty()||std::find(sourceFilterIds.begin(),sourceFilterIds.end(),id)!=sourceFilterIds.end())continue;
   auto label=wide(peer.name);for(auto& c:label)if(c==L'&'||c==L'\t'||c==L'\r'||c==L'\n')c=L' ';
   if(label.empty())label=wide(id);
   if(sourceFilterIds.empty())AppendMenuW(sources,MF_SEPARATOR,0,nullptr);
   AppendMenuW(sources,MF_STRING|(from=="sync:"+id?MF_CHECKED:0),1040+sourceFilterIds.size(),label.c_str());
   sourceFilterIds.push_back(std::move(id));
  }
  AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(sources),language?L"\u540c\u6b65\u6765\u6e90":L"Sync source");
 }
 }
 POINT pt=menuPoint(hwnd,3);
 busy=true;auto choice=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 if(choice>=1000&&choice<1007){filter=static_cast<int>(choice-1000);cursors.assign(1,0);requestPage(hwnd);}
 else if(choice>=1011&&choice<=1015)applyVisualSearch(hwnd,int(choice-1010));
 else if(choice==1030)applyVisualSearch(hwnd,7);
 else if(choice>=1031&&choice<=1034){constexpr const char* v[]={"local","iphone","sync","android"};applyVisualSearch(hwnd,6,v[choice-1031]);}
 else if(choice>=1040&&choice<1040+static_cast<int>(sourceFilterIds.size()))applyVisualSearch(hwnd,6,"sync:"+sourceFilterIds[choice-1040]);
 else if(modes&&choice>=1021&&choice<=1024&&searchBox){
  const auto next=parsed.toggle(static_cast<dk::SearchToggle>(choice-1021));
  auto value=wide(next);if(value.size()>1024){status=tr(L"Invalid search");return;}
  SetWindowTextW(searchBox,value.c_str());submitChangedSearch(hwnd,true);activateSearch(hwnd);
  SendMessageW(searchBox,EM_SETSEL,value.size(),value.size());
 }
}
} // namespace dk_native
