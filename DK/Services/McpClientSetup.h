#pragma once
#include <cstddef>
#include <string>
#include <string_view>
namespace dk::app::mcp_setup {
// Config fragments only: never a shell command, registration request, config
// file write or persistent secret. Provider syntax is covered by fixture tests.
enum class Copy { address, token, command, argument, httpJson, httpToml, stdioJson, stdioToml, test };
inline bool sensitive(Copy kind)noexcept{
 return kind==Copy::token||kind==Copy::httpJson||kind==Copy::httpToml;
}
inline bool printable(std::wstring_view s)noexcept{
 for(std::size_t i=0;i<s.size();++i){
  const unsigned c=static_cast<unsigned>(s[i]);
  if(c<32||c==127||c>0x10ffff||(c>=0xdc00&&c<=0xdfff))return false;
  if(c>=0xd800&&c<=0xdbff){
   if(++i==s.size()||s[i]<0xdc00||s[i]>0xdfff)return false;
  }
 }
 return true;
}
inline bool localPath(std::wstring_view s)noexcept{
 if(!printable(s)||s.size()>32767||s.find(L'"')!=s.npos)return false;
 if(s.starts_with(L"\\\\?\\"))s.remove_prefix(4);
 return s.size()>3&&((s[0]>=L'A'&&s[0]<=L'Z')||(s[0]>=L'a'&&s[0]<=L'z'))&&s[1]==L':'&&s[2]==L'\\';
}
// The listener owns address / TLS validation. Refuse a secret in a URL, a
// cleartext remote endpoint, header injection or malformed scalar sequences.
inline bool endpoint(std::wstring_view url)noexcept{
 return !url.empty()&&url.size()<=1024&&printable(url)&&url.find_first_of(L" \\\"@?#")==url.npos&&
  (url.starts_with(L"http://127.0.0.1:")||url.starts_with(L"http://[::1]:")||url.starts_with(L"https://"));
}
inline std::wstring quoted(std::wstring_view value){
 std::wstring out=L"\"";
 for(auto c:value){if(c==L'\\'||c==L'"')out+=L'\\';out+=c;}
 out+=L'"';return out;
}
inline std::wstring format(Copy kind,std::wstring_view exe,std::wstring_view url,std::wstring_view token,bool zh){
 if(kind==Copy::test)return zh?
  L"请调用 Daste 的 daste_status，报告 bridge 的实际返回值。只有 live 表示本次调用成功；不要读取剪贴板或执行其他操作。":
  L"Call Daste's daste_status. Report the actual bridge value; only live is a successful check. Do not read any clipboard items or take other actions.";
 if(kind==Copy::argument)return L"--mcp-stdio";
 if(kind==Copy::command||kind==Copy::stdioJson||kind==Copy::stdioToml){
  if(!localPath(exe))return {};
  if(kind==Copy::command)return std::wstring(exe);
  if(kind==Copy::stdioToml)return L"[mcp_servers.daste]\r\ncommand = "+quoted(exe)+L"\r\nargs = [\"--mcp-stdio\"]\r\n";
  return L"{\r\n  \"mcpServers\": {\r\n    \"daste\": {\"type\": \"stdio\", \"command\": "+quoted(exe)+L", \"args\": [\"--mcp-stdio\"]}\r\n  }\r\n}";
 }
 if(!endpoint(url))return {};
 if(kind==Copy::address)return std::wstring(url);
 if(kind==Copy::httpJson||!sensitive(kind)||token.empty()||token.size()>1024||!printable(token)||token.find_first_of(L" \"\\")!=token.npos)return {};
 if(kind==Copy::token)return std::wstring(token);
 // No token-bearing temporaries from concatenation; caller clears the result.
 auto text=L"[mcp_servers.daste]\r\nurl = "+quoted(url)+L"\r\nhttp_headers = { Authorization = \"Bearer ";
 text.reserve(text.size()+token.size()+32);
 text.append(token);
 text+=L"\" }\r\n";
 return text;
}
}
