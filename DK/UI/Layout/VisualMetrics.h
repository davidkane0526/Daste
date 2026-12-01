#pragma once
#include "PanelGeometry.h"
#include <string>
#include <string_view>
namespace dk {
inline PanelRect aspectFit(PanelRect box,unsigned w,unsigned h) noexcept {
 if(!w||!h||box.right<=box.left||box.bottom<=box.top)return {};
 float s=(std::min)((box.right-box.left)/w,(box.bottom-box.top)/h);
 float iw=w*s,ih=h*s,x=(box.left+box.right-iw)/2,y=(box.top+box.bottom-ih)/2;
 return {x,y,x+iw,y+ih};
}
// Display basename without executable suffix, never infer a product name.
inline std::wstring displayOwner(std::wstring_view name){
 if(name.size()>4&&name[name.size()-4]==L'.'){
   auto lower=[](wchar_t c){return c>=L'A'&&c<=L'Z'?c+32:c;};
   if(lower(name[name.size()-3])==L'e'&&lower(name[name.size()-2])==L'x'&&lower(name.back())==L'e')name.remove_suffix(4);
 }
 return std::wstring(name);
}
inline std::wstring sizeLabel(std::int64_t bytes){
 if(bytes<0)return L"";
 if(bytes<1024)return std::to_wstring(bytes)+L" B";
 const std::int64_t unit=bytes>=1024*1024?1024*1024:1024;
 auto whole=bytes/unit,decimal=(bytes%unit)*10/unit;
 return std::to_wstring(whole)+L"."+std::to_wstring(decimal)+(unit==1024?L" KiB":L" MiB");
}
}
