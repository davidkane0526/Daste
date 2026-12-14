// Part of EmbeddedHistory.h. No network work, persistent credential or client
// registration lives here; the host owns the single, session-scoped service.
#pragma once
#include "../../Adapters/Win32McpSetupClipboard.h"
#include "../../UI/Renderer/McpSetupDialog.h"

namespace dk_native {
dk::app::McpHttpOptions mcpDraft;
dk::win32::McpSetupClipboard mcpClipboard;
dk::app::IMcpSession* currentMcp()noexcept{
 return dk::panel::boundHost?dk::panel::boundHost->mcpSession():nullptr;
}
dk::app::McpHttpStatus mcpHttpStatus(){
 auto* session=currentMcp();
 auto* control=session?session->http():nullptr;
 return control?control->status():dk::app::McpHttpStatus{};
}
bool mcpHttpActive(){return mcpHttpStatus().state==dk::app::HttpState::running;}
bool mcpSettingsOwner(HWND h,dk::app::IMcpSession* session){
 return IsWindow(h)&&h==panel&&settingsOpen&&settingsPage==mcpPage&&session==currentMcp();
}
std::wstring mcpSettingValue(int i){
 using namespace dk::app;
 auto* session=currentMcp();const auto state=mcpState();
 const auto http=mcpHttpStatus();
 const bool running=http.state==HttpState::running;
 const auto& options=running?http.options:mcpDraft;
 const bool restricted=state==McpSharing::restricted;
 const bool enabled=state==McpSharing::live;
 switch(i){
  case 0:
   if(restricted||!session||!session->http())return language?L"不可用":L"Unavailable";
   if(running)return language?L"同时停止两项":L"Stop both";
   return language?L"启动":L"Start";
  case 1:return language?L"查看 / 复制":L"View / copy";
  case 2:
   if(options.scope==HttpScope::lan)return language?L"局域网 HTTPS":L"LAN HTTPS";
   if(options.scope==HttpScope::tailscale)return L"Tailscale HTTPS";
   return L"127.0.0.1";
  case 3:return std::to_wstring(options.port);
  case 4:return running?(language?L"•••• · 更换":L"•••• · Rotate"):(language?L"启动时生成":L"Auto on start");
  case 5:
   if(!enabled)return tr(L"Off");
   if(running)return L"HTTP "+std::to_wstring(http.activeClients)+(session->recentClient()?
    (language?L" · 已响应":L" · Replied"):(language?L" · 待测试":L" · Test"));
   return session->recentClient()?(language?L"已响应":L"Replied"):(language?L"待测试":L"Test");
  case 6:
   if(restricted)return language?L"不可用":L"Unavailable";
   if(running)return language?L"随 HTTP 开启":L"With HTTP";
   return enabled?tr(L"On"):(language?L"单独启动":L"Start alone");
  case 7:
   if(session&&session->selectionRequest())return language?L"拒绝请求":L"Deny request";
   return language?L"如何授权":L"How it works";
 }
 return {};
}
std::wstring mcpLiveLabel(){
 auto* session=currentMcp();
 if(!session||session->state()!=dk::app::McpSharing::live)
  return language?L"未启动。返回设置，先开启服务。":L"Off. Go back and start the service.";
 const auto http=mcpHttpStatus();
 auto value=http.state==dk::app::HttpState::running?
  (language?L"HTTP 会话/在途：":L"HTTP sessions/in flight: ")+std::to_wstring(http.activeClients):
  std::wstring(language?L"仅本机 STDIO 已就绪":L"Local STDIO only: ready");
 value+=session->recentClient()?(language?L"\r\n近 30 秒内有工具响应（任一方式）":L"\r\nTool reply in last 30s (either transport)"):
  (language?L"\r\n近 30 秒内尚无工具响应":L"\r\nNo tool reply in the last 30s");
 return value;
}
void mcpShowSetup(HWND hwnd,dk::app::IMcpSession* session){
 using namespace dk::app;
 using Copy=mcp_setup::Copy;
 using Result=dk::McpSetupDialog::Result;
 const auto http=mcpHttpStatus();
 dk::McpSetupDialog d;
 d.zh=language!=0;d.dark=darkAppearance;d.high=highContrast;d.theme=palette;
 d.http=http.state==HttpState::running||mcpState()!=McpSharing::live;
 if(http.state==HttpState::running)d.url=wide(http.endpoint);
 d.exe.resize(32768);
 const auto n=GetModuleFileNameW(nullptr,d.exe.data(),static_cast<DWORD>(d.exe.size()));
 if(n&&n<d.exe.size())d.exe.resize(n);else d.exe.clear();
 if(!mcp_setup::localPath(d.exe))d.exe.clear();
 d.sample=[&]{
  if(session&&mcpSettingsOwner(hwnd,session))session->refresh();
  return mcpLiveLabel();
 };
 d.copy=[&](HWND dialog,Copy item){
  if(!mcpSettingsOwner(hwnd,session))return Result::failed;
  const bool secret=mcp_setup::sensitive(item);
  if(secret){
   if(prompt(dialog,language?
      L"复制当前访问 Token 到系统剪贴板？\n\n其他程序可能读取它。仅粘贴到可信客户端的私密设置，不要发到聊天或共享文件。若内容未变，Daste 将在 60 秒后尝试清除。":
      L"Copy the access token to the system clipboard?\n\nOther apps may read it. Paste only into private client settings, never a chat or shared file. Daste will try to clear it after 60 seconds if unchanged.",
      language?L"私密 MCP 配置":L"Private MCP configuration",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES)
    return Result::cancelled;
  }
  if(!mcpSettingsOwner(hwnd,session)||!IsWindow(dialog))return Result::failed;
  if(secret||item==Copy::address){
   const auto live=mcpHttpStatus();
   if(!session||!session->http()||mcpState()!=McpSharing::live||
      live.state!=HttpState::running||d.url!=wide(live.endpoint)||!mcp_setup::endpoint(d.url))return Result::failed;
  }
  struct Scratch{
   std::string bytes;
   std::wstring token,text;
   ~Scratch(){
    if(!bytes.empty())SecureZeroMemory(bytes.data(),bytes.size());
    if(!token.empty())SecureZeroMemory(token.data(),token.size()*sizeof(wchar_t));
    if(!text.empty())SecureZeroMemory(text.data(),text.size()*sizeof(wchar_t));
   }
  } tmp;
  if(item==Copy::httpJson){
   tmp.bytes=session->http()->configuration(true);tmp.text=wide(tmp.bytes);
  }else{
   if(secret){tmp.bytes=session->http()->credential(true);tmp.token=wide(tmp.bytes);}
   tmp.text=mcp_setup::format(item,d.exe,d.url,tmp.token,d.zh);
  }
  return mcpClipboard.copy(hwnd,tmp.text,secret)?Result::copied:Result::failed;
 };
 if(!d.run(hwnd)&&mcpSettingsOwner(hwnd,session))
  prompt(hwnd,language?L"无法打开连接设置。":L"Unable to open client setup.",L"Daste",MB_OK|MB_ICONWARNING);
}
void mcpChooseScope(HWND hwnd,dk::app::IMcpSession* session){
 using namespace dk::app;
 HMENU menu=CreatePopupMenu();if(!menu)return;
 const auto labels={language?L"本机（默认）127.0.0.1":L"Local only (default) 127.0.0.1",
  language?L"局域网 · 已配置的 HTTPS 代理…":L"LAN · existing HTTPS proxy...",
  language?L"Tailscale · 已配置的 HTTPS 代理…":L"Tailscale · existing HTTPS proxy..."};
 int i=0;
 for(auto label:labels){
  AppendMenuW(menu,MF_STRING|(i==static_cast<int>(mcpDraft.scope)?MF_CHECKED:0),7260+i,label);++i;
 }
 RECT r{};GetWindowRect(hwnd,&r);
 const auto selected=styledMenu(hwnd,menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,r.left+24,r.top+120,0,hwnd,nullptr);
 DestroyMenu(menu);
 if(selected<7260||selected>7262||!mcpSettingsOwner(hwnd,session)||mcpHttpActive())return;
 const auto scope=static_cast<HttpScope>(selected-7260);
 if(scope==HttpScope::loopback){mcpDraft.scope=scope;mcpDraft.authority.clear();return;}
 const bool tailscale=scope==HttpScope::tailscale;
 const auto* label=language?L"HTTPS 主机名[:端口]":L"HTTPS host[:port]";
 dk::NameDialog d{tailscale?L"Tailscale HTTPS":L"LAN HTTPS",label,tailscale?
  (language?L"需先配置代理，如 pc.tailnet.ts.net，不填路径。":L"Existing proxy, e.g. pc.tailnet.ts.net. No path."):
  (language?L"需先配置代理，如 pc.local:443，不填路径。":L"Existing proxy, e.g. pc.local:443. No path."),
  tr(L"Apply"),tr(L"Cancel"),scope==mcpDraft.scope?wide(mcpDraft.authority):std::wstring{},
  palette,darkAppearance,highContrast,dk::popupMaterialMode(materialPreference,materialMode)};
 d.maxLength=259;
 if(!d.run(hwnd)||!mcpSettingsOwner(hwnd,session)||mcpHttpActive())return;
 if(d.value.empty()||d.value.size()>=259||!std::all_of(d.value.begin(),d.value.end(),[](auto c){
   return (c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z')||(c>=L'0'&&c<=L'9')||c==L'-'||c==L'.'||c==L':';
  })){
  prompt(hwnd,language?L"请只填主机名和可选端口，不要输入协议、路径或 Token。":L"Enter only a host and optional port. No scheme, path or token.",label,MB_OK|MB_ICONWARNING);return;
 }
 mcpDraft.authority=utf8(d.value);mcpDraft.scope=scope;
}
void mcpSetting(HWND hwnd,int choice){
 using namespace dk::app;
 auto* session=currentMcp();
 auto* http=session?session->http():nullptr;
 const auto state=mcpState();
 const bool running=mcpHttpActive(),enabled=state==McpSharing::live;
 const auto* title=tr(L"AI connection (MCP)");
 if((choice==0&&running)||(choice==6&&enabled&&!running)){
  session->disable();mcpClipboard.clear(hwnd);return;
 }
 // Modal dialogs pump the message loop. Do not allow nested setup or a
 // deferred click to grant privileges to a different host after a restart.
 struct PromptGuard{PromptGuard(){busy=true;}~PromptGuard(){busy=false;}} guard;
 if(choice==1){mcpShowSetup(hwnd,session);return;}
 if(choice==5){
  auto details=mcpLiveLabel();
  if(running){
   const auto live=mcpHttpStatus();
   details+=L"\n\n127.0.0.1:"+std::to_wstring(live.options.port)+L"/mcp\n"+wide(live.endpoint);
   details+=language?L"\nHTTP 会话数含握手和在途请求，不等于用户数。":L"\nHTTP sessions include handshakes and in-flight calls, not unique people.";
   if(live.options.scope!=HttpScope::loopback)details+=language?L"\n未验证外部 HTTPS 代理是否可达。":L"\nExternal HTTPS proxy reachability is not verified.";
  }
  details+=language?L"\n\n就绪不代表已连接。让客户端调用 daste_status，检查 bridge = live。多个客户端可共用本次服务。":
   L"\n\nReady does not mean connected. Ask the client to call daste_status and verify bridge = live. Multiple clients can use this session.";
  prompt(hwnd,details.c_str(),title,MB_OK);return;
 }
 if(choice==7){
  if(session)if(const auto ticket=session->selectionRequest()){session->cancelSelection(ticket);return;}
  prompt(hwnd,language?
   L"先调用 daste_status，再调用 daste_read_selected_text 或 daste_read_selected_image。最多 20 秒内，右键一条本机纯文本或图片卡片，明确确认这一次分享。\n\n仅限短纯文本（最多 1024 字节）或一张图片/已有截图的 SDR 预览（最长边 256 像素）。不取原图、不截屏、不开历史列表。":
   L"Call daste_status, then daste_read_selected_text or daste_read_selected_image. Within 20 seconds, right-click one local card and confirm this request.\n\nShort plain text (1024 UTF-8 bytes) or a 256 px SDR preview of an image or saved screenshot. No original, screen capture or history list.",title,MB_OK);return;
 }
 if(!session||state==McpSharing::restricted)return;
 if(choice==6&&!running){
  const auto* question=language?
   L"仅在本次运行期间开启 MCP 诊断共享？\n\n同一 Windows 登录会话中的本机客户端可读取运行指标并发给模型。分享内容须另行确认。不启动 HTTP，退出后自动关闭。":
   L"Enable MCP diagnostics for this session only?\n\nLocal clients using this Daste.exe in your Windows login can read metrics and send them to a model. Each item needs separate approval. HTTP stays off. Access ends at exit.";
  if(prompt(hwnd,question,tr(L"MCP diagnostics"),MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES||
     !mcpSettingsOwner(hwnd,session))return;
  session->enable(true);
  if(session->state()!=McpSharing::live)prompt(hwnd,language?L"本机通道未能启动。请检查是否有其他 Daste 实例。":
   L"Could not start the local bridge. Check for another Daste instance.",title,MB_OK|MB_ICONWARNING);
  return;
 }
 if(!http)return;
 if(choice==4&&running){
  if(prompt(hwnd,language?L"更换访问 Token？现有 HTTP 会话将断开。需重新复制配置，原 Token 将失效。":
   L"Rotate the access token? This disconnects HTTP sessions and revokes the old token. Copy a new configuration.",
   title,MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES||!mcpSettingsOwner(hwnd,session)||!mcpHttpActive())return;
  if(http->rotate(true))mcpClipboard.clear(hwnd);
  else prompt(hwnd,language?L"未能更换 Token，请停止服务并重启。":L"Rotation failed. Stop and restart the service.",title,MB_OK|MB_ICONWARNING);
  return;
 }
 if(running){
  if(choice==2||choice==3)prompt(hwnd,language?L"请先停止 HTTP 服务，再修改地址或端口。":L"Stop HTTP before changing its address or port.",title,MB_OK);
  return;
 }
 if(choice==2){mcpChooseScope(hwnd,session);return;}
 if(choice==3){
  dk::NameDialog d{title,tr(L"Local port"),language?L"请输入 1024 至 65535 之间的整数。":L"Enter an integer from 1024 to 65535.",
   tr(L"Apply"),tr(L"Cancel"),std::to_wstring(mcpDraft.port),palette,darkAppearance,highContrast,
   dk::popupMaterialMode(materialPreference,materialMode)};
  d.maxLength=6;
  if(!d.run(hwnd)||!mcpSettingsOwner(hwnd,session)||mcpHttpActive())return;
  unsigned port=0;
  if(d.value.size()<=5)for(auto c:d.value){if(c<L'0'||c>L'9'){port=0;break;}port=port*10+unsigned(c-L'0');}
  if(port<1024||port>65535){prompt(hwnd,language?L"无效端口，原设置未变。":L"Invalid port. No change.",title,MB_OK|MB_ICONWARNING);return;}
  mcpDraft.port=port;return;
 }
 if(choice==4){
  prompt(hwnd,language?L"启动 HTTP 时自动生成本次 Token。可在「客户端配置」复制，或点击这里更换。停止服务时立即失效。":
   L"Starting HTTP generates a session token. Copy it in Client setup or rotate it here. Stopping the service revokes it.",title,MB_OK);return;
 }
 if(choice!=0)return;
 const auto options=mcpDraft;
 const bool remote=options.scope!=HttpScope::loopback;
 std::wstring question=language?L"仅本次运行启动 Streamable HTTP 和本机 STDIO？\n\n监听：":L"Start Streamable HTTP and local STDIO for this session?\n\nListen: ";
 question+=L"127.0.0.1:"+std::to_wstring(options.port)+L"/mcp";
 if(remote){
  question+=language?L"\n允许远程 HTTPS 代理：":L"\nAllow remote HTTPS proxy: ";
  question+=L"https://"+wide(options.authority)+L"/mcp";
  question+=language?L"\n只在已配置可信本机代理并限制其访问时继续。Daste 不安装或验证代理。":
   L"\nContinue only with a trusted, access-controlled proxy on this PC. Daste does not install or verify it.";
 }
 question+=language?
  L"\n\n持有 Token 的 HTTP 客户端和本机 STDIO 可读取运行指标并发给模型。分享单条文本或图片预览须逐次确认。停止或退出即撤销。":
  L"\n\nToken holders and local STDIO clients can read metrics and send them to a model. Each text or preview needs separate consent. Stop or exit to revoke.";
 if(prompt(hwnd,question.c_str(),title,MB_YESNO|MB_DEFBUTTON2|(remote?MB_ICONWARNING:MB_ICONQUESTION))!=IDYES||
    !mcpSettingsOwner(hwnd,session)||session->http()!=http||mcpHttpActive())return;
 if(!enabled)session->enable(true);
 if(session->state()==McpSharing::live&&http->start(options,true))return;
 const auto failure=http->status().state;
 if(!enabled)session->disable();
 prompt(hwnd,failure==HttpState::invalid?
  (language?L"HTTPS 地址或端口无效，请检查主机名和端口。":L"Invalid HTTPS authority or port. Check the hostname and port."):
  (language?L"启动失败。请检查端口是否被占用，或是否有其他 Daste 实例。":L"Could not start. Check the port and other Daste instances."),
  title,MB_OK|MB_ICONWARNING);
}
}
