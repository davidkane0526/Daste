#pragma once
#include <algorithm>
namespace dk {
// The look of the live acrylic (modes 3 and 8) and of every glass popup: DKMaterial's
// glass style, set with three values per appearance. The older acrylic / persistent
// parameters are only what remains when the compositor refuses the style.
struct GlassStyleSetting{
 int thickness=67; // percent; 0 ultra thin, 33 thin, 67 regular, 100 thick
 int accent=0;     // accent colour cast in percent
 int fill=0;       // card fill over the whole glass in percent
 void normalize()noexcept{
  for(int* v:{&thickness,&accent,&fill})*v=(std::max)(0,(std::min)(100,*v));
 }
 bool operator==(const GlassStyleSetting& b)const noexcept{
  return thickness==b.thickness&&accent==b.accent&&fill==b.fill;
 }
};
}
