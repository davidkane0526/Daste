#include "../../DK/Services/McpClientSetup.h"
#include <cassert>
#include "../../DK/Services/McpDisplayedPreview.h"
#include <string>
using namespace dk::app::mcp_setup;
static void checkPreview(){
 using Bytes=std::vector<std::uint8_t>;
 DisplayedPreview a,b;
 auto bytes=[&]{return Bytes(a.bytes().begin(),a.bytes().end());};
 // Hidden color and invalid premultiplied color under zero alpha must
 // both disappear, including during downsampling.
 assert(a.set(2,1,Bytes{0,0,255,255,199,3,11,0},false));
 assert(a.width()==2&&a.height()==1&&bytes()==(Bytes{0,0,255,255,255,255,255,255}));
 assert(b.set(2,1,Bytes{0,0,255,255,99,201,0,0},true)&&a.sameAs(b));
 assert(a.set(1,1,Bytes{10,20,30,128},false));
 assert(bytes()==(Bytes{132,137,142,255}));
 assert(b.set(1,1,Bytes{5,10,15,128},true)&&a.sameAs(b));
 assert(b.set(1,1,Bytes{20,10,15,128},true)&&!a.sameAs(b));
 Bytes pixels(512*512*4,0);
 for(unsigned i=0;i<pixels.size();i+=4){
  pixels[i]=111;pixels[i+1]=i%211;pixels[i+2]=59;pixels[i+3]=0;
 }
 assert(a.set(512,512,pixels,false)&&a.width()==256&&a.height()==256);
 assert(a.bytes().size()==256*256*4);
 for(auto v:a.bytes())assert(v==255);
 assert(a.set(512,1,Bytes(512*4,255),true)&&a.height()==1&&a.width()==256);
 assert(a.set(1,512,Bytes(512*4,255),true)&&a.height()==256&&a.width()==1);
 assert(!a.set(0,1,{},false)&&a.bytes().empty());
 assert(!a.set(1,513,Bytes(513*4,0),false));
 assert(!a.set(513,1,Bytes(513*4,0),false));
 assert(!a.set(1,1,Bytes{0,0,255},false)&&a.width()==0&&a.height()==0);
}
int main(){
 checkPreview();
 constexpr auto exe=LR"(C:\中文 & a#b\Daste.exe)";
 constexpr auto url=L"http://127.0.0.1:38473/mcp";
 const auto token=std::wstring(64,L'a');
 const auto value=[&](Copy c){return format(c,exe,url,token,false);};
 assert(value(Copy::command)==exe&&value(Copy::argument)==L"--mcp-stdio");
 assert(value(Copy::address)==url&&value(Copy::token)==token);
 assert(value(Copy::test).find(L"daste_status")!=std::wstring::npos);
 assert(format(Copy::test,{},{},{},true).find(L"daste_status")!=std::wstring::npos);
 assert(value(Copy::stdioJson)==L"{\r\n  \"mcpServers\": {\r\n    \"daste\": {\"type\": \"stdio\", \"command\": \"C:\\\\中文 & a#b\\\\Daste.exe\", \"args\": [\"--mcp-stdio\"]}\r\n  }\r\n}");
 assert(value(Copy::stdioToml)==L"[mcp_servers.daste]\r\ncommand = \"C:\\\\中文 & a#b\\\\Daste.exe\"\r\nargs = [\"--mcp-stdio\"]\r\n");
 assert(value(Copy::httpToml)==L"[mcp_servers.daste]\r\nurl = \"http://127.0.0.1:38473/mcp\"\r\nhttp_headers = { Authorization = \"Bearer "+token+L"\" }\r\n");
 assert(value(Copy::httpJson).empty()); // supplied only by confirmed live HTTP control
 assert(localPath(LR"(\\?\C:\a\Daste.exe)"));
 for(auto path:{L"",L"relative.exe",LR"(\\host\share\Daste.exe)",L"C:\\evil\nbad",L"C:\\bad\"file"}){
  assert(!localPath(path));assert(format(Copy::stdioJson,path,url,token,false).empty());
 }
 for(auto endpoint:{L"http://192.168.3.7:1234/mcp",L"https://pc.local/mcp?t=x",L"https://t@pc.local/mcp",L"https://bad host/mcp",L"https://bad\nhost/mcp"}){
  assert(format(Copy::httpToml,exe,endpoint,token,false).empty());
 }
 assert(format(Copy::address,exe,L"https://pc.local/mcp",{},false)==L"https://pc.local/mcp");
 for(auto unsafe:{L"",L"bad\nheader",L"bad\"value",L"bad\\value",L"bad space"})
  assert(format(Copy::httpToml,exe,url,unsafe,false).empty());
 for(auto kind:{Copy::httpJson,Copy::httpToml,Copy::token})assert(sensitive(kind));
 for(auto kind:{Copy::command,Copy::argument,Copy::address,Copy::stdioJson,Copy::stdioToml,Copy::test}){
  assert(!sensitive(kind)&&value(kind).find(token)==std::wstring::npos);
 }
}
