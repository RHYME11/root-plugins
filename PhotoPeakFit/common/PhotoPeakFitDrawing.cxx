#include "PhotoPeakFitDrawing.h"

#include "PhotoPeakBackground.h"
#include <RootPlugins/detail/RootObjectName.h>
#include <algorithm>
#include <cmath>
#include <TCanvas.h>
#include <TF1.h>
#include <TLegend.h>
#include <TMath.h>
#include <vector>
#include <TH1.h>
#include <TList.h>
#include <TString.h>
#include <TVirtualPad.h>

// ============== RemovePhotoPeakFitObjects ==============
// Purpose: Remove previous minimal PhotoPeakFit curves for one histogram.
// Inputs: Target pad and histogram.
// Outputs: Pad without prior plugin-owned fit functions.
void RemovePhotoPeakFitObjects(TVirtualPad* pad, TH1* hist) {
  if(!pad || !hist || !pad->GetListOfPrimitives())
    return;
  const TString prefix = TString::Format("PhotoPeak_%p_", static_cast<void*>(hist));
  std::vector<TObject*> remove;
  TIter next(pad->GetListOfPrimitives());
  while(TObject* object = next()) {
    if(TString(object->GetName()).BeginsWith(prefix))
      remove.push_back(object);
  }
  for(TObject* object : remove) {
    pad->GetListOfPrimitives()->Remove(object);
    delete object;
  }
}

namespace {

class PhotoPeakBackgroundEvaluator {
  public:
    explicit PhotoPeakBackgroundEvaluator(double midpoint)
      : fMidpoint(midpoint) {
    }

    // ============== PhotoPeakBackgroundEvaluator::operator() ==============
    // Purpose: Evaluate quadratic plus smoothed-step background.
    // Inputs: ROOT x and fitted parameter arrays.
    // Outputs: Background-only function value.
    double operator()(double* x, double* par) const {
      const double fwhm = std::max(par[kPhotoPeakFwhm], 1.0e-12);
      const double sigma = fwhm / 2.35482;
      const double w = (x[0] - par[kPhotoPeakPosition]) /
        (sigma * TMath::Sqrt2());
      const double centered = x[0] - fMidpoint;
      const double background = par[kPhotoPeakA] +
        par[kPhotoPeakB] * centered +
        par[kPhotoPeakC] * centered * centered;
      const double step = par[kPhotoPeakHeight] * par[kPhotoPeakStep] *
        TMath::Erfc(w) / 200.0;
      return background + step;
    }

  private:
    double fMidpoint;
};

// ============== MakeLegend ==============
// Purpose: Match the macro's transparent legend placement and typography.
// Inputs: Target histogram. Outputs: Unpainted centroid-only legend.
TLegend* MakeLegend(TH1* histogram, std::size_t peakCount = 1) {
  const double rows = static_cast<double>(std::max<std::size_t>(peakCount, 1));
  const double height = std::min(0.65, std::max(0.20, 0.045 * rows));
  auto* legend = new TLegend(0.12, 0.90 - height, 0.42, 0.90);
  legend->SetName(TString::Format("PhotoPeak_%p_legend", static_cast<void*>(histogram)));
  legend->SetBorderSize(0);
  legend->SetFillStyle(0);
  legend->SetTextSize(std::min(0.035, 0.8 * height / rows));
  return legend;
}

// ============== PreparePlot ==============
// Purpose: Restore the fitted baseline and style the total curve.
// Inputs: Selected target, residual fit and estimate. Outputs: Display curve.
TF1* PreparePlot(TVirtualPad* pad, TH1* hist, TF1* total,
  const PhotoPeakBackgroundEstimate& estimate, int width) {
  pad->cd();
  RemovePhotoPeakFitObjects(pad, hist);
  DrawPhotoPeakBackground(pad, hist, estimate);
  total = RestorePhotoPeakBackground(total, estimate);
  total->SetName(TString::Format("PhotoPeak_%p_total_fit", static_cast<void*>(hist)));
  total->SetLineColor(kRed);
  total->SetLineWidth(width);
  total->SetNpx(2000);
  return total;
}

} // namespace

// ============== DrawSinglePeak ==============
// Purpose: Draw the single-peak fit. Inputs: Target, fit and estimate. Outputs: Updated pad.
void DrawSinglePeak(TVirtualPad* pad, TH1* hist, TF1* total,
  const PhotoPeakBackgroundEstimate& estimate, const PhotoPeakFitResult& output) {
  TVirtualPad* targetPad = pad ? pad : gPad;
  if(!targetPad) {
    const auto name = RootPluginDetail::AvailableObjectName("PhotoPeak_canvas");
    targetPad = new TCanvas(name.c_str(), "PhotoPeak_canvas", 900, 650);
    hist->Draw();
  }
  const double fitLow = total->GetXmin(), fitHigh = total->GetXmax();
  const double midpoint = 0.5 * (fitLow + fitHigh);
  total = PreparePlot(targetPad, hist, total, estimate, 3);
  total->SetLineStyle(1);
  auto backgroundEvaluator = [midpoint, estimate](double* x, double* par) {
    return PhotoPeakBackgroundEvaluator(midpoint)(x, par) + PhotoPeakBackgroundAt(estimate, x[0]);
  };
  auto* background = new TF1(
    TString::Format("PhotoPeak_%p_background_fit",
                    static_cast<void*>(hist)).Data(),
    backgroundEvaluator, fitLow, fitHigh,
    kPhotoPeakNPars);
  for(int index = 0; index < kPhotoPeakNPars; ++index)
    background->SetParameter(index, output.parameters[index]);
  background->SetLineColor(kBlack);
  background->SetLineStyle(2);
  background->SetLineWidth(3);
  // Bin-scale sampling avoids sharp miter artifacts on a stepped estimate.
  background->SetNpx(estimate.histogram ? std::max(20, output.fitBins) : 2000);

  total->Draw("same");
  background->Draw("same");

  auto* legend = MakeLegend(hist);
  legend->AddEntry(total,
    TString::Format("%.3f", output.parameters[kPhotoPeakPosition]).Data(), "l");
  legend->Draw();

  targetPad->Modified();
  targetPad->Update();
}

// ============== DrawMultiplePeaks ==============
// Purpose: Draw fitted components. Inputs: Target, fit, estimate and model flags. Outputs: Updated pad.
void DrawMultiplePeaks(TVirtualPad* pad, TH1* hist, TF1* total,
  const PhotoPeakBackgroundEstimate& estimate, const PhotoPeakFitResult& output,
  bool useStep, bool useTail) {
  TVirtualPad* targetPad = pad ? pad : gPad;
  if(!targetPad) {
    delete total;
    return;
  }
  const double low = total->GetXmin(), high = total->GetXmax();
  const double midpoint = 0.5 * (low + high);
  total = PreparePlot(targetPad, hist, total, estimate, 4);
  total->Draw("same");
  auto* legend = MakeLegend(hist, output.peaks.size());
  const auto& parameters = output.parameters;
  auto backgroundEvaluator = [midpoint, useStep, parameters, peaks = output.peaks, estimate]
    (double* x, double*) {
      const double centered = x[0] - midpoint;
      double value = parameters[kPhotoPeakA] + parameters[kPhotoPeakB] * centered +
        parameters[kPhotoPeakC] * centered * centered;
      if(useStep) {
        for(const auto& peak : peaks) {
          const double sigma = std::max(peak.fwhm, 1.0e-12) / 2.35482;
          const double w = (x[0] - peak.centroid) / (sigma * TMath::Sqrt2());
          value += peak.height * parameters[kPhotoPeakStep] * TMath::Erfc(w) / 200.0;
        }
      }
      return value + PhotoPeakBackgroundAt(estimate, x[0]);
    };
  auto* background = new TF1(TString::Format(
    "PhotoPeak_%p_background_fit", static_cast<void*>(hist)).Data(),
    backgroundEvaluator, low, high, 0);
  background->SetLineColor(kBlack);
  background->SetLineStyle(9);
  background->SetLineWidth(4);
  background->SetNpx(estimate.histogram ? std::max(20, output.fitBins) : 2000);
  background->Draw("same");
  for(std::size_t index = 0; index < output.peaks.size(); ++index) {
    const auto& peak = output.peaks[index];
    const int colors[] = {kBlue + 1, kGreen + 2, kMagenta + 1, kCyan + 2,
      kOrange + 7, kViolet + 1, kAzure + 7, kSpring + 5, kPink + 7, kTeal + 3};
    const int color = colors[index % 10];
    auto componentEvaluator = [peak, useTail, parameters, backgroundEvaluator]
      (double* x, double*) {
        const double position = peak.centroid;
        const double fwhm = std::max(peak.fwhm, 1.0e-12);
        const double sigma = fwhm / 2.35482;
        const double w = (x[0] - position) /
          (sigma * TMath::Sqrt2());
        const double gaussian = std::exp(-w * w);
        double skew = 0.0;
        if(useTail) {
          const double beta = std::max(
            parameters[kPhotoPeakBeta], 1.0e-12);
          const double y = fwhm / (beta * 3.33021838);
          const double argument = (x[0] - position) / beta;
          if(std::fabs(argument) <= 700.0) {
            skew = std::exp(argument) * TMath::Erfc(w + y) /
              std::max(TMath::Erfc(y), 1.0e-300);
          }
        }
        const double fraction = parameters[kPhotoPeakR] / 100.0;
        return backgroundEvaluator(x, nullptr) + peak.height *
          ((1.0 - fraction) * gaussian + fraction * skew);
      };
    auto* component = new TF1(TString::Format(
      "PhotoPeak_%p_component_%zu", static_cast<void*>(hist), index).Data(),
      componentEvaluator, low, high, 0);
    component->SetLineColor(color);
    component->SetLineWidth(2);
    component->SetNpx(2000);
    component->Draw("same");
    legend->AddEntry(component,
      TString::Format("%.3f", peak.centroid).Data(), "l");
  }
  legend->Draw();
  targetPad->Modified();
  targetPad->Update();
}
