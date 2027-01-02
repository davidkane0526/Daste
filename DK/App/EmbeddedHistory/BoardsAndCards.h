// Part of EmbeddedHistory.h: boards, card hit testing, card menus and pins.
// Include only from EmbeddedHistory.h, in the order listed there.
#pragma once
namespace dk_native {
void manageBoard(HWND hwnd,bool remove,std::int64_t id){
 if(!id||busy||loading||!sameDatabase())return;
 busy=true;
 if(remove){
   if(prompt(hwnd,tr(L"Delete this pinboard only if it is empty? No clips will be deleted."),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES){
     const bool protectedBoard=dk::panel::engineCompatibility().protectedBoard(id);
     if(protectedBoard)operationNotice=tr(L"Pinboard is in use and cannot be removed");
     else if(startClipMutation(hwnd,dk::ClipMutationKind::removeBoard,{id}))return;
     else operationNotice=tr(L"Pinboard is not empty, in use, or unavailable");
   }
 }else{
   try{std::wstring value;for(const auto& item:page.boards)if(item.id==id){value=wide(item.title);break;}
     if(nameBoard(hwnd,true,value)&&sameDatabase()){
       busy=false;
       if(startClipMutation(hwnd,dk::ClipMutationKind::renameBoard,{id},false,0,false,std::u16string(value.begin(),value.end())))return;
       operationNotice=tr(L"Rename failed");
     }
   }catch(...){dk::panel::discardPanelException();}
 }
 busy=false;cursors.assign(1,0);requestPage(hwnd);
}
std::wstring boardTitle(std::size_t i){
 if(i==0)return tr(L"All history");
 if(i>page.boards.size())return L"";
 auto s=wide(page.boards[i-1].title);return s.empty()?tr(L"Untitled pinboard"):s;
}
void selectBoard(HWND hwnd){
 if(loading||busy||transition.closing())return;
 resetMotion(hwnd);boardsOpen=true;boardSelection=0;
 for(std::size_t i=0;i<page.boards.size();++i)if(page.boards[i].id==board){boardSelection=i+1;break;}
 refreshAccess(hwnd);setSearchVisible(hwnd,false);SetFocus(hwnd);InvalidateRect(hwnd,nullptr,FALSE);
}
void openSelectedBoard(HWND hwnd){
 if(!boardsOpen||boardSelection>page.boards.size())return;
 board=boardSelection?page.boards[boardSelection-1].id:0;favorites=false;filter=0;cursors.assign(1,0);requestPage(hwnd);
}
void boardCommand(HWND hwnd,int command){
 if(!boardsOpen||busy||loading)return;
 switch(command){
 case 0:closeBoards(hwnd);return;
 case 1:createBoard(hwnd);return;
 case 2:openSelectedBoard(hwnd);return;
 case 3:case 4:if(boardSelection&&boardSelection<=page.boards.size())manageBoard(hwnd,command==4,page.boards[boardSelection-1].id);return;
 }
}
void moveBoardSelection(HWND hwnd,int delta){
 dk::BoardGrid g(clientWidth(hwnd),clientHeight(hwnd),sideDock());boardSelection=g.step(boardSelection,delta,page.boards.size()+1);refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);
}
void drawBoards(float w,float h){
 drawNavigation(w,h);dk::BoardGrid g(w,h,sideDock());
 const wchar_t* labels[]={tr(L"< Back"),tr(L"+ New"),tr(L"Open"),tr(L"Rename"),tr(L"Delete")};
 for(std::size_t i=0;i<5;++i){
   auto r=g.toolbar(i);bool disabled=i>=3&&boardSelection==0;
   auto rect=D2D1::RectF(r.left,r.top,r.right,r.bottom);
   if(i==1&&!highContrast)renderer.rounded(rect,static_cast<float>(uiStyle.tabRadius),palette.toolbar);
   renderer.mediumCentered(labels[i],rect,disabled?palette.muted:palette.foreground);
 }
 
 const auto first=g.first(boardSelection),total=page.boards.size()+1;
 for(std::size_t slot=0;slot<g.capacity()&&first+slot<total;++slot){
   auto i=first+slot;auto r=g.tile(slot);
   if(sideDock()){
     const auto row=D2D1::RectF(r.left,r.top,r.right,r.bottom);const float middle=(r.top+r.bottom)/2;const bool current=i&&page.boards[i-1].id==board;
     if(!highContrast)renderer.shadow(row,12,darkAppearance);
     renderer.rounded(row,12,palette.card);renderer.insetOutline(row,12,i==boardSelection?palette.selection:palette.line,i==boardSelection?uiStyle.selectionStroke/10.f:.75f);
     renderer.glyph(i?1:0,r.left+16,middle-10,20,palette.selection);
     renderer.middle(boardTitle(i),D2D1::RectF(r.left+16+renderer.glyphInkBounds(i?1:0,20).right+dk::buttonSpacing(14.f,dk::ButtonDensity::regular).iconGap,r.top,r.right-(current?96.f:14.f),r.bottom),palette.ink);
     if(current)renderer.labelRight(tr(L"Current board"),D2D1::RectF(r.right-96,r.top,r.right-14,r.bottom),palette.cardMuted);
     continue;
   }
   auto rect=D2D1::RectF(r.left,r.top,r.right,r.bottom);
   if(!highContrast)renderer.shadow(rect,12,darkAppearance);
   renderer.rounded(rect,12,palette.card);
   renderer.insetOutline(rect,12,palette.line,.75f);renderer.glyph(i?1:0,r.left+12,r.top+8,20,palette.selection);
   renderer.labelMiddle(i?tr(L"PINBOARD"):tr(L"HISTORY"),D2D1::RectF(r.left+12+renderer.glyphInkBounds(i?1:0,20).right+dk::buttonSpacing(12.f,dk::ButtonDensity::regular).iconGap,r.top+8,r.right-12,r.top+28),palette.cardMuted);
   renderer.mediumCentered(boardTitle(i),D2D1::RectF(r.left+12,r.top+30,r.right-12,r.bottom-22),palette.ink);
   renderer.centered(i&&page.boards[i-1].id==board?tr(L"Current board"):tr(L"Double-click to open"),D2D1::RectF(r.left+12,r.bottom-25,r.right-12,r.bottom-5),palette.cardMuted);
   if(i==boardSelection)renderer.insetOutline(rect,12,palette.selection,uiStyle.selectionStroke/10.f);
 }
 auto label=std::wstring(tr(L"Pinboards"))+L"  \u00b7  "+std::to_wstring(page.boards.size())+tr(L" groups | ")+std::to_wstring(first/g.capacity()+1)+L"/"+std::to_wstring((total+g.capacity()-1)/g.capacity());
 renderer.labelMiddle(label,D2D1::RectF(16,h-40,w-128,h-16),palette.muted);
 for(int i=0;i<2;++i){
   auto r=i?g.next():g.prev();renderer.rounded(D2D1::RectF(r.left,r.top,r.right,r.bottom),6,palette.toolbar);
   renderer.chevron((r.left+r.right)/2,(r.top+r.bottom)/2,i!=0,palette.foreground);
 }
 
}
std::size_t cardAt(HWND hwnd,float x,float y){
 if(sideDock())return boardsOpen||previewing||settingsOpen||transition.closing()?static_cast<std::size_t>(-1):sideCardAt(hwnd,x,y);
 const auto g=geometry(hwnd);
 if(boardsOpen||previewing||settingsOpen||transition.closing()||loading||x>=clientWidth(hwnd)-layout.outerInset)return static_cast<std::size_t>(-1);
 auto w=clientWidth(hwnd);syncPinStack(hwnd);
 if(x<layout.ordinaryLeft(w))return pinStack.hit(x,y,layout.outerInset,g.cardTop,layout.cardWidth,g.cardBottom-g.cardTop,float(uiStyle.cardRadius));
 if(y<g.cardTop||y>g.cardBottom)return std::size_t(-1);
 auto i=motion.hit(x,page.rows.size(),layout.ordinaryLeft(w),layout.stride(),layout.cardWidth);return i>=page.pinned?i:std::size_t(-1);
}
// Shared geometry for paint and hit testing; fixed cards use the fixed layer.
int quickCardAction(HWND hwnd,std::size_t index,float x,float y){
 if(index>=page.rows.size()||loading||busy)return 0;
 if(sideDock())return sideQuickAction(hwnd,index,x,y);
 auto w=clientWidth(hwnd);auto g=geometry(hwnd);
 syncPinStack(hwnd);
 float right=0.f;
 if(index<page.pinned){
   const auto pose=pinStack.pose(index,layout.outerInset,g.cardTop,layout.cardWidth,g.cardBottom-g.cardTop);
   // No action may fire on an obscured or still-moving back card.
   if(layout.depthStack()&&(index!=pinStack.front()||pose.scale<.999f||pinStack.active()))return 0;
   if(pinStack.hit(x,y,layout.outerInset,g.cardTop,layout.cardWidth,g.cardBottom-g.cardTop,float(uiStyle.cardRadius))!=index)return 0;
   x=pose.localX(x);y=pose.localY(pose.x+x*pose.scale,y)+g.cardTop;right=layout.cardWidth;
 }else right=motion.x(index,layout.ordinaryLeft(w),layout.stride())+layout.cardWidth;
 if(y<g.cardTop+2||y>=g.cardTop+34)return 0;
 if(x>=right-34&&x<right-4)return 2;
 if(x>=right-64&&x<right-34)return 1;
 return 0;
}
void quickCardToggle(HWND hwnd,std::size_t index,int button){
 if(busy||loading||index>=page.rows.size()||!sameDatabase())return;
 auto id=page.rows[index].id;auto now=GetTickCount64();
 if(lastQuickId==id&&lastQuickButton==button&&now-lastQuickTick<GetDoubleClickTime())return;
 lastQuickId=id;lastQuickButton=button;lastQuickTick=now;cancelDrag(hwnd);
 bool started=false;
 if(button==1)started=startClipMutation(hwnd,dk::ClipMutationKind::favorite,{id},!page.rows[index].favorite,0,true);
 else if(button==2)started=startClipMutation(hwnd,dk::ClipMutationKind::pin,{id},index>=page.pinned,board,true);
 if(!started){status=tr(button==2?L"Pin change failed":L"Favorites update failed");InvalidateRect(hwnd,nullptr,FALSE);return;}
 // Feedback belongs to the click, not to the database round trip: the star
 // fills (reverted if the write fails) and the button pulses immediately.
 if(button==1&&!favorites)page.rows[index].favorite=!page.rows[index].favorite;
 actionPulse.begin(dk::motion::nowMs(),animationsAllowed(),260);if(actionPulse.active())startVisualTimer(hwnd);
 InvalidateRect(hwnd,nullptr,FALSE);
}
bool pickCard(HWND hwnd,float x,float y,bool context=false){
 auto i=cardAt(hwnd,x,y);if(i>=page.rows.size())return false;
 if(context){if(!selection.contains(i))selection.click(i);}
 else selection.click(i,(GetKeyState(VK_CONTROL)&0x8000)!=0,(GetKeyState(VK_SHIFT)&0x8000)!=0);
 // Ctrl-click may deselect the focused card; preserve a valid action target.
 layout.selected=i;
 if(!selection.contains(i))for(std::size_t j=0;j<page.rows.size();++j)if(selection.contains(j)){layout.selected=j;break;}
 SetFocus(hwnd);layout.normalize(layoutExtent(hwnd));animateMotion(hwnd);return true;
}
bool orderScope(){
 return !boardsOpen&&!loading&&!busy&&!previewing&&!settingsOpen&&!favorites&&!filter&&query.empty()&&selection.size()==1&&layout.selected<page.rows.size();
}
bool canReorder(std::size_t i){
 if(!orderScope()||i>=page.rows.size()||i==layout.selected)return false;
 const auto& src=page.rows[layout.selected];const auto& dest=page.rows[i];
 return (src.stickyOrder!=-2147483647.)==(dest.stickyOrder!=-2147483647.)&&(!layout.depthStack()||src.stickyOrder==-2147483647.);
}
void insertCard(HWND hwnd,const PendingOrder& source,std::size_t i,bool before){
 if(!orderScope()||!source.id||source.scope!=board||i>=page.rows.size()||!sameDatabase())return;
 const auto& dest=page.rows[i];const bool pinned=dest.stickyOrder!=-2147483647.;if(dest.id==source.id||pinned!=source.pinned)return;
 if(startClipMutation(hwnd,pinned?dk::ClipMutationKind::insertPinnedOrder:dk::ClipMutationKind::insertOrder,{source.id,dest.id},before,board,false,{},source.rank,pinned?dest.stickyOrder:dest.sortOrder))return;
 pickedOrder={};operationNotice=tr(L"Order changed, tied or too dense; no change");
 cursors.assign(1,0);requestPage(hwnd);
}
void rememberOrder(HWND hwnd){
 if(!orderScope())return;const auto& src=page.rows[layout.selected];const bool pinned=src.stickyOrder!=-2147483647.;
 pickedOrder={src.id,board,pinned?src.stickyOrder:src.sortOrder,pinned};InvalidateRect(hwnd,nullptr,FALSE);
}
// Explicit order UI also works when 3D stack exposes only narrow edges.
void pinnedOrderMenu(HWND hwnd,POINT pt,std::size_t source=static_cast<std::size_t>(-1)){
 if(!orderScope()||page.pinned<2)return;
 auto titleFor=[&](std::size_t i){auto label=page.rows[i].summary.substr(0,64);for(auto& c:label)if(c==L'\r'||c==L'\n'||c==L'\t'||c==L'&')c=L' ';if(label.empty())label=tr(kinds[page.rows[i].kind]);return std::to_wstring(i+1)+L". "+label;};
 if(source>=page.pinned){
  HMENU menu=CreatePopupMenu();if(!menu)return;
  AppendMenuW(menu,MF_STRING|MF_GRAYED,0,tr(L"Choose pinned card to move"));
  for(std::size_t i=0;i<page.pinned;++i){auto label=titleFor(i);AppendMenuW(menu,MF_STRING,4500+i,label.c_str());}
  busy=true;auto choice=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
  if(choice<4500||choice>=4500+page.pinned)return;source=choice-4500;
 }
 if(source>=page.pinned||!sameDatabase())return;
 const auto& src=page.rows[source];PendingOrder moving{src.id,board,src.stickyOrder,true};
 HMENU menu=CreatePopupMenu();if(!menu)return;
 AppendMenuW(menu,MF_STRING|MF_GRAYED,0,tr(L"Choose new pinned position"));
 for(std::size_t i=0;i<page.pinned;++i){
  if(i==source)continue;auto label=titleFor(i);auto before=std::wstring(tr(L"Insert before"))+L" "+label,after=std::wstring(tr(L"Insert after"))+L" "+label;
  AppendMenuW(menu,MF_STRING,5000+2*i,before.c_str());AppendMenuW(menu,MF_STRING,5001+2*i,after.c_str());
 }
 busy=true;auto choice=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 if(choice>=5000&&choice<5000+2*page.pinned)insertCard(hwnd,moving,(choice-5000)/2,(choice-5000)%2==0);
}
// One file from a file card goes to the iPhone pasteboard; the user pastes it
// in Files (or saves it with a shortcut). Several files or folders are refused.
void sendCardFileToIPhone(HWND hwnd,std::int64_t clipId){
 if(busy||!sameDatabase()||clipId<=0)return;
 std::wstring file;
 try{
  dk::NativeHistoryStore store(path,false,true);
  auto data=store.readPayload(clipId);
  const auto* drop=data.status==dk::ClipboardLoadStatus::loaded?data.payload.find(dk::ClipboardFormatId::fileDrop):nullptr;
  if(drop){auto list=dk::dropFiles(drop->bytes.data(),drop->bytes.size());if(list.names.size()==1&&!list.truncated)file.assign(list.names.front().begin(),list.names.front().end());}
 }catch(...){}
 const auto attr=file.empty()?INVALID_FILE_ATTRIBUTES:GetFileAttributesW(file.c_str());
 if(attr==INVALID_FILE_ATTRIBUTES||(attr&FILE_ATTRIBUTE_DIRECTORY)){
  busy=true;prompt(hwnd,language?L"\u53ea\u80fd\u53d1\u9001\u4e00\u4e2a\u4ecd\u5728\u7535\u8111\u4e0a\u7684\u6587\u4ef6\uff08\u4e0d\u652f\u6301\u6587\u4ef6\u5939\u548c\u591a\u4e2a\u6587\u4ef6\uff09\u3002":L"Only one file that is still on this PC can be sent (not folders or several files).",L"Daste",MB_OK|MB_ICONWARNING);busy=false;return;
 }
 if(!iphoneSendFile(file)){
  busy=true;prompt(hwnd,language?L"\u65e0\u6cd5\u53d1\u9001\uff1aiPhone \u672a\u8fde\u63a5\uff0c\u6216\u6587\u4ef6\u8d85\u8fc7 32 MB\u3002":L"Could not send: the iPhone is not connected, or the file is larger than 32 MB.",L"Daste",MB_OK|MB_ICONWARNING);busy=false;return;
 }
 operationNotice=language?L"\u5df2\u53d1\u9001\u5230 iPhone \u526a\u8d34\u677f\uff0c\u53ef\u5728\u201c\u6587\u4ef6\u201d App \u91cc\u7c98\u8d34":L"Sent to the iPhone clipboard; paste it in the Files app";
 InvalidateRect(hwnd,nullptr,FALSE);
}
void cardMenu(HWND hwnd,POINT pt){
 if(busy||previewing||loading||layout.selected>=page.rows.size())return;
 if(!currentSearchForAction(hwnd))return;
 auto id=page.rows[layout.selected].id;auto multiple=selection.size()>1;HMENU menu=CreatePopupMenu();if(!menu)return;
 auto* mcpOwner=currentMcp();
 const auto mcpRevision=page.rows[layout.selected].crc;
 const auto mcpTicket=mcpOwner?mcpOwner->selectionRequest():0;
 const bool mcpImage=mcpTicket&&mcpOwner->selectionWantsImage(mcpTicket);
 if(mcpTicket&&mcpEligibleCard(hwnd,id,mcpRevision,mcpImage)&&
    AppendMenuW(menu,MF_STRING,26,mcpImage?(language?L"仅向 AI 分享图片预览…":L"Share this image preview with AI once..."):
      (language?L"仅向 AI 分享这条文本…":L"Share this text with AI once...")))
  SetPropW(hwnd,L"Daste.McpShareMenu",reinterpret_cast<HANDLE>(INT_PTR(mcpImage?2:1))); // visible command, never a ticket or card ID
 AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),1,tr(L"Paste"));
 AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),2,tr(L"Paste as plain text"));
 HMENU transformMenu=nullptr;
 if(!multiple&&page.rows[layout.selected].kind!=2&&page.rows[layout.selected].kind!=4){
  transformMenu=CreatePopupMenu();
  if(transformMenu){
   AppendMenuW(transformMenu,MF_STRING,7401,tr(L"UPPERCASE"));
   AppendMenuW(transformMenu,MF_STRING,7402,tr(L"lowercase"));
   AppendMenuW(transformMenu,MF_STRING,7403,tr(L"Title Case"));
   AppendMenuW(transformMenu,MF_STRING,7404,tr(L"Trim whitespace"));
   AppendMenuW(transformMenu,MF_STRING,7405,tr(L"Collapse to single line"));
   AppendMenuW(transformMenu,MF_STRING,7406,tr(L"Slugify (kebab-case)"));
   AppendMenuW(transformMenu,MF_STRING,7407,tr(L"Windows path -> POSIX slashes"));
   AppendMenuW(transformMenu,MF_STRING,7408,tr(L"Append current timestamp"));
   AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(transformMenu),tr(L"Paste transformed"));
  }
 }
 if(multiple&&dk::panel::backend().capabilities().imageComposition){
  AppendMenuW(menu,MF_STRING,21,language?L"横向拼接图片并粘贴":L"Paste images side by side");
  AppendMenuW(menu,MF_STRING,22,language?L"纵向拼接图片并粘贴":L"Paste images vertically");
 }
 AppendMenuW(menu,MF_STRING,3,multiple?tr(L"Copy selected clips"):tr(L"Copy to clipboard"));
 AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),4,tr(L"Preview"));
 AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),8,tr(L"Edit (F2)..."));
#ifdef DASTE_NATIVE_BACKEND_ONLY
 const wchar_t* zhTools[]={L"打开文本副本…",L"打开图片副本…",L"打开富文本副本…",L"比较两条文本…"};
 const wchar_t* enTools[]={L"Open text copy...",L"Open image copy...",L"Open RTF copy...",L"Compare two texts..."};
 for(int i=0;i<4;++i)if(selection.size()==(i==3?2:1)&&!dk::panel::PanelProfile::GetProfileString(dk::win32::tools::keys[i],L"").empty())
  AppendMenuW(menu,MF_STRING,7300+i,language?zhTools[i]:enTools[i]);
#endif
 AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),9,tr(L"Properties..."));
 AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),20,language?L"设置条目快捷键…":L"Set clip shortcut...");
 AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),23,tr(L"Export clip file..."));
 AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),24,tr(L"Remove a stored format..."));
 AppendMenuW(menu,MF_STRING,25,tr(L"New clip..."));
 const auto kind=page.rows[layout.selected].kind;
 const bool textCandidate=kind==1||kind==3||kind==6;
 AppendMenuW(menu,MF_STRING|((multiple||!textCandidate||peerConnectionTask.valid()||liveSync.active())?MF_GRAYED:0),10,tr(L"Send text to device"));
 const bool richCandidate=kind!=4;
 AppendMenuW(menu,MF_STRING|((multiple||!richCandidate||peerConnectionTask.valid()||liveSync.active())?MF_GRAYED:0),16,tr(L"Send image or rich text"));
 if(kind==4&&dk::panel::services().iphoneSync())
  AppendMenuW(menu,MF_STRING|((multiple||!iphoneCanSendFile())?MF_GRAYED:0),27,language?L"\u53d1\u9001\u5230 iPhone":L"Send to iPhone");
 AppendMenuW(menu,MF_STRING,6,multiple?tr(L"Toggle favorites for selection"):(page.rows[layout.selected].favorite?tr(L"Remove favorite (allow auto-delete)"):tr(L"Favorite (protect from auto-delete)")));
 AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),15,tr(page.rows[layout.selected].stickyOrder==-2147483647.?L"Pin card":L"Unpin card"));
 AppendMenuW(menu,MF_STRING,7,tr(L"Move to pinboard..."));AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 AppendMenuW(menu,MF_STRING|(multiple?MF_GRAYED:0),5,tr(L"Delete..."));
 if(orderScope()){
   AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
   const auto& row=page.rows[layout.selected];
   const bool pinned=row.stickyOrder!=-2147483647.;
   AppendMenuW(menu,MF_STRING,11,tr(pinned?L"Pick up pinned card for reordering":L"Pick up card for reordering across pages"));
   if(pinned){
    AppendMenuW(menu,MF_STRING|(layout.selected==0?MF_GRAYED:0),17,tr(L"Move pinned card earlier"));
    AppendMenuW(menu,MF_STRING|(layout.selected+1>=page.pinned?MF_GRAYED:0),18,tr(L"Move pinned card later"));
    AppendMenuW(menu,MF_STRING|(page.pinned<2?MF_GRAYED:0),19,tr(L"Reorder pinned cards..."));
   }
   if(pickedOrder.id){bool allowed=pickedOrder.scope==board&&pickedOrder.id!=row.id&&pickedOrder.pinned==pinned;
     AppendMenuW(menu,MF_STRING|(allowed?0:MF_GRAYED),12,tr(L"Insert picked card before this"));
     AppendMenuW(menu,MF_STRING|(allowed?0:MF_GRAYED),13,tr(L"Insert picked card after this"));
     AppendMenuW(menu,MF_STRING,14,tr(L"Cancel picked card"));}
 }
 busy=true;auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 RemovePropW(hwnd,L"Daste.McpShareMenu");
 if(selected==26){beginMcpProof(hwnd,mcpOwner,mcpTicket,id,mcpRevision,mcpImage);return;}
 if(selected==25){createNewClipDialog(hwnd);return;}
 if(layout.selected>=page.rows.size()||page.rows[layout.selected].id!=id)return;
 if(selected>=7401&&selected<=7408){pasteTransformedClip(hwnd,id,static_cast<int>(selected));return;}
 if(selected==23){exportClipFileDialog(hwnd,id);return;}
 if(selected==24){removeStoredFormatMenu(hwnd,id,pt);return;}
#ifdef DASTE_NATIVE_BACKEND_ONLY
 if(selected>=7300&&selected<=7303&&sameDatabase()){
  const int i=selected-7300;
  auto exe=dk::panel::PanelProfile::GetProfileString(dk::win32::tools::keys[i],L"");
  auto ids=selectedIds();
  auto question=(language?L"保存副本到 %LOCALAPPDATA%\\Daste\\Exports 并使用以下程序打开？修改不会写回历史。\n":L"Keep copies in %LOCALAPPDATA%\\Daste\\Exports and open with the following program? Edits do not change history.\n")+exe;
  if(!confirmOption(hwnd,question.c_str())||!sameDatabase()||ids!=selectedIds())return;
  bool useUtf8=i!=3||dk::panel::PanelProfile::GetProfileLong(dk::win32::tools::keys[5],1)!=0;
  if(!SetTimer(hwnd,toolTimer,80,nullptr))return;
  if(!toolJob.start([db=path,ids,exe,i,useUtf8]{return dk::win32::tools::launch(db,ids,static_cast<dk::win32::tools::Action>(i),exe,useUtf8);})){
   KillTimer(hwnd,toolTimer);return;
  }
  busy=true;return;
 }
#endif
 if(selected==21||selected==22){startImagePaste(hwnd,selected==21);return;}
 if(selected==27){sendCardFileToIPhone(hwnd,id);return;}
 switch(selected){case 20:if(!multiple)editHistoryKey(hwnd,id);break;case 1:action(hwnd,0);break;case 2:action(hwnd,0,true);break;case 3:action(hwnd,1);break;case 4:requestPreview(hwnd);break;case 5:action(hwnd,2);break;case 6:setFavorite(hwnd);break;case 7:moveBoard(hwnd,pt);break;case 8:editClip(hwnd);break;case 9:showProperties(hwnd);break;case 10:if(!multiple&&textCandidate&&sameDatabase()&&selection.size()==1&&selection.contains(layout.selected)){const auto row=page.rows[layout.selected];startPeerConnection(hwnd,dk::sync::PeerConnectionMode::sendText,row.id,row.crc,row.summary);}break;case 16:if(!multiple&&richCandidate&&sameDatabase()&&selection.size()==1&&selection.contains(layout.selected)){const auto row=page.rows[layout.selected];startPeerConnection(hwnd,dk::sync::PeerConnectionMode::sendPayload,row.id,row.crc,row.summary);}break;case 11:rememberOrder(hwnd);break;case 12:case 13:{auto source=pickedOrder;insertCard(hwnd,source,layout.selected,selected==12);break;}case 14:pickedOrder={};InvalidateRect(hwnd,nullptr,FALSE);break;case 17:case 18:{auto i=layout.selected;if(i<page.pinned&&((selected==17&&i>0)||(selected==18&&i+1<page.pinned))){auto& row=page.rows[i];insertCard(hwnd,{row.id,board,row.stickyOrder,true},selected==17?i-1:i+1,selected==17);}break;}case 19:pinnedOrderMenu(hwnd,pt,layout.selected);break;case 15:if(!multiple&&sameDatabase()){if(!startClipMutation(hwnd,dk::ClipMutationKind::pin,{id},page.rows[layout.selected].stickyOrder==-2147483647.,board)){status=tr(L"Pin change failed");InvalidateRect(hwnd,nullptr,FALSE);}}break;}
}
dk::PanelRect pinOverflowRect(const dk::PanelGeometry& g){
 auto right=g.footerStatus.right;return {(std::max)(g.footerStatus.left,right-(g.vertical?62.f:100.f)),g.footerStatus.top,right,g.footerStatus.bottom};
}
void showHiddenPins(HWND hwnd){
 if(loading||busy||page.pinned<=layout.fixedVisible(layoutExtent(hwnd)))return;
 auto fixed=layout.fixedVisible(layoutExtent(hwnd));HMENU menu=CreatePopupMenu();if(!menu)return;
 if(orderScope()&&page.pinned>1){AppendMenuW(menu,MF_STRING,4299,tr(L"Reorder pinned cards..."));AppendMenuW(menu,MF_SEPARATOR,0,nullptr);}
 for(std::size_t i=fixed;i<page.pinned;++i){auto label=page.rows[i].summary.substr(0,64);for(auto& c:label)if(c==L'\r'||c==L'\n'||c==L'\t'||c==L'&')c=L' ';if(label.empty())label=tr(kinds[page.rows[i].kind]);AppendMenuW(menu,MF_STRING,4300+i,label.c_str());}
 if(page.pinsMore)AppendMenuW(menu,MF_STRING|MF_GRAYED,0,tr(L"Refine search for more pinned clips"));
 auto r=pinOverflowRect(geometry(hwnd));auto dpi=uiDpi(hwnd);POINT pt{MulDiv(static_cast<int>(r.left),dpi,96),MulDiv(static_cast<int>(r.top),dpi,96)};ClientToScreen(hwnd,&pt);
 busy=true;auto choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_BOTTOMALIGN|TPM_RIGHTBUTTON,pt.x,pt.y,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 if(choice==4299){pinnedOrderMenu(hwnd,pt);return;}
 if(choice>=4300+fixed&&choice<4300+page.pinned){layout.selected=choice-4300;selection.click(layout.selected);action(hwnd,0);}
}
// Accessible action IDs of the two header buttons, below every other range.
constexpr LONG quickAccessBase=-2000;
LONG quickAccessAction(std::size_t index,int button){return quickAccessBase-static_cast<LONG>(index*2)-(button-1);}
// Where a card is painted relative to its layout slot, in card-local DIPs.
// Paint and accessibility share it, so reported bounds match the pixels
// during hover lift, page reveal and reflow.
D2D1_POINT_2F cardPaintOffset(std::size_t i,float reveal){
 const bool pinned=i<page.pinned;const auto id=page.rows[i].id;
 const float lift=!pinned&&animationsAllowed()?cardMotion.hoverWeight(id)*2.f:0.f;
 return {cardMotion.offsetX(id),(pinned?0.f:(1.f-reveal)*5.f-lift)+cardMotion.offsetY(id)};
}
dk::AccessibleSnapshot accessSnapshot(HWND hwnd){
 dk::AccessibleSnapshot result;result.window=hwnd;result.message=accessibleAction;result.token=accessSerial;
 auto dpi=uiDpi(hwnd);float scale=(dpi?dpi:96)/96.f;
 auto pixels=[&](dk::PanelRect r){return RECT{std::lround(r.left*scale),std::lround(r.top*scale),std::lround(r.right*scale),std::lround(r.bottom*scale)};};
 auto add=[&](LONG action,LONG role,LONG state,dk::PanelRect r,std::wstring name){result.items.push_back({action,role,state,pixels(r),std::move(name)});};
 const auto w=clientWidth(hwnd);const auto g=geometry(hwnd);
 if(boardsOpen){
   dk::BoardGrid grid(w,clientHeight(hwnd),sideDock());const wchar_t* names[]={L"Back to history",L"New pinboard",L"Open selected pinboard",L"Rename selected pinboard",L"Delete selected empty pinboard"};
   for(int i=0;i<5;++i)add(-201-i,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE|((i>=3&&!boardSelection)?STATE_SYSTEM_UNAVAILABLE:0),grid.toolbar(i),names[i]);
   auto first=grid.first(boardSelection);for(std::size_t slot=0;slot<grid.capacity()&&first+slot<=page.boards.size();++slot){auto i=first+slot;add(-1000-static_cast<LONG>(i),ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE|(i==boardSelection?STATE_SYSTEM_SELECTED:0),grid.tile(slot),boardTitle(i));if(i==boardSelection)result.focused=static_cast<LONG>(result.items.size());}
   add(-206,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE,grid.prev(),L"Previous board page");add(-207,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE,grid.next(),L"Next board page");
 }else if(settingsOpen){
   if(updateView){for(int i=0;i<updateActionCount;++i)add(-401-i,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE|((nativeUpdate.installing()||(nativeUpdate.running()&&i!=0&&i!=5)||(i==2&&nativeAvailable<=dk::programVersion))?STATE_SYSTEM_UNAVAILABLE:0),updateActionRect(w,clientHeight(hwnd),i),updateActionName(i));result.focused=updateSelection+1;return result;}
   if(settingsIndexOpen){
     for(int i=0;i<publicSettingsCount;++i)add(-700-i,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE|(i==settingsIndexSelection?STATE_SYSTEM_SELECTED:0),categoryRect(w,clientHeight(hwnd),i),tr(settingsTabs[publicSettingsPages[i]]));
     add(-305,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE,g.tabs[4],tr(L"Settings"));
     result.focused=settingsIndexSelection+1;return result;
   }
   for(int i=0;i<settingTabCount();++i)add(-301-i,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE,settingTab(w,i),tr(settingsTabs[settingTabPage(i)]));
   for(int i=0;i<settingCount();++i)add(-101-i,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE|((nativeSettingReadOnly(i)||syncReadOnly(i))?STATE_SYSTEM_READONLY:0),settingRect(w,i),std::wstring(settingName(i))+L": "+settingValue(i));
   add(-305,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE,g.tabs[4],tr(L"All settings categories"));
   result.focused=settingsSelection+settingTabCount()+1;
 }else if(!previewing){
   const wchar_t* names[]={tr(L"History"),tr(L"Pinboards"),tr(L"Favorites"),tr(L"Filter"),tr(L"Settings")};
   for(int i=0;i<5;++i)add(-1-i,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE,g.tabs[i],tr(names[i]));
   if(page.pinned>layout.fixedVisible(layoutExtent(hwnd)))add(-6,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE,pinOverflowRect(g),tr(L"Pinned"));
   // Sample copies: a query must not advance or finish a running animation.
   auto revealing=pageReveal;const float reveal=revealing.value(dk::motion::nowMs());
   std::vector<dk::AccessibleItem> quick;
   if(!loading)for(std::size_t i=0;i<page.rows.size();++i){
     if(sideDock()){
       const auto& row=page.rows[i];const bool pinned=i<page.pinned;const float extent=layoutExtent(hwnd);
       auto r=sideCardRect(hwnd,i);const float shift=pinned?cardMotion.offsetY(row.id):cardPaintOffset(i,reveal).y;r.top+=shift;r.bottom+=shift;
       const float top=pinned?g.cardTop:g.cardTop+layout.ordinaryLeft(extent);
       const bool off=(pinned&&i>=layout.fixedVisible(extent))||r.bottom<=top||r.top>=g.cardBottom;
       LONG state=STATE_SYSTEM_SELECTABLE|STATE_SYSTEM_FOCUSABLE|(selection.contains(i)?STATE_SYSTEM_SELECTED:0)|(off?STATE_SYSTEM_OFFSCREEN:0);
       const auto card=r;if(!off){r.top=(std::max)(r.top,top);r.bottom=(std::min)(r.bottom,g.cardBottom);}
       add(static_cast<LONG>(row.id),ROLE_SYSTEM_LISTITEM,state,r,std::wstring(row.partial?(language?L"部分格式未保存 / ":L"Some formats not saved / "):L"")+(pinned?std::wstring(tr(L"Pinned"))+L" / ":L"")+std::wstring(tr(kinds[row.kind]))+L": "+row.summary.substr(0,100));
       if(!off)for(int button=1;button<=2;++button){
         const bool on=button==1?row.favorite:pinned;if(!on&&i!=hovered&&!selection.contains(i))continue;
         const auto b=dk::sideCardButton(card,button,sideTall(i));if(b.top<top||b.bottom>g.cardBottom)continue;
         quick.push_back({quickAccessAction(i,button),ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE|(on?STATE_SYSTEM_PRESSED:0),pixels(b),tr(button==1?L"Favorites":L"Pinned"),static_cast<LONG>(result.items.size())});
       }
       if(i==layout.selected)result.focused=static_cast<LONG>(result.items.size());
       continue;
     }
     syncPinStack(hwnd);
     const auto& row=page.rows[i];const auto exposed=pinStack.exposed(i,layout.outerInset,g.cardTop,layout.cardWidth,g.cardBottom-g.cardTop);
     const bool pinned=i<page.pinned,stacked=pinned&&layout.depthStack();
     auto shift=cardPaintOffset(i,reveal);
     // The depth stack paints through its pose and never applies offsetX.
     if(stacked)shift={0.f,shift.y*pinStack.pose(i,layout.outerInset,g.cardTop,layout.cardWidth,g.cardBottom-g.cardTop).scale};
     auto x=(pinned?exposed.left:motion.x(i,layout.ordinaryLeft(w),layout.stride()))+shift.x;
     const float exposedWidth=i<page.pinned?exposed.right-exposed.left:layout.cardWidth;
     LONG state=STATE_SYSTEM_SELECTABLE|STATE_SYSTEM_FOCUSABLE;if(selection.contains(i))state|=STATE_SYSTEM_SELECTED;
     if((i<page.pinned&&i>=layout.fixedVisible(w))||(i>=page.pinned&&x+layout.cardWidth<=layout.ordinaryLeft(w))||x>=w-layout.outerInset)state|=STATE_SYSTEM_OFFSCREEN;
     std::wstring name=std::wstring(row.partial?(language?L"部分格式未保存 / ":L"Some formats not saved / "):L"")+(i<page.pinned?std::wstring(tr(L"Pinned"))+L" / ":L"")+std::wstring(tr(kinds[row.kind]))+L": "+row.summary.substr(0,100);
     add(static_cast<LONG>(row.id),ROLE_SYSTEM_LISTITEM,state,{(std::max)(x,i<page.pinned?layout.outerInset:layout.ordinaryLeft(w)),(i<page.pinned?exposed.top:g.cardTop)+shift.y,(std::min)(x+exposedWidth,w-layout.outerInset),(i<page.pinned?exposed.bottom:g.cardBottom)+shift.y},std::move(name));
     // Header buttons, only while painted. A card fading out of hover still
     // counts, and an obscured or moving back card has no usable button.
     if(!(state&STATE_SYSTEM_OFFSCREEN)&&(!stacked||(i==pinStack.front()&&!pinStack.active()))){
       const bool all=i==hovered||selection.contains(i)||cardMotion.hoverWeight(row.id)>.004f;
       const float right=x+layout.cardWidth,top=g.cardTop+shift.y;
       for(int button=1;button<=2;++button){
         const bool on=button==1?row.favorite:pinned;if(!all&&!on)continue;
         const float left=right-(button==1?64.f:34.f);
         if(left<(pinned?layout.outerInset:layout.ordinaryLeft(w))||left+30.f>w-layout.outerInset)continue;
         quick.push_back({quickAccessAction(i,button),ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE|(on?STATE_SYSTEM_PRESSED:0),pixels({left,top+2.f,left+30.f,top+34.f}),tr(button==1?L"Favorites":L"Pinned"),static_cast<LONG>(result.items.size())});
       }
     }
     if(i==layout.selected)result.focused=static_cast<LONG>(result.items.size());
   }
   for(auto& item:quick)result.items.push_back(std::move(item));
 }else {
   const auto pane=previewPane(hwnd);const auto toolbar=previewToolbar(pane.right-pane.left);
   for(int i=0;i<5;++i)if(toolbar.visible(i)){auto r=toolbar.actions[i];r.left+=pane.left;r.right+=pane.left;add(-110-i,ROLE_SYSTEM_PUSHBUTTON,STATE_SYSTEM_FOCUSABLE|(previewEnabled(i)?0:STATE_SYSTEM_UNAVAILABLE),r,previewLabel(i));}
 }
 return result;
}
} // namespace dk_native
