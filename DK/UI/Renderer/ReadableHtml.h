#pragma once
#include <string>
#include <string_view>
#include <cstdint>
namespace dk {
// A bounded text-only projection of simple CF_HTML fragments, not an HTML renderer.
// Reject unknown tags, comments, malformed markup or attributes that cannot be
// scanned safely. No URLs, scripts, CSS, images or external resources are evaluated.
inline std::string readableHtml(std::string_view raw){
 if(raw.empty()||raw.size()>65536)return {};
 constexpr std::string_view begin="<!--StartFragment-->",end="<!--EndFragment-->";
 auto start=raw.find(begin);
 if(start!=raw.npos){start+=begin.size();auto stop=raw.find(end,start);if(stop==raw.npos)return {};raw=raw.substr(start,stop-start);}
 else if(raw.find("Version:")==0)return {};
 auto lower=[](char c){return c>='A'&&c<='Z'?char(c+32):c;};
 auto alpha=[&](char c){c=lower(c);return c>='a'&&c<='z';};
 auto white=[](char c){return c==' '||c=='\t'||c=='\r'||c=='\n';};
 std::string out;out.reserve(raw.size());
 auto line=[&](){while(!out.empty()&&out.back()==' ')out.pop_back();if(!out.empty()&&out.back()!='\n')out+='\n';};
 auto emit=[&](char c){if(white(c)){if(!out.empty()&&out.back()!=' '&&out.back()!='\n')out+=' ';}else out+=c;};
 for(std::size_t i=0;i<raw.size();){
   if(raw[i]=='<'){
     ++i;bool closing=i<raw.size()&&raw[i]=='/';if(closing)++i;
     std::string tag;while(i<raw.size()&&alpha(raw[i])){if(tag.size()>=16)return {};tag+=lower(raw[i++]);}
     if(tag.empty()||i>=raw.size()||(!white(raw[i])&&raw[i]!='>'&&raw[i]!='/'&&!(raw[i]>='1'&&raw[i]<='6'&&tag=="h")))return {};
     if(tag=="h"&&i<raw.size()&&raw[i]>='1'&&raw[i]<='6')tag+=raw[i++];
     bool block=tag=="p"||tag=="div"||tag=="br"||tag=="li"||tag=="ul"||tag=="ol"||tag=="blockquote"||tag=="pre"||tag=="tr"||tag=="table"||(tag.size()==2&&tag[0]=='h');
     bool cell=tag=="td"||tag=="th";
     bool inlineTag=tag=="span"||tag=="b"||tag=="strong"||tag=="i"||tag=="em"||tag=="u"||tag=="s"||tag=="a"||tag=="code"||tag=="html"||tag=="body";
     if(!block&&!cell&&!inlineTag)return {};
     char quote=0;bool done=false;
     for(;i<raw.size();++i){char c=raw[i];if(quote){if(c==quote)quote=0;continue;}if(c=='"'||c=='\''){quote=c;continue;}if(c=='<')return {};if(c=='>'){++i;done=true;break;}}
     if(!done)return {};
     if(block){line();if(tag=="li"&&!closing)out+="- ";}
     if(cell&&closing)emit(' ');
     continue;
   }
   if(raw[i]=='&'){
     auto stop=raw.find(';',i+1);
     if(stop!=raw.npos&&stop-i<=12){
       auto entity=raw.substr(i+1,stop-i-1);char decoded=0;
       if(entity=="amp")decoded='&';else if(entity=="lt")decoded='<';else if(entity=="gt")decoded='>';else if(entity=="quot")decoded='"';else if(entity=="apos"||entity=="#39")decoded='\'';else if(entity=="nbsp")decoded=' ';
       if(decoded){emit(decoded);i=stop+1;continue;}
     }
   }
   emit(raw[i++]);
 }
 while(!out.empty()&&(out.back()==' '||out.back()=='\n'))out.pop_back();
 return out;
}
inline std::wstring previewNewlines(std::wstring_view source){
 std::wstring out;out.reserve(source.size());
 for(std::size_t i=0;i<source.size();++i){
   if(source[i]==L'\r'){out+=L"\r\n";if(i+1<source.size()&&source[i+1]==L'\n')++i;}
   else if(source[i]==L'\n')out+=L"\r\n";else out+=source[i];
 }
 return out;
}
}
