#pragma once
#include "../Core/ClipboardPayload.h"
#include <algorithm>
#include <iterator>
#include <optional>
#include <string>
namespace dk {
inline std::optional<std::string> richSeparator(std::u16string_view value){
 std::string out;
 for(std::size_t i=0;i<value.size();++i){
  auto c=static_cast<std::uint32_t>(value[i]);
  if(c>=0xd800&&c<=0xdbff){if(i+1==value.size())return {};auto low=static_cast<std::uint32_t>(value[++i]);if(low<0xdc00||low>0xdfff)return {};c=0x10000+((c-0xd800)<<10)+(low-0xdc00);}
  if(!c||(c>=0xdc00&&c<=0xdfff))return {};
  if(c<0x80)out.push_back(static_cast<char>(c));
  else if(c<0x800){out.push_back(static_cast<char>(0xc0|(c>>6)));out.push_back(static_cast<char>(0x80|(c&63)));}
  else if(c<0x10000){out.push_back(static_cast<char>(0xe0|(c>>12)));out.push_back(static_cast<char>(0x80|((c>>6)&63)));out.push_back(static_cast<char>(0x80|(c&63)));}
  else{out.push_back(static_cast<char>(0xf0|(c>>18)));out.push_back(static_cast<char>(0x80|((c>>12)&63)));out.push_back(static_cast<char>(0x80|((c>>6)&63)));out.push_back(static_cast<char>(0x80|(c&63)));}
 }
 return out;
}
inline std::optional<std::string_view> terminatedRich(const std::vector<std::uint8_t>& b){
 auto end=std::find(b.begin(),b.end(),0);if(b.empty()||end==b.end()||end==b.begin())return {};
 return std::string_view(reinterpret_cast<const char*>(b.data()),static_cast<std::size_t>(end-b.begin()));
}
inline std::optional<std::size_t> htmlOffset(std::string_view header,std::string_view key){
 auto at=header.find(key);if(at==header.npos||(at&&header[at-1]!='\n'))return {};
 at+=key.size();std::size_t n=0,count=0;
 while(at<header.size()&&header[at]>='0'&&header[at]<='9'){if(n>ClipboardPayload::maxBytes/10)return {};n=n*10+header[at++]-'0';++count;}
 if(!count||at>=header.size()||(header[at]!='\r'&&header[at]!='\n'))return {};
 return n;
}
inline std::optional<std::string_view> htmlFragment(const std::vector<std::uint8_t>& b){
 auto data=terminatedRich(b);if(!data||data->rfind("Version:",0)!=0)return {};
 auto header=data->substr(0,std::min<std::size_t>(data->size(),65536));
 auto start=htmlOffset(header,"StartFragment:"),end=htmlOffset(header,"EndFragment:");
 if(!start||!end||*start>=*end||*end>data->size())return {};
 return data->substr(*start,*end-*start);
}
inline std::optional<std::vector<std::uint8_t>> composeHtml(const std::vector<std::vector<std::uint8_t>>& inputs,std::u16string_view separator){
 auto utf=richSeparator(separator);if(!utf||inputs.empty())return {};
 std::string sep;for(std::size_t i=0;i<utf->size();++i){char c=(*utf)[i];if(c=='\r'&&i+1<utf->size()&&(*utf)[i+1]=='\n'){sep+="<br>";++i;}else if(c=='\n')sep+="<br>";else if(c=='&')sep+="&amp;";else if(c=='<')sep+="&lt;";else if(c=='>')sep+="&gt;";else sep+=c;}
 std::string body;
 for(const auto& item:inputs){auto frag=htmlFragment(item);if(!frag)return {};if(body.size()+sep.size()+frag->size()>ClipboardPayload::maxBytes-1024)return {};if(!body.empty())body+=sep;body+=*frag;}
 std::string header="Version:1.0\r\nStartHTML:0000000000\r\nEndHTML:0000000000\r\nStartFragment:0000000000\r\nEndFragment:0000000000\r\n";
 std::string prefix="<html><body>\r\n<!--StartFragment-->",suffix="<!--EndFragment-->\r\n</body></html>";
 auto put=[&](std::string_view key,std::size_t n){auto digits=std::to_string(n);header.replace(header.find(key)+key.size(),10,std::string(10-digits.size(),'0')+digits);};
 auto start=header.size()+prefix.size(),end=start+body.size();
 put("StartHTML:",header.size());put("StartFragment:",start);put("EndFragment:",end);put("EndHTML:",end+suffix.size());
 auto result=header+prefix+body+suffix;std::vector<std::uint8_t> bytes(result.begin(),result.end());bytes.push_back(0);return bytes;
}
// Conservative RTF subset: same ANSI header, no resource-table remapping.
// Each source body stays in a separate group; reject unknown resources rather
// than silently corrupt fonts, colours, list IDs, embedded objects or binary data.
inline std::optional<std::string_view> simpleRtfBody(const std::vector<std::uint8_t>& bytes){
 auto data=terminatedRich(bytes);constexpr std::string_view head="{\\rtf1\\ansi ";
 if(!data||data->rfind(head,0)!=0||data->back()!='}')return {};
 auto body=data->substr(head.size(),data->size()-head.size()-1);
 int depth=0;
 for(std::size_t i=0;i<body.size();++i){
  const char c=body[i];
  if(c=='{'){if(++depth>128)return {};}
  else if(c=='}'){if(--depth<0)return {};}
  else if(c=='\\'){
   if(++i==body.size())return {};
   if(body[i]=='\\'||body[i]=='{'||body[i]=='}'||body[i]=='~'||body[i]=='-'||body[i]=='_')continue;
   if(body[i]=='\''){if(i+2>=body.size())return {};auto hex=[](char h){return (h>='0'&&h<='9')||(h>='a'&&h<='f')||(h>='A'&&h<='F');};if(!hex(body[i+1])||!hex(body[i+2]))return {};i+=2;continue;}
   auto first=i;while(i<body.size()&&((body[i]>='a'&&body[i]<='z')||(body[i]>='A'&&body[i]<='Z')))++i;
   auto word=body.substr(first,i-first);
   constexpr std::string_view allowed[]={"b","i","ul","ulnone","strike","plain","par","line","tab","fs","super","sub","nosupersub","u","uc","pard","ql","qr","qc","qj"};
   if(std::find(std::begin(allowed),std::end(allowed),word)==std::end(allowed))return {};
   if(i<body.size()&&body[i]=='-')++i;while(i<body.size()&&body[i]>='0'&&body[i]<='9')++i;
   if(i==body.size()||body[i]!=' ')--i;
  }
 }
 if(depth)return {};return body;
}
inline std::optional<std::vector<std::uint8_t>> composeSimpleRtf(const std::vector<std::vector<std::uint8_t>>& inputs,std::u16string_view separator){
 if(inputs.empty())return {};std::string sep;
 for(std::size_t i=0;i<separator.size();++i){auto c=separator[i];if(c=='\r'&&i+1<separator.size()&&separator[i+1]=='\n'){sep+="\\par ";++i;}else if(c=='\n')sep+="\\par ";else if(c=='\\'||c=='{'||c=='}'){sep+='\\';sep+=static_cast<char>(c);}else if(c>=32&&c<127)sep+=static_cast<char>(c);else sep+="\\u"+std::to_string(static_cast<std::int16_t>(c))+"?";}
 std::string result="{\\rtf1\\ansi ";bool first=true;
 for(const auto& item:inputs){auto body=simpleRtfBody(item);if(!body||result.size()+sep.size()+body->size()+4>ClipboardPayload::maxBytes)return {};if(!first)result+=sep;first=false;result+='{';result+=*body;result+='}';}
 result+='}';std::vector<std::uint8_t> bytes(result.begin(),result.end());bytes.push_back(0);return bytes;
}
}
