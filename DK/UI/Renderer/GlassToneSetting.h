#pragma once
#include <windows.h>
#include "MaterialEngine.h"
#include "MaterialParameters.h"
#include "GlassStyleSetting.h"
#include <algorithm>
namespace dk {
inline dk::material::GlassStyleV1 glassStyleFor(const GlassStyleSetting& s,std::uint32_t accentRgb)noexcept{
 dk::material::GlassStyleV1 g{};
 g.thickness=static_cast<float>(s.thickness)/100.f;
 g.accentRgb=accentRgb;g.accent=static_cast<float>(s.accent)/100.f;
 g.fill=static_cast<float>(s.fill)/100.f;
 return g;
}
// Sets or clears the style on an attached session of mode 3 or 8. Daste.GlassStyle
// is DKMaterial's glassStylePath()+1 (2 soft curve, 3 linear); absent = classic look.
inline void applyGlassStyle(dk::material::MaterialSession& session,HWND hwnd,const GlassStyleSetting& s,std::uint32_t accentRgb)noexcept{
 if(s.on&&session.setGlassStyle(glassStyleFor(s,accentRgb))){SetPropW(hwnd,L"Daste.GlassStyle",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(session.glassStylePath()+1)));return;}
 if(!s.on&&session.hasGlassStyle())session.clearGlassStyle();
 RemovePropW(hwnd,L"Daste.GlassStyle");
}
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
