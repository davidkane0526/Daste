// Part of EmbeddedHistory.h: search surface, search commits and selection helpers.
// Include only from EmbeddedHistory.h, in the order listed there.
#pragma once
namespace dk_native {
COLORREF winColor(std::uint32_t c);
std::uint32_t searchSurfaceColor(){return highContrast||backgroundColor<0?palette.bg:static_cast<std::uint32_t>(backgroundColor);}
// Search and preview share the same foreground-only native surface.
bool createSearchHost(HWND owner){
 if(!searchSurface.create(owner,L"DasteSearchSurface"))return false;
 SetPropW(owner,L"Daste.SearchHost",searchHost);return true;
}
// Keep the text host at its final screen coordinates even while collapsed.
bool suppressSearchSurface(HWND edit){auto region=CreateRectRgn(0,0,0,0);if(!region)return false;if(!SetWindowRgn(edit,region,FALSE)){DeleteObject(region);return false;}return true;}
void positionSearchIme(HWND edit){
 if(!edit||GetFocus()!=edit||searchImeUpdating)return;
 RECT bounds{};if(!GetClientRect(edit,&bounds)||bounds.right<=0||bounds.bottom<=0)return;
 HIMC imc=ImmGetContext(edit);if(!imc)return;
 searchImeUpdating=true;
 POINT caret{};GUITHREADINFO gui{sizeof(gui)};
 if(GetGUIThreadInfo(GetCurrentThreadId(),&gui)&&gui.hwndCaret){
   caret={gui.rcCaret.left,gui.rcCaret.top};MapWindowPoints(gui.hwndCaret,edit,&caret,1);
 }else{
   DWORD first=0,last=0;SendMessageW(edit,EM_GETSEL,reinterpret_cast<WPARAM>(&first),reinterpret_cast<LPARAM>(&last));
   if(edit==previewEdit?previewRich:searchRich){POINTL pos{};SendMessageW(edit,EM_POSFROMCHAR,reinterpret_cast<WPARAM>(&pos),last);caret={pos.x,pos.y};}
   else{auto pos=SendMessageW(edit,EM_POSFROMCHAR,last,0);if(pos!=-1)caret={GET_X_LPARAM(pos),GET_Y_LPARAM(pos)};}
 }
 caret.x=(std::max)(0L,(std::min)(bounds.right-1,caret.x));caret.y=(std::max)(0L,(std::min)(bounds.bottom-1,caret.y));
 COMPOSITIONFORM comp{};comp.dwStyle=CFS_POINT;comp.ptCurrentPos=caret;
 ImmSetCompositionWindow(imc,&comp);
 CANDIDATEFORM cand{};cand.dwIndex=0;cand.dwStyle=CFS_EXCLUDE;
 cand.ptCurrentPos={caret.x,bounds.bottom};cand.rcArea=bounds;
 ImmSetCandidateWindow(imc,&cand);
 ImmReleaseContext(edit,imc);searchImeUpdating=false;
}
void placeSearch(HWND hwnd,bool expanding=false) {
 if(!searchBox||!searchHost||settingsOpen||boardsOpen||previewing)return;
 auto r=geometry(hwnd).search;auto dpi=uiDpi(hwnd);if(!dpi)dpi=96;
 const bool expanded=expanding||GetFocus()==searchBox;
 const int l=static_cast<int>(r.left+29),rr=static_cast<int>(r.right-28);
 HDC dc=GetDC(searchBox);TEXTMETRICW tm{};
 if(dc){auto old=searchFont?SelectObject(dc,searchFont):nullptr;GetTextMetricsW(dc,&tm);if(old)SelectObject(dc,old);ReleaseDC(searchBox,dc);}
 const int height=(std::max)(MulDiv(22,dpi,96),static_cast<int>(tm.tmHeight)+6);
 const int y=MulDiv(static_cast<int>((r.top+r.bottom)/2),dpi,96)-height/2;
 const int width=(std::max)(1,MulDiv(rr-l,dpi,96));
 POINT origin{MulDiv(l,dpi,96),y};ClientToScreen(hwnd,&origin);
 if(!expanded){searchSurface.hide();ShowWindow(searchBox,SW_HIDE);suppressSearchSurface(searchBox);}
 const auto change=searchSurface.sync(hwnd,searchBox,origin,width,height);
 if(expanded&&change.valid){if(!IsWindowVisible(searchBox))SetWindowRgn(searchBox,nullptr,TRUE);searchSurface.show(searchBox,change.repaint);}
 positionSearchIme(searchBox);
}
void activateSearch(HWND hwnd){
 if(!searchBox||settingsOpen||boardsOpen||previewing)return;
 // TSF must see the real HWND bounds BEFORE the focus change.
 if(GetFocus()!=searchBox){placeSearch(hwnd,true);SetActiveWindow(searchHost);SetFocus(searchBox);}
 positionSearchIme(searchBox);
 InvalidateRect(hwnd,nullptr,FALSE);
}
void setSearchVisible(HWND hwnd,bool visible){
 if(!searchBox)return;
 if(visible){placeSearch(hwnd);if(historyDirty)scheduleHistoryRefresh(hwnd,90);}
 else{
   searchDragging=false;searchOffset=0.f;if(GetCapture()==hwnd)ReleaseCapture();if(GetFocus()==searchBox)SetFocus(hwnd);
   suppressSearchSurface(searchBox);ShowWindow(searchBox,SW_HIDE);if(searchHost)ShowWindow(searchHost,SW_HIDE);RemovePropW(hwnd,L"Daste.SearchWidth");RemovePropW(hwnd,L"Daste.SearchFocused");
 }
 InvalidateRect(hwnd,nullptr,FALSE);
}
void applySearchColors(){
 if(!searchBox)return;
 const auto fg=winColor(darkAppearance&&!highContrast?0xffffff:palette.foreground);
 const auto solid=winColor(searchSurfaceColor());
 const auto bg=searchSurface.apply(solid,highContrast);
 if(searchRich){
   SendMessageW(searchBox,EM_SETBKGNDCOLOR,FALSE,bg);
   // Clear inherited per-character backgrounds, not the transient IME selection.
   CHARFORMAT2W fmt{};fmt.cbSize=sizeof(fmt);fmt.dwMask=CFM_COLOR|CFM_BACKCOLOR;
   fmt.dwEffects=CFE_AUTOBACKCOLOR;fmt.crTextColor=fg;
   SendMessageW(searchBox,EM_SETCHARFORMAT,SCF_ALL,reinterpret_cast<LPARAM>(&fmt));
 }
 // The hint is drawn once by Daste, not a selected/native gray cue banner.
 SendMessageW(searchBox,EM_SETCUEBANNER,FALSE,reinterpret_cast<LPARAM>(L""));
 if(auto owner=searchOwner()){
   SetPropW(owner,L"Daste.SearchTransparency",reinterpret_cast<HANDLE>(INT_PTR(searchColorKey?1:2)));
   SetPropW(owner,L"Daste.SearchKey",reinterpret_cast<HANDLE>(INT_PTR(searchKeyColor)+1));
 }
 InvalidateRect(searchBox,nullptr,TRUE);
}
// Search is read-only: a native composition session must not block the
// query worker. Never modify the editor text or focus when results arrive.
void submitChangedSearch(HWND hwnd,bool force=false){
 if(!hwnd||!IsWindowVisible(hwnd)||!searchBox||!worker||settingsOpen||boardsOpen||previewing||transition.closing())return;
 try{
   wchar_t text[1025]{};
   GetWindowTextW(searchBox,text,static_cast<int>(std::size(text)));
   if(force||utf8(text)!=query)submit(hwnd);
 }catch(...){status=tr(L"Invalid search");InvalidateRect(hwnd,nullptr,FALSE);}
}
void queueSearchCommit(HWND hwnd){
 if(!hwnd||!IsWindowVisible(hwnd)||transition.closing())return;
 KillTimer(hwnd,searchCommitTimer);
 if(!SetTimer(hwnd,searchCommitTimer,45,nullptr))submitChangedSearch(hwnd);
}
// The native EDIT updates immediately; the worker query is debounced.
// Do not act on a result set belonging to a previous editor value.
bool currentSearchForAction(HWND hwnd){
 if(!searchBox)return true;
 try{
  wchar_t text[1025]{};
  GetWindowTextW(searchBox,text,static_cast<int>(std::size(text)));
  if(utf8(text)==query)return true;
  KillTimer(hwnd,searchCommitTimer);
  submitChangedSearch(hwnd);
 }catch(...){status=tr(L"Invalid search");InvalidateRect(hwnd,nullptr,FALSE);}
 return false;
}
std::vector<std::int64_t> selectedIds(){
 std::vector<std::int64_t> ids;ids.reserve(selection.size());
 for(std::size_t i=0;i<page.rows.size();++i)if(selection.contains(i))ids.push_back(page.rows[i].id);
 return ids;
}
bool sameDatabase(){
 if(archivePreview)return false;
 try{auto current=dk::panel::PanelProfile::GetDBPath();return path==utf8(std::wstring_view(current.c_str(),current.size()))&&(!nativeTrial||nativeTrial->valid());}catch(...){return false;}
}
std::unique_ptr<dk::IClipboardLoadPort> panelClipboardLoader(const std::wstring& script=std::wstring()){
 if(nativeTrial){if(!script.empty())throw std::invalid_argument("native scripts unavailable");return nativeTrial->loader();}
 return dk::panel::clipboardLoader(script);
}
std::wstring nativePathWide(std::string_view value){
 if(value.empty())return {};
 const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0);
 if(n<=0)throw std::runtime_error("invalid native UTF-8 path");
 std::wstring out(static_cast<std::size_t>(n),L'\0');
 if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),out.data(),n)!=n)throw std::runtime_error("native path conversion failed");
 return out;
}
} // namespace dk_native
