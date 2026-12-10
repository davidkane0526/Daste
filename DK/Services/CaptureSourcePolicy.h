#pragma once
#include "AutoPayloadPolicy.h"
#include <algorithm>
#include <string>
#include <vector>
namespace dk::sync {
struct CaptureSource {std::string id;bool privacyExcluded=false,nativeFormatsKnown=true;bool uncertainOwner=false;};
struct CapturePolicy {std::vector<std::string> allowed,excluded;bool images=false;bool allLocalApplications=false;};
inline bool sourceIdValid(std::string_view id)noexcept{
 const auto split=id.find(':');
 if(id.empty()||id.size()>512||split==id.npos||!split||split+1==id.size())return false;
 for(unsigned char c:id)if(c<=32||c==127)return false;
 return true;
}
inline bool capturePolicyValid(const CapturePolicy& p)noexcept{
 if(p.allowed.size()>128||p.excluded.size()>128)return false;
 for(const auto* list:{&p.allowed,&p.excluded})for(const auto& id:*list)if(!sourceIdValid(id))return false;
 return true;
}
inline bool sourceAllowed(const CapturePolicy& p,const CaptureSource& s)noexcept{
 return !s.privacyExcluded&&s.nativeFormatsKnown&&sourceIdValid(s.id)&&capturePolicyValid(p)&&
 (!s.uncertainOwner||p.allLocalApplications)&&
 (p.allLocalApplications||std::find(p.allowed.begin(),p.allowed.end(),s.id)!=p.allowed.end())&&std::find(p.excluded.begin(),p.excluded.end(),s.id)==p.excluded.end();
}
}
