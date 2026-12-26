#pragma once
#include <string>
#include <string_view>
#include <vector>
namespace dk {
struct AdvancedSearch {
 bool active=false,valid=true,favorite=false,pinned=false;
 int kind=0;
 std::string app;
 // Sync source: "local" (copied on this PC), "iphone", "android", "sync" (any paired
 // PC) or "sync:<device id prefix>" (one paired PC). Empty means any source.
 std::string from;
 std::vector<std::string> terms;
};
inline std::string searchAsciiLower(std::string_view s){
 std::string out(s);for(auto& c:out)if(c>='A'&&c<='Z')c=char(c-'A'+'a');return out;
}
inline AdvancedSearch parseAdvancedSearch(std::string_view input){
 AdvancedSearch q;
 if(input.size()<2||input[0]!='?'||input[1]!=' ')return q;
 q.active=true;
 auto fail=[&]{q.valid=false;return q;};
 auto space=[](char c){return c==' '||c=='\t'||c=='\r'||c=='\n';};
 if(input.size()>4096)return fail();
 for(std::size_t i=2;i<input.size();){
  while(i<input.size()&&space(input[i]))++i;
  if(i==input.size())break;
  std::string token;bool quoted=false;bool literal=input[i]=='"';
  while(i<input.size()&&(quoted||!space(input[i]))){
   char c=input[i++];
   if(c=='"'){quoted=!quoted;continue;}
   token+=c;
  }
  if(quoted||token.empty()||token.size()>1024)return fail();
  const auto lower=searchAsciiLower(token);
  if(!literal&&lower.rfind("app:",0)==0){
   if(!q.app.empty()||token.size()<=4||token.size()>132)return fail();
   q.app=token.substr(4);
   for(unsigned char c:q.app)if(c<32||c==127||c=='/'||c==92||c==':')return fail();
  }else if(!literal&&lower.rfind("type:",0)==0){
   if(q.kind)return fail();
   auto v=lower.substr(5);
   if(v=="text")q.kind=1;else if(v=="image")q.kind=2;else if(v=="link")q.kind=3;else if(v=="file")q.kind=4;else if(v=="rich")q.kind=5;else if(v=="code")q.kind=6;else return fail();
  }else if(!literal&&lower.rfind("from:",0)==0){
   if(!q.from.empty()||token.size()<=5)return fail();
   auto v=lower.substr(5);
   if(v=="local"||v=="iphone"||v=="android"||v=="sync")q.from=v;
   else if(v.rfind("sync:",0)==0&&v.size()>5&&v.size()<=5+64){
    for(unsigned char c:v.substr(5))if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'))return fail();
    q.from=v;
   }else return fail();
  }else if(!literal&&lower.rfind("is:",0)==0){
   auto v=lower.substr(3);
   if(v=="favorite")q.favorite=true;else if(v=="pinned")q.pinned=true;else return fail();
  }else{
   if(q.terms.size()>=8)return fail();
   q.terms.push_back(std::move(token));
  }
 }
 return q;
}
// Build a canonical advanced query from visual controls without losing terms.
// The existing syntax has no escaped quotes, so reject unrepresentable input.
inline bool visualSearchQuery(std::string_view current,int command,std::string_view app,std::string& result){
 auto q=parseAdvancedSearch(current);
 if(!q.valid)return false;
 if(!q.active&&!current.empty()){
  if(current.find('"')!=current.npos||current.size()>1024)return false;
  q.terms.emplace_back(current);
 }
 if(command==1)q.favorite=!q.favorite;
 else if(command==2)q.pinned=!q.pinned;
 else if(command==3){
  if(app.empty()||app.size()>128)return false;
  for(unsigned char c:app)if(c<32||c==127||c=='/'||c==92||c==':'||c=='"')return false;
  q.app=std::string(app);
 }else if(command==4)q.app.clear();
 else if(command==5){q.favorite=q.pinned=false;q.kind=0;q.app.clear();q.from.clear();}
 else if(command==6){
  // Set the sync source; `app` carries the value, as parseAdvancedSearch accepts it.
  const auto check=parseAdvancedSearch(std::string("? from:")+std::string(app));
  if(!check.valid||check.from.empty()||!check.terms.empty())return false;
  q.from=check.from;
 }else if(command==7)q.from.clear();
 else return false;
 std::string value="? ";
 auto add=[&](std::string_view term){if(value.size()>2)value+=' ';value.append(term);};
 for(auto& term:q.terms)add("\""+term+"\"");
 if(q.favorite)add("is:favorite");if(q.pinned)add("is:pinned");
 if(q.kind){constexpr const char* types[]={"","text","image","link","file","rich","code"};add(std::string("type:")+types[q.kind]);}
 if(!q.app.empty())add("app:\""+q.app+"\"");
 if(!q.from.empty())add("from:"+q.from);
 if(value.size()>4096)return false;
 result=std::move(value);return true;
}

}
