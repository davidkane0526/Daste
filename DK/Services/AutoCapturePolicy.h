#pragma once
#include "CaptureSourcePolicy.h"
#include "HostUtf8.h"
#include <string>
#include <optional>

namespace dk::sync {
// Explicit application-name allowlist and denylist. A basename is a user
// convenience rule, not an authentication boundary. Unknown owners fail closed.
struct AutoCapturePolicy {
 std::wstring allowed=L"notepad.exe";
 std::wstring excluded;
 bool images=false;
 bool richText=false; // explicitly authorized together with images
};
inline wchar_t autoLower(wchar_t c)noexcept{return c>=L'A'&&c<=L'Z'?c+32:c;}
inline bool autoNameValid(std::wstring_view name)noexcept{
 if(name.size()<5||name.size()>128)return false;
 for(auto c:name)if(!((c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z')||(c>=L'0'&&c<=L'9')||c==L'.'||c==L'_'||c==L'-'))return false;
 const auto n=name.size();return name[n-4]==L'.'&&autoLower(name[n-3])==L'e'&&autoLower(name[n-2])==L'x'&&autoLower(name[n-1])==L'e';
}
inline bool autoNameEqual(std::wstring_view a,std::wstring_view b)noexcept{
 if(a.size()!=b.size())return false;
 for(std::size_t i=0;i<a.size();++i)if(autoLower(a[i])!=autoLower(b[i]))return false;
 return true;
}
inline bool autoListValid(std::wstring_view list,bool emptyAllowed)noexcept{
 if(list.empty())return emptyAllowed;
 if(list.size()>128)return false;
 for(;;){
  const auto p=list.find(L';');if(!autoNameValid(list.substr(0,p)))return false;
  if(p==list.npos)return true;list.remove_prefix(p+1);
 }
}
inline bool autoListContains(std::wstring_view list,std::wstring_view name)noexcept{
 while(!list.empty()){
  const auto p=list.find(L';');if(autoNameEqual(list.substr(0,p),name))return true;
  if(p==list.npos)break;list.remove_prefix(p+1);
 }
 return false;
}
inline constexpr std::wstring_view allKnownSyncApps=L"@all-known";
inline constexpr const wchar_t* blockedSyncOwners[]={L"daste.exe",L"dastenativecandidate.exe",L"dastenative.exe",L"ditto.exe",L"keepass.exe",L"keepassxc.exe",L"1password.exe",L"bitwarden.exe",L"lastpass.exe"};
inline bool autoPolicyValid(const AutoCapturePolicy& p)noexcept{return (!p.richText||p.images)&&(p.allowed==allKnownSyncApps||autoListValid(p.allowed,false))&&autoListValid(p.excluded,true);}
inline bool autoOwnerAllowed(const AutoCapturePolicy& p,std::wstring_view owner)noexcept{
 if(!autoPolicyValid(p)||!autoNameValid(owner)||(p.allowed!=allKnownSyncApps&&!autoListContains(p.allowed,owner))||autoListContains(p.excluded,owner))return false;
 // Daste/Ditto and common password manager owners are always excluded.
 for(auto blocked:blockedSyncOwners)
  if(autoNameEqual(owner,blocked))return false;
 return true;
}
// Windows basename policy is a host adapter, not a common policy.
inline CaptureSource windowsCaptureSource(std::wstring_view name,bool privacy=false,bool known=true){
 CaptureSource s{{},privacy,known};if(!autoNameValid(name))return s;
 s.id="win32:";for(auto c:name)s.id.push_back(static_cast<char>(autoLower(c)));return s;
}
inline CapturePolicy windowsCapturePolicy(const AutoCapturePolicy& p){
 CapturePolicy result;result.images=p.images;result.richText=p.richText;
 if(!autoPolicyValid(p))return result;
 if(p.allowed==allKnownSyncApps){
  result.allKnownApplications=true;
  for(auto blocked:blockedSyncOwners)result.excluded.push_back(windowsCaptureSource(blocked).id);
  std::wstring_view list=p.excluded;while(!list.empty()){auto pos=list.find(L';');result.excluded.push_back(windowsCaptureSource(list.substr(0,pos)).id);if(pos==list.npos)break;list.remove_prefix(pos+1);}
  return result;
 }
 std::wstring_view list=p.allowed;
 while(!list.empty()){
  auto pos=list.find(L';');auto name=list.substr(0,pos);
  if(autoOwnerAllowed(p,name))result.allowed.push_back(windowsCaptureSource(name).id);
  if(pos==list.npos)break;list.remove_prefix(pos+1);
 }
 return result;
}
// Wildcard is only valid for explicitly authorized standalone LOCAL history.
inline bool localPatternListValid(std::wstring_view list,bool emptyAllowed)noexcept{
 if(list.empty())return emptyAllowed;if(list.size()>128)return false;
 for(;;){
  auto pos=list.find(L';');auto part=list.substr(0,pos);
  if(part.empty())return false;
  if(!autoNameValid(part)){
   if(part.find_first_of(L"*?")==part.npos)return false;
   for(auto c:part)if(!((c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z')||(c>=L'0'&&c<=L'9')||c==L'.'||c==L'_'||c==L'-'||c==L'*'||c==L'?'))return false;
  }
  if(pos==list.npos)return true;list.remove_prefix(pos+1);
 }
}
inline bool standalonePolicyValid(const AutoCapturePolicy& p)noexcept{
 return localPatternListValid(p.allowed,false)&&localPatternListValid(p.excluded,true);
}
// Ordinary Windows process basenames may contain spaces or non-ASCII characters.
inline CaptureSource windowsLocalCaptureSource(std::wstring_view name){
 auto ordinary=windowsCaptureSource(name);if(!ordinary.id.empty())return ordinary;
 if(name.empty()||name.size()>128)return {};
 auto utf8=host::hostUtf8(std::wstring(name));if(!utf8||utf8->size()>160)return {};
 static constexpr char hex[]="0123456789abcdef";std::string id="win32:";
 for(unsigned char c:*utf8){id.push_back('%');id.push_back(hex[c>>4]);id.push_back(hex[c&15]);}
 return {std::move(id),false,true};
}
inline CapturePolicy windowsStandaloneCapturePolicy(const AutoCapturePolicy& p){
 CapturePolicy result;if(!standalonePolicyValid(p))return result;
 result.images=p.images;result.allLocalApplications=p.allowed==L"*";result.localPatterns=true;
 auto add=[](std::wstring_view list,std::vector<std::string>& out){
  while(!list.empty()){
   auto pos=list.find(L';');std::string id="win32:";
   for(auto c:list.substr(0,pos))id.push_back(static_cast<char>(autoLower(c)));
   out.push_back(std::move(id));if(pos==list.npos)break;list.remove_prefix(pos+1);
  }
 };
 if(!result.allLocalApplications)add(p.allowed,result.allowed);
 add(p.excluded,result.excluded);
 return result;
}
inline bool localPolicyHasSources(const CapturePolicy& p)noexcept{return p.allLocalApplications||!p.allowed.empty();}
}
