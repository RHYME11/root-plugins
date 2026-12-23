#ifndef PHOTOPEAK_PARAMETER_LAYOUT_H
#define PHOTOPEAK_PARAMETER_LAYOUT_H

#include <PhotoPeakFit/PhotoPeakFitResult.h>

namespace PeakLayout {
inline constexpr int globalOrder[] = {
  kPhotoPeakR, kPhotoPeakBeta, kPhotoPeakStep, kPhotoPeakA, kPhotoPeakB, kPhotoPeakC
};
inline constexpr const char* names[] = {"A", "B", "C", "R", "BETA", "STEP", "WSCALE"};
inline constexpr int widthScaleIndex = kPhotoPeakStep + 1;
inline constexpr int peakBase = widthScaleIndex + 1;
inline constexpr int stride = 3;
static_assert(std::size(globalOrder) == widthScaleIndex && std::size(names) == peakBase);

// ============== Position ==============
// Purpose: Locate the P/W/H triplet. Inputs: Zero-based peak. Outputs: First TF1 index.
constexpr int Position(int i) { return peakBase + stride * i; }

} // namespace PeakLayout
#endif
