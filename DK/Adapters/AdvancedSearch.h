#pragma once
#include <string>
#include <string_view>
#include <vector>
namespace dk {
struct AdvancedSearch {
 bool active=false,valid=true,favorite=false,pinned=false;
 int kind=0;
 std::string app;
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
}
