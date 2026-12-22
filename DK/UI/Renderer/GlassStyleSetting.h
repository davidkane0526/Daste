#pragma once
#include <algorithm>
namespace dk {
// DKMaterial 1.3 glass style (preview) for the live acrylic of modes 3 and 8 and
// for popups. Off = the classic look driven by the acrylic / persistent parameters.
struct GlassStyleSetting{
 bool on=false;
 int thickness=67; // percent; 0 ultra thin, 33 thin, 67 regular, 100 thick
 int accent=0;     // accent colour cast in percent
 int fill=0;       // card fill over the whole glass in percent
 void normalize()noexcept{
  for(int* v:{&thickness,&accent,&fill})*v=(std::max)(0,(std::min)(100,*v));
 }
 bool operator==(const GlassStyleSetting& b)const noexcept{
  return on==b.on&&thickness==b.thickness&&accent==b.accent&&fill==b.fill;
 }
};
}
