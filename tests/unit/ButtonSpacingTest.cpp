#include "ButtonSpacing.h"
#include <array>
#include <cassert>
#include <cmath>
static bool near(float a,float b){return std::abs(a-b)<0.001f;}
int main(){
 using dk::ButtonDensity;
 // Derivation: padding is a function of font size at every density, and
 // the ratios reproduce the shipped density (badge 11 DIP font / 8 DIP
 // side padding; dialog 13/30; tab icon gap 8 at 14 DIP).
 const auto badge=dk::buttonSpacing(11.f,ButtonDensity::compact);
 assert(near(badge.padX,8.25f)&&near(badge.minHeight,22.f));
 const auto dialog=dk::buttonSpacing(13.f,ButtonDensity::regular);
 assert(near(dialog.padX,14.95f)&&dialog.minHeight>=29.9f&&dialog.minHeight<=30.1f);
 const auto tab=dk::buttonSpacing(14.f,ButtonDensity::regular);
 assert(near(tab.iconGap,8.12f));
 assert(dk::buttonSpacing(26.f,ButtonDensity::regular).padX==2.f*dialog.padX);
 assert(dk::buttonSpacing(12.f,ButtonDensity::comfortable).padX>
        dk::buttonSpacing(12.f,ButtonDensity::regular).padX);
 assert(dk::buttonSpacing(12.f,ButtonDensity::regular).padX>
        dk::buttonSpacing(12.f,ButtonDensity::compact).padX);
 // Content width: short label keeps the design base, long label grows by
 // measured ink + derived padding on both sides, icon adds ink + gap.
 assert(dk::contentButtonWidth(30.f,13.f,ButtonDensity::regular,86.f)==86.f);
 assert(near(dk::contentButtonWidth(90.f,13.f,ButtonDensity::regular,86.f),90.f+2.f*dialog.padX));
 assert(near(dk::contentButtonWidth(50.f,14.f,ButtonDensity::regular,102.f,16.f),
             50.f+16.f+tab.iconGap+2.f*tab.padX));
 // Candidates: widest label sizes the button once (state/language switch
 // must not resize it).
 const std::array<float,3> candidates{30.f,72.f,45.f};
 assert(near(dk::widestContentButtonWidth(candidates,12.f,ButtonDensity::regular,76.f),
             72.f+2.f*dk::buttonSpacing(12.f,ButtonDensity::regular).padX));
 const std::array<float,2> shortOnes{10.f,20.f};
 assert(dk::widestContentButtonWidth(shortOnes,12.f,ButtonDensity::regular,76.f)==76.f);
 // Ink centring direction and residual: ink sitting low in its line box
 // (large inherent blank above, small below) must be moved UP, leaving
 // equal visual whitespace. This is the Din tooltip regression: a model
 // that gets the sign wrong pushes the text further down.
 const dk::InkBounds lowInk{2.f,6.f,42.f,16.f}; // 40x10 ink, blank 6 above
 const auto origin=dk::inkOrigin(86.f,30.f,lowInk,0,0);
 // Paragraph centring would put the 18 DIP line box at y=6 and the ink
 // centre at 17 in a 30 DIP plate (sitting low). The ink correction
 // moves the origin up from there: 4, not 6.
 assert(near(origin.y,4.f)&&origin.y<6.f);
 const auto ws=dk::inkWhitespace(86.f,30.f,lowInk,origin);
 assert(near(ws.top,ws.bottom)&&near(ws.top,10.f));
 assert(near(ws.left,ws.right)&&near(ws.left,23.f));
 // Ink sitting high moves down; leading/trailing align the ink edge.
 const dk::InkBounds highInk{1.f,1.f,41.f,11.f};
 assert(dk::inkOrigin(86.f,30.f,highInk,0,0).y>6.f); // down from line-box origin
 assert(near(dk::inkOrigin(86.f,30.f,lowInk,-1,-1).x,-2.f));
 assert(near(dk::inkWhitespace(86.f,30.f,lowInk,dk::inkOrigin(86.f,30.f,lowInk,1,1)).right,0.f));
 // Layout padding per side: target visual minus inherent blank, clamped.
 assert(near(dk::layoutPadding(10.f,6.f),4.f));
 assert(near(dk::layoutPadding(10.f,2.f),8.f));
 assert(dk::layoutPadding(5.f,9.f)==0.f);
 // Pixel-grid snapping: exact at scale 1, half-pixel steps at 200%.
 assert(dk::snapToPixelGrid(10.4f,1.f)==10.f);
 assert(dk::snapToPixelGrid(10.6f,1.f)==11.f);
 assert(near(dk::snapToPixelGrid(10.3f,2.f),10.5f));
 assert(near(dk::snapToPixelGrid(10.3f,1.25f),10.4f));
 assert(dk::snapToPixelGrid(10.3f,0.f)==10.3f);
 // Vector icon ink: geometry bounds widened by half the stroke.
 const auto widened=dk::widenInkBounds({4.f,4.f,20.f,20.f},1.6f);
 assert(near(widened.left,3.2f)&&near(widened.right,20.8f)&&near(widened.width(),17.6f));
 // Bitmap icon ink: alpha trim finds the real content, ignores border.
 const auto alpha=[](int x,int y){return (x>=3&&x<9&&y>=2&&y<7)?255:0;};
 const auto trimmed=dk::alphaInkBounds(16,16,alpha);
 assert(trimmed.left==3.f&&trimmed.top==2.f&&trimmed.right==9.f&&trimmed.bottom==7.f);
 assert(dk::alphaInkBounds(4,4,[](int,int){return 0;}).empty());
 // Icon+text group: gap is measured ink edge to ink edge.
 const float group=16.f+tab.iconGap+50.f;
 assert(near((102.f-group)/2.f,13.94f)); // tab plate keeps ~14 DIP sides
}
