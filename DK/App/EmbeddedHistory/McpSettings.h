// Part of EmbeddedHistory.h: local controls only, never accessible over MCP.
#pragma once
namespace dk_native {
std::wstring mcpSettingValue(int i){
 using State=dk::app::McpSharing;
 const auto state=mcpState();
 switch(i){
  case 0:
   if(state==State::restricted)return language?L"不可用":L"Unavailable";
   if(state==State::failed)return language?L"重试":L"Retry";
   return tr(state==State::live?L"On":L"Off");
  case 1:return language?L"查看配置":L"Show setup";
  case 2:
   if(state==State::live)return language?L"已就绪":L"Live";
   if(state==State::disabled)return language?L"已关闭":L"Disabled";
   return language?L"不可用":L"Unavailable";
  case 3:return language?L"本机只读":L"Read-only";
  case 4:return language?L"仅本次运行":L"This session";
  case 5:return language?L"查看详情":L"Details";
 }
 return {};
}
void mcpSetting(HWND hwnd,int choice){
 using State=dk::app::McpSharing;
 auto* session=dk::panel::services().mcpSession();
 const auto state=mcpState();
 const auto* title=tr(L"MCP diagnostics");
 if(choice==0&&session&&state==State::live){session->disable();return;}
 // A modal dialog pumps window messages. No nested consent or settings changes.
 struct PromptGuard{PromptGuard(){busy=true;}~PromptGuard(){busy=false;}} guard;
 if(choice==0&&session&&state!=State::restricted){
  const auto* question=language?
   L"仅在本次运行期间开启 MCP 诊断共享？\n\n同一 Windows 登录会话中使用这份 Daste.exe 的客户端可读取监听、同步和进程指标。客户端可能将指标发给模型。不会共享剪贴板内容或历史记录。退出 Daste 后自动关闭。":
   L"Enable MCP diagnostics for this session only?\n\nLocal clients using this Daste.exe in your Windows login can read listener, sync and process metrics. Clients may send metrics to a model. Clipboard contents and history are excluded. Sharing ends when Daste exits.";
  const auto answer=prompt(hwnd,question,title,MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION);
  if(answer!=IDYES||!IsWindow(hwnd)||!settingsOpen||settingsPage!=mcpPage||
     !dk::panel::boundHost||session!=dk::panel::boundHost->mcpSession())return;
  session->enable(true);
  if(session->state()==State::failed)prompt(hwnd,language?
   L"本机诊断通道未能启动，未共享数据。请检查是否有其他 Daste 实例，再点击重试。":
   L"Local diagnostics could not start. Nothing is shared. Check for another Daste instance, then retry.",title,MB_OK|MB_ICONWARNING);
 }else if(choice==1){
  // Resolve the running image only on request. No clipboard read/write, file,
  // history entry, profile setting, automatic client registration or logging.
  std::wstring path(32768,L'\0');
  const auto n=GetModuleFileNameW(nullptr,path.data(),static_cast<DWORD>(path.size()));
  if(!n||n>=path.size()){
   prompt(hwnd,language?L"无法获取当前程序路径。":L"Cannot resolve the running executable.",title,MB_OK|MB_ICONWARNING);return;
  }
  path.resize(n);
  std::wstring guide=language?L"在可信的本机客户端中添加 stdio 服务。\n\n命令（完整路径）：\n":L"Add a stdio server in a trusted local client.\n\nCommand (full path):\n";
  guide+=path;
  guide+=language?L"\n\n唯一参数：--mcp-stdio\n验证工具：daste_status\n\n客户端不能开启共享。请在此页单独授权。":
   L"\n\nOnly argument: --mcp-stdio\nCheck with: daste_status\n\nThe client cannot enable sharing. Grant access separately on this page.";
  prompt(hwnd,guide.c_str(),title,MB_OK);
 }else if(choice==5){
  std::wstring details=language?
   L"仅共享本机状态、监听和同步概况、运行时间、内存及句柄数。不提供剪贴板内容、历史记录、日志或任何修改操作。\n\n仅支持同一登录会话、同一权限级别、同一路径的 Daste.exe。关闭共享后，已接入的客户端也无法再读取新指标。":
   L"Read-only: host, listener, sync, uptime, memory and handles. No clipboard contents, history, logs or changes.\n\nUse the same Daste.exe, login and privilege level. Turning sharing off stops new reads even for connected clients.";
  if(state==State::restricted)details+=language?L"\n\n当前运行模式不支持共享。请正常启动独立版。":L"\n\nUnavailable in this mode. Start a regular standalone session.";
  prompt(hwnd,details.c_str(),title,MB_OK);
 }
}
}
