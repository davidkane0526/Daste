// Part of EmbeddedHistory.h: clip properties, import/export, paste and clip mutations.
// Include only from EmbeddedHistory.h, in the order listed there.
#pragma once
namespace dk_native {
std::wstring syncHistoryPath(){return dk::panel::PanelProfile::GetDBPath();}
std::wstring nativeSidecar(){return syncHistoryPath()+L".sync.db";}
void editClip(HWND hwnd){
 if(busy||loading||previewing||settingsOpen||transition.closing()||selection.size()!=1||layout.selected>=page.rows.size()||!selection.contains(layout.selected)||!sameDatabase()||!host||!IsWindow(host))return;
 if(!currentSearchForAction(hwnd))return;
 requestPreview(hwnd);
}
std::uint64_t activeActivationDelayMs(){
 const auto v=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeWindowActivationDelay",static_cast<long>(dk::FocusPastePolicy::settleMs));
 return static_cast<std::uint64_t>(v<0?0:v>5000?5000:v);
}
std::wstring liveSyncStatus();
void finishFocusPaste(HWND hwnd);
void showProperties(HWND hwnd){
 if(busy||loading||settingsOpen||selection.size()!=1||layout.selected>=page.rows.size()||!selection.contains(layout.selected))return;
 const auto& row=page.rows[layout.selected];
 const bool fromSync=row.ownerExe.rfind(L"Sync \u00b7 ",0)==0;
 std::wstring value=tr(L"Type: ");value+=tr(kinds[row.kind]);value+=L"\r\n";value+=tr(L"Copied: ");value+=row.time;value+=L"\r\n";value+=tr(L"Clipboard owner: ");value+=row.ownerExe.empty()?tr(L"Unknown"):row.ownerExe.c_str();value+=L"\r\n";value+=tr(L"Stored payload: ");value+=std::to_wstring(row.bytes)+L" bytes\r\n";value+=tr(L"Stored summary: ");value+=std::to_wstring(row.summaryChars)+tr(L" characters");value+=L"\r\n";
 value+=fromSync?(std::wstring(language?L"来源设备：":L"Device: ")+row.ownerExe):std::wstring(tr(L"Device: Local history"));
 value+=L"\r\n";
 value+=liveSync.active()?(std::wstring(language?L"同步状态：":L"Synchronization: ")+liveSyncStatus()):std::wstring(tr(L"Synchronization: Not connected"));
 if(row.partial){
  value+=language?L"\r\n部分剪贴板格式未能保存，粘贴效果可能不同。此条目不参与同步。":L"\r\nSome clipboard formats could not be saved. Paste may differ. Sync disabled.";
  if(!row.savedFormats.empty()){value+=language?L"\r\n已保存的格式：":L"\r\nSaved formats: ";value+=row.savedFormats;}
 }
 if(row.preview.width)value+=L"\r\n"+std::wstring(tr(L"Image dimensions: "))+std::to_wstring(row.preview.originalWidth)+L" x "+std::to_wstring(row.preview.originalHeight);
 if(!path.empty()){
  try{
   dk::NativeHistoryStore inspect(path,false,true);
   const auto formats=inspect.listClipFormats(row.id);
   if(!formats.empty()){
    value+=L"\r\n";value+=tr(L"Stored formats:");
    for(const auto& f:formats){
     value+=L"\r\n  \u2022 "+wide(f.name)+L" ("+std::to_wstring(f.bytes)+L" B)";
    }
   }
  }catch(...){}
 }
 busy=true;prompt(hwnd,value.c_str(),tr(L"Daste - Clip properties"),MB_OK|MB_ICONINFORMATION);busy=false;
}
void removeStoredFormatMenu(HWND hwnd,std::int64_t clipId,POINT pt){
 if(busy||loading||!sameDatabase()||clipId<=0)return;
 std::vector<dk::NativeHistoryStore::StoredClipFormat> formats;
 try{dk::NativeHistoryStore inspect(path,false,true);formats=inspect.listClipFormats(clipId);}catch(...){return;}
 if(formats.size()<2){
  busy=true;prompt(hwnd,language?L"该条目仅包含一种格式，不能删除唯一格式。":L"This clip has only one stored format; the sole format cannot be removed.",L"Daste",MB_OK|MB_ICONINFORMATION);busy=false;return;
 }
 HMENU menu=CreatePopupMenu();if(!menu)return;
 for(std::size_t i=0;i<formats.size()&&i<128;++i){
  auto label=wide(formats[i].name)+L"  ("+std::to_wstring(formats[i].bytes)+L" B)";
  for(auto& c:label)if(c==L'&')c=L'+';
  AppendMenuW(menu,MF_STRING,7450+i,label.c_str());
 }
 busy=true;const auto choice=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,hwnd,nullptr);busy=false;DestroyMenu(menu);
 if(choice<7450||choice-7450>=formats.size()||!sameDatabase())return;
 const auto& target=formats[choice-7450];
 const auto confirmMsg=(language?L"从当前历史条目中永久删除以下存储格式？\n":L"Permanently remove this stored format from the clip?\n")+wide(target.name);
 busy=true;const bool approved=prompt(hwnd,confirmMsg.c_str(),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES;busy=false;
 if(!approved||!sameDatabase())return;
 bool ok=false;
 try{dk::NativeHistoryStore store(path,false);ok=store.removeClipFormat(clipId,target.name);}catch(...){}
 status=ok?(language?L"已删除所选存储格式":L"Removed stored format"):(language?L"无法删除该格式":L"Could not remove stored format");
 if(ok){cursors.assign(1,0);requestPage(hwnd);}else InvalidateRect(hwnd,nullptr,FALSE);
}
bool createNewClipDialog(HWND hwnd){
 if(busy||databaseTaskGate.occupied())return false;
 const auto dbPath=dk::panel::PanelProfile::GetDBPath();
 const auto utf8Db=utf8(std::wstring_view(dbPath.c_str(),dbPath.size()));
 if(utf8Db.empty())return false;
 dk::NameDialog d{tr(L"New clip"),tr(L"Clip text"),tr(L"Enter text to save as a new clipboard entry."),tr(L"Create"),tr(L"Cancel"),L"",palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode)};
 d.multiline=true;d.preserveWhitespace=true;d.maxLength=32768;d.outlined=true;
 busy=true;const bool accepted=d.run(hwnd);busy=false;
 if(!accepted||d.value.empty())return false;
 dk::ClipId created=0;
 try{dk::NativeHistoryStore store(utf8Db,false);created=store.createTextClip(std::u16string(d.value.begin(),d.value.end()),(panel&&IsWindowVisible(panel))?board:0);}catch(...){}
 if(created<=0){
  busy=true;prompt(hwnd,language?L"无法创建新条目（可能触发内容排除规则或超出大小限制）。":L"Could not create clip (check content exclusions or size limit).",L"Daste",MB_OK|MB_ICONWARNING);busy=false;
  return false;
 }
 dk::historyCommitted();
 if(panel&&IsWindow(panel)){operationNotice=language?L"已创建新条目":L"New clip created";cursors.assign(1,0);requestPage(panel);}
 return true;
}
bool exportClipFileDialog(HWND hwnd,std::int64_t clipId){
 if(busy||loading||clipId<=0||path.empty())return false;
 wchar_t fileBuf[32768]{};
 swprintf_s(fileBuf,L"Daste-clip-%lld.daste",static_cast<long long>(clipId));
 OPENFILENAMEW ofn{};ofn.lStructSize=sizeof(ofn);ofn.hwndOwner=hwnd;ofn.lpstrFile=fileBuf;ofn.nMaxFile=32768;
 ofn.lpstrFilter=language
  ?L"Daste 完整多格式条目 (*.daste)\0*.daste\0UTF-8 文本 (*.txt)\0*.txt\0富文本 (*.rtf)\0*.rtf\0PNG 图片 (*.png)\0*.png\0BMP 位图 (*.bmp)\0*.bmp\0\0"
  :L"Daste full-format clip (*.daste)\0*.daste\0UTF-8 text (*.txt)\0*.txt\0Rich text (*.rtf)\0*.rtf\0PNG image (*.png)\0*.png\0Bitmap (*.bmp)\0*.bmp\0\0";
 ofn.lpstrDefExt=L"daste";ofn.lpstrTitle=tr(L"Export clip file...");
 ofn.Flags=OFN_EXPLORER|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_OVERWRITEPROMPT;
 busy=true;const BOOL picked=GetSaveFileNameW(&ofn);busy=false;
 if(!picked)return false;
 std::filesystem::path target(fileBuf);
 std::wstring ext=target.extension().wstring();
 for(auto& c:ext)if(c>=L'A'&&c<=L'Z')c=static_cast<wchar_t>(c+32);
 std::vector<std::uint8_t> bytes;
 try{
  dk::NativeHistoryStore store(path,false,true);
  if(ext==L".txt"){
#ifdef DASTE_NATIVE_BACKEND_ONLY
   bytes=dk::win32::tools::exportCopy(store,clipId,dk::win32::tools::Action::text,true).bytes;
#endif
  }else if(ext==L".rtf"){
#ifdef DASTE_NATIVE_BACKEND_ONLY
   bytes=dk::win32::tools::exportCopy(store,clipId,dk::win32::tools::Action::rtf,true).bytes;
#endif
  }else if(ext==L".png"||ext==L".bmp"){
#ifdef DASTE_NATIVE_BACKEND_ONLY
   auto exported=dk::win32::tools::exportCopy(store,clipId,dk::win32::tools::Action::image,true);
   if(exported.extension==ext)bytes=std::move(exported.bytes);
#endif
  }else{
   bytes=store.exportClipContainer(clipId);
  }
 }catch(...){}
 if(bytes.empty()){
  busy=true;prompt(hwnd,language?L"当前条目不包含所选导出文件类型的有效数据。":L"This clip does not contain data matching the selected export format.",L"Daste",MB_OK|MB_ICONWARNING);busy=false;
  return false;
 }
 HANDLE out=CreateFileW(target.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
 if(out==INVALID_HANDLE_VALUE)return false;
 BY_HANDLE_FILE_INFORMATION info{};
 DWORD written=0;
 const bool safe=GetFileInformationByHandle(out,&info)&&!(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT);
 const bool ok=safe&&WriteFile(out,bytes.data(),static_cast<DWORD>(bytes.size()),&written,nullptr)&&written==bytes.size();
 CloseHandle(out);
 if(!ok){if(safe)DeleteFileW(target.c_str());return false;}
 status=language?L"条目已导出到文件":L"Clip exported to file";
 InvalidateRect(hwnd,nullptr,FALSE);
 return true;
}
bool importClipFileDialog(HWND hwnd){
 if(busy||databaseTaskGate.occupied())return false;
 const auto dbPath=dk::panel::PanelProfile::GetDBPath();
 const auto utf8Db=utf8(std::wstring_view(dbPath.c_str(),dbPath.size()));
 if(utf8Db.empty())return false;
 wchar_t fileBuf[32768]{};
 OPENFILENAMEW ofn{};ofn.lStructSize=sizeof(ofn);ofn.hwndOwner=hwnd;ofn.lpstrFile=fileBuf;ofn.nMaxFile=32768;
 ofn.lpstrFilter=language
  ?L"剪贴板条目文件 (*.daste;*.txt;*.md;*.json;*.rtf;*.png;*.bmp)\0*.daste;*.txt;*.md;*.json;*.rtf;*.png;*.bmp\0所有文件 (*.*)\0*.*\0\0"
  :L"Clip files (*.daste;*.txt;*.md;*.json;*.rtf;*.png;*.bmp)\0*.daste;*.txt;*.md;*.json;*.rtf;*.png;*.bmp\0All files (*.*)\0*.*\0\0";
 ofn.lpstrTitle=tr(L"Import clip file...");
 ofn.Flags=OFN_EXPLORER|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_HIDEREADONLY;
 busy=true;const BOOL picked=GetOpenFileNameW(&ofn);busy=false;
 if(!picked)return false;
 HANDLE in=CreateFileW(fileBuf,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
 if(in==INVALID_HANDLE_VALUE)return false;
 BY_HANDLE_FILE_INFORMATION info{};
 if(!GetFileInformationByHandle(in,&info)||(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||info.nFileSizeHigh||info.nFileSizeLow==0||info.nFileSizeLow>dk::ClipboardPayload::maxBytes){
  CloseHandle(in);
  busy=true;prompt(hwnd,language?L"文件无效、为空或超出大小限制。":L"Invalid, empty, or oversized clip file.",L"Daste",MB_OK|MB_ICONWARNING);busy=false;
  return false;
 }
 std::vector<std::uint8_t> raw(info.nFileSizeLow);
 DWORD got=0;const bool readOk=ReadFile(in,raw.data(),info.nFileSizeLow,&got,nullptr)&&got==info.nFileSizeLow;
 CloseHandle(in);
 if(!readOk)return false;
 std::wstring ext=std::filesystem::path(fileBuf).extension().wstring();
 for(auto& c:ext)if(c>=L'A'&&c<=L'Z')c=static_cast<wchar_t>(c+32);
 dk::ClipId importedId=0;
 const auto destBoard=(panel&&IsWindowVisible(panel))?board:0;
 try{
  dk::NativeHistoryStore store(utf8Db,false);
  if(raw.size()>=16&&std::memcmp(raw.data(),"DASTECLP",8)==0){
   importedId=store.importClipContainer(raw,destBoard);
  }else if(ext==L".png"||(raw.size()>8&&std::memcmp(raw.data(),"\x89PNG\r\n\x1a\n",8)==0)){
   dk::ClipboardPayload p;
   if(p.add(dk::ClipboardFormatId::png,std::move(raw))==dk::ClipboardPayloadStatus::ok){
    dk::LocalClipboardRecord r{std::move(p),"win32:daste.exe",static_cast<std::uint64_t>(std::time(nullptr))*1000};
    r.destinationGroup=destBoard;auto res=store.saveLocal(r);
    if(res.status==dk::LocalSaveStatus::inserted||res.status==dk::LocalSaveStatus::duplicate)importedId=res.id;
   }
  }else if(ext==L".bmp"&&raw.size()>sizeof(BITMAPFILEHEADER)&&raw[0]=='B'&&raw[1]=='M'){
   std::vector<std::uint8_t> dib(raw.begin()+sizeof(BITMAPFILEHEADER),raw.end());
   if(dk::dibThumbnail(dib.data(),dib.size(),1).width>0){
    dk::ClipboardPayload p;
    if(p.add(dk::ClipboardFormatId::dib,std::move(dib))==dk::ClipboardPayloadStatus::ok){
     dk::LocalClipboardRecord r{std::move(p),"win32:daste.exe",static_cast<std::uint64_t>(std::time(nullptr))*1000};
     r.destinationGroup=destBoard;auto res=store.saveLocal(r);
     if(res.status==dk::LocalSaveStatus::inserted||res.status==dk::LocalSaveStatus::duplicate)importedId=res.id;
    }
   }
  }else if(ext==L".rtf"&&raw.size()>=5&&std::memcmp(raw.data(),"{\\rtf",5)==0){
   if(raw.back()!=0)raw.push_back(0);
   dk::ClipboardPayload p;
   if(p.add(dk::ClipboardFormatId::richText,std::move(raw))==dk::ClipboardPayloadStatus::ok){
    dk::LocalClipboardRecord r{std::move(p),"win32:daste.exe",static_cast<std::uint64_t>(std::time(nullptr))*1000};
    r.destinationGroup=destBoard;auto res=store.saveLocal(r);
    if(res.status==dk::LocalSaveStatus::inserted||res.status==dk::LocalSaveStatus::duplicate)importedId=res.id;
   }
  }else{
   std::wstring decoded;
   if(raw.size()>=2&&raw[0]==0xFF&&raw[1]==0xFE&&!(raw.size()%2)){
    decoded.resize((raw.size()-2)/2);
    std::memcpy(decoded.data(),raw.data()+2,raw.size()-2);
   }else{
    std::size_t start=(raw.size()>=3&&raw[0]==0xEF&&raw[1]==0xBB&&raw[2]==0xBF)?3:0;
    const int count=static_cast<int>(raw.size()-start);
    if(count>0){
     const int wlen=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,reinterpret_cast<const char*>(raw.data()+start),count,nullptr,0);
     if(wlen>0){decoded.resize(wlen);MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,reinterpret_cast<const char*>(raw.data()+start),count,decoded.data(),wlen);}
    }
   }
   while(!decoded.empty()&&decoded.back()==L'\0')decoded.pop_back();
   if(!decoded.empty()&&decoded.find(L'\0')==decoded.npos)
    importedId=store.createTextClip(std::u16string(decoded.begin(),decoded.end()),destBoard);
  }
 }catch(...){}
 if(importedId<=0){
  busy=true;prompt(hwnd,language?L"无法导入所选文件（格式不受支持或内容已排除）。":L"Could not import clip file (unsupported format or excluded content).",L"Daste",MB_OK|MB_ICONWARNING);busy=false;
  return false;
 }
 dk::historyCommitted();
 if(panel&&IsWindow(panel)){operationNotice=language?L"已导入条目文件":L"Clip file imported";cursors.assign(1,0);requestPage(panel);}
 return true;
}
void pasteTransformedClip(HWND hwnd,std::int64_t clipId,int transformCommand){
 if(busy||loading||!sameDatabase()||clipId<=0)return;
 std::wstring text;
 try{
  dk::NativeHistoryStore store(path,false,true);
  auto plain=store.readPlainPayload(clipId);
  const auto* f=plain.payload.find(dk::ClipboardFormatId::unicodeText);
  if(!f||f->bytes.size()<2||(f->bytes.size()%2)!=0)return;
  text.resize(f->bytes.size()/2);
  std::memcpy(text.data(),f->bytes.data(),f->bytes.size());
  while(!text.empty()&&text.back()==L'\0')text.pop_back();
 }catch(...){return;}
 if(text.empty())return;
 std::wstring out;
 switch(transformCommand){
 case 7401:out=dk::transformSelection(text,dk::TextTransform::upper);break;
 case 7402:out=dk::transformSelection(text,dk::TextTransform::lower);break;
 case 7403:out=dk::transformSelection(text,dk::TextTransform::titleCase);break;
 case 7404:out=dk::transformSelection(text,dk::TextTransform::trim);break;
 case 7405:out=dk::transformSelection(text,dk::TextTransform::singleLine);break;
 case 7406:out=dk::transformSelection(text,dk::TextTransform::slugify);break;
 case 7407:out=dk::transformSelection(text,dk::TextTransform::posixPath);break;
 case 7408:{
  __time64_t nowSec=_time64(nullptr);tm local{};wchar_t stamp[40]{};
  if(_localtime64_s(&local,&nowSec)==0&&wcsftime(stamp,std::size(stamp),L"%Y-%m-%d %H:%M:%S",&local))
   out=text+L" "+stamp;
  else out=text;
  break;
 }
 default:return;
 }
 if(out.empty())return;
 std::vector<std::uint8_t> utf16((out.size()+1)*2,0);
 std::memcpy(utf16.data(),out.data(),out.size()*2);
 dk::ClipboardPayload staged;
 if(staged.add(dk::ClipboardFormatId::unicodeText,std::move(utf16))!=dk::ClipboardPayloadStatus::ok)return;
 busy=true;
 if(!dk::panel::backend().stagePayload(staged)){busy=false;status=tr(L"Cannot load clip");InvalidateRect(hwnd,nullptr,FALSE);return;}
 if(!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::pasteAfterSelection)||!pasteTargetPort.validTarget()){
  busy=false;status=tr(L"Copied without sending paste");InvalidateRect(hwnd,nullptr,FALSE);return;
 }
 nativePasteIds={clipId};pasteSequence=GetClipboardSequenceNumber();focusPastePolicy.begin(GetTickCount64(),activeActivationDelayMs());pastePending=true;
 if(!SetTimer(hwnd,pasteFocusTimer,25,nullptr)){nativePasteIds.clear();pastePending=false;busy=false;InvalidateRect(hwnd,nullptr,FALSE);return;}
 finishFocusPaste(hwnd);
}
void finishFocusPaste(HWND hwnd){
 if(!pastePending)return;
 using Decision=dk::PasteDecision;using Outcome=dk::PasteOutcome;
 // Native target and clipboard identity are checked again on each timer tick.
 const bool targetValid=pasteTargetPort.validTarget();
 const bool intact=GetClipboardSequenceNumber()==pasteSequence;
 const bool released=!dk::win32::modifiersDown()&&!(GetAsyncKeyState(VK_LBUTTON)&0x8000);
 if(dk::FocusPastePolicy::mayHidePanel(targetValid,intact,released)&&IsWindowVisible(hwnd)){
   // Keep the second mouse-up in the panel.
   const auto current=GetForegroundWindow();
   if(!current||current==host||foregroundBelongsToPanel(hwnd))pasteTargetPort.activateBoundTarget();
   ShowWindow(hwnd,SW_HIDE);focusPastePolicy.panelHidden(GetTickCount64());
 }
 if(GetForegroundWindow()==pasteTarget.hwnd)focusPastePolicy.targetReached();
 const auto decision=focusPastePolicy.observe({targetValid&&pasteTargetPort.validTarget(),
   intact&&GetClipboardSequenceNumber()==pasteSequence,
   released&&!dk::win32::modifiersDown()&&!(GetAsyncKeyState(VK_LBUTTON)&0x8000),
   pasteTargetPort.focusedTarget(),GetTickCount64()});
 if(decision==Decision::wait)return;
 if(decision==Decision::restoreTarget){
   auto foreground=GetForegroundWindow();if(foreground==pasteTarget.hwnd)pasteTargetPort.restoreFocus();
   // Hiding the panel can make Windows activate an unrelated window first.
   else if(focusPastePolicy.mayActivate(!foreground||foreground==hwnd||foreground==host,GetTickCount64()))pasteTargetPort.activateBoundTarget();
   return;
 }
 KillTimer(hwnd,pasteFocusTimer);pastePending=false;busy=false;
 Outcome outcome=Outcome::timedOut;
 if(decision==Decision::send){
   // Adapter revalidates sequence, focus and modifiers immediately before input.
   if(pasteTargetPort.sendBoundPaste(pasteSequence)){
     dk::panel::PanelProfile::SetProfileLong(L"DasteLastPasteResult",static_cast<int>(Outcome::sent));
     if(!nativePasteIds.empty()){dk::panel::engineCompatibility().pasteDispatched(nativePasteIds);nativePasteIds.clear();}
     historyDirty=true;parkPanel(hwnd);return;
   }
   outcome=Outcome::sendFailed;
 }else if(decision==Decision::targetInvalid)outcome=Outcome::targetInvalid;
 else if(decision==Decision::clipboardChanged)outcome=Outcome::clipboardChanged;
 dk::diagnostics::info("paste_not_sent","outcome=%d target_foreground=%d",static_cast<int>(outcome),GetForegroundWindow()==pasteTarget.hwnd?1:0);
 dk::panel::PanelProfile::SetProfileLong(L"DasteLastPasteResult",static_cast<int>(outcome));
 nativePasteIds.clear();status=tr(L"Target focus not restored; clip copied only");parkPanel(hwnd);
}
bool startClipMutation(HWND hwnd,dk::ClipMutationKind kind,std::vector<std::int64_t> ids,
                       bool enabled=false,std::int64_t group=0,bool quick=false,
                       std::u16string name={},double sourceRank=0,double targetRank=0){
 if(databaseTaskGate.occupied()||!sameDatabase()||ids.size()>48||(ids.empty()&&kind!=dk::ClipMutationKind::createBoard))return false;
 dk::ClipMutationRequest request{path,kind,std::move(ids),group,enabled,std::move(name),sourceRank,targetRank};
 if(!SetTimer(hwnd,clipMutationTimer,50,nullptr))return false;
 pendingMutation=request;mutationQuick=quick;
 if(!dk::launchBackgroundTask(clipMutation,[request=std::move(request)]{auto repository=dk::panel::panelBackend().history(request.path);
   const auto result=repository->mutate(dk::historyMutation(request));
   return dk::ClipMutationResult{result.committed(),result.count,result.createdId};})){
  KillTimer(hwnd,clipMutationTimer);pendingMutation={};mutationQuick=false;return false;
 }
 busy=true;SetPropW(hwnd,L"Daste.ClipMutationPending",reinterpret_cast<HANDLE>(1));
 InvalidateRect(hwnd,nullptr,FALSE);return true;
}
void completeClipMutation(HWND hwnd){
 if(!clipMutation.valid()||clipMutation.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
 KillTimer(hwnd,clipMutationTimer);
 dk::ClipMutationResult result;try{result=clipMutation.get();}catch(...){}
 auto request=std::move(pendingMutation);pendingMutation={};const bool quick=mutationQuick;mutationQuick=false;
 RemovePropW(hwnd,L"Daste.ClipMutationPending");busy=false;
 if(request.path!=path||!sameDatabase()){historyDirty=true;return;}
 using K=dk::ClipMutationKind;
 if(!result.committed){
  if(request.kind==K::insertOrder||request.kind==K::swapOrder||request.kind==K::insertPinnedOrder){
   pickedOrder={};operationNotice=tr(L"Order changed, tied or too dense; no change");cursors.assign(1,0);requestPage(hwnd);return;
  }
  if(quick&&request.kind==K::favorite)for(auto& row:page.rows)if(!request.ids.empty()&&row.id==request.ids.front())row.favorite=!request.enabled;
  status=tr(request.kind==K::pin?L"Pin change failed":request.kind==K::remove?L"Delete failed":request.kind==K::removeBoard?L"Delete pinboard failed":request.kind==K::renameBoard?L"Rename failed":request.kind==K::createBoard?L"Create pinboard failed":request.kind==K::moveBoard?L"Move failed":L"Favorites update failed");
  if(request.kind==K::renameBoard){operationNotice=status;cursors.assign(1,0);requestPage(hwnd);}
  else InvalidateRect(hwnd,nullptr,FALSE);
  return;
 }
 const auto id=request.ids.empty()?result.createdId:request.ids.front();
 if((request.kind==dk::ClipMutationKind::remove||request.kind==dk::ClipMutationKind::removeBoard))dk::panel::notifyHistoryDeleted(id);
 if(!IsWindowVisible(hwnd)||transition.closing()){historyDirty=true;return;}
 if(request.kind==K::createBoard){board=result.createdId;favorites=false;filter=0;cursors.assign(1,0);requestPage(hwnd);return;}
 if(request.kind==K::removeBoard){if(board==id){board=0;favorites=false;filter=0;}operationNotice=tr(L"Empty pinboard removed");cursors.assign(1,0);requestPage(hwnd);return;}
 if(request.kind==K::renameBoard){operationNotice=tr(L"Pinboard renamed");cursors.assign(1,0);requestPage(hwnd);return;}
 if(request.kind==K::moveBoard){operationNotice=std::wstring(tr(L"Moved "))+std::to_wstring(result.count)+L"/"+std::to_wstring(request.ids.size())+tr(L" clips");reflowPage(hwnd);return;}
 if(request.kind==K::insertOrder||request.kind==K::swapOrder||request.kind==K::insertPinnedOrder){pickedOrder={};operationNotice=tr(request.kind==K::insertPinnedOrder?L"Pinned order updated":L"Card inserted");if(cursors.size()==1)reflowPage(hwnd);else{cursors.assign(1,0);requestPage(hwnd);}return;}
 if(request.kind==dk::ClipMutationKind::favorite&&quick&&!favorites&&!loading){
  // The star already changed and pulsed at the click (quickCardToggle).
  for(auto& row:page.rows)if(row.id==id)row.favorite=request.enabled;
  SetPropW(hwnd,L"Daste.QuickFavoriteId",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(id)));
  InvalidateRect(hwnd,nullptr,FALSE);
  return;
 }
 if(request.kind==dk::ClipMutationKind::favorite&&!quick)
  operationNotice=std::wstring(tr(L"Favorites updated: "))+std::to_wstring(result.count)+L"/"+std::to_wstring(request.ids.size());
 const auto keep=quick&&(request.kind==dk::ClipMutationKind::pin||request.kind==dk::ClipMutationKind::favorite)?id:0;
 if(request.kind==dk::ClipMutationKind::pin&&cursors.size()!=1){cursors.assign(1,0);requestPage(hwnd);refreshSelection=keep;return;}
 reflowPage(hwnd,keep);
}

void requestPreview(HWND hwnd);
void dispatchMultiPaste(HWND hwnd,std::vector<dk::ClipId> ids){
    if(!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::pasteAfterSelection)||!pasteTargetPort.validTarget()){busy=false;status=tr(L"Copied without sending paste");InvalidateRect(hwnd,nullptr,FALSE);return;}
    nativePasteIds=std::move(ids);pasteSequence=GetClipboardSequenceNumber();focusPastePolicy.begin(GetTickCount64(),activeActivationDelayMs());pastePending=true;
    if(!SetTimer(hwnd,pasteFocusTimer,25,nullptr)){nativePasteIds.clear();pastePending=false;busy=false;return;}
    finishFocusPaste(hwnd);return;
}
constexpr UINT_PTR imagePasteTimer=528;
dk::BackgroundTaskSlot<dk::ClipboardPayload> imagePasteTask{databaseTaskGate};
std::uint64_t targetGeneration=0;
struct ImagePasteRequest {
 std::vector<dk::ClipId> ids;
 DWORD sequence=0;
 std::uint64_t target=0,history=0;
} imageRequest;
void startImagePaste(HWND hwnd,bool horizontal){
 if(busy||loading||!sameDatabase()||!currentSearchForAction(hwnd))return;
 auto& provider=dk::panel::backend();
 auto ids=selectedIds();
 const auto seq=GetClipboardSequenceNumber();
 if(!seq||ids.size()<2||!provider.capabilities().imageComposition)return;
 imageRequest={ids,seq,targetGeneration,activeGeneration};
 if(provider.settings().integer(u"DasteNativeReverseMultiPaste",0))std::reverse(ids.begin(),ids.end());
 if(!SetTimer(hwnd,imagePasteTimer,40,nullptr)||
    !dk::launchBackgroundTask(imagePasteTask,[backend=&provider,ids=std::move(ids),horizontal]{
      return backend->composeImages(ids,horizontal);
    })){
  KillTimer(hwnd,imagePasteTimer);imageRequest={};status=tr(L"Multi-copy failed");
 }else busy=true;
 InvalidateRect(hwnd,nullptr,FALSE);
}
void completeImagePaste(HWND hwnd){
 if(!imagePasteTask.valid()||imagePasteTask.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
 KillTimer(hwnd,imagePasteTimer);
 auto request=std::move(imageRequest);
 dk::ClipboardPayload image;
 try{image=imagePasteTask.get();}catch(...){}
 if(!image.empty()&&IsWindowVisible(hwnd)&&GetForegroundWindow()==hwnd&&!transition.closing()&&
    request.target==targetGeneration&&request.history==activeGeneration&&!loading&&
    sameDatabase()&&request.ids==selectedIds()&&request.sequence==GetClipboardSequenceNumber()&&
    dk::panel::backend().stageImage(image)){
  dispatchMultiPaste(hwnd,std::move(request.ids));return;
 }
 busy=false;
 status=image.empty()?(language?L"无法拼接，请检查图片格式和尺寸":L"Check image formats and dimensions"):
  tr(L"Multi-copy failed");
 InvalidateRect(hwnd,nullptr,FALSE);
}
void action(HWND hwnd, int command, bool plain=false,const std::wstring& scriptGuid=std::wstring()) {
 if(busy || loading || previewing || settingsOpen || transition.closing() || layout.selected>=page.rows.size()) return;
 if(!currentSearchForAction(hwnd))return;
 if(selection.size()>1){
   if(command==0){
    if(!sameDatabase()||!scriptGuid.empty())return;auto ids=selectedIds();
    busy=true;std::unique_ptr<dk::IClipboardLoadPort> clipboard;try{clipboard=panelClipboardLoader();}catch(...){busy=false;return;}
    auto loaded=clipboard->load({ids,plain?dk::PasteMode::PlainText:dk::PasteMode::Original});
    if(!plain&&loaded.status==dk::ClipboardLoadStatus::unsupported){
     if(prompt(hwnd,language?L"原始多选格式暂不支持。是否合并为纯文本？":L"Original multi-paste is unavailable for these formats. Combine as plain text instead?",L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES)loaded=clipboard->load({ids,dk::PasteMode::PlainText});
    }
    if(!loaded.loaded()){busy=false;status=tr(L"Multi-copy failed");InvalidateRect(hwnd,nullptr,FALSE);return;}
    dispatchMultiPaste(hwnd,std::move(ids));return;
   }
   if(command==2){if(!sameDatabase())return;auto ids=selectedIds();if(!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::confirmDelete)||prompt(hwnd,language?L"删除选中的历史条目？":L"Delete the selected history entries?",L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES)startClipMutation(hwnd,dk::ClipMutationKind::remove,std::move(ids));return;}
   if(command!=1){status=tr(L"Select a single card for paste or delete");InvalidateRect(hwnd,nullptr,FALSE);return;}
   if(!sameDatabase())return;
   busy=true;auto ids=selectedIds();std::unique_ptr<dk::IClipboardLoadPort> clipboard;try{clipboard=panelClipboardLoader();}catch(...){busy=false;status=tr(L"Cannot load clip");InvalidateRect(hwnd,nullptr,FALSE);return;}
   const auto loaded=clipboard->load({std::move(ids),plain?dk::PasteMode::PlainText:dk::PasteMode::Original});busy=false;
   status=loaded.loaded()?tr(L"Selected clips copied to clipboard"):tr(L"Multi-copy failed");InvalidateRect(hwnd,nullptr,FALSE);return;
 }
 const auto id=page.rows[layout.selected].id;
 if(!selection.contains(layout.selected))return;
 try {
   auto current=dk::panel::PanelProfile::GetDBPath();
   if(path!=utf8(std::wstring_view(current.c_str(),current.size()))) {
     status=tr(L"Database changed; reopen panel"); InvalidateRect(hwnd,nullptr,FALSE); return;
   }
 } catch(...) { status=tr(L"Database unavailable"); InvalidateRect(hwnd,nullptr,FALSE); return; }
 busy=true;
 if(command==2) {
   if(!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::confirmDelete)||prompt(hwnd,tr(L"Delete this history entry from this device?"),L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES) {
     if(startClipMutation(hwnd,dk::ClipMutationKind::remove,{id}))return;
     status=tr(L"Delete failed");
   }
 } else if(command==1) {
   std::unique_ptr<dk::IClipboardLoadPort> clipboard;try{clipboard=panelClipboardLoader();}catch(...){busy=false;status=tr(L"Cannot load clip");InvalidateRect(hwnd,nullptr,FALSE);return;}
   const auto loaded=clipboard->load({{id},plain?dk::PasteMode::PlainText:dk::PasteMode::Original});
   status=loaded.loaded()?tr(L"Copied to clipboard"):tr(L"Copy failed");
 } else {
   std::unique_ptr<dk::IClipboardLoadPort> clipboard;try{clipboard=panelClipboardLoader(scriptGuid);}catch(...){busy=false;status=tr(L"Cannot load clip");InvalidateRect(hwnd,nullptr,FALSE);return;}
   const auto loaded=clipboard->load({{id},plain?dk::PasteMode::PlainText:dk::PasteMode::Original});
   if(!loaded.loaded())status=tr(L"Cannot load clip");
   else if(!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::pasteAfterSelection)){status=tr(L"Copied without sending paste");}
   else if(!pasteTargetPort.validTarget()){
     dk::panel::PanelProfile::SetProfileLong(L"DasteLastPasteResult",2);status=tr(L"Target focus not restored; clip copied only");
   }else{
     nativePasteIds={id};
     pasteSequence=GetClipboardSequenceNumber();focusPastePolicy.begin(GetTickCount64(),activeActivationDelayMs());pastePending=true;
     if(!SetTimer(hwnd,pasteFocusTimer,25,nullptr)){
       pastePending=false;busy=false;status=tr(L"Target focus not restored; clip copied only");
       InvalidateRect(hwnd,nullptr,FALSE);return;
     }
     finishFocusPaste(hwnd);return;
   }
 }
 busy=false; InvalidateRect(hwnd,nullptr,FALSE);
}
// Both scopes use the existing bound-target paste and board capture path.
bool executeHistoryShortcut(HWND hwnd,const dk::HistoryShortcut& v){
 if(!hwnd||busy||loading||settingsOpen||previewing||drag.armed()||transition.closing()||!sameDatabase()||!foregroundBelongsToPanel(hwnd)||v.id<=0)return false;
 if(v.action==dk::HistoryShortcutAction::copyToGroup)return v.group&&dk::panel::services().copySelectionToGroup(hwnd,v.id);
 if(v.group){board=v.id;favorites=false;filter=0;cursors.assign(1,0);requestPage(hwnd);return true;}
 busy=true;
 try{
  auto clipboard=panelClipboardLoader();
  if(!clipboard->load({{v.id},dk::PasteMode::Original}).loaded()){busy=false;status=tr(L"Cannot load clip");InvalidateRect(hwnd,nullptr,FALSE);return true;}
  if(!dk::panel::engineCompatibility().panelBehavior(dk::PanelBehavior::pasteAfterSelection)||!pasteTargetPort.validTarget()){busy=false;status=tr(L"Copied without sending paste");InvalidateRect(hwnd,nullptr,FALSE);return true;}
  nativePasteIds={v.id};pasteSequence=GetClipboardSequenceNumber();focusPastePolicy.begin(GetTickCount64(),activeActivationDelayMs());pastePending=true;
  if(!SetTimer(hwnd,pasteFocusTimer,25,nullptr)){nativePasteIds.clear();pastePending=false;busy=false;return true;}
  finishFocusPaste(hwnd);return true;
 }catch(...){busy=false;return true;}
}
bool handleHistoryKey(HWND hwnd,WPARAM key,LPARAM flags,bool fromSearch=false){
 if(!hwnd||busy||settingsOpen||previewing||key>255||(flags&(1L<<30)))return false;
 BYTE mods=0;if(GetKeyState(VK_SHIFT)&0x8000)mods|=HOTKEYF_SHIFT;if(GetKeyState(VK_CONTROL)&0x8000)mods|=HOTKEYF_CONTROL;
 if(GetKeyState(VK_MENU)&0x8000)mods|=HOTKEYF_ALT;if((GetKeyState(VK_LWIN)&0x8000)||(GetKeyState(VK_RWIN)&0x8000))mods|=HOTKEYF_EXT;
 // Preserve unmodified typing and IME input in the search field.
 if(fromSearch&&!(mods&(HOTKEYF_CONTROL|HOTKEYF_ALT|HOTKEYF_EXT))&&(key<VK_F1||key>VK_F24))return false;
 try{auto v=dk::panel::backend().shortcuts().panelHistoryCommand(MAKEWORD(key,mods));return v&&executeHistoryShortcut(hwnd,*v);}catch(...){return false;}
}
// Image area of a card, shared by card paint and the preview zoom origin.
dk::PanelRect cardImageFit(const ViewRow& row,float x,float right,float cardTop,float cardBottom){
 const dk::PanelRect area{x+6,cardTop+59,right-6,cardBottom-31};
 auto fit=dk::aspectFit({area.left+2,area.top+2,area.right-2,area.bottom-2},row.preview.width,row.preview.height);
 if(row.preview.width&&row.preview.height){float maxW=row.preview.originalWidth*1.5f,maxH=row.preview.originalHeight*1.5f;float fw=fit.right-fit.left,fh=fit.bottom-fit.top;if(maxW>0&&maxH>0&&(fw>maxW||fh>maxH)){float ratio=(std::min)(maxW/fw,maxH/fh);float cx=(fit.left+fit.right)/2,cy=(fit.top+fit.bottom)/2;fit={cx-fw*ratio/2,cy-fh*ratio/2,cx+fw*ratio/2,cy+fh*ratio/2};}}
 return fit;
}
// Where the selected image card shows its picture now, so the preview can
// grow out of it. Not available for the transformed pinned depth stack.
bool previewSource(HWND hwnd,std::size_t i,dk::PanelRect& out){
 if(sideDock())return false; // the pane opens beside the list, not over the card
 if(i>=page.rows.size()||page.rows[i].kind!=2||!page.rows[i].preview.width||!page.rows[i].preview.height)return false;
 const float w=clientWidth(hwnd);const dk::PanelGeometry g(w,clientHeight(hwnd));
 float x=0.f;
 if(i<page.pinned){if(layout.depthStack()||i>=layout.fixedVisible(w))return false;x=layout.fixedX(i);}
 else x=motion.x(i,layout.ordinaryLeft(w),layout.stride());
 out=cardImageFit(page.rows[i],x,x+layout.cardWidth,g.cardTop,g.cardBottom);
 return out.right>out.left&&out.bottom>out.top&&out.right>0&&out.left<w;
}
void requestPreview(HWND hwnd){
 if(previewing){if(!previewEditing)closePreview(hwnd);return;}
 if(busy||loading||settingsOpen||transition.closing()||!worker||layout.selected>=page.rows.size())return;
 if(!currentSearchForAction(hwnd))return;
 if(selection.size()!=1||!selection.contains(layout.selected)){status=tr(L"Select one card to preview");InvalidateRect(hwnd,nullptr,FALSE);return;}
 try{previewZoom.reset();previewOriginValid=previewSource(hwnd,layout.selected,previewOrigin);resetMotion(hwnd);previewKind=page.rows[layout.selected].kind;previewing=detailLoading=true;detail={};refreshAccess(hwnd);setSearchVisible(hwnd,false);
     activeGeneration=worker->submit(Request{{},0,0,0,page.rows[layout.selected].id,false});
     if(sideDock())placePanel(hwnd);
 }catch(...){closePreview(hwnd);return;}
 InvalidateRect(hwnd,nullptr,FALSE);
}
} // namespace dk_native
