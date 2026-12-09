#pragma once
#include <windows.h>
#include "PanelSettings.h"
namespace dk::standalone {
inline constexpr wchar_t panelSettingsKey[]=L"Software\\Daste\\Standalone";
inline PanelSettings readPanelSettings()noexcept {
 PanelSettingsRecord r{};DWORD size=sizeof(r);
 if(RegGetValueW(HKEY_CURRENT_USER,panelSettingsKey,L"PanelSettings",RRF_RT_REG_BINARY,nullptr,r.data(),&size)!=ERROR_SUCCESS||size%sizeof(r[0])!=0)return {};
 return decodePanelSettings(std::span(r).first(size/sizeof(r[0])));
}
inline bool writePanelSettings(PanelSettings value)noexcept {
 if(!value.valid())return false;
 const auto r=encodePanelSettings(value);
 return RegSetKeyValueW(HKEY_CURRENT_USER,panelSettingsKey,L"PanelSettings",REG_BINARY,r.data(),sizeof(r))==ERROR_SUCCESS;
}
}
