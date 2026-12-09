#pragma once
#include <array>
#include <cstdint>
namespace dk::standalone {
enum class PanelColorMode : std::uint32_t { dark=0, light=1 };
struct PanelSettings {
 PanelColorMode color=PanelColorMode::dark;
 std::uint32_t width=460;
 bool hideOnDeactivate=true;
 bool valid()const noexcept {
  return (color==PanelColorMode::dark||color==PanelColorMode::light)
   &&(width==360||width==460||width==560);
 }
};
using PanelSettingsRecord=std::array<std::uint32_t,4>;
inline PanelSettingsRecord encodePanelSettings(PanelSettings value)noexcept {
 if(!value.valid())value={};
 return {1,static_cast<std::uint32_t>(value.color),value.width,value.hideOnDeactivate?1u:0u};
}
inline PanelSettings decodePanelSettings(const PanelSettingsRecord& r)noexcept {
 if(r[0]!=1||r[3]>1)return {};
 PanelSettings value{static_cast<PanelColorMode>(r[1]),r[2],r[3]!=0};
 return value.valid()?value:PanelSettings{};
}
}
