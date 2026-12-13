#pragma once
#include "AutoPayloadPolicy.h"
#include <algorithm>
#include <string>
#include <vector>
namespace dk::sync {
struct CaptureSource {std::string id;bool privacyExcluded=false,nativeFormatsKnown=true;bool uncertainOwner=false;};
struct CapturePolicy {std::vector<std::string> allowed,excluded;bool images=false;bool allLocalApplications=false;bool localPatterns=false;bool allKnownApplications=false;bool richText=false;};
inline bool sourceIdValid(std::string_view id)noexcept{
 const auto split=id.find(':');
 if(id.empty()||id.size()>512||split==id.npos||!split||split+1==id.size())return false;
 for(unsigned char c:id)if(c<=32||c==127)return false;
 return true;
}
inline bool capturePolicyValid(const CapturePolicy& p)noexcept{
 if(p.allowed.size()>128||p.excluded.size()>128||(p.richText&&!p.images))return false;
 for(const auto* list:{&p.allowed,&p.excluded})for(const auto& id:*list)if(!sourceIdValid(id))return false;
 return true;
}
// Bounded basename glob, used exclusively by the local-history policy.
inline bool localGlob(std::string_view pattern,std::string_view name)noexcept{
 std::size_t p=0,n=0,star=pattern.npos,again=0;
 while(n<name.size()){
  if(p<pattern.size()&&(pattern[p]=='?'||pattern[p]==name[n])){++p;++n;}
  else if(p<pattern.size()&&pattern[p]=='*'){star=p++;again=n;}
  else if(star!=pattern.npos){p=star+1;n=++again;}
  else return false;
 }
 while(p<pattern.size()&&pattern[p]=='*')++p;
 return p==pattern.size();
}
inline bool policyMatch(const std::vector<std::string>& list,std::string_view id,bool patterns)noexcept{
 for(const auto& value:list)if(value==id||(patterns&&localGlob(value,id)))return true;
 return false;
}
inline bool sourceAllowed(const CapturePolicy& p,const CaptureSource& s)noexcept{
 return !s.privacyExcluded&&s.nativeFormatsKnown&&sourceIdValid(s.id)&&capturePolicyValid(p)&&
 (!s.uncertainOwner||p.allLocalApplications)&&
 (p.allLocalApplications||p.allKnownApplications||policyMatch(p.allowed,s.id,p.localPatterns))&&!policyMatch(p.excluded,s.id,p.localPatterns);
}
}
