#pragma once
#include <windows.h>
#include <dwmapi.h>
#include "PanelSettings.h"

namespace dk::standalone {
inline bool applyPanelBackdrop(HWND window, PanelMaterial material) noexcept {
 // DWM system backdrop attribute and values from the Windows 11 SDK.
 // Older SDKs can build this code and older systems reject the attribute.
 constexpr DWORD systemBackdropAttribute=38;
 constexpr DWORD none=1, mica=2, acrylic=3;
 HIGHCONTRASTW contrast{sizeof(HIGHCONTRASTW)};
 BOOL composed=FALSE;
 if(material!=PanelMaterial::solid
    &&SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(contrast),&contrast,0)
    &&!(contrast.dwFlags&HCF_HIGHCONTRASTON)
    &&SUCCEEDED(DwmIsCompositionEnabled(&composed))&&composed){
  const DWORD backdrop=material==PanelMaterial::mica?mica:acrylic;
  const MARGINS glass{-1,-1,-1,-1};
  if(SUCCEEDED(DwmSetWindowAttribute(window,systemBackdropAttribute,&backdrop,sizeof(backdrop)))
     &&SUCCEEDED(DwmExtendFrameIntoClientArea(window,&glass)))return true;
 }
 DwmSetWindowAttribute(window,systemBackdropAttribute,&none,sizeof(none));
 const MARGINS opaque{};
 DwmExtendFrameIntoClientArea(window,&opaque);
 return false;
}
}
