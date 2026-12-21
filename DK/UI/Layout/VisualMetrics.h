#pragma once
#include "PanelGeometry.h"
#include <string>
#include <string_view>
namespace dk {
inline constexpr std::uint32_t searchHitPosition(std::uint32_t limit,std::uint32_t position,std::uint32_t length,bool trailing) noexcept {
 const auto pos=(std::min)(limit,position);
 return pos+(trailing?(std::min)(limit-pos,length):0u);
}
inline constexpr int tintPercent(int v) noexcept{return v<0?0:v>100?100:v;}
// Mode 3 (Desktop Acrylic) luminosity opacity default per appearance. Light is 80:
// at the old 65 a black window under the white acrylic read as mid grey.
inline constexpr long defaultAcrylicLuminosity(bool dark) noexcept{return dark?65:80;}
inline constexpr float hoverEase(std::uint64_t elapsed,unsigned duration=120) noexcept{
 if(elapsed>=duration)return 1.f;
 float t=1.f-static_cast<float>(elapsed)/duration;return 1.f-t*t*t;
}
inline constexpr std::uint32_t blendRgb(std::uint32_t a,std::uint32_t b,float t) noexcept {
 if(t<0)t=0;if(t>1)t=1;
 auto channel=[&](unsigned shift){return static_cast<std::uint32_t>(float((a>>shift)&255)*(1-t)+float((b>>shift)&255)*t+.5f);};
 return (channel(16)<<16)|(channel(8)<<8)|channel(0);
}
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
 std::wstring value(name);
 // File names are often lower case ("chrome"); show them as a name ("Chrome").
 if(!value.empty()&&value.front()>=L'a'&&value.front()<=L'z')value.front()=static_cast<wchar_t>(value.front()-32);
 return value;
}
inline std::wstring sizeLabel(std::int64_t bytes){
 if(bytes<0)return L"";
 if(bytes<1024)return std::to_wstring(bytes)+L" B";
 const std::int64_t unit=bytes>=1024*1024?1024*1024:1024;
 auto whole=bytes/unit,decimal=(bytes%unit)*10/unit;
 return std::to_wstring(whole)+L"."+std::to_wstring(decimal)+(unit==1024?L" KiB":L" MiB");
}
}
