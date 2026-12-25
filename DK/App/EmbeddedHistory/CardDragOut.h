// Part of EmbeddedHistory.h: dragging cards inside the panel and to other programs.
// Include only from EmbeddedHistory.h, in the order listed there.
#pragma once
#ifdef DASTE_NATIVE_BACKEND_ONLY
namespace dk_native {
// Clip kinds as short type marks on the dragged tile.
const wchar_t* dragBadge(int kind){
 constexpr const wchar_t* marks[]={L"",L"TXT",L"IMG",L"URL",L"FILE",L"RTF",L"CODE"};
 return kind>0&&kind<static_cast<int>(std::size(marks))?marks[kind]:L"";
}
std::wstring dragLabel(const std::wstring& text){
 std::wstring out;bool gap=false;
 for(auto c:text){
  if(c<=32||c==0x3000){gap=!out.empty();continue;}
  if(gap){out.push_back(L' ');gap=false;}
  out.push_back(c);if(out.size()>=64)break;
 }
 return out;
}
dk::CardDragVisual dragVisual(){
 const auto& row=page.rows[layout.selected];dk::CardDragVisual v;
 v.count=static_cast<unsigned>(dragIds.size());v.dark=darkAppearance;v.highContrast=highContrast;v.accent=palette.selection;
 if(row.kind==2&&row.preview.width&&row.preview.bgra.size()==std::size_t(row.preview.width)*row.preview.height*4){
  v.photo=true;v.picture=row.preview;v.picture.hdrPixels.reset();
 }else if(row.appIcon)v.picture=*row.appIcon;
 v.badge=dragBadge(row.kind);
 v.label=v.count>1?std::to_wstring(v.count)+(language?L" 个条目":L" clips"):dragLabel(row.summary);
 if(v.label.empty())v.label=tr(kinds[(std::clamp)(row.kind,0,6)]);
 return v;
}
void startCardDragJob(HWND hwnd){
 const auto& row=page.rows[layout.selected];
 auto load=dk::panel::backend().dragLoader(dragIds);
 const bool single=dragIds.size()==1;
 const bool file=single&&row.kind!=4&&dk::panel::PanelProfile::GetProfileLong(L"DasteNativeDragExport",0)!=0;
 if(!SetTimer(hwnd,dragFileTimer,15,nullptr))return;
 if(!cardDragJob.start([load=std::move(load),db=path,id=row.id,kind=row.kind,file,single]{
   dk::win32::tools::CardDragData out;
   if(file)out.file=dk::win32::tools::cardFileExport(db,id,kind);
   if(out.file.bytes.empty()&&load)out.payload=load();
   if(single&&kind==4)dk::win32::tools::describeFiles(out);
   return out;
  })){KillTimer(hwnd,dragFileTimer);return;}
 cardDragJobSerial=cardDragSerial;
}
// The pointer passed the drag threshold: show the tile at once, read the
// original formats on a worker and hand over to OLE when they are ready.
void beginCardDrag(HWND hwnd){
 if(busy||layout.selected>=page.rows.size())return;
 try{
  dragIds=selectedIds();++cardDragSerial;if(dragIds.empty())return;
  POINT at{};GetCursorPos(&at);dragImage.show(dragVisual(),at);
  if(!cardDragJob.valid())startCardDragJob(hwnd);
 }catch(...){dk::panel::discardPanelException();}
}
// Drop marker for a position in the panel. Repaints only when it changes.
void updateDragHover(HWND hwnd,float x,float y){
 const auto next=drag.target(geometry(hwnd),x,y);
 const auto i=cardAt(hwnd,x,y);
 const auto target=drag.active()&&next==dk::CardDrop::none&&canReorder(i)?i:static_cast<std::size_t>(-1);
 bool before=reorderBefore;
 if(target<page.rows.size())before=x<(i<page.pinned?layout.fixedX(i):motion.x(i,layout.ordinaryLeft(clientWidth(hwnd)),layout.stride()))+layout.cardWidth/2;
 if(next==dropTarget&&target==reorderTarget&&before==reorderBefore)return;
 dropTarget=next;reorderTarget=target;reorderBefore=before;InvalidateRect(hwnd,nullptr,FALSE);
}
void clearDragHover(HWND hwnd){
 if(dropTarget==dk::CardDrop::none&&reorderTarget==static_cast<std::size_t>(-1))return;
 dropTarget=dk::CardDrop::none;reorderTarget=static_cast<std::size_t>(-1);InvalidateRect(hwnd,nullptr,FALSE);
}
void finishPanelDrop(HWND hwnd,float x,float y){
 auto insertion=drag.active()?cardAt(hwnd,x,y):static_cast<std::size_t>(-1);
 const bool before=insertion<page.rows.size()&&x<(insertion<page.pinned?layout.fixedX(insertion):motion.x(insertion,layout.ordinaryLeft(clientWidth(hwnd)),layout.stride()))+layout.cardWidth/2;
 const bool wasDrag=drag.active();auto destination=drag.release(geometry(hwnd),x,y);
 cancelDrag(hwnd);InvalidateRect(hwnd,nullptr,FALSE);
 // The page may have been refreshed while the card was in the air.
 if(wasDrag&&(layout.selected>=page.rows.size()||selectedIds()!=dragIds))return;
 if(destination==dk::CardDrop::favorites)setFavorite(hwnd,true);
 else if(destination==dk::CardDrop::boards)moveBoard(hwnd,menuPoint(hwnd,1));
 else if(wasDrag&&canReorder(insertion)){auto& src=page.rows[layout.selected];const bool pinned=src.stickyOrder!=-2147483647.;insertCard(hwnd,PendingOrder{src.id,board,pinned?src.stickyOrder:src.sortOrder,pinned},insertion,before);}
 else if(!wasDrag&&selection.size()>1&&layout.selected<page.rows.size())selection.click(layout.selected);
}
// The window under the pointer refused the OLE drop. Focus the input control
// there, or the input that was selected in that window when Daste opened, and
// paste through the same guarded path as a double-click.
void dropIntoInput(HWND hwnd,std::vector<dk::ClipId> ids,POINT at,dk::win32::DropInputProbe& probe){
 const HWND root=dk::win32::dropRootAt(at);
 if(!root||ids.empty()||busy||loading||previewing||settingsOpen||transition.closing()||!sameDatabase())return;
 auto target=pasteTarget;bool automation=false;
 auto* rules=dk::panel::backend().applicationRules();auto* settings=&dk::panel::backend().settings();
 if(const auto input=dk::win32::nativeInputAt(at,true)){
  target.bind(input->root,input->focus,rules,settings);
  if(input->caret){target.selectionStart=target.selectionEnd=*input->caret;target.hasSelection=true;}
 }else if((automation=probe.editableAt(at,450)))target.bind(root,root,rules,settings);
 else if(root!=pasteTarget.hwnd)return;
 if(!target.validTarget())return;
 busy=true;bool loaded=false;
 try{
  auto clipboard=panelClipboardLoader();
  auto result=clipboard->load({ids,dk::PasteMode::Original});
  if(ids.size()>1&&result.status==dk::ClipboardLoadStatus::unsupported)result=clipboard->load({ids,dk::PasteMode::PlainText});
  loaded=result.loaded();
 }catch(...){}
 InvalidateRect(hwnd,nullptr,FALSE);
 if(!loaded){busy=false;status=tr(L"Cannot load clip");return;}
 pasteTarget=target;++targetGeneration;
 if(automation&&(!pasteTargetPort.activateBoundTarget()||!probe.focusAnswer(450))){
  busy=false;status=tr(L"Target focus not restored; clip copied only");return;
 }
 nativePasteIds=std::move(ids);pasteSequence=GetClipboardSequenceNumber();focusPastePolicy.begin(GetTickCount64(),activeActivationDelayMs());pastePending=true;
 if(!SetTimer(hwnd,pasteFocusTimer,25,nullptr)){nativePasteIds.clear();pastePending=false;busy=false;return;}
 finishFocusPaste(hwnd);
}
void dropOutside(HWND hwnd,POINT at){
 auto ids=dragIds;cancelDrag(hwnd);InvalidateRect(hwnd,nullptr,FALSE);
 dk::win32::DropInputProbe probe;dropIntoInput(hwnd,std::move(ids),at,probe);
}
void runCardOleDrag(HWND hwnd,dk::win32::tools::CardDragData data){
 using namespace dk::win32;
 struct Release{void operator()(IUnknown* p)const noexcept{p->Release();}};
 std::unique_ptr<tools::CardFileObject,Release> file;std::unique_ptr<IDataObject,Release> object;
 if(!data.file.bytes.empty())file.reset(new tools::CardFileObject(std::move(data.file)));
 else object.reset(cardDragObject(data.payload));
 data={}; // The object owns its own copy.
 const auto ids=dragIds;DropInputProbe probe;
 POINT last{LONG_MIN,LONG_MIN};ULONGLONG still=0;
 auto dip=[hwnd](POINT p){ScreenToClient(hwnd,&p);const float s=96.f/uiDpi(hwnd);return D2D1::Point2F(p.x*s,p.y*s);};
 CardDragHooks hooks;
 hooks.moved=[&](POINT p){if(p.x!=last.x||p.y!=last.y){last=p;still=GetTickCount64();dragImage.move(p);}};
 hooks.own=[&](POINT p){
  if(!IsWindow(hwnd)||panel!=hwnd)return false;
  const HWND under=WindowFromPoint(p),root=under?GetAncestor(under,GA_ROOT):nullptr;
  if(!root||(root!=hwnd&&GetWindow(root,GW_OWNER)!=hwnd)){clearDragHover(hwnd);return false;}
  const auto at=dip(p);updateDragHover(hwnd,at.x,at.y);return true;
 };
 hooks.pasteable=[&](POINT p){
  const HWND root=dropRootAt(p);if(!root)return false;
  if(root==pasteTarget.hwnd||nativeInputAt(p,false))return true;
  // Ask the program about a custom-drawn control only once the pointer rests.
  if(GetTickCount64()-still>=120)probe.ask(p);
  return probe.known(p);
 };
 oleDragging=true;if(GetCapture()==hwnd)ReleaseCapture();
 const auto result=runCardDrag(file?static_cast<IDataObject*>(file.get()):object.get(),std::move(hooks));
 oleDragging=false;dragImage.hide();
 if(file&&result.end!=CardDragEnd::accepted)file->discard();
 file.reset();object.reset();
 if(!IsWindow(hwnd)||panel!=hwnd)return;
 if(result.end==CardDragEnd::panel){const auto at=dip(result.point);finishPanelDrop(hwnd,at.x,at.y);return;}
 cancelDrag(hwnd);InvalidateRect(hwnd,nullptr,FALSE);
 if(result.end==CardDragEnd::refused)dropIntoInput(hwnd,ids,result.point,probe);
 else if(result.end==CardDragEnd::accepted){
  try{dk::panel::engineCompatibility().pasteDispatched(ids);}catch(...){dk::panel::discardPanelException();}
  historyDirty=true;scheduleHistoryRefresh(hwnd,180);
 }
}
void pollCardDrag(HWND hwnd){
 if(!cardDragJob.valid()){KillTimer(hwnd,dragFileTimer);return;}
 if(cardDragJob.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)return;
 KillTimer(hwnd,dragFileTimer);
 dk::win32::tools::CardDragData data;try{data=cardDragJob.get();}catch(...){}
 const bool dragging=drag.active()&&GetCapture()==hwnd&&!oleDragging&&layout.selected<page.rows.size();
 if(!dragging)return;
 if(cardDragJobSerial!=cardDragSerial){startCardDragJob(hwnd);return;}
 // Already released: the queued button-up decides what happens.
 const int button=GetSystemMetrics(SM_SWAPBUTTON)?VK_RBUTTON:VK_LBUTTON;
 if(!(GetAsyncKeyState(button)&0x8000)||busy||transition.closing()||!sameDatabase())return;
 if(!data.label.empty()||data.icon.width){
  auto v=dragImage.visual();if(!data.label.empty())v.label=data.label;if(!data.badge.empty())v.badge=data.badge;if(data.icon.width)v.picture=std::move(data.icon);
  POINT at{};GetCursorPos(&at);dragImage.update(std::move(v),at);
 }
 runCardOleDrag(hwnd,std::move(data));
}
} // namespace dk_native
#endif
