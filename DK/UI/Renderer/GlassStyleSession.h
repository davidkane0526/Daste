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
// Sets the style on an attached session of mode 3 or 8. Daste.GlassStyle is DKMaterial's
// glassStylePath()+1 (2 soft curve, 3 linear); absent = refused, the classic look shows.
inline void applyGlassStyle(dk::material::MaterialSession& session,HWND hwnd,const GlassStyleSetting& s,std::uint32_t accentRgb)noexcept{
 if(session.setGlassStyle(glassStyleFor(s,accentRgb))&&session.glassStylePath())SetPropW(hwnd,L"Daste.GlassStyle",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(session.glassStylePath()+1)));
 else RemovePropW(hwnd,L"Daste.GlassStyle");
}
}
