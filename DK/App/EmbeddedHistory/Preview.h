// Part of EmbeddedHistory.h: preview surface, rich text reading, AI and preview saves.
// Include only from EmbeddedHistory.h, in the order listed there.
#pragma once
namespace dk_native {
COLORREF winColor(std::uint32_t c);
bool createPreviewHost(HWND owner){
 if(!previewSurface.create(owner,L"DastePreviewSurface",previewCommand))return false;
 SetPropW(owner,L"Daste.PreviewHost",previewHost);return true;
}
void applyPreviewColors(HWND hwnd){
 if(!previewHost)return;
 const auto bg=previewSurface.apply(winColor(palette.bg),highContrast);
 if(previewEdit&&previewRich)SendMessageW(previewEdit,EM_SETBKGNDCOLOR,FALSE,bg);
 SetPropW(hwnd,L"Daste.PreviewTransparency",reinterpret_cast<HANDLE>(INT_PTR(previewKeyed?1:2)));
 SetPropW(hwnd,L"Daste.PreviewKey",reinterpret_cast<HANDLE>(INT_PTR(previewKey)+1));
 RedrawWindow(previewHost,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
}
void placePreview(HWND hwnd){
 if(!previewEdit||!previewHost)return;auto dpi=uiDpi(hwnd);RECT rc{};GetClientRect(hwnd,&rc);
 const auto pane=previewPane(hwnd);const int left=MulDiv(int(pane.left),dpi,96);
 if(sideDock())rc.right=MulDiv(int(pane.right-pane.left),dpi,96);
 const int width=(std::max)(1,int(rc.right)-MulDiv(60,dpi,96)),height=(std::max)(1,int(rc.bottom)-MulDiv(120,dpi,96));
 POINT origin{left+MulDiv(30,dpi,96),MulDiv(72,dpi,96)};ClientToScreen(hwnd,&origin);
 const auto change=previewSurface.sync(hwnd,previewEdit,origin,width,height);if(!change.valid)return;
 const int margin=MulDiv(6,dpi,96);
 const DWORD margins=static_cast<DWORD>(SendMessageW(previewEdit,EM_GETMARGINS,0,0));
 if(LOWORD(margins)!=margin||HIWORD(margins)!=margin)
   SendMessageW(previewEdit,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(margin,margin));
 if(IsWindowVisible(hwnd)&&!transition.closing())previewSurface.show(previewEdit,change.repaint);
 else previewSurface.hide();
 positionSearchIme(previewEdit);
}
bool composing(HWND hwnd){
 auto imc=ImmGetContext(hwnd);if(!imc)return false;
 auto n=ImmGetCompositionStringW(imc,GCS_COMPSTR,nullptr,0);ImmReleaseContext(hwnd,imc);return n>0;
}
COLORREF winColor(std::uint32_t c);
void previewTextMenu(HWND owner,POINT point);
LRESULT CALLBACK editKeys(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR){
 if(id==searchId&&(msg==WM_KEYDOWN||msg==WM_SYSKEYDOWN)&&!searchImeActive&&!composing(hwnd)&&handleHistoryKey(searchOwner(),wp,lp,true))return 0;
 if(msg==WM_KEYDOWN&&!(id==searchId&&searchImeActive)&&!composing(hwnd)){
   auto parent=id==searchId?searchOwner():id==previewEditId&&previewHost?GetWindow(previewHost,GW_OWNER):GetParent(hwnd);
   if(wp==VK_ESCAPE||wp==VK_F12||(wp==VK_F5&&(GetKeyState(VK_CONTROL)&0x8000)&&(GetKeyState(VK_SHIFT)&0x8000))){SendMessageW(parent,WM_KEYDOWN,wp,lp);return 0;}
   if((id==searchId&&(wp==VK_TAB||wp==VK_DOWN))||(id==previewEditId&&wp==VK_TAB&&!previewEditing)){SetFocus(parent);return 0;}
   if(id==searchId&&wp==VK_RETURN){KillTimer(parent,searchCommitTimer);submitChangedSearch(parent,true);return 0;}
 }
 if(id==searchId){
   if(msg==WM_NCDESTROY){RemoveWindowSubclass(hwnd,editKeys,id);return DefSubclassProc(hwnd,msg,wp,lp);}
   auto parent=searchOwner();
   // Enter during composition belongs to the IME. Always schedule a query
   // after the native handler; do not forward Enter to the history paste action.
   if(msg==WM_KEYDOWN&&wp==VK_RETURN){
     if(searchImeActive||composing(hwnd)){auto result=DefSubclassProc(hwnd,msg,wp,lp);queueSearchCommit(parent);return result;}
     KillTimer(parent,searchCommitTimer);submitChangedSearch(parent,true);return 0;
   }
   if(msg==WM_CHAR&&(wp==L'\r'||wp==L'\n')){queueSearchCommit(parent);return 0;}
   // TranslateMessage has already queued WM_CHAR for a normal Backspace.
   // Give that character the sole deletion path; do not also pass the
   // plain key-down through the EDIT's command processing. Leave IME
   // composition and modified shortcuts to the native control.
   if(!searchRich&&msg==WM_KEYDOWN&&wp==VK_BACK&&!searchImeActive&&!composing(hwnd)&&
      !(GetKeyState(VK_CONTROL)&0x8000)&&!(GetKeyState(VK_MENU)&0x8000)&&
      !(GetKeyState(VK_SHIFT)&0x8000))return 0;
   if(msg==WM_SETFOCUS){searchExpanded=true;searchFrom=searchFraction;searchReveal.reset();searchGrow.begin(dk::motion::nowMs(),animationsAllowed()&&!highContrast&&searchFrom<.99f,130,dk::motion::decelerate);if(searchGrow.active())startVisualTimer(parent);else searchFraction=searchFrom=1.f;placeSearch(parent,true);SetTimer(parent,searchWatchTimer,100,nullptr);}
   if(msg==WM_IME_STARTCOMPOSITION){searchImeActive=true;positionSearchIme(hwnd);}
   if(msg==WM_IME_COMPOSITION)positionSearchIme(hwnd);
   auto result=DefSubclassProc(hwnd,msg,wp,lp);
   if(msg==WM_KILLFOCUS){KillTimer(parent,searchWatchTimer);searchImeActive=false;searchDragging=false;searchOffset=0.f;searchExpanded=false;searchGrow.reset();searchFrom=searchFraction;searchReveal.begin(dk::motion::nowMs(),animationsAllowed(),120);if(searchReveal.active())startVisualTimer(parent);suppressSearchSurface(hwnd);ShowWindow(hwnd,SW_HIDE);if(searchHost)ShowWindow(searchHost,SW_HIDE);queueSearchCommit(parent);}
   if(msg==WM_IME_ENDCOMPOSITION){searchImeActive=false;queueSearchCommit(parent);}
   if(msg==WM_SETTEXT||msg==WM_CHAR||msg==WM_CUT||msg==WM_PASTE||msg==WM_CLEAR||msg==WM_UNDO||msg==WM_IME_COMPOSITION||msg==EM_REPLACESEL||(msg==WM_KEYUP&&(wp==VK_RETURN||wp==VK_BACK||wp==VK_DELETE)))queueSearchCommit(parent);
   if(msg==WM_SETFOCUS||msg==WM_IME_STARTCOMPOSITION||msg==WM_IME_COMPOSITION||msg==WM_INPUTLANGCHANGE||
      msg==WM_KEYUP||msg==WM_LBUTTONUP||msg==WM_WINDOWPOSCHANGED||
      (msg==WM_IME_NOTIFY&&(wp==IMN_OPENCANDIDATE||wp==IMN_CHANGECANDIDATE)))positionSearchIme(hwnd);
   switch(msg){case WM_SETFOCUS:case WM_KILLFOCUS:case WM_KEYDOWN:case WM_KEYUP:case WM_CHAR:case WM_SETTEXT:case EM_SETSEL:case WM_CUT:case WM_PASTE:case WM_CLEAR:case WM_UNDO:case WM_IME_STARTCOMPOSITION:case WM_IME_COMPOSITION:case WM_IME_ENDCOMPOSITION:InvalidateRect(parent,nullptr,FALSE);break;}
   return result;
 }
 if(id==previewEditId){
   if(msg==WM_NCDESTROY){RemoveWindowSubclass(hwnd,editKeys,id);return DefSubclassProc(hwnd,msg,wp,lp);}
   if(msg==WM_KEYDOWN&&(GetKeyState(VK_CONTROL)&0x8000)&&!composing(hwnd)){
    if(wp=='A'){SendMessageW(hwnd,EM_SETSEL,0,-1);return 0;}
    if(wp=='S'&&previewEditing){PostMessageW(GetParent(hwnd),previewCommand,2,0);return 0;}
   }
   if(msg==WM_KEYDOWN&&wp==VK_F2&&!composing(hwnd)){PostMessageW(GetParent(hwnd),previewCommand,1,0);return 0;}
   if(msg==WM_CONTEXTMENU){
    POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
    if(p.x==-1&&p.y==-1){RECT r{};GetWindowRect(hwnd,&r);p={r.left+12,r.top+12};}
    if(previewHost)previewTextMenu(GetWindow(previewHost,GW_OWNER),p);
    return 0;
   }
   if(previewRich&&previewEditing&&msg==WM_PASTE){if(IsClipboardFormatAvailable(CF_UNICODETEXT))SendMessageW(hwnd,EM_PASTESPECIAL,CF_UNICODETEXT,0);return 0;}
   if(msg==WM_MOUSEWHEEL){
    UINT lines=3;SystemParametersInfoW(SPI_GETWHEELSCROLLLINES,0,&lines,0);
    const int steps=previewWheel.feed(-GET_WHEEL_DELTA_WPARAM(wp));
    if(steps&&lines==WHEEL_PAGESCROLL){for(int i=0;i<std::abs(steps);++i)SendMessageW(hwnd,EM_SCROLL,steps>0?SB_PAGEDOWN:SB_PAGEUP,0);}
    else if(steps&&lines)SendMessageW(hwnd,EM_LINESCROLL,0,steps*int((std::min)(lines,100u)));
    return 0;
   }
   auto result=DefSubclassProc(hwnd,msg,wp,lp);
   if(msg==WM_SETFOCUS||msg==WM_IME_STARTCOMPOSITION||msg==WM_IME_COMPOSITION||msg==WM_KEYUP||msg==WM_LBUTTONUP||msg==WM_INPUTLANGCHANGE||(msg==WM_IME_NOTIFY&&(wp==IMN_OPENCANDIDATE||wp==IMN_CHANGECANDIDATE)))positionSearchIme(hwnd);
   return result;
 }
 if(msg==WM_NCDESTROY)RemoveWindowSubclass(hwnd,editKeys,id);
 return DefSubclassProc(hwnd,msg,wp,lp);
}
struct RtfInput { std::string_view data; std::size_t offset=0; };
DWORD CALLBACK readRtf(DWORD_PTR cookie,LPBYTE buffer,LONG count,LONG* read){
 auto& input=*reinterpret_cast<RtfInput*>(cookie);
 if(count<0){*read=0;return 1;}
 auto n=(std::min)(static_cast<std::size_t>(count),input.data.size()-input.offset);
 for(std::size_t i=0;i<n;++i)buffer[i]=static_cast<BYTE>(input.data[input.offset+i]);
 input.offset+=n;*read=static_cast<LONG>(n);return 0;
}
bool showNativeRtf(HWND hwnd){
 if(highContrast||detail.markupTruncated||detail.htmlMarkup||!dk::safeTextRtf(detail.markup))return false;
 // Keep the system DLL resident for the lifetime of the process.
 static HMODULE module=LoadLibraryExW(L"Msftedit.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
 if(!module)return false;
 if(!createPreviewHost(hwnd))return false;
 auto edit=CreateWindowExW(0,L"RICHEDIT50W",L"",WS_CHILD|ES_MULTILINE|ES_AUTOVSCROLL|ES_NOOLEDRAGDROP|WS_TABSTOP,0,0,1,1,previewHost,reinterpret_cast<HMENU>(static_cast<INT_PTR>(previewEditId)),GetModuleHandleW(nullptr),nullptr);
 if(!edit)return false;
 SendMessageW(edit,EM_AUTOURLDETECT,FALSE,0);
 // The document's default background is the transparent host key.
 applyPreviewColors(hwnd);SendMessageW(edit,EM_SETBKGNDCOLOR,FALSE,previewKey);
 RtfInput input{detail.markup};EDITSTREAM stream{};
 stream.dwCookie=reinterpret_cast<DWORD_PTR>(&input);stream.pfnCallback=readRtf;
 SendMessageW(edit,EM_STREAMIN,SF_RTF,reinterpret_cast<LPARAM>(&stream));
 if(stream.dwError||input.offset!=input.data.size()||!GetWindowTextLengthW(edit)){DestroyWindow(edit);return false;}
 SendMessageW(edit,EM_SETREADONLY,TRUE,0);
 SendMessageW(edit,EM_SETSEL,0,0);
 if(!SetWindowSubclass(edit,editKeys,previewEditId,0)){DestroyWindow(edit);return false;}
 previewEdit=edit;previewRich=true;previewScroll=0;SetPropW(hwnd,L"Daste.PreviewEdit",edit);applyPreviewColors(hwnd);placePreview(hwnd);
 return true;
}
bool canReadStyled(){return detail.id&&!detail.truncated&&!detail.markupTruncated&&!detail.text.empty()&&detail.text.size()<=65536&&detail.files.names.empty()&&!detail.image.width&&detail.markup.empty()&&!highContrast;}
bool showStyledReading(HWND hwnd,int mode){
 if(!canReadStyled())return false;
 const auto view=dk::makeReadingView(std::wstring(detail.text.begin(),detail.text.end()),mode==11);
 if(view.text.empty())return false;
 static HMODULE module=LoadLibraryExW(L"Msftedit.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
 if(!module||!createPreviewHost(hwnd))return false;
 auto edit=CreateWindowExW(0,L"RICHEDIT50W",L"",WS_CHILD|ES_MULTILINE|ES_AUTOVSCROLL|ES_NOOLEDRAGDROP|WS_TABSTOP,0,0,1,1,previewHost,reinterpret_cast<HMENU>(static_cast<INT_PTR>(previewEditId)),GetModuleHandleW(nullptr),nullptr);
 if(!edit)return false;
 SendMessageW(edit,EM_AUTOURLDETECT,FALSE,0);
 SendMessageW(edit,EM_EXLIMITTEXT,0,1048576);
 if(!SetWindowTextW(edit,view.text.c_str())){DestroyWindow(edit);return false;}
 CHARFORMAT2W base{};base.cbSize=sizeof(base);base.dwMask=CFM_COLOR|CFM_FACE|CFM_SIZE|CFM_BOLD;
 base.crTextColor=winColor(palette.foreground);base.yHeight=220;
 wcscpy_s(base.szFaceName,L"Microsoft YaHei");
 SendMessageW(edit,EM_SETCHARFORMAT,SCF_ALL,reinterpret_cast<LPARAM>(&base));
 for(const auto& span:view.spans){
  CHARFORMAT2W fmt{};fmt.cbSize=sizeof(fmt);
  if(span.style==dk::ReadingStyle::heading){fmt.dwMask=CFM_BOLD|CFM_SIZE;fmt.dwEffects=CFE_BOLD;fmt.yHeight=span.level==1?340:span.level==2?280:240;}
  else if(span.style==dk::ReadingStyle::code){fmt.dwMask=CFM_FACE|CFM_SIZE;fmt.yHeight=210;wcscpy_s(fmt.szFaceName,L"Consolas");}
  else {fmt.dwMask=CFM_COLOR;fmt.crTextColor=winColor(span.style==dk::ReadingStyle::comment?(darkAppearance?0x86b58a:0x39744a):(darkAppearance?0xc5a6ff:0x7041a6));}
  SendMessageW(edit,EM_SETSEL,span.start,span.start+span.length);
  SendMessageW(edit,EM_SETCHARFORMAT,SCF_SELECTION,reinterpret_cast<LPARAM>(&fmt));
 }
 SendMessageW(edit,EM_SETREADONLY,TRUE,0);SendMessageW(edit,EM_SETSEL,0,0);
 if(!SetWindowSubclass(edit,editKeys,previewEditId,0)){DestroyWindow(edit);return false;}
 if(previewEdit)DestroyWindow(previewEdit);
 previewEdit=edit;previewRich=true;readingMode=mode;previewScroll=0;
 SetPropW(hwnd,L"Daste.PreviewEdit",edit);SetPropW(hwnd,L"Daste.ReadingMode",reinterpret_cast<HANDLE>(INT_PTR(mode)));
 applyPreviewColors(hwnd);placePreview(hwnd);SetFocus(edit);return true;
}
void showPreviewText(HWND hwnd){
 if(detail.image.width)return;
 if(detail.files.names.empty()&&showNativeRtf(hwnd))return;
 std::wstring content;
 if(!detail.files.names.empty()){
   content=tr(L"Stored file paths (not opened)");content+=L"\r\n\r\n";
   for(const auto& name:detail.files.names){content+=std::wstring(name.begin(),name.end());content+=L"\r\n";}
   if(detail.files.truncated)content+=tr(L"[File list limited to 128 entries]");
 }else if(!detail.text.empty())content.assign(detail.text.begin(),detail.text.end());
 else if(!detail.markup.empty()){
   auto readable=detail.htmlMarkup&&!detail.markupTruncated?dk::readableHtml(detail.markup):std::string{};
   if(!readable.empty()){content=tr(L"HTML text preview");content+=L"\r\n\r\n";content+=wide(readable);}
   else{content=tr(L"Stored markup - plain text only");content+=L"\r\n\r\n";content+=wide(detail.markup);}
 }
 else if(detail.summary=="[OLE metadata only]")content=language?L"此条目仅保存了 OLE 管理信息，没有可显示的内容。请在源应用中重新复制对象。":L"Only OLE metadata was saved. Copy the object again in the source application.";
 else content=wide(detail.summary);
 if(detail.truncated){content+=L"\r\n\r\n";content+=tr(L"[Preview limited to first 64 KiB]");}
 if(content.empty())content=tr(L"No stored text preview");
 content=dk::previewNewlines(content);
 if(!createPreviewHost(hwnd))return;
 previewEdit=CreateWindowExW(0,L"EDIT",content.c_str(),WS_CHILD|ES_MULTILINE|ES_AUTOVSCROLL|ES_READONLY|WS_TABSTOP,0,0,1,1,previewHost,reinterpret_cast<HMENU>(static_cast<INT_PTR>(previewEditId)),GetModuleHandleW(nullptr),nullptr);
 if(previewEdit){SendMessageW(previewEdit,EM_SETLIMITTEXT,1048576,0);if(!SetWindowSubclass(previewEdit,editKeys,previewEditId,0)){DestroyWindow(previewEdit);previewEdit=nullptr;return;}rebuildPreviewFont(GetDpiForWindow(hwnd));int tab=16;SendMessageW(previewEdit,EM_SETTABSTOPS,1,reinterpret_cast<LPARAM>(&tab));previewScroll=0;SetPropW(hwnd,L"Daste.PreviewEdit",previewEdit);applyPreviewColors(hwnd);placePreview(hwnd);}
}
bool canEditPreview(){return previewEdit&&detail.id&&!detail.truncated&&!detail.markupTruncated&&detail.files.names.empty()&&!detail.image.width&&(previewRich||!detail.text.empty()||(!detail.markup.empty()&&detail.htmlMarkup));}
bool previewEnabled(int action){
 if(previewSave.valid())return false;
 switch(action){case 0:return true;case 1:return !previewEditing&&canEditPreview();case 2:return previewEdit&&previewEditing;case 3:return previewEdit&&previewEditing&&previewCanOverwrite;case 4:return previewEdit!=nullptr;default:return false;}
}
const wchar_t* previewLabel(int action,bool compact=false){
 switch(action){
 case 0:return tr(L"Back to history");
 case 1:return language?L"\u7f16\u8f91":L"Edit";
 case 2:return language?L"\u53e6\u5b58\u4e3a\u65b0":compact?L"Save new":L"Save as new";
 case 3:return language?(compact?L"\u8986\u76d6":L"\u8986\u76d6\u539f\u6761\u76ee"):L"Overwrite";
 case 4:return language?(compact?L"\u590d\u5236":L"\u590d\u5236\u9009\u4e2d"):compact?L"Copy":L"Copy selection";
 default:return L"";
 }
}
// Content-measured preview toolbar: candidate labels in both languages
// (compact variants included), ink + derived padding, design base floor.
// Paint, hit testing and accessibility share this geometry.
dk::PreviewToolbar previewToolbar(float width){
 const bool compact=width<(previewEditing&&previewEdit?760.f:640.f);
 const float font=renderer.labelFontSize()>0.f?renderer.labelFontSize():12.f;
 auto widthOf=[&](std::initializer_list<const wchar_t*> candidates,float base){
  float widest=0.f;
  for(auto* c:candidates)widest=(std::max)(widest,renderer.labelWidth(c));
  return dk::contentButtonWidth(widest,font,dk::ButtonDensity::regular,base);
 };
 std::array<float,5> widths{};
 if(!compact){
  const float medium=renderer.mediumFontSize()>0.f?renderer.mediumFontSize():14.f;
  const float backInk=(std::max)(renderer.mediumWidth(L"Back to history"),
                                 renderer.mediumWidth(L"\u8fd4\u56de\u5386\u53f2"));
  // Chevron ink (~7 DIP) + derived icon gap + label ink + side padding.
  widths[0]=dk::contentButtonWidth(backInk,medium,dk::ButtonDensity::regular,142.f,7.f);
 }
 widths[1]=widthOf({L"Edit",L"\u7f16\u8f91"},72.f);
 widths[2]=widthOf({L"Save as new",L"Save new",L"\u53e6\u5b58\u4e3a\u65b0"},72.f);
 widths[3]=widthOf({L"Overwrite",L"\u8986\u76d6\u539f\u6761\u76ee",L"\u8986\u76d6"},72.f);
 widths[4]=widthOf({L"Copy selection",L"Copy",L"\u590d\u5236\u9009\u4e2d",L"\u590d\u5236"},72.f);
 return dk::PreviewToolbar(width,previewEditing,previewEdit!=nullptr,widths);
}
struct PreviewRtfOutput {std::string data;};
DWORD CALLBACK writePreviewRtf(DWORD_PTR cookie,LPBYTE buffer,LONG count,LONG* written){
 auto& out=*reinterpret_cast<PreviewRtfOutput*>(cookie);
 *written=0;if(count<0||out.data.size()+size_t(count)>4194304)return 1;
 try{out.data.append(reinterpret_cast<const char*>(buffer),size_t(count));*written=count;return 0;}catch(...){return 1;}
}
bool transformPreviewSelection(HWND hwnd,int action){
 // Plain text only: RichEdit replacements could flatten mixed formatting.
 if(!previewing||!previewEditing||previewRich||!previewEdit||action<5||action>10||composing(previewEdit))return false;
 DWORD start=0,end=0;SendMessageW(previewEdit,EM_GETSEL,reinterpret_cast<WPARAM>(&start),reinterpret_cast<LPARAM>(&end));
 const int n=GetWindowTextLengthW(previewEdit);
 if(n<=0||n>1048576||start>=end||end>DWORD(n))return false;
 std::wstring value(std::size_t(n)+1,L'\0');const int copied=GetWindowTextW(previewEdit,value.data(),n+1);
 if(copied!=n)return false;
 auto part=std::wstring_view(value).substr(start,end-start);
 std::wstring transformed;
 if(action>=9){
  if(!dk::formatJsonText(part,action==9,transformed)||transformed.size()>1048576-(value.size()-part.size())){
   busy=true;prompt(hwnd,language?L"\u9009\u4e2d\u5185\u5bb9\u4e0d\u662f\u6709\u6548 JSON\uff0c\u6216\u8d85\u51fa\u5904\u7406\u9650\u5236\u3002\u539f\u6587\u672a\u6539\u53d8\u3002":L"Invalid JSON or formatting limit exceeded. The draft is unchanged.",L"Daste",MB_OK|MB_ICONWARNING);busy=false;
   if(previewEdit)SetFocus(previewEdit);return false;
  }
 }else transformed=dk::transformSelection(part,static_cast<dk::TextTransform>(action));
 if(transformed==part)return false;
 SetFocus(previewEdit);
 SendMessageW(previewEdit,EM_REPLACESEL,TRUE,reinterpret_cast<LPARAM>(transformed.c_str()));
 SendMessageW(previewEdit,EM_SETSEL,start,start+transformed.size());
 SendMessageW(previewEdit,EM_SETMODIFY,TRUE,0);
 InvalidateRect(hwnd,nullptr,FALSE);return true;
}
bool aiField(HWND hwnd,const wchar_t* title,const wchar_t* hint,std::wstring& value,unsigned limit,bool password=false){
 dk::NameDialog d{title,title,hint,tr(L"Apply"),tr(L"Cancel"),value,palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode)};
 d.maxLength=limit;d.password=password;d.allowEmpty=password;
 if(!d.run(hwnd))return false;
 value=std::move(d.value);return true;
}
void configureAi(HWND hwnd){
 if(aiJob)return;
 dk::AiConfig next=aiConfig;
 busy=true;
 if(next.endpoint.empty())next.endpoint=L"https://api.openai.com/v1/chat/completions";
 if(next.model.empty())next.model=L"gpt-4o-mini";
 bool ok=aiField(hwnd,L"AI endpoint",L"HTTPS URL ending in /chat/completions",next.endpoint,1024);
 dk::AiEndpoint ep;
 if(ok&&!dk::parseAiEndpoint(next.endpoint,ep)){prompt(hwnd,L"Invalid HTTPS Chat Completions endpoint.",L"Daste",MB_OK|MB_ICONWARNING);ok=false;}
 if(ok)ok=aiField(hwnd,L"AI model",L"Use the exact model ID from your provider.",next.model,128)&&dk::aiModelValid(next.model);
 if(ok)ok=aiField(hwnd,L"AI API key",L"Session only; empty if your endpoint requires no key.",next.key,512,true)&&dk::aiKeyValid(next.key);
 if(ok){aiConfig.clear();aiConfig=next;prompt(hwnd,language?L"AI \u5df2\u914d\u7f6e\uff0c\u4ec5\u672c\u6b21\u8fd0\u884c\u751f\u6548\u3002":L"AI configured for this session only.",L"Daste",MB_OK);}
 busy=false;if(previewEdit)SetFocus(previewEdit);
}
void startPreviewAi(HWND hwnd,int operation){
 if(!previewEdit||previewRich||readingMode||aiJob||!aiConfig.ready()||composing(previewEdit)||!sameDatabase())return;
 DWORD start=0,end=0;SendMessageW(previewEdit,EM_GETSEL,reinterpret_cast<WPARAM>(&start),reinterpret_cast<LPARAM>(&end));
 const int n=GetWindowTextLengthW(previewEdit);
 if(n<=0||n>1048576||start>=end||end>DWORD(n)||end-start>8192)return;
 std::wstring value(std::size_t(n)+1,L'\0');if(GetWindowTextW(previewEdit,value.data(),n+1)!=n)return;
 auto selected=value.substr(start,end-start);
 dk::AiEndpoint ep;if(!dk::parseAiEndpoint(aiConfig.endpoint,ep))return;
 std::wstring message=language?L"\u4ec5\u53d1\u9001\u9009\u4e2d\u6587\u5b57\u81f3\u4ee5\u4e0b\u670d\u52a1\uff1f\u670d\u52a1\u5546\u53ef\u80fd\u4fdd\u7559\u5185\u5bb9\u5e76\u6536\u8d39\u3002":L"Send only the selected text to this service? The provider may retain it and charge for the request.";
 message+=L"\r\n\r\n"+ep.host+L":"+std::to_wstring(ep.port)+L"\r\n"+aiConfig.model+L"\r\n"+std::to_wstring(selected.size())+L" UTF-16 units";
 busy=true;const bool approved=prompt(hwnd,message.c_str(),L"Daste AI",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)==IDYES;busy=false;
 if(!approved)return;
 aiJob=dk::startAiText(aiConfig,std::move(selected),operation);
 if(aiJob){aiSource=detail.id;SetPropW(hwnd,L"Daste.AiPending",reinterpret_cast<HANDLE>(1));if(!SetTimer(hwnd,aiResultTimer,150,nullptr)){aiSource=0;aiJob.reset();RemovePropW(hwnd,L"Daste.AiPending");}}
 InvalidateRect(hwnd,nullptr,FALSE);
}
bool startPreviewWrite(HWND hwnd,std::int64_t source,const std::wstring& value,const std::string& rtf,bool overwrite,bool closeOnSuccess,bool aiResult);
void completePreviewAi(HWND hwnd){
 if(!aiJob){KillTimer(hwnd,aiResultTimer);return;}
 if(busy||modalDepth)return;
 dk::AiResult result;
 {std::lock_guard<std::mutex> lock(aiJob->mutex);if(!aiJob->done)return;result=std::move(aiJob->result);}
 aiJob.reset();KillTimer(hwnd,aiResultTimer);RemovePropW(hwnd,L"Daste.AiPending");
 auto source=aiSource;aiSource=0;
 if(!source||!previewing||detail.id!=source||!IsWindowVisible(hwnd)||!sameDatabase())return;
 busy=true;
 if(result.text.empty()){
  auto message=L"AI request failed or returned unsupported content. HTTP status: "+std::to_wstring(result.status);
  prompt(hwnd,message.c_str(),L"Daste AI",MB_OK|MB_ICONWARNING);
 }else{
  dk::NameDialog review{L"Daste AI",language?L"\u68c0\u67e5 AI \u7ed3\u679c":L"Review AI result",language?L"\u4ec5\u53e6\u5b58\u65b0\u6761\u76ee\uff0c\u4e0d\u8986\u76d6\u539f\u6587\u3002":L"Save as a new clip only; the original stays unchanged.",language?L"\u53e6\u5b58":L"Save new",tr(L"Cancel"),dk::previewNewlines(result.text),palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode)};
  review.multiline=true;review.preserveWhitespace=true;review.maxLength=16384;
  if(review.run(hwnd)&&sameDatabase()){
   if(!startPreviewWrite(hwnd,source,review.value,{},false,false,true))
    prompt(hwnd,L"Could not start the background save. Your AI result is still available for review.",L"Daste",MB_OK|MB_ICONWARNING);
   else return;
  }
 }
 busy=false;if(previewEdit)SetFocus(previewEdit);InvalidateRect(hwnd,nullptr,FALSE);
}
void finishPreviewSave(HWND hwnd,std::int64_t saved,std::int64_t backupId,bool conflict,
                      bool closeOnSuccess=true,bool aiResult=false,bool wasEditing=true){
 if(!saved){
  if(previewEdit)SendMessageW(previewEdit,EM_SETREADONLY,wasEditing?FALSE:TRUE,0);
  if(conflict){previewCanOverwrite=false;SetPropW(hwnd,L"Daste.PreviewCanOverwrite",reinterpret_cast<HANDLE>(INT_PTR(0)));refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);}
  SetPropW(hwnd,L"Daste.PreviewSaveFailed",reinterpret_cast<HANDLE>(INT_PTR(conflict?2:1)));
  busy=true;
  prompt(hwnd,conflict?(language?L"\u539f\u6761\u76ee\u5df2\u53d8\u66f4\uff0c\u65e0\u6cd5\u8986\u76d6\u3002\u8349\u7a3f\u5df2\u4fdd\u7559\uff0c\u53ef\u53e6\u5b58\u4e3a\u65b0\u6761\u76ee\u3002":L"The original clip changed or is unavailable. Your draft is retained; save it as a new clip."):(language?L"\u4fdd\u5b58\u5931\u8d25\uff0c\u8349\u7a3f\u5df2\u4fdd\u7559\u3002":L"Save failed. Your draft is retained."),L"Daste",MB_OK|MB_ICONWARNING);
  busy=false;if(wasEditing&&previewEdit)SetFocus(previewEdit);return;
 }
 RemovePropW(hwnd,L"Daste.PreviewSaveFailed");
 SetPropW(hwnd,L"Daste.PreviewSavedId",reinterpret_cast<HANDLE>(INT_PTR(saved)));
 SetPropW(hwnd,L"Daste.PreviewBackupId",reinterpret_cast<HANDLE>(INT_PTR(backupId)));
 if(aiResult){
  historyDirty=true;SetPropW(hwnd,L"Daste.AiSavedId",reinterpret_cast<HANDLE>(INT_PTR(saved)));
  if(previewEdit)SendMessageW(previewEdit,EM_SETREADONLY,wasEditing?FALSE:TRUE,0);
  busy=true;prompt(hwnd,language?L"\u5df2\u53e6\u5b58\u65b0\u6761\u76ee\u3002":L"Saved as a new clip.",L"Daste AI",MB_OK);busy=false;
  if(wasEditing&&previewEdit)SetFocus(previewEdit);return;
 }
 if(closeOnSuccess){closePreview(hwnd);cursors.assign(1,0);requestPage(hwnd);}
}
void completePreviewSave(HWND hwnd){
 if(!previewSave.valid()||previewSave.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
 KillTimer(hwnd,previewSaveTimer);
 dk::PreviewOverwriteResult result;try{result=previewSave.get();}catch(...){}
 const auto source=previewSaveSource;previewSaveSource=0;
 const auto savedPath=std::move(previewSavePath);previewSavePath.clear();
 const bool wasEditing=previewSaveWasEditing,closeOnSuccess=previewSaveCloseOnSuccess,aiResult=previewSaveAiResult,isNew=previewSaveIsNew;
 previewSaveWasEditing=true;previewSaveCloseOnSuccess=true;previewSaveAiResult=false;previewSaveIsNew=false;
 RemovePropW(hwnd,L"Daste.PreviewSavePending");busy=false;
 if(result.saved&&isNew&&path==savedPath&&sameDatabase()){
  dk::panel::engineCompatibility().previewCreated(result.saved,result.crc);
 }
 if(!previewing||!previewEdit||(!wasEditing&&!aiResult)||detail.id!=source||path!=savedPath||!sameDatabase()){
  if(previewEdit)SendMessageW(previewEdit,EM_SETREADONLY,wasEditing?FALSE:TRUE,0);
  historyDirty=true;InvalidateRect(hwnd,nullptr,FALSE);return;
 }
 finishPreviewSave(hwnd,result.saved,result.backup,result.conflict,closeOnSuccess,aiResult,wasEditing);
}
bool startPreviewWrite(HWND hwnd,std::int64_t source,const std::wstring& value,const std::string& rtf,
                      bool overwrite,bool closeOnSuccess,bool aiResult){
 if(databaseTaskGate.occupied()||!sameDatabase()||!previewEdit||source<=0||source!=detail.id||
    value.empty()||value.size()>1048576||rtf.size()>4194304)return false;
 try{
  // MFC format preparation and CRC stay on their owning UI thread. The
  // immutable request and independent SQLite transaction run in the worker.
  auto revision=overwrite?detail.revision:dk::PreviewSnapshot{};
  auto prepared=dk::panel::prepareHistoryEdit(source,value,rtf,revision);
  if(!prepared)return false;
  auto request=std::move(*prepared);
  request.updateDescription=dk::panel::PanelProfile::GetProfileLong(L"DasteNativeUpdateDescription",1)!=0;
  previewSavePath=path;previewSaveSource=source;
  previewSaveWasEditing=previewEditing;previewSaveCloseOnSuccess=closeOnSuccess;previewSaveAiResult=aiResult;previewSaveIsNew=!overwrite;
  if(!SetTimer(hwnd,previewSaveTimer,50,nullptr)){previewSavePath.clear();previewSaveSource=0;previewSaveCloseOnSuccess=true;previewSaveAiResult=false;previewSaveWasEditing=true;previewSaveIsNew=false;return false;}
  if(!dk::launchBackgroundTask(previewSave,[request=std::move(request),overwrite,dbPath=path]{
      auto repository=dk::panel::panelBackend().history(dbPath);return repository->saveEdit(request,overwrite);
  })){
   KillTimer(hwnd,previewSaveTimer);previewSavePath.clear();previewSaveSource=0;
   previewSaveCloseOnSuccess=true;previewSaveAiResult=false;previewSaveWasEditing=true;previewSaveIsNew=false;return false;
  }
  busy=true;SendMessageW(previewEdit,EM_SETREADONLY,TRUE,0);
  SetPropW(hwnd,L"Daste.PreviewSavePending",reinterpret_cast<HANDLE>(1));
  InvalidateRect(hwnd,nullptr,FALSE);return true;
 }catch(...){dk::panel::discardPanelException();}
 previewSavePath.clear();previewSaveSource=0;previewSaveCloseOnSuccess=true;previewSaveAiResult=false;previewSaveWasEditing=true;previewSaveIsNew=false;
 return false;
}
void previewAction(HWND hwnd,int action){
 if(!previewing||busy)return;
 if(action==20){configureAi(hwnd);return;}
 if(action>=21&&action<=24){startPreviewAi(hwnd,action);return;}
 if(action==25){aiConfig.clear();aiSource=0;return;}
 if(action>=11&&action<=13){
  if(previewEditing||!previewEdit)return;
  if(action==13){if(!readingMode)return;destroyPreviewSurface(hwnd);readingMode=0;previewRich=false;showPreviewText(hwnd);if(previewEdit)SetFocus(previewEdit);}
  else if(!showStyledReading(hwnd,action))return;
  refreshAccess(hwnd);InvalidateRect(hwnd,nullptr,FALSE);return;
 }
 if(action>=5&&action<=10){transformPreviewSelection(hwnd,action);return;}
 if(!previewEnabled(action))return;
 if(action==0){
  if(previewEditing&&SendMessageW(previewEdit,EM_GETMODIFY,0,0)){
   busy=true;const bool discard=prompt(hwnd,language?L"\u653e\u5f03\u672a\u4fdd\u5b58\u7684\u4fee\u6539\uff1f":L"Discard unsaved changes?",L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES;busy=false;
   if(!discard)return;
  }
  closePreview(hwnd);return;
 }
 if(action==1&&canEditPreview()&&!previewEditing){
  // Derived styled text is never an editable source or persisted as RTF.
  if(readingMode){destroyPreviewSurface(hwnd);readingMode=0;previewRich=false;showPreviewText(hwnd);if(!canEditPreview())return;}
  previewCanOverwrite=sameDatabase()&&detail.revision.overwriteAllowed(previewRich);
  previewEditing=true;SendMessageW(previewEdit,EM_SETREADONLY,FALSE,0);SendMessageW(previewEdit,EM_SETMODIFY,FALSE,0);
  if(previewRich)SendMessageW(previewEdit,EM_EXLIMITTEXT,0,1048576);
  SetPropW(hwnd,L"Daste.PreviewEditing",reinterpret_cast<HANDLE>(INT_PTR(1)));
  SetPropW(hwnd,L"Daste.PreviewCanOverwrite",reinterpret_cast<HANDLE>(INT_PTR(previewCanOverwrite?1:0)));
  previewHover=-1;refreshAccess(hwnd);
  RemovePropW(hwnd,L"Daste.PreviewSaveFailed");
  SetFocus(previewEdit);applyPreviewColors(hwnd);RedrawWindow(previewHost,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);InvalidateRect(hwnd,nullptr,FALSE);return;
 }
 if(action==4&&previewEdit){SetFocus(previewEdit);SendMessageW(previewEdit,WM_COPY,0,0);return;}
 if((action!=2&&action!=3)||!previewEditing||!sameDatabase()||(action==3&&!previewCanOverwrite))return;
 if(action==3){
  busy=true;const bool yes=prompt(hwnd,language?L"\u8986\u76d6\u539f\u6761\u76ee\uff1f\n\u539f\u5185\u5bb9\u5c06\u4fdd\u5b58\u4e3a\u6536\u85cf\u5907\u4efd\u3002":L"Overwrite the original clip?\nThe original content will be kept as a protected favorite backup.",L"Daste",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES;busy=false;if(!yes)return;
 }
 const int n=GetWindowTextLengthW(previewEdit);
 if(n<=0||n>1048576)return;
 std::wstring value(size_t(n)+1,L'\0');const int copied=GetWindowTextW(previewEdit,value.data(),n+1);value.resize(size_t(copied));
 PreviewRtfOutput out;
 if(previewRich){EDITSTREAM stream{};stream.dwCookie=reinterpret_cast<DWORD_PTR>(&out);stream.pfnCallback=writePreviewRtf;SendMessageW(previewEdit,EM_STREAMOUT,SF_RTF,reinterpret_cast<LPARAM>(&stream));if(stream.dwError||out.data.empty())return;}
 if(!startPreviewWrite(hwnd,detail.id,value,out.data,action==3,true,false))
  finishPreviewSave(hwnd,0,0,false,true,false,true);
 return;
}

void previewTextMenu(HWND owner,POINT point){
 if(!owner||!previewing||!previewEdit||busy)return;
 DWORD a=0,b=0;SendMessageW(previewEdit,EM_GETSEL,reinterpret_cast<WPARAM>(&a),reinterpret_cast<LPARAM>(&b));
 const bool selected=a<b;
 const bool transform=previewEditing&&!previewRich&&selected;
 HMENU menu=CreatePopupMenu();if(!menu)return;
 auto add=[&](int id,const wchar_t* zh,const wchar_t* en,bool enabled){AppendMenuW(menu,MF_STRING|(enabled?0:MF_GRAYED),id,language?zh:en);};
 add(1,L"\u590d\u5236\u9009\u4e2d",L"Copy selection",selected);
 add(2,L"\u5168\u9009",L"Select all",true);
 if(!previewEditing&&canReadStyled()){
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  add(11,L"Markdown \u9884\u89c8",L"Markdown reading view",readingMode!=11);
  add(12,L"\u4ee3\u7801\u9ad8\u4eae",L"Code highlighting",readingMode!=12);
  add(13,L"\u539f\u59cb\u6587\u672c",L"Original text",readingMode!=0);
 }
 if(previewEditing){
  add(3,L"\u64a4\u9500",L"Undo",SendMessageW(previewEdit,EM_CANUNDO,0,0)!=0);
  add(4,L"\u7c98\u8d34",L"Paste",IsClipboardFormatAvailable(CF_UNICODETEXT)!=FALSE);
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  add(5,L"\u53bb\u9664\u9996\u5c3e\u7a7a\u767d",L"Trim selected whitespace",transform);
  add(6,L"\u82f1\u6587\u8f6c\u5927\u5199",L"Uppercase selection",transform);
  add(7,L"\u82f1\u6587\u8f6c\u5c0f\u5199",L"Lowercase selection",transform);
  add(8,L"\u906e\u853d\u9009\u4e2d\u6570\u5b57",L"Mask selected digits",transform);
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  add(9,L"JSON \u683c\u5f0f\u5316",L"Format selected JSON",transform);
  add(10,L"JSON \u538b\u7f29",L"Minify selected JSON",transform);
 }
 AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
 add(20,L"AI \u63a5\u53e3\u914d\u7f6e",L"Configure AI (session only)",!aiJob);
 const bool aiAvailable=selected&&!previewRich&&!readingMode&&aiConfig.ready()&&!aiJob&&b-a<=8192;
 add(21,L"AI \u603b\u7ed3\u9009\u4e2d\u5185\u5bb9",L"AI: summarize selection",aiAvailable);
 add(22,L"AI \u7ffb\u8bd1\u4e3a\u4e2d\u6587",L"AI: translate to Chinese",aiAvailable);
 add(23,L"AI \u7ffb\u8bd1\u4e3a\u82f1\u6587",L"AI: translate to English",aiAvailable);
 add(24,L"AI \u6da6\u8272\u9009\u4e2d\u5185\u5bb9",L"AI: polish selection",aiAvailable);
 add(25,L"\u6e05\u9664 AI \u914d\u7f6e",L"Clear AI configuration / discard result",aiConfig.ready()||bool(aiJob));
 busy=true;const auto choice=styledMenu(owner,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,point.x,point.y,0,owner,nullptr);busy=false;DestroyMenu(menu);
 if(!previewEdit||!previewing)return;
 SetFocus(previewEdit);
 switch(choice){
 case 1:if(selected)SendMessageW(previewEdit,WM_COPY,0,0);break;
 case 2:SendMessageW(previewEdit,EM_SETSEL,0,-1);break;
 case 3:if(previewEditing)SendMessageW(previewEdit,WM_UNDO,0,0);break;
 case 4:if(previewEditing)SendMessageW(previewEdit,WM_PASTE,0,0);break;
 default:if((choice>=5&&choice<=13)||(choice>=20&&choice<=25))previewAction(owner,int(choice));break;
 }
}
} // namespace dk_native
