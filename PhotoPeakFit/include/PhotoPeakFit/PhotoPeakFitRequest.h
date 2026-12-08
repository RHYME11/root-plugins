#ifndef __PHOTOPEAKFITREQUEST_H__
#define __PHOTOPEAKFITREQUEST_H__

#include <cstdint>
#include <vector>

#include <PhotoPeakFit/PhotoPeakFitConfig.h>

struct PhotoPeakSeed {
  PhotoPeakParameterControl centroid;
  PhotoPeakParameterControl height;
  PhotoPeakParameterControl fwhm;
  std::uint64_t id = 0; // Session identity; ignored by the numerical fitter.
};

struct PhotoPeakFitRequest {
  double fitLow = 0.0;
  double fitHigh = 0.0;
  std::vector<PhotoPeakSeed> peaks;
  PhotoPeakFitConfig config = PhotoPeakFitConfig::Defaults();

  // ============== RecalculateRelativeWidths ==============
  // Purpose: Apply the current resolution curve to every relative-width seed.
  // Inputs: Current peak centroids and F, G, H. Outputs: Updated reference widths.
  void RecalculateRelativeWidths() {
    if(!config.relativeFwhm || peaks.size() < 2)
      return;
    for(auto& peak : peaks)
      peak.fwhm.value = config.StartingFwhm(peak.centroid.value, peaks.size());
  }
};

#endif
