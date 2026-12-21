#pragma once
#include "MaterialParameters.h"
#include <algorithm>
namespace dk {
// "Keep from greying" strength (0..100 %) for the live acrylic of modes 3 and 8.
// Light theme: a white glass over a dark backdrop keeps a black level (DKMaterial
// floor). Dark theme: a black glass over a light backdrop keeps a white level
// (DKMaterial ceiling). 0 = off, the look of DKMaterial 1.1.
inline int clampGlassTone(int strength)noexcept{return (std::max)(0,(std::min)(100,strength));}
inline dk::material::GlassToneV1 glassToneFor(int strength,bool dark)noexcept{
 dk::material::GlassToneV1 t{};
 strength=clampGlassTone(strength);
 if(strength<=0)return t;
 const float k=static_cast<float>(strength)/100.f*dk::material::kMaxGlassToneFloor;
 if(dark)t.ceiling=1.f-k;else t.floor=k;
 t.exponent=dk::material::kDefaultGlassToneExponent;
 return t;
}
}
