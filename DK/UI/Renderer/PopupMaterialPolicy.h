#pragma once
namespace dk {
// Popup surfaces are transient and must retain legible native controls.
// Keep Mica/Mica Alt, use Desktop Acrylic for other glass choices, and
// respect explicit solid/off. Liquid refraction is panel-only.
inline constexpr int popupMaterialMode(bool enabled,int mode)noexcept{
 if(!enabled||mode<=0||mode==5||mode>8)return 0;
 return mode==1||mode==2||mode==8?mode:3;
}
inline constexpr unsigned popupSystemBackdrop(int mode)noexcept{
 return mode==1?2u:mode==2?4u:mode==3?3u:1u;
}
// Menus need a minimum surface tint for text contrast against busy desktops.
inline constexpr unsigned popupOverlayAlpha(int opacity)noexcept{
 return static_cast<unsigned>((opacity<30?30:opacity>85?85:opacity)*255+50)/100;
}
}
