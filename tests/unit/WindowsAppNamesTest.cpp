// Application names come from Windows' own lists (Start menu shortcuts,
// installed programs), never from per-application rules. Builds an index over
// a private folder and registry key so the result does not depend on what the
// test machine has installed.
#include "../../DK/UI/Renderer/WindowsAppNames.h"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using namespace dk::appnames;
namespace fs=std::filesystem;

namespace {
void touch(const fs::path& p){fs::create_directories(p.parent_path());std::ofstream(p,std::ios::binary)<<"MZ";assert(fs::exists(p));}
void shortcut(const fs::path& link,const fs::path& target,const wchar_t* args=L""){
 fs::create_directories(link.parent_path());
 IShellLinkW* shell=nullptr;assert(SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&shell))));
 assert(SUCCEEDED(shell->SetPath(target.c_str())));assert(SUCCEEDED(shell->SetArguments(args)));
 IPersistFile* file=nullptr;assert(SUCCEEDED(shell->QueryInterface(IID_PPV_ARGS(&file))));
 assert(SUCCEEDED(file->Save(link.c_str(),TRUE)));file->Release();shell->Release();
}
void setText(HKEY key,const wchar_t* name,const std::wstring& value){
 assert(RegSetValueExW(key,name,0,REG_SZ,reinterpret_cast<const BYTE*>(value.c_str()),static_cast<DWORD>((value.size()+1)*sizeof(wchar_t)))==ERROR_SUCCESS);
}
void installed(const std::wstring& base,const wchar_t* id,const std::wstring& display,const std::wstring& icon,const std::wstring& location,DWORD system=0){
 HKEY key=nullptr;assert(RegCreateKeyExW(HKEY_CURRENT_USER,(base+L"\\"+id).c_str(),0,nullptr,0,KEY_WRITE,nullptr,&key,nullptr)==ERROR_SUCCESS);
 setText(key,L"DisplayName",display);
 if(!icon.empty())setText(key,L"DisplayIcon",icon);
 if(!location.empty())setText(key,L"InstallLocation",location);
 if(system)assert(RegSetValueExW(key,L"SystemComponent",0,REG_DWORD,reinterpret_cast<const BYTE*>(&system),sizeof(system))==ERROR_SUCCESS);
 RegCloseKey(key);
}
}

int main(){
 assert(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)));
 assert(withoutVersion(L"Snipaste 2.10.3")==L"Snipaste");
 assert(withoutVersion(L"7-Zip 23.01 (x64)")==L"7-Zip");
 assert(withoutVersion(L"WPS Office (11.1.0.1234)")==L"WPS Office");
 assert(withoutVersion(L"Foo v1.2")==L"Foo");
 assert(withoutVersion(L"Microsoft Office 2019")==L"Microsoft Office 2019");
 assert(withoutVersion(L"万兴PDF")==L"万兴PDF");
 assert(detail::processStart(L"--processStart \"Slackish.exe\"")==L"slackish.exe");
 assert(detail::processStart(L"--processStart ..\\evil.exe").empty());

 wchar_t temp[MAX_PATH]{};assert(GetTempPathW(MAX_PATH,temp));
 wchar_t longTemp[MAX_PATH]{};if(!GetLongPathNameW(temp,longTemp,MAX_PATH))wcscpy_s(longTemp,temp);
 const fs::path root=fs::path(longTemp)/(L"daste-appnames-"+std::to_wstring(GetCurrentProcessId()));
 fs::remove_all(root);
 const auto apps=root/L"apps",menu=root/L"menu",desk=root/L"desk",win=root/L"win",shared=root/L"shared";
 const std::wstring regBase=L"Software\\DasteAppNamesTest"+std::to_wstring(GetCurrentProcessId());
 const std::wstring regKey=regBase+L"\\Uninstall";

 // A program whose file is named in English but shown in Chinese.
 const auto weixin=apps/L"Tencent"/L"Weixin"/L"Weixin.exe";touch(weixin);
 const auto helper=apps/L"Tencent"/L"Weixin"/L"x64"/L"WeChatAppEx.exe";touch(helper);
 shortcut(menu/L"微信"/L"微信.lnk",weixin);
 installed(regKey,L"Weixin",L"Weixin",L"\""+weixin.wstring()+L"\",0",{}); // the Start menu name wins
 // The plain shortcut names the program; one with arguments is a mode of it.
 const auto tool=apps/L"Tool"/L"tool.exe";touch(tool);
 shortcut(menu/L"工具箱.lnk",tool);shortcut(menu/L"工具箱 设置.lnk",tool,L"--settings");
 // One executable behind several different tools has no single name.
 const auto mmc=apps/L"Console"/L"mmc.exe";touch(mmc);
 shortcut(menu/L"服务.lnk",mmc,L"services.msc");shortcut(menu/L"计算机管理.lnk",mmc,L"compmgmt.msc");
 // The same file name in two programs is not guessed from the name alone.
 const auto alpha=apps/L"A"/L"launcher.exe",beta=apps/L"B"/L"launcher.exe";touch(alpha);touch(beta);
 shortcut(menu/L"Alpha.lnk",alpha);shortcut(desk/L"Beta.lnk",beta);
 // Squirrel-style launcher.
 const auto update=apps/L"Slackish"/L"Update.exe";touch(update);touch(apps/L"Slackish"/L"app-1.0"/L"slackish.exe");
 shortcut(menu/L"Slackish 聊天.lnk",update,L"--processStart \"slackish.exe\"");
 // Installed-programs list only.
 const auto snipaste=apps/L"Snipaste"/L"Snipaste.exe";touch(snipaste);
 installed(regKey,L"Snipaste",L"Snipaste 2.10.3",L"\""+snipaste.wstring()+L"\",0",{});
 const auto zipDir=apps/L"7-Zip";touch(zipDir/L"7zFM.exe");
 installed(regKey,L"7-Zip",L"7-Zip 23.01 (x64)",{},zipDir.wstring()+L"\\");
 const auto hidden=apps/L"Hidden"/L"hidden.exe";touch(hidden);
 installed(regKey,L"Hidden",L"Hidden Runtime",L"\""+hidden.wstring()+L"\"",{},1);
 // Shared folders and the Windows folder never name every file inside them.
 const auto one=shared/L"one.exe";touch(one);shortcut(menu/L"One.lnk",one);
 const auto explorer=win/L"explorer.exe";touch(explorer);shortcut(menu/L"Origin 2024 示例数据.lnk",explorer,L"D:\\Examples");
 shortcut(menu/L"文件资源管理器.lnk",explorer);

 Roots roots;
 roots.shortcuts={{menu.wstring(),0},{desk.wstring(),1}};
 roots.uninstall={{HKEY_CURRENT_USER,regKey,0}};
 roots.genericDirs={shared.wstring()};
 roots.windowsDir=win.wstring();
 const auto index=buildIndex(roots);

 assert(nameForProcess(index,weixin.wstring())==L"微信");
 assert(nameForProcess(index,L"\""+weixin.wstring()+L"\"")==L"微信");
 assert(nameForFile(index,L"Weixin.exe")==L"微信"&&nameForFile(index,L"WEIXIN.EXE")==L"微信");
 assert(nameForProcess(index,helper.wstring())==L"微信");
 assert(nameForProcess(index,tool.wstring())==L"工具箱"&&nameForFile(index,L"tool.exe")==L"工具箱");
 assert(nameForProcess(index,mmc.wstring()).empty()&&nameForFile(index,L"mmc.exe").empty());
 assert(nameForProcess(index,alpha.wstring())==L"Alpha"&&nameForProcess(index,beta.wstring())==L"Beta");
 assert(nameForFile(index,L"launcher.exe").empty());
 assert(nameForFile(index,L"slackish.exe")==L"Slackish 聊天");
 assert(nameForProcess(index,(apps/L"Slackish"/L"app-1.0"/L"slackish.exe").wstring())==L"Slackish 聊天");
 assert(nameForProcess(index,snipaste.wstring())==L"Snipaste"&&nameForFile(index,L"snipaste.exe")==L"Snipaste");
 assert(nameForProcess(index,(zipDir/L"7zFM.exe").wstring())==L"7-Zip");
 assert(nameForFile(index,L"hidden.exe").empty()&&nameForProcess(index,hidden.wstring()).empty());
 assert(nameForProcess(index,one.wstring())==L"One");
 assert(nameForProcess(index,(shared/L"other.exe").wstring()).empty());
 assert(nameForProcess(index,explorer.wstring())==dk::explorerDisplayName());
 assert(nameForFile(index,L"explorer.exe")==dk::explorerDisplayName());
 assert(nameForProcess(index,(apps/L"Unrelated"/L"weixin.exe").wstring()).empty());
 assert(nameForProcess(index,(win/L"notepad.exe").wstring()).empty());
 assert(nameForFile(index,L"..\\weixin.exe").empty()&&nameForFile(index,L"").empty());
 assert(nameForProcess(index,L"relative\\weixin.exe").empty());

 // The real catalog builds in the background and never blocks a lookup.
 auto first=Catalog::get().current();
 // Lookups run on the capture thread: copies made during a wait would be lost.
 const auto asked=std::chrono::steady_clock::now();
 Catalog::get().current();Catalog::get().current(true);
 assert(std::chrono::steady_clock::now()-asked<std::chrono::milliseconds(100));
 auto built=Catalog::get().current();
 for(int i=0;i<1200&&!built;++i){Sleep(50);built=Catalog::get().current();}
 assert(built);(void)first;

 assert(RegDeleteTreeW(HKEY_CURRENT_USER,regBase.c_str())==ERROR_SUCCESS);
 std::error_code ec;fs::remove_all(root,ec);
 CoUninitialize();
 std::puts("windows_app_names ok");
 return 0;
}
