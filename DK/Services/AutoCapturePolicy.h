#pragma once
#include "../Core/ClipboardPayload.h"
#include <string>
#include <optional>

namespace dk::sync {
// Explicit application-name allowlist and denylist. A basename is a user
// convenience rule, not an authentication boundary. Unknown owners fail closed.
struct AutoCapturePolicy {
 std::wstring allowed=L"notepad.exe";
 std::wstring excluded;
 bool images=false;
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
inline bool autoPolicyValid(const AutoCapturePolicy& p)noexcept{return autoListValid(p.allowed,false)&&autoListValid(p.excluded,true);}
inline bool autoOwnerAllowed(const AutoCapturePolicy& p,std::wstring_view owner)noexcept{
 if(!autoPolicyValid(p)||!autoNameValid(owner)||!autoListContains(p.allowed,owner)||autoListContains(p.excluded,owner))return false;
 // Daste/Ditto and common password manager owners are always excluded.
 for(auto blocked:{L"daste.exe",L"ditto.exe",L"keepass.exe",L"keepassxc.exe",L"1password.exe",L"bitwarden.exe",L"lastpass.exe"})
  if(autoNameEqual(owner,blocked))return false;
 return true;
}
inline constexpr std::size_t autoImageLimit=8u*1024u*1024u;
inline bool autoImagePayload(const ClipboardPayload& p)noexcept{
 return p.valid()&&p.formatCount()==1&&p.totalBytes()<=autoImageLimit&&(p.contains(ClipboardFormatId::dib)||p.contains(ClipboardFormatId::png));
}
// Deliberately project one format: Unicode with ANSI companion, OR a single
// PNG/DIB with other known bitmap representations. No HTML, RTF, files,
// unknown custom formats or standalone DIBV5. Never transform the local clip.
inline std::optional<ClipboardPayload> projectAutoPayload(const ClipboardPayload& p,bool images){
 if(!p.valid()||p.empty())return {};
 const bool image=p.contains(ClipboardFormatId::dib)||p.contains(ClipboardFormatId::png);
 const auto* item=image?(p.find(ClipboardFormatId::dib)?p.find(ClipboardFormatId::dib):p.find(ClipboardFormatId::png)):p.find(ClipboardFormatId::unicodeText);
 if(!item)return {};
 if(image){
  if(!images||item->bytes.size()>autoImageLimit)return {};
  for(const auto& f:p.formats())if(f.format!=ClipboardFormatId::dib&&f.format!=ClipboardFormatId::png&&f.format!=ClipboardFormatId::dibV5)return {};
 }else{
  if(item->bytes.size()>65536||item->encoding!=ClipboardDataEncoding::utf16LittleEndian)return {};
  for(const auto& f:p.formats())if(f.format!=ClipboardFormatId::unicodeText&&f.format!=ClipboardFormatId::ansiText)return {};
 }
 ClipboardPayload result;
 if(result.addCopy(item->format,item->bytes.data(),item->bytes.size(),item->encoding,item->codePage)!=ClipboardPayloadStatus::ok)return {};
 return result;
}
}
