#ifndef __PHOTOPEAKFITCONFIG_H__
#define __PHOTOPEAKFITCONFIG_H__

#include <array>
#include <string>

#include <PhotoPeakFit/PhotoPeakFitResult.h>

enum class PhotoPeakFitMode { Auto, HighStat, LowStat };
enum class PhotoPeakBackgroundMode { None, Local, Global };
enum class PhotoPeakParameterMode { Free, Fixed, Limited };

struct PhotoPeakParameterControl {
  double value = 0.0;
  PhotoPeakParameterMode mode = PhotoPeakParameterMode::Free;
  double lower = 0.0;
  double upper = 0.0;

  // ============== operator== ==============
  // Purpose: Detect changed fit inputs. Inputs: Another PhotoPeakParameterControl. Outputs: Exact equality.
  bool operator==(const PhotoPeakParameterControl& other) const {
    return value == other.value && mode == other.mode && lower == other.lower && upper == other.upper;
  }
};

struct PhotoPeakFitConfig {
  PhotoPeakFitMode mode = PhotoPeakFitMode::Auto;
  PhotoPeakBackgroundMode background = PhotoPeakBackgroundMode::None;
  std::string rootOptions = "RQSN";
  int backgroundIterations = 20;
  std::string backgroundOptions = "BackDecreasingWindow BackOrder2 nosmoothing";
  double backgroundLow = 0.0;
  double backgroundHigh = 0.0;
  bool relativePosition = false;
  bool relativeFwhm = true;
  std::array<PhotoPeakParameterControl, kPhotoPeakNPars> global{};
  PhotoPeakParameterControl widthScale{1.0, PhotoPeakParameterMode::Free,
                                       0.1, 10.0};
  static constexpr std::array<double, 3> defaultRelativeWidth{3.0, 2.0, 0.0};
  std::array<double, 3> relativeWidth = defaultRelativeWidth; // GF3 F, G, H.

  static PhotoPeakFitConfig Defaults();
  double StartingFwhm(double centroid, std::size_t peakCount) const;
  std::string WidthScaleError() const;
  void Normalize(std::size_t peakCount);

  // ============== operator== ==============
  // Purpose: Detect changed fit inputs. Inputs: Another PhotoPeakFitConfig. Outputs: Exact equality.
  bool operator==(const PhotoPeakFitConfig& other) const {
    return mode == other.mode && background == other.background && rootOptions == other.rootOptions &&
      backgroundIterations == other.backgroundIterations &&
      backgroundOptions == other.backgroundOptions && backgroundLow == other.backgroundLow &&
      backgroundHigh == other.backgroundHigh && relativePosition == other.relativePosition &&
      relativeFwhm == other.relativeFwhm && global == other.global &&
      widthScale == other.widthScale && relativeWidth == other.relativeWidth;
  }
};

#endif
