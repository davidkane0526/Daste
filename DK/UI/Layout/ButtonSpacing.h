#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
namespace dk {
// Unified button spacing derivation.
//
// Every padding below is a function of the font size (em), never an
// independent integer token. The em ratios are reverse-derived from the
// density Daste already shipped, so the look stays where it was while the
// method changes:
//   compact     version badge / pill: 11 DIP caption, 8 DIP side padding
//               (0.73 em), 22 DIP tall; menu row: 13 DIP font, 32 DIP row.
//   regular     dialog button: 13 DIP font, 30 DIP tall, 86-118 DIP wide
//               for short labels (the design base dominates); update
//               button: 12 DIP label, 28-36 DIP tall, 76/120/148 DIP wide;
//               top tab: 14 DIP medium, 102x34, 16 DIP icon + 8 DIP gap
//               (0.57 em) + measured label.
//   comfortable settings sidebar tab / category tile: same label, wider
//               plate and larger side padding than a dialog button.
// Target visual padding is the whitespace around the *ink*, not around the
// line box. Callers measure the real ink (DirectWrite overhang metrics plus
// baseline, or icon geometry/alpha bounds) and subtract the font's inherent
// blank space separately for each side; see inkOrigin() and
// layoutPadding(). No representative-glyph estimate is used anywhere: a
// model correction once pushed Din's tooltip text down instead of up.
enum class ButtonDensity { compact, regular, comfortable };
struct ButtonSpacing {
 float padX;       // target visual whitespace left/right of the ink
 float padY;       // target visual whitespace above/below the ink
 float iconGap;    // target visual gap between icon ink and text ink
 float minHeight;  // click-target floor, from the existing component
};
inline constexpr ButtonSpacing buttonSpacing(float fontSize,ButtonDensity density) noexcept {
 const float em=fontSize>0.f?fontSize:13.f;
 switch(density){
  case ButtonDensity::compact:     return {0.75f*em,0.45f*em,0.50f*em,2.00f*em};
  case ButtonDensity::comfortable: return {1.35f*em,0.70f*em,0.65f*em,2.45f*em};
  case ButtonDensity::regular: default:
                                   return {1.15f*em,0.60f*em,0.58f*em,2.30f*em};
 }
}
// Width of a text (optionally icon+text) button: measured ink plus the
// derived side padding on both sides, never below the design base width the
// component already had. Long labels in either language grow the button
// instead of truncating; short labels keep the familiar plate.
inline constexpr float contentButtonWidth(float inkWidth,float fontSize,ButtonDensity density,
                                          float baseWidth,float iconInkWidth=0.f) noexcept {
 const auto s=buttonSpacing(fontSize,density);
 const float content=(iconInkWidth>0.f?iconInkWidth+s.iconGap:0.f)+(inkWidth>0.f?inkWidth:0.f);
 return (std::max)(baseWidth,content+2.f*s.padX);
}
// Widest candidate wins, so a button whose label changes state (On/Off,
// Check/Download, zh/en) is sized once for every label it can show and does
// not jump when the text changes.
template<class Widths>
inline float widestContentButtonWidth(const Widths& inkWidths,float fontSize,ButtonDensity density,
                                      float baseWidth,float iconInkWidth=0.f) noexcept {
 float widest=0.f;
 for(float w:inkWidths)widest=(std::max)(widest,w);
 return contentButtonWidth(widest,fontSize,density,baseWidth,iconInkWidth);
}
// Measured ink rectangle relative to the text layout origin, in DIP.
// left/top are the ink's offset from the origin (side bearing / inherent
// blank space above the ink); right/bottom are the ink's far edges.
struct InkBounds {
 float left=0,top=0,right=0,bottom=0;
 constexpr float width()const noexcept{return right>left?right-left:0.f;}
 constexpr float height()const noexcept{return bottom>top?bottom-top:0.f;}
 constexpr bool empty()const noexcept{return width()<=0.f||height()<=0.f;}
};
// Layout-box padding that leaves exactly `targetVisual` whitespace around
// the ink on one side: target minus the font's inherent blank space on
// that side. Top and bottom are computed separately because the inherent
// blank space above the ink (ascent gap) differs from below (descent gap).
// A negative result means the inherent blank space already exceeds the
// target; it is clamped to zero and the residual is the caller's to see in
// the measured ink position, never hidden by a model.
inline constexpr float layoutPadding(float targetVisual,float inherentBlank) noexcept {
 return (std::max)(0.f,targetVisual-inherentBlank);
}
// Origin offset that places measured ink inside a container. This is the
// single centring correction: container, badge plate and text must not each
// add their own. `align` is -1 leading, 0 centre, +1 trailing on each axis;
// the returned offset is added to the container's top-left corner.
struct InkOrigin {float x,y;};
inline constexpr InkOrigin inkOrigin(float containerWidth,float containerHeight,
                                     InkBounds ink,int alignX,int alignY) noexcept {
 const float x=alignX<0?-ink.left
              :alignX>0?containerWidth-ink.right
              :(containerWidth-ink.width())*0.5f-ink.left;
 const float y=alignY<0?-ink.top
              :alignY>0?containerHeight-ink.bottom
              :(containerHeight-ink.height())*0.5f-ink.top;
 return {x,y};
}
// Residual whitespace around ink placed at `origin` inside a container:
// {left,top,right,bottom}. Equal top/bottom (within snapping) is the proof
// of visual centring that snapshot/pixel measurement checks on Windows.
struct InkWhitespace {float left,top,right,bottom;};
inline constexpr InkWhitespace inkWhitespace(float containerWidth,float containerHeight,
                                             InkBounds ink,InkOrigin origin) noexcept {
 return {origin.x+ink.left,origin.y+ink.top,
         containerWidth-(origin.x+ink.right),containerHeight-(origin.y+ink.bottom)};
}
// Snap a DIP coordinate to the physical pixel grid at `scale`
// (device pixels per DIP, i.e. effective DPI / 96). Ink centring is
// computed in DIP, then the origin is snapped once so the correction is
// not smeared across fractional pixels; at scale 1 a sub-half-pixel
// correction legitimately rounds to zero and must be reported as such.
inline float snapToPixelGrid(float dip,float scale) noexcept {
 if(!(scale>0.f))return dip;
 return std::round(dip*scale)/scale;
}
// Ink bounds of a stroked vector path from its exact geometry bounds:
// widen by half the stroke on every side (round caps/joins reach exactly
// that far). Filled paths pass stroke 0.
inline constexpr InkBounds widenInkBounds(InkBounds geometry,float stroke) noexcept {
 const float half=(std::max)(0.f,stroke)*0.5f;
 return {geometry.left-half,geometry.top-half,geometry.right+half,geometry.bottom+half};
}
// Alpha-trimmed ink bounds of a bitmap (source-app icons, brand icon).
// `alphaAt(x,y)` returns 0-255; pixels above `threshold` count as ink.
// Returns pixel-space bounds; empty when fully transparent.
template<class AlphaAt>
inline InkBounds alphaInkBounds(int width,int height,AlphaAt alphaAt,int threshold=8) noexcept {
 InkBounds bounds{float(width),float(height),0.f,0.f};
 for(int y=0;y<height;++y)for(int x=0;x<width;++x){
  if(alphaAt(x,y)<=threshold)continue;
  bounds.left=(std::min)(bounds.left,float(x));
  bounds.top=(std::min)(bounds.top,float(y));
  bounds.right=(std::max)(bounds.right,float(x+1));
  bounds.bottom=(std::max)(bounds.bottom,float(y+1));
 }
 if(bounds.right<=bounds.left||bounds.bottom<=bounds.top)return {};
 return bounds;
}
}
