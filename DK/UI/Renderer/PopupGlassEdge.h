#pragma once
#include <algorithm>
namespace dk {
// Glass thickness of popup surfaces (menus and dialogs), drawn by DKMaterial
// inside their live glass. The main panel keeps its own rim and takes none.
struct PopupGlassEdge{
 int thickness=4;   // band width in dip, 0..16; 0 = no edge
 int layers=4;      // stacked strokes, 1..8
 int light=315;     // where the light comes from: 0 top, 90 right, 180 bottom, 270 left
 int intensity=100; // highlight strength in percent, 0..200
 void normalize()noexcept{
  thickness=(std::max)(0,(std::min)(16,thickness));
  layers=(std::max)(1,(std::min)(8,layers));
  light=((light%360)+360)%360;
  intensity=(std::max)(0,(std::min)(200,intensity));
 }
 bool operator==(const PopupGlassEdge& b)const noexcept{
  return thickness==b.thickness&&layers==b.layers&&light==b.light&&intensity==b.intensity;
 }
};
}
