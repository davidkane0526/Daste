#pragma once
#include "RichPayloadValidation.h"
#include "../UI/Renderer/SafeTextRtf.h"
namespace dk::sync {
inline bool passiveClipboardHtml(const wire::Bytes& bytes){
 using namespace rich_validation;
 if(!html(bytes)||bytes.size()>65536)return false;
 std::string_view s(reinterpret_cast<const char*>(bytes.data()),bytes.size());
 if(s.back()=='\0')s.remove_suffix(1);
 // Accept only the four required offsets and version, no SourceURL or
 // other metadata. The entire HTML document (not just the fragment) is checked.
 auto pos=s.find("StartHTML:");if(pos==s.npos)return false;
 pos+=10;std::size_t start=0;
 while(pos<s.size()&&s[pos]>='0'&&s[pos]<='9')start=start*10+unsigned(s[pos++]-'0');
 if(!start||start>=s.size())return false;
 auto header=s.substr(0,start);
 for(std::size_t p=0;p<header.size();){
  auto e=header.find('\n',p);if(e==header.npos)return false;
  auto line=header.substr(p,e-p);if(!line.empty()&&line.back()=='\r')line.remove_suffix(1);
  const auto colon=line.find(':');if(colon==line.npos)return false;
  const auto key=line.substr(0,colon),value=line.substr(colon+1);
  if(key=="Version"){if(value!="0.9"&&value!="1.0")return false;}
  else{
   if(key!="StartHTML"&&key!="EndHTML"&&key!="StartFragment"&&key!="EndFragment")return false;
   if(value.empty()||value.size()>10)return false;
   for(char c:value)if(c<'0'||c>'9')return false;
  }
  p=e+1;
 }
 s.remove_prefix(start);
 std::vector<std::string_view> stack;
 constexpr std::string_view tags[]={"html","body","div","p","span","b","strong","i","em","u","s","pre","code","blockquote","ul","ol","li","table","tr","td","th","h1","h2","h3","h4","h5","h6"};
 for(std::size_t i=0;i<s.size();){
  if(s[i]!='<'){++i;continue;}
  if(s.substr(i,20)=="<!--StartFragment-->"){i+=20;continue;}
  if(s.substr(i,18)=="<!--EndFragment-->"){i+=18;continue;}
  const auto end=s.find('>',i+1);if(end==s.npos||end-i>18)return false;
  auto tag=s.substr(i+1,end-i-1);i=end+1;
  if(tag=="br"||tag=="br/"||tag=="br /")continue;
  const bool closing=!tag.empty()&&tag.front()=='/';
  if(closing)tag.remove_prefix(1);
  if(std::find(std::begin(tags),std::end(tags),tag)==std::end(tags))return false;
  if(closing){if(stack.empty()||stack.back()!=tag)return false;stack.pop_back();}
  else{if(stack.size()>=64)return false;stack.push_back(tag);}
 }
 return stack.empty();
}
}
