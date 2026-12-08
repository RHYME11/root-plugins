#include <PhotoPeakFit/PhotoPeakFitConfig.h>

#include <algorithm>
#include <cmath>

// ============== PhotoPeakFitConfig::Defaults ==============
// Purpose: Build defaults matching the PhotoPeak macro configuration.
// Inputs: None.
// Outputs: Normalized default parameter controls.
PhotoPeakFitConfig PhotoPeakFitConfig::Defaults() {
  PhotoPeakFitConfig config;
  return config;
}

// ============== PhotoPeakFitConfig::StartingFwhm ==============
// Purpose: Evaluate the GF3 starting-width curve in histogram axis units.
// Inputs: Centroid and peak count. Outputs: Independent or relative reference FWHM.
double PhotoPeakFitConfig::StartingFwhm(double centroid, std::size_t peakCount) const {
  if(peakCount < 2 || !relativeFwhm)
    return std::sqrt(std::max(9.0 + 0.004 * centroid, 1.0e-12));
  const auto [f, g, h] = relativeWidth;
  const double x = centroid / 1000.0;
  const double hx = h * x;
  return std::sqrt(std::max(f * f + g * g * x + hx * hx, 1.0e-12));
}

// ============== PhotoPeakFitConfig::Normalize ==============
// Purpose: Enforce mode and relative-parameter invariants.
// Inputs: Number of configured peak seeds.
// Outputs: Self-consistent configuration.
void PhotoPeakFitConfig::Normalize(std::size_t peakCount) {
  if(peakCount < 2) {
    relativePosition = false;
    relativeFwhm = false;
  }
  auto& r = global[kPhotoPeakR];
  auto& beta = global[kPhotoPeakBeta];
  if(r.mode == PhotoPeakParameterMode::Fixed && r.value == 0.0) {
    beta.value = 0.0;
    beta.mode = PhotoPeakParameterMode::Fixed;
  }
  if(widthScale.lower > widthScale.upper)
    std::swap(widthScale.lower, widthScale.upper);
  if(mode == PhotoPeakFitMode::LowStat) {
    global[kPhotoPeakR] = {0.0, PhotoPeakParameterMode::Fixed, 0.0, 0.0};
    global[kPhotoPeakBeta] = {0.0, PhotoPeakParameterMode::Fixed, 0.0, 0.0};
    global[kPhotoPeakStep] = {0.0, PhotoPeakParameterMode::Fixed, 0.0, 0.0};
    global[kPhotoPeakC] = {0.0, PhotoPeakParameterMode::Fixed, 0.0, 0.0};
  }
}
