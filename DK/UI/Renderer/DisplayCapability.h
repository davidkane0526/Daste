#pragma once
#include <cstdint>
namespace dk::display {
enum class OutputColor { Unknown, SDR, HDR10, Other };
struct Capability {
 bool topologyKnown=false,advancedKnown=false,advancedSupported=false,advancedEnabled=false;
 bool whiteKnown=false;
 std::uint32_t whiteLevel=0,bitsPerColor=0;
 OutputColor color=OutputColor::Unknown;
 // Windows reports reference white in thousandths of 80 nits.
 float whiteNits()const noexcept{return whiteKnown?static_cast<float>(whiteLevel)*0.08f:0.f;}
 bool hdrOutput()const noexcept{return color==OutputColor::HDR10;}
 // A future FP16 path may use this conservative eligibility policy; not yet an active renderer.
 bool eligibleForHdr()const noexcept{return topologyKnown&&advancedKnown&&advancedSupported&&advancedEnabled&&hdrOutput()&&whiteKnown&&whiteLevel>0&&bitsPerColor>=10;}
};
}
