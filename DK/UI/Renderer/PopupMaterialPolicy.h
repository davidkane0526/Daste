#pragma once
namespace dk {
// Popup surfaces are transient and must retain legible native controls.
// Use persistent live glass for every material-enabled Daste popup.
// Respect explicit solid/off and the unavailable material choice.
inline constexpr int popupMaterialMode(bool enabled,int mode)noexcept{
 if(!enabled||mode<=0||mode==5||mode>8)return 0;
 return 8;
}
inline constexpr unsigned popupSystemBackdrop(int mode)noexcept{
 return mode==1?2u:mode==2?4u:mode==3?3u:1u;
}
// Menus need a minimum surface tint for text contrast against busy desktops.
// A light menu needs far more: a thin white veil over a dark or busy desktop
// reads as muddy grey and leaves dark text without contrast.
inline constexpr unsigned popupOverlayAlpha(int opacity,bool dark=true)noexcept{
 const int floor=dark?30:76,clamped=opacity<floor?floor:opacity>85?85:opacity;
 return static_cast<unsigned>(clamped*255+50)/100;
}
}
