#pragma once
#include <algorithm>
#include <cstdint>
namespace dk {
struct PersistentGlassParameters{
 int blur=26,tint=12,saturation=100,brightness=100,overlay=12;
 std::int32_t color=-1; // -1 uses the surface's current theme color.
 static int limit(int value,int maximum)noexcept{return (std::max)(0,(std::min)(maximum,value));}
 void normalize()noexcept{
  blur=limit(blur,100);tint=limit(tint,100);saturation=limit(saturation,200);
  brightness=limit(brightness,200);overlay=limit(overlay,100);
  if(color<0||color>0xffffff)color=-1;
 }
 bool operator==(const PersistentGlassParameters& b)const noexcept{
  return blur==b.blur&&tint==b.tint&&saturation==b.saturation&&brightness==b.brightness&&overlay==b.overlay&&color==b.color;
 }
};
}
