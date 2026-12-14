#pragma once
#include <cstdint>
namespace dk::display {
enum class OutputColor { Unknown, SDR, HDR10, Other };
// Numeric values are also emitted by the opt-in physical acceptance collector.
// Unknown includes systems without the separate HDR/WCG CCD query.
enum class HdrSignal : std::uint32_t { Unknown=1, Unsupported, WideOnly, Limited, Off, Inactive, Active };
struct Capability {
 bool topologyKnown=false,advancedKnown=false,advancedSupported=false,advancedEnabled=false;
 bool whiteKnown=false;
 std::uint32_t whiteLevel=0,bitsPerColor=0;
 OutputColor color=OutputColor::Unknown;
 HdrSignal signal=HdrSignal::Unknown;
 // WinGDI DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2.value and activeColorMode.
 // User preference, active Advanced Color and an HDR signal are distinct.
 void advancedColor2(std::uint32_t flags,std::uint32_t mode)noexcept{
  constexpr std::uint32_t supported=1,active=2,limited=8,hdr=16,hdrEnabled=32,wcg=64,hdrMode=2;
  advancedKnown=true;advancedSupported=(flags&supported)!=0;advancedEnabled=(flags&active)!=0;
  if(!(flags&hdr))signal=(flags&wcg)?HdrSignal::WideOnly:HdrSignal::Unsupported;
  else if(advancedSupported&&advancedEnabled&&mode==hdrMode)signal=HdrSignal::Active;
  else if(flags&limited)signal=HdrSignal::Limited;
  else if((flags&hdrEnabled)||mode>=hdrMode)signal=HdrSignal::Inactive;
  else signal=HdrSignal::Off;
 }
 // Windows reports reference white in thousandths of 80 nits.
 float whiteNits()const noexcept{return whiteKnown?static_cast<float>(whiteLevel)*0.08f:0.f;}
 bool hdrOutput()const noexcept{return color==OutputColor::HDR10;}
 // On older Windows keep the conservative legacy gate. Newer CCD and DXGI
 // must agree; WCG alone and a requested but inactive HDR mode are not HDR.
 bool eligibleForHdr()const noexcept{
  return (signal==HdrSignal::Unknown||signal==HdrSignal::Active)&&topologyKnown&&advancedKnown&&
   advancedSupported&&advancedEnabled&&hdrOutput()&&whiteKnown&&whiteLevel>0&&bitsPerColor>=10;
 }
};
}
