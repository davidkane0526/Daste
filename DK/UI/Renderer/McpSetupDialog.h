#pragma once
#include "DialogChrome.h"
#include "../../Services/McpClientSetup.h"
#include <functional>
#include <string>
namespace dk {
// The view receives only a public endpoint/path and copy actions. Credentials
// are never window text, a tooltip, accessibility data or a window property.
struct McpSetupDialog {
 using Copy=app::mcp_setup::Copy;
 enum class Result {copied,cancelled,failed};
 enum : int {httpTab=2840,stdioTab,help,field1,field2,copy1,copy2,copyJson,copyToml,
             info,status,copyTest,feedback,usage};
 bool zh=false,dark=false,high=false,http=true;
 int materialMode=0;
 PanelTheme theme{};
 std::wstring url,exe;
 std::function<Result(HWND,Copy)> copy;
 std::function<std::wstring()> sample;
 HFONT font=nullptr;HBRUSH bg=nullptr;
 std::wstring last;
 bool copying=false;
 ~McpSetupDialog(){if(font)DeleteObject(font);if(bg)DeleteObject(bg);}
 void poll(HWND h){
  if(!sample)return;
  auto value=sample();if(value!=last){last=std::move(value);SetDlgItemTextW(h,status,last.c_str());}
 }
 void show(HWND h){
  auto set=[&](int id,const wchar_t* text){SetDlgItemTextW(h,id,text);};
  const bool usable=http?!url.empty():!exe.empty();
  set(help,http?(zh?L"在可信客户端中添加 Streamable HTTP 服务，名称填 daste。使用 Bearer Token，不要把它放在网址里。":
   L"Add a Streamable HTTP server named daste in a trusted client. Use a Bearer token, never a token in the URL."):
   (zh?L"同一台 Windows 电脑：添加 STDIO 服务，名称填 daste。命令和参数分开填，无需网址、端口或 Token。":
   L"On this Windows PC add a STDIO server named daste. Enter command and argument separately. No URL, port or token."));
  set(field1,usable?(http?url:exe).c_str():(http?(zh?L"请先启动 MCP 服务":L"Start MCP first"):(zh?L"无法获取本机程序路径":L"Local path unavailable")));
  set(field2,http?(usable?L"Authorization: Bearer ••••••••":L"—"):L"--mcp-stdio");
  set(copy1,http?(zh?L"复制地址":L"Copy URL"):(zh?L"复制命令":L"Copy command"));
  set(copy2,http?(zh?L"复制 Token":L"Copy token"):(zh?L"复制参数":L"Copy argument"));
  set(info,http?(zh?L"或复制含 Token 的完整配置，仅粘贴到私密设置中。":L"Or copy a configuration with the token. Use private settings only."):
   (zh?L"或复制配置。命令为当前程序的完整路径，移动程序后需更新。":L"Or copy a configuration. Update the path if you move Daste."));
  set(usage,zh?L"保存并重启客户端，再让 AI 调用 daste_status，确认 bridge = live。":L"Save and restart the client. Ask it to call daste_status and check for bridge = live.");
  for(auto id:{copy1,copy2,copyJson,copyToml})EnableWindow(GetDlgItem(h,id),usable);
  set(feedback,zh?L"只会复制到系统剪贴板，不会自动安装或修改客户端。":L"Copies to the system clipboard. No automatic setup or file changes.");
  RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);poll(h);
 }
 bool initialize(HWND h){
  SetWindowTextW(h,zh?L"连接 AI (MCP)":L"Connect AI (MCP)");
  const UINT realDpi=GetDpiForWindow(h)?GetDpiForWindow(h):96;const UINT dpi=dialogChrome::effectiveDpi(h);auto px=[&](int v){return MulDiv(v,int(dpi),96);};
  font=dialogChrome::font(dpi);bg=CreateSolidBrush(dialogChrome::rgb(theme.bg));
  if(!font||!bg)return false;
  dialogChrome::frame(h,dark,high,materialMode);
  const int top=dialogChrome::headerHeight(high);
  auto owner=GetWindow(h,GW_OWNER);MONITORINFO mi{sizeof(mi)};
  if(!GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&mi))return false;
  RECT frame{0,0,px(548),px(top+392)};
  if(!AdjustWindowRectExForDpi(&frame,DWORD(GetWindowLongPtrW(h,GWL_STYLE)),FALSE,DWORD(GetWindowLongPtrW(h,GWL_EXSTYLE)),realDpi))return false;
  auto w=frame.right-frame.left,height=frame.bottom-frame.top;
  auto area=mi.rcWork;
  if(w>area.right-area.left||height>area.bottom-area.top)return false;
  SetWindowPos(h,nullptr,(area.left+area.right-w)/2,(area.top+area.bottom-height)/2,w,height,SWP_NOZORDER|SWP_NOACTIVATE);
  bool valid=true;
  auto make=[&](int id,const wchar_t* text,int x,int y,int width,int height,bool button=false,bool line=false){
   DWORD style=button?WS_TABSTOP|BS_OWNERDRAW:SS_LEFT|SS_NOPREFIX|(line?SS_CENTERIMAGE|SS_PATHELLIPSIS:0);
   auto child=CreateWindowExW(0,button?L"BUTTON":L"STATIC",text,WS_CHILD|WS_VISIBLE|style,px(x),px(top+y),px(width),px(height),h,reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
   if(!child)valid=false;else SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(font),FALSE);
  };
  make(httpTab,zh?L"Streamable HTTP（推荐）":L"Streamable HTTP (preferred)",18,6,250,32,true);
  make(stdioTab,zh?L"STDIO（本机）":L"STDIO (local)",278,6,252,32,true);
  make(help,L"",18,47,512,40);
  // Copy buttons sized by every label they can show (both tabs, both
  // languages); the field takes the remaining width.
  const int copyW=dialogChrome::buttonWidthDip(
    {L"Copy URL",L"Copy command",L"Copy token",L"Copy argument",
     L"\u590d\u5236\u5730\u5740",L"\u590d\u5236\u547d\u4ee4",L"\u590d\u5236 Token",L"\u590d\u5236\u53c2\u6570"},142);
  const int fieldW=512-6-copyW;
  make(field1,L"",18,89,fieldW,30,false,true);make(copy1,L"",18+fieldW+6,89,copyW,30,true);
  make(field2,L"",18,125,fieldW,30,false,true);make(copy2,L"",18+fieldW+6,125,copyW,30,true);
  make(info,L"",18,164,512,35);
  make(copyJson,zh?L"复制 JSON 配置":L"Copy mcpServers JSON",18,201,250,32,true);
  make(copyToml,zh?L"复制 Codex TOML":L"Copy Codex TOML",278,201,252,32,true);
  make(usage,L"",18,243,512,37);
  const int testW=dialogChrome::buttonWidthDip({L"Copy test prompt",L"\u590d\u5236\u6d4b\u8bd5\u6307\u4ee4"},156);
  const int doneW=dialogChrome::buttonWidthDip({L"Done",L"\u5b8c\u6210"},118);
  make(status,L"",18,285,530-18-testW-6,42);make(copyTest,zh?L"复制测试指令":L"Copy test prompt",530-testW,282,testW,32,true);
  make(feedback,L"",18,335,530-18-doneW-6,50);make(IDCANCEL,zh?L"完成":L"Done",530-doneW,335,doneW,32,true);
  if(!valid||!dialogChrome::header(h,theme,high))return false;
  dialogChrome::styleButtons(h);dialogChrome::styleLabels(h,theme,high);show(h);
  // DialogBox owns this modal loop, so the host's thread timer cannot
  // refresh live samples. Poll only while this owner-thread view exists.
  if(!SetTimer(h,1,500,nullptr))return false;
  SendMessageW(h,DM_SETDEFID,IDCANCEL,0);SetFocus(GetDlgItem(h,IDCANCEL));return true;
 }
 static INT_PTR CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp)noexcept{
  try{
   auto* self=reinterpret_cast<McpSetupDialog*>(GetWindowLongPtrW(h,DWLP_USER));
   if(msg==WM_INITDIALOG){
    self=reinterpret_cast<McpSetupDialog*>(lp);SetWindowLongPtrW(h,DWLP_USER,lp);
    if(!self->initialize(h))EndDialog(h,-2);
    return FALSE;
   }
   if(!self)return FALSE;
   switch(msg){
   case WM_CLOSE:EndDialog(h,IDCANCEL);return TRUE;
   case WM_DESTROY:KillTimer(h,1);break;
   case WM_TIMER:if(wp==1){self->poll(h);return TRUE;}break;
   case WM_DWMCOMPOSITIONCHANGED:case WM_SETTINGCHANGE:case WM_THEMECHANGED:
    dialogChrome::refresh(h,self->dark,self->high,self->materialMode);return FALSE;
   case WM_ERASEBKGND:if(dialogChrome::erase(h,reinterpret_cast<HDC>(wp)))return TRUE;break;
   case WM_CTLCOLORDLG:return reinterpret_cast<INT_PTR>(dialogChrome::background(h,self->bg));
   case WM_CTLCOLORSTATIC:{
    auto dc=reinterpret_cast<HDC>(wp);SetTextColor(dc,dialogChrome::rgb(self->theme.foreground));SetBkColor(dc,dialogChrome::rgb(self->theme.bg));
    return reinterpret_cast<INT_PTR>(dialogChrome::labelBackground(h,reinterpret_cast<HWND>(lp),dc,self->bg));}
   case WM_DRAWITEM:{
    auto d=reinterpret_cast<DRAWITEMSTRUCT*>(lp);
    if(d&&dialogChrome::button(d,self->font,self->theme,d->CtlID==UINT(self->http?httpTab:stdioTab),self->high))return TRUE;
    break;}
   case WM_COMMAND:{
    const auto id=LOWORD(wp);
    if(id==IDCANCEL){EndDialog(h,IDCANCEL);return TRUE;}
    const auto child=GetDlgItem(h,id);
    if(self->copying||!child||!IsWindowEnabled(h)||HIWORD(wp)!=BN_CLICKED||!IsWindowEnabled(child)||child!=reinterpret_cast<HWND>(lp))return FALSE;
    if(id==httpTab||id==stdioTab){self->http=id==httpTab;self->show(h);return TRUE;}
    Copy item;
    switch(id){
    case copy1:item=self->http?Copy::address:Copy::command;break;
    case copy2:item=self->http?Copy::token:Copy::argument;break;
    case copyJson:item=self->http?Copy::httpJson:Copy::stdioJson;break;
    case copyToml:item=self->http?Copy::httpToml:Copy::stdioToml;break;
    case copyTest:item=Copy::test;break;
    default:return FALSE;
    }
    self->copying=true;const auto result=self->copy(h,item);self->copying=false;
    SetDlgItemTextW(h,feedback,result==Result::copied?
     (self->zh?L"已复制。请只粘贴到可信客户端。":L"Copied. Paste only into your trusted client."):
     result==Result::cancelled?(self->zh?L"已取消，未复制。":L"Cancelled. Nothing copied."):
     (self->zh?L"复制失败，请检查服务状态或稍后重试。":L"Copy failed. Check service status or retry."));
    return TRUE;}
   }
  }catch(...){EndDialog(h,-2);return TRUE;}
  return FALSE;
 }
 bool run(HWND owner){
  struct alignas(4) Template{DLGTEMPLATE header;WORD menu=0,cls=0,title=0;} t{};
  t.header.style=WS_POPUP|WS_SYSMENU|DS_CENTER|(high?WS_CAPTION|DS_MODALFRAME:0);
  t.header.dwExtendedStyle=high?WS_EX_DLGMODALFRAME:0;t.header.cx=278;t.header.cy=122;
  return DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&t.header,owner,proc,reinterpret_cast<LPARAM>(this))==IDCANCEL;
 }
};
}
