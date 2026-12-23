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

  // ============== operator== ==============
  // Purpose: Detect changed fit inputs. Inputs: Another PhotoPeakSeed. Outputs: Exact equality.
  bool operator==(const PhotoPeakSeed& other) const {
    return id == other.id && centroid == other.centroid && height == other.height && fwhm == other.fwhm;
  }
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

  // ============== operator== ==============
  // Purpose: Detect changed fit inputs. Inputs: Another PhotoPeakFitRequest. Outputs: Exact equality.
  bool operator==(const PhotoPeakFitRequest& other) const {
    return fitLow == other.fitLow && fitHigh == other.fitHigh &&
      peaks == other.peaks && config == other.config;
  }
};

#endif
