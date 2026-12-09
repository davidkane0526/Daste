#pragma once
#include <array>
#include <cstdint>
#include <span>
namespace dk::standalone {
enum class PanelColorMode : std::uint32_t { dark=0, light=1 };
enum class PanelMaterial : std::uint32_t { solid=0, acrylic=1, mica=2 };
enum class PanelShortcut : std::uint32_t { ctrlShiftV=0, ctrlAltV=1, ctrlShiftSpace=2 };
struct PanelSettings {
 PanelColorMode color=PanelColorMode::dark;
 std::uint32_t width=460;
 bool hideOnDeactivate=true;
 PanelMaterial material=PanelMaterial::solid;
 PanelShortcut shortcut=PanelShortcut::ctrlShiftV;
 bool valid()const noexcept {
  return (color==PanelColorMode::dark||color==PanelColorMode::light)
   &&(width==360||width==460||width==560)
   &&(material==PanelMaterial::solid||material==PanelMaterial::acrylic||material==PanelMaterial::mica)
   &&(shortcut==PanelShortcut::ctrlShiftV||shortcut==PanelShortcut::ctrlAltV||shortcut==PanelShortcut::ctrlShiftSpace);
 }
};
using PanelSettingsRecord=std::array<std::uint32_t,6>;
inline PanelSettingsRecord encodePanelSettings(PanelSettings value)noexcept {
 if(!value.valid())value={};
 return {3,static_cast<std::uint32_t>(value.color),value.width,value.hideOnDeactivate?1u:0u,
  static_cast<std::uint32_t>(value.material),static_cast<std::uint32_t>(value.shortcut)};
}
inline PanelSettings decodePanelSettings(std::span<const std::uint32_t> r)noexcept {
 const bool v1=r.size()==4&&r[0]==1;
 const bool v2=r.size()==5&&r[0]==2;
 const bool v3=r.size()==6&&r[0]==3;
 if((!v1&&!v2&&!v3)||r[3]>1)return {};
 PanelSettings value{static_cast<PanelColorMode>(r[1]),r[2],r[3]!=0,
  v1?PanelMaterial::solid:static_cast<PanelMaterial>(r[4]),
  v3?static_cast<PanelShortcut>(r[5]):PanelShortcut::ctrlShiftV};
 return value.valid()?value:PanelSettings{};
}
}
