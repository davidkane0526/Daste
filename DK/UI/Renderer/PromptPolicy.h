#pragma once
#include <windows.h>
#include <array>
namespace dk {
struct PromptPolicy {
 std::array<int,3> ids{};
 unsigned count=0;
 int defaultId=0,closeId=0;
 constexpr bool accepts(int id)const noexcept{
  for(unsigned i=0;i<count;++i)if(ids[i]==id)return true;
  return false;
 }
};
inline constexpr PromptPolicy promptPolicy(UINT flags)noexcept{
 switch(flags&MB_TYPEMASK){
 case MB_OK:return {{IDOK,0,0},1,IDOK,IDOK};
 case MB_OKCANCEL:return {{IDOK,IDCANCEL,0},2,IDCANCEL,IDCANCEL};
 case MB_YESNO:return {{IDYES,IDNO,0},2,IDNO,IDNO};
 case MB_YESNOCANCEL:
  // Keep the caller's explicit negative default. Never default to Yes.
  return {{IDYES,IDNO,IDCANCEL},3,(flags&MB_DEFMASK)==MB_DEFBUTTON2?IDNO:IDCANCEL,IDCANCEL};
 default:return {};
 }
}
}
