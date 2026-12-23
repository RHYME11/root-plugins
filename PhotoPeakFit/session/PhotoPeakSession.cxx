#include <PhotoPeakFit/PhotoPeakSession.h>

#include <RootPlugins/detail/HistogramSnapshot.h>
#include <RootPlugins/detail/HistogramPreview.h>
#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

#include <Buttons.h>
#include <KeySymbols.h>
#include <TCanvas.h>
#include <TDirectory.h>
#include <TH1.h>
#include <TList.h>
#include <TROOT.h>
#include <TVirtualFitter.h>
#include <TVirtualPad.h>

#include <PhotoPeakFit/PhotoPeakControlWindow.h>
#include <PhotoPeakFit/PhotoPeakRoot.h>
#include <PhotoPeakFit/detail/PhotoPeakRootController.h>
#include <PhotoPeakFit/PhotoPeakFitter.h>

#include "PhotoPeakDrawController.h"
#include "PhotoPeakMarkerController.h"
#include "PhotoPeakTarget.h"
#include "PhotoPeakBackground.h"

namespace {

// ============== ExtractionPreview ==============
// Purpose: Share a preview across this plugin's windows. Inputs: None. Outputs: Process-local owner.
RootPluginDetail::HistogramPreview& ExtractionPreview() {
  static RootPluginDetail::HistogramPreview preview;
  return preview;
}

// ============== RestoreHistogramData ==============
// Purpose: Restore bins while retaining the live object's ROOT identity and owner.
// Inputs: Drawn target and saved spectrum. Outputs: Updated data at the original address.
void RestoreHistogramData(TH1& target, const TH1& source) {
  const std::string name = target.GetName();
  const auto id = target.GetUniqueID();
  const bool referenced = target.TestBit(TObject::kIsReferenced);
  const bool padOwned = target.TestBit(TObject::kCanDelete);
  auto* owner = target.GetDirectory();
  TDirectory::TContext directory(nullptr);
  source.Copy(target);
  target.SetName(name.c_str());
  target.SetDirectory(owner);
  target.SetUniqueID(id);
  target.SetBit(TObject::kIsReferenced, referenced);
  target.SetBit(TObject::kCanDelete, padOwned);
  target.SetBit(TObject::kMustCleanup);
}

// ============== ReleaseSessionFitter ==============
// Purpose: Release ROOT's retained fitter when it belongs to this session.
// Inputs: Session histogram.
// Outputs: Cleared global fitter without affecting unrelated ROOT fits.
void ReleaseSessionFitter(TH1* histogram) {
  if(!histogram)
    return;
  TVirtualFitter* fitter = TVirtualFitter::GetFitter();
  if(!fitter || fitter->GetObjectFit() != histogram)
    return;
  TVirtualFitter::SetFitter(nullptr);
  delete fitter;
}

// ============== MakeRefitRequest ==============
// Purpose: Use physical fitted peak values as the next seeds without changing relative constraints.
// Inputs: Original request and returned estimates. Outputs: Complete valid controls or no update.
bool MakeRefitRequest(const PhotoPeakFitRequest& input, const PhotoPeakFitResult& result,
  PhotoPeakFitRequest& next) {
  if(result.model.empty() || result.peaks.size() != input.peaks.size() ||
     result.peaks.empty() || (result.status != 0 && result.ndf <= 0))
    return false;
  const double scale = result.relativeFwhm ? result.widthScale : 1.0;
  if(!std::isfinite(scale) || scale <= 0.0)
    return false;
  auto validControl = [](const PhotoPeakParameterControl& control, bool useLimits = true) {
    return std::isfinite(control.value) && std::isfinite(control.lower) && std::isfinite(control.upper) &&
      (!useLimits || control.mode != PhotoPeakParameterMode::Limited ||
       (control.lower < control.upper && control.value >= control.lower && control.value <= control.upper));
  };
  next = input;
  for(std::size_t index = 0; index < next.peaks.size(); ++index) {
    auto& seed = next.peaks[index];
    const auto& peak = result.peaks[index];
    // Secondary positions follow the reference peak; their inactive limits move with it.
    if(input.config.relativePosition && index > 0) {
      const double shift = peak.centroid - seed.centroid.value;
      seed.centroid.lower += shift;
      seed.centroid.upper += shift;
    }
    if(result.relativeFwhm) {
      seed.fwhm.lower *= scale;
      seed.fwhm.upper *= scale;
    }
    seed.centroid.value = peak.centroid;
    seed.height.value = peak.height;
    seed.fwhm.value = peak.fwhm;
    if(!validControl(seed.centroid) || !validControl(seed.height) || !validControl(seed.fwhm, !result.relativeFwhm) ||
       peak.height < 0.0 || peak.fwhm <= 0.0)
      return false;
  }
  if(result.relativeFwhm) {
    // New reference widths already include the fitted scale; preserve the same physical limits.
    next.config.widthScale.value = 1.0;
    next.config.widthScale.lower /= scale;
    next.config.widthScale.upper /= scale;
  }
  return validControl(next.config.widthScale);
}

} // namespace

// ============== PhotoPeakSession::PhotoPeakSession ==============
// Purpose: Create one PhotoPeak application-overlay session for a pad.
// Inputs: Owner canvas, event pad, and target histogram.
// Outputs: Initialized session and non-modal control window.
PhotoPeakSession::PhotoPeakSession(TCanvas* canvas, TVirtualPad* pad, TH1* histogram, bool createWindow)
  : fManaged(!createWindow),
    fCanvas(canvas),
    fPad(pad),
    fHistogram(histogram) {
  fMarkers = std::make_unique<PhotoPeakMarkerController>(fPad, fHistogram);
  fDrawing = std::make_unique<PhotoPeakDrawController>(fPad, fHistogram);
  if(fHistogram) {
    fOriginalHistogram = RootPluginDetail::CopyHistogramData(*fHistogram);
    const int first = fHistogram->GetXaxis()->GetFirst();
    const int last = fHistogram->GetXaxis()->GetLast();
    fState.request.fitLow = fHistogram->GetXaxis()->GetBinLowEdge(first);
    fState.request.fitHigh = fHistogram->GetXaxis()->GetBinUpEdge(last);
    fState.request.config.backgroundLow = fState.request.fitLow;
    fState.request.config.backgroundHigh = fState.request.fitHigh;
    fState.request.config.global[kPhotoPeakR] = {
      10.0, PhotoPeakParameterMode::Limited, 0.0, 100.0};
    fState.request.config.global[kPhotoPeakBeta] = {
      0.0, PhotoPeakParameterMode::Limited, 1.0e-6,
      std::max(fState.request.fitHigh - fState.request.fitLow, 1.0)};
    fState.request.config.global[kPhotoPeakStep] = {
      0.25, PhotoPeakParameterMode::Limited, 0.0, 100.0};
  }
  if(createWindow && !gROOT->IsBatch()) {
    fWindow = std::make_unique<PhotoPeakControlWindow>(this);
    fWindow->Show();
  }
}

PhotoPeakSession::~PhotoPeakSession() {
  Abandon();
}

// ============== PhotoPeakSession::HandleEvent ==============
// Purpose: Apply fit tools after ROOT handles native input.
// Inputs: Pad-local coordinates and key/button identity. Outputs: Updated session.
bool PhotoPeakSession::HandleEvent(const PhotoPeakInputEvent& event) {
  if(!ValidateTarget() || fState.fitting)
    return true;
  if(event.type == kKeyPress) {
    switch(event.code) {
      case kKey_f:
      case kKey_Return:
      case kKey_Enter: Fit(); break;
      case kKey_x: ExtractHistogram(); break;
      case kKey_n: Clean(); break;
      case kKey_w: Rebin(false); break;
      case kKey_q: Rebin(true); break;
      case kKey_b: ShowBackground(); break;
      case kKey_o: Unzoom(); break;
      case kKey_F9:
        fCanvas->SetCrosshair(!fCanvas->HasCrosshair());
        fCanvas->Modified();
        fCanvas->Update();
        break;
      case kKey_l:
        fPad->SetLogy(!fPad->GetLogy());
        fPad->Update();
        break;
      case kKey_d:
      case kKey_Delete: RemoveSelectedPeak(); break;
      case kKey_Escape: SetInteraction(PhotoPeakInteraction::Browse); break;
      default: break;
    }
    return true;
  }
  if(event.type == kArrowKeyPress) {
    if(event.code == kKey_Left)
      Pan(-1);
    else if(event.code == kKey_Right)
      Pan(1);
    return true;
  }
  if(event.type == kButton1Up) {
    const bool dragging = fDraggingRange >= 0 || fDraggingPeak != 0;
    CancelDrag();
    if(dragging)
      RefreshMarkers();
    return true;
  }
  if(fState.interaction == PhotoPeakInteraction::Browse)
    return true;
  if(event.type == kButton1Down || event.type == kButton1Shift) {
    if(!event.inPlot || !CommitPending())
      return true;
    CancelDrag();
    fDragStart = event.px;
    const double tolerance = std::fabs(fPad->PadtoX(fPad->AbsPixeltoX(event.px + 7)) -
      fPad->PadtoX(fPad->AbsPixeltoX(event.px)));
    const bool rangeTool = event.type == kButton1Shift;
    if(fState.rangeVisible && !rangeTool) {
      if(std::fabs(event.x - fState.request.fitLow) <= tolerance)
        fDraggingRange = 0;
      else if(std::fabs(event.x - fState.request.fitHigh) <= tolerance)
        fDraggingRange = 1;
      if(fDraggingRange >= 0)
        return true;
    }
    if(rangeTool) {
      fDraggingRange = fRangeClicks++ % 2;
      SetRange(fDraggingRange == 0 ? event.x : fState.request.fitLow,
        fDraggingRange == 1 ? event.x : fState.request.fitHigh);
    } else {
      const auto found = std::min_element(fState.request.peaks.begin(),
        fState.request.peaks.end(), [&](const PhotoPeakSeed& a, const PhotoPeakSeed& b) {
          return std::fabs(a.centroid.value - event.x) < std::fabs(b.centroid.value - event.x);
        });
      if(found != fState.request.peaks.end() &&
         std::fabs(found->centroid.value - event.x) <= tolerance)
        SelectPeak(found->id);
      else
        AddPeak(event.x);
      fDraggingPeak = fState.selectedPeak;
    }
    return true;
  }
  if((event.type == kButton1Motion || event.type == kButton1ShiftMotion) &&
     event.inPlot && std::abs(event.px - fDragStart) >= 3) {
    if(fDraggingRange >= 0) {
      double low = fDraggingRange == 0 ? event.x : fState.request.fitLow;
      double high = fDraggingRange == 1 ? event.x : fState.request.fitHigh;
      if(low > high) {
        std::swap(low, high);
        fDraggingRange = 1 - fDraggingRange;
      }
      SetRange(low, high);
    } else if(fDraggingPeak) {
      auto request = fState.request;
      for(auto& peak : request.peaks) {
        if(peak.id == fDraggingPeak) {
          peak.centroid.value = event.x;
          if(peak.centroid.mode == PhotoPeakParameterMode::Limited)
            peak.centroid.value = std::clamp(event.x, peak.centroid.lower, peak.centroid.upper);
        }
      }
      ReplaceRequest(request);
    }
  }
  return true;
}

// ============== PhotoPeakSession::ValidateTarget ==============
// Purpose: Reject removed pads or histograms before GUI and event commands.
// Inputs: Borrowed canvas, pad, and target identities.
// Outputs: True for a live session; otherwise safely released resources.
bool PhotoPeakSession::ValidateTarget() {
  if(fState.closed)
    return false;
  if(IsPhotoPeakPadAlive(fCanvas, fPad) &&
     IsPhotoPeakTargetDrawn(fPad, fHistogram))
    return true;
  Abandon();
  return false;
}

// ============== PhotoPeakSession::DetachTarget ==============
// Purpose: Forget a pad or canvas that is already being destroyed.
// Inputs: None.
// Outputs: Closed session without accessing the removed drawing hierarchy.
void PhotoPeakSession::DetachTarget() {
  ReleaseSessionFitter(fHistogram);
  fCanvas = nullptr;
  fPad = nullptr;
  fHistogram = nullptr;
  Abandon();
}

// ============== PhotoPeakSession::Abandon ==============
// Purpose: Release session resources without dereferencing a removed histogram.
// Inputs: Borrowed identities; target membership is not required.
// Outputs: Empty closed session and safely scheduled control-window deletion.
void PhotoPeakSession::Abandon() {
  if(fState.closed)
    return;
  PhotoPeakRootController::Instance().ParkEditor(this);
  fState.closed = true;
  ReleaseSessionFitter(fHistogram);
  if(IsPhotoPeakPadAlive(fCanvas, fPad)) {
    if(fMarkers)
      fMarkers->Clear();
    if(fDrawing)
      fDrawing->CleanFitObjects();
    RemovePhotoPeakBackground(fPad, fHistogram);
    fPad->Modified();
  }
  if(fWindow) {
    auto* window = fWindow.release();
    window->DetachSession();
    window->DeleteWindow();
  }
  fOriginalHistogram.reset();
  fMarkers.reset();
  fDrawing.reset();
  fState = PhotoPeakSessionState{};
  fState.closed = true;
  fCanvas = nullptr;
  fPad = nullptr;
  fHistogram = nullptr;
}

// ============== PhotoPeakSession::ExitMode ==============
// Purpose: Discard a complete interactive session.
// Inputs: None.
// Outputs: Closed session with all PhotoPeak resources released.
void PhotoPeakSession::ExitMode() {
  Abandon();
  if(fManaged) PhotoPeakRootController::Instance().Poll(true);
}

// ============== PhotoPeakSession::RaiseWindow ==============
// Purpose: Raise the existing panel without replacing drafts.
// Inputs: None. Outputs: Visible control window for a valid target.
void PhotoPeakSession::RaiseWindow() {
  if(!ValidateTarget())
    return;
  if(fWindow)
    fWindow->Show();
}

// ============== PhotoPeakSession::CommitPending ==============
// Purpose: Share draft submission between GUI and canvas actions.
// Inputs: Current window. Outputs: True when all pending edits are valid.
bool PhotoPeakSession::CommitPending() {
  return !fState.closed && !fState.fitting && (!fWindow || fWindow->CommitEdits());
}

// ============== PhotoPeakSession::SetStatus ==============
// Purpose: Report an operation outcome in the control window.
// Inputs: English message. Outputs: Updated status.
void PhotoPeakSession::SetStatus(const std::string& message) {
  fState.status = fState.sourceOutOfDate ? "SOURCE OUT OF DATE: " + fState.sourceMessage + " " + message : message;
  RefreshGui();
}

// ============== PhotoPeakSession::ValidateRequest ==============
// Purpose: Reject invalid inputs before fitting or accepting edits.
// Inputs: Requested parameters. Outputs: Validity and an actionable status.
bool PhotoPeakSession::ValidateRequest(const PhotoPeakFitRequest& request) {
  auto fail = [&](const std::string& message) {
    SetStatus(message);
    return false;
  };
  const double minimum = fHistogram->GetXaxis()->GetXmin();
  const double maximum = fHistogram->GetXaxis()->GetXmax();
  const bool relative = request.config.relativeFwhm && request.peaks.size() > 1;
  const auto [f, g, h] = request.config.relativeWidth;
  if(relative && (!std::isfinite(f) || !std::isfinite(g) || !std::isfinite(h) || f <= 0 || g < 0 || h < 0))
    return fail("Starting FWHM: enter finite F > 0, G >= 0 and H >= 0.");
  if(!std::isfinite(request.fitLow) || !std::isfinite(request.fitHigh) ||
     request.fitLow >= request.fitHigh || request.fitLow < minimum || request.fitHigh > maximum)
    return fail("Fit range: require histogram minimum <= Low < High <= maximum.");
  auto validControl = [&](const PhotoPeakParameterControl& control, const std::string& label, bool useLimits = true) {
    if(!std::isfinite(control.value) || !std::isfinite(control.lower) || !std::isfinite(control.upper))
      return fail(label + ": enter finite values.");
    if(control.mode == PhotoPeakParameterMode::Limited &&
       (control.lower >= control.upper || (useLimits && (control.value < control.lower || control.value > control.upper))))
      return fail(label + ": require Lower < Upper and a value within the limits.");
    return true;
  };
  for(const auto& peak : request.peaks) {
    const std::string label = "Peak " + std::to_string(peak.id);
    if(!validControl(peak.centroid, label + " centroid") ||
       !validControl(peak.height, label + " height") ||
       !validControl(peak.fwhm, label + " FWHM", !relative))
      return false;
    if(peak.centroid.value < request.fitLow || peak.centroid.value > request.fitHigh)
      return fail(label + ": centroid must be inside the fit range.");
    if(peak.fwhm.value <= 0.0 || peak.height.value < 0.0)
      return fail(label + ": require FWHM > 0 and height >= 0.");
  }
  auto effective = request.config;
  effective.Normalize(request.peaks.size());
  const int parameters[] = {kPhotoPeakR, kPhotoPeakBeta, kPhotoPeakStep, kPhotoPeakA, kPhotoPeakB, kPhotoPeakC};
  const char* names[] = {"R", "BETA", "STEP", "A", "B", "C"};
  for(int index = 0; index < 6; ++index) {
    if(parameters[index] == kPhotoPeakBeta && request.peaks.empty() &&
       effective.global[kPhotoPeakBeta].value == 0.0)
      continue;
    if(!validControl(effective.global[parameters[index]], names[index]))
      return false;
  }
  if(relative) {
    const auto error = request.config.WidthScaleError();
    if(!error.empty())
      return fail(error);
  }
  if(request.config.backgroundIterations < 1)
    return fail("Background iterations: enter a positive integer.");
  if(request.config.background == PhotoPeakBackgroundMode::Local &&
     (!std::isfinite(request.config.backgroundLow) || !std::isfinite(request.config.backgroundHigh) ||
      request.config.backgroundLow >= request.config.backgroundHigh ||
      request.config.backgroundLow < minimum || request.config.backgroundHigh > maximum))
    return fail("Local background range: require minimum <= Low < High <= maximum.");
  return true;
}

// ============== PhotoPeakSession::Fit ==============
// Purpose: Fit a validated snapshot and synchronize usable peak estimates for refinement.
// Inputs: Committed user settings. Outputs: Result, input snapshot and drawings.
void PhotoPeakSession::Fit() {
  if(fState.sourceOutOfDate) {
    SetStatus("Reopen PhotoPeakFit from MatrixGate to refresh this spectrum snapshot."); return;
  }
  if(!ValidateTarget() || !CommitPending() || !ValidateRequest(fState.request))
    return;
  if(fState.request.peaks.empty()) {
    SetStatus("Select at least one initial peak before fitting.");
    return;
  }
  TVirtualPad::TContext context(fPad);
  fState.fitting = true;
  SetStatus("Fitting...");
  const auto snapshot = fState.request;
  const auto revision = fState.revision;
  auto result = PhotoPeakFitter::Fit(fHistogram, snapshot, fPad, true);
  if(!ValidateTarget())
    return;
  fState.fitting = false;
  fState.fittedRequest = snapshot;
  fState.result = std::move(result);
  fState.hasResult = true;
  fState.resultRevision = revision;
  fState.fittedRebinFactor = fState.rebinFactor;
  PhotoPeakFitRequest next;
  const bool synchronized = MakeRefitRequest(snapshot, fState.result, next);
  if(synchronized) {
    fState.request = std::move(next);
    SortPeaks();
    fState.resultRevision = ++fState.revision;
    RefreshMarkers();
  }
  SetStatus(!fState.result.message.empty() ? fState.result.message :
    fState.result.status == 0 ? (synchronized ? "Fit completed. Peak values updated for the next fit." :
      "Fit completed, but peak estimates could not be copied. Previous starting values retained.") :
    synchronized ? "Fit did not converge. Peak estimates copied for refinement; inspect Results." :
    "Fit failed or returned unusable estimates. Previous starting values retained.");
  if(synchronized && fWindow)
    fWindow->Refresh(true);
}

// ============== PhotoPeakSession::Changed ==============
// Purpose: Invalidate drawings while keeping inspectable previous results.
// Inputs: Changed request or binning. Outputs: New input revision.
void PhotoPeakSession::Changed() {
  ++fState.revision;
  ReleaseSessionFitter(fHistogram);
  if(fDrawing)
    fDrawing->CleanFitObjects();
  fState.status = fState.hasResult ? "Input changed. Refit required; previous results are out of date." :
    "Input updated. Ready to fit.";
}

// ============== PhotoPeakSession::CancelDrag ==============
// Purpose: End one mouse gesture without deleting a peak.
// Inputs: None. Outputs: Idle drag state.
void PhotoPeakSession::CancelDrag() {
  fDraggingRange = -1;
  fDraggingPeak = 0;
}

// ============== PhotoPeakSession::Clean ==============
// Purpose: Discard selections, drafts and results while retaining fit options.
// Inputs: Current target. Outputs: Clean canvas and empty session input.
void PhotoPeakSession::Clean() {
  if(!ValidateTarget() || fState.fitting)
    return;
  TVirtualPad::TContext context(fPad);
  Changed();
  if(fMarkers)
    fMarkers->Clear();
  RemovePhotoPeakBackground(fPad, fHistogram);
  fState.request.peaks.clear();
  fNextPeakId = 1;
  fState.selectedPeak = 0;
  fState.rangeVisible = false;
  fState.hasResult = false;
  fState.result = PhotoPeakFitResult{};
  fState.fittedRequest = PhotoPeakFitRequest{};
  const auto* axis = fHistogram->GetXaxis();
  fState.request.fitLow = axis->GetBinLowEdge(axis->GetFirst());
  fState.request.fitHigh = axis->GetBinUpEdge(axis->GetLast());
  fRangeClicks = 0;
  CancelDrag();
  fState.status = (fState.sourceOutOfDate ? "SOURCE OUT OF DATE: " + fState.sourceMessage + " " : "") +
    "Selections and results cleared. Fit settings and binning retained.";
  if(fWindow)
    fWindow->Refresh(true);
  fPad->Modified();
  fPad->Update();
}

// ============== PhotoPeakSession::SetRange ==============
// Purpose: Set mouse-selected bounds without silently deleting excluded peaks.
// Inputs: Bounds in histogram coordinates. Outputs: Range and synchronized markers.
void PhotoPeakSession::SetRange(double low, double high) {
  if(!ValidateTarget() || !CommitPending() || !std::isfinite(low) || !std::isfinite(high))
    return;
  if(low > high)
    std::swap(low, high);
  low = std::max(low, fHistogram->GetXaxis()->GetXmin());
  high = std::min(high, fHistogram->GetXaxis()->GetXmax());
  if(low >= high)
    return;
  const bool changed = low != fState.request.fitLow || high != fState.request.fitHigh;
  if(changed)
    Changed();
  fState.request.fitLow = low;
  fState.request.fitHigh = high;
  fState.rangeVisible = true;
  RefreshMarkers();
  RefreshGui();
  if(changed && fState.request.config.background == PhotoPeakBackgroundMode::Local)
    ShowBackground();
}

// ============== PhotoPeakSession::SortPeaks ==============
// Purpose: Order seeds while retaining their stable identities.
// Inputs: Current seeds. Outputs: Centroid-ordered request.
void PhotoPeakSession::SortPeaks() {
  std::stable_sort(fState.request.peaks.begin(), fState.request.peaks.end(),
    [](const PhotoPeakSeed& a, const PhotoPeakSeed& b) { return a.centroid.value < b.centroid.value; });
}

// ============== PhotoPeakSession::AddPeak ==============
// Purpose: Add and select one uniquely identified peak.
// Inputs: Exact clicked centroid. Outputs: Seed, editor selection and marker.
void PhotoPeakSession::AddPeak(double centroid) {
  if(!ValidateTarget() || !CommitPending())
    return;
  if(!std::isfinite(centroid) || centroid < fState.request.fitLow || centroid > fState.request.fitHigh) {
    SetStatus("New peak: choose a centroid inside the fit range.");
    return;
  }
  auto next = fState.request;
  const auto peakCount = next.peaks.size() + 1;
  if(peakCount == 2 && next.config.relativeFwhm)
    next.config.relativeWidth = PhotoPeakFitConfig::defaultRelativeWidth;
  const double width = next.config.StartingFwhm(centroid, peakCount);
  if(!std::isfinite(width)) {
    SetStatus("New peak: starting FWHM is not finite at this centroid.");
    return;
  }
  PhotoPeakSeed seed;
  seed.id = fNextPeakId++;
  seed.centroid = {centroid, PhotoPeakParameterMode::Free, fState.request.fitLow, fState.request.fitHigh};
  seed.fwhm = {width,
    PhotoPeakParameterMode::Free, 1.0e-6, fState.request.fitHigh - fState.request.fitLow};
  const double background = 0.5 *
    (fHistogram->GetBinContent(fHistogram->FindBin(fState.request.fitLow)) +
     fHistogram->GetBinContent(fHistogram->FindBin(fState.request.fitHigh)));
  seed.height = {std::max(fHistogram->GetBinContent(fHistogram->FindBin(centroid)) - background, 1.0),
    PhotoPeakParameterMode::Free, 0.0, std::max(10.0 * fHistogram->GetMaximum(), 10.0)};
  if(next.peaks.empty() && next.config.global[kPhotoPeakBeta].value == 0.0)
    next.config.global[kPhotoPeakBeta].value = 0.5 * seed.fwhm.value;
  next.peaks.push_back(seed);
  if(peakCount == 2)
    next.RecalculateRelativeWidths();
  if(ReplaceRequest(next))
    SelectPeak(seed.id);
}

// ============== PhotoPeakSession::ReplaceRequest ==============
// Purpose: Atomically accept valid user settings without destructive normalization.
// Inputs: Edited request. Outputs: Success and synchronized state, or retained old state.
bool PhotoPeakSession::ReplaceRequest(const PhotoPeakFitRequest& request) {
  if(!ValidateTarget() || fState.fitting)
    return false;
  auto next = request;
  // When individual bounds become active again, restart inside those bounds.
  if(fState.request.config.relativeFwhm && fState.request.peaks.size() > 1 &&
     (!next.config.relativeFwhm || next.peaks.size() < 2)) {
    for(auto& peak : next.peaks) {
      auto& width = peak.fwhm;
      if(width.mode == PhotoPeakParameterMode::Limited && width.lower < width.upper)
        width.value = std::clamp(width.value, width.lower, width.upper);
    }
  }
  std::set<std::uint64_t> used;
  for(auto& peak : next.peaks) {
    if(!peak.id || used.count(peak.id))
      peak.id = fNextPeakId++;
    used.insert(peak.id);
    fNextPeakId = std::max(fNextPeakId, peak.id + 1);
  }
  if(!ValidateRequest(next))
    return false;
  auto sameControl = [](const PhotoPeakParameterControl& a, const PhotoPeakParameterControl& b) {
    return a.value == b.value && a.mode == b.mode && a.lower == b.lower && a.upper == b.upper;
  };
  const auto& old = fState.request;
  bool same = old.fitLow == next.fitLow && old.fitHigh == next.fitHigh && old.peaks.size() == next.peaks.size();
  for(std::size_t index = 0; same && index < old.peaks.size(); ++index) {
    const auto& a = old.peaks[index];
    const auto& b = next.peaks[index];
    same = a.id == b.id && sameControl(a.centroid, b.centroid) && sameControl(a.height, b.height) && sameControl(a.fwhm, b.fwhm);
  }
  const auto& a = old.config;
  const auto& b = next.config;
  const bool backgroundChanged = a.background != b.background ||
    (b.background != PhotoPeakBackgroundMode::None &&
      (a.backgroundIterations != b.backgroundIterations || a.backgroundOptions != b.backgroundOptions ||
       a.backgroundLow != b.backgroundLow || a.backgroundHigh != b.backgroundHigh ||
       (b.background == PhotoPeakBackgroundMode::Local &&
        (old.fitLow != next.fitLow || old.fitHigh != next.fitHigh))));
  same = same && a.mode == b.mode && a.background == b.background && a.rootOptions == b.rootOptions &&
    a.backgroundIterations == b.backgroundIterations && a.backgroundOptions == b.backgroundOptions &&
    a.backgroundLow == b.backgroundLow && a.backgroundHigh == b.backgroundHigh &&
    a.relativePosition == b.relativePosition && a.relativeFwhm == b.relativeFwhm &&
    a.relativeWidth == b.relativeWidth && sameControl(a.widthScale, b.widthScale);
  for(int index = 0; same && index < kPhotoPeakNPars; ++index)
    same = sameControl(a.global[index], b.global[index]);
  if(!same) {
    Changed();
    fState.rangeVisible = true;
    fState.request = std::move(next);
    SortPeaks();
    if(!used.count(fState.selectedPeak))
      fState.selectedPeak = fState.request.peaks.empty() ? 0 : fState.request.peaks.front().id;
    RefreshMarkers();
  }
  RefreshGui();
  if(!same && backgroundChanged)
    ShowBackground();
  return true;
}

// ============== PhotoPeakSession::SelectPeak ==============
// Purpose: Select a stable peak identity without changing fit inputs.
// Inputs: Peak ID. Outputs: Highlighted marker and matching parameter editor.
void PhotoPeakSession::SelectPeak(std::uint64_t id) {
  if(!ValidateTarget() || !CommitPending())
    return;
  for(const auto& peak : fState.request.peaks) {
    if(peak.id == id) {
      fState.selectedPeak = id;
      RefreshMarkers();
      RefreshGui();
      return;
    }
  }
}

// ============== PhotoPeakSession::RemoveSelectedPeak ==============
// Purpose: Delete only the explicitly selected peak.
// Inputs: Current selection. Outputs: Remaining seeds retain their identities.
void PhotoPeakSession::RemoveSelectedPeak() {
  if(!ValidateTarget() || !CommitPending())
    return;
  auto request = fState.request;
  request.peaks.erase(std::remove_if(request.peaks.begin(), request.peaks.end(),
    [&](const PhotoPeakSeed& peak) { return peak.id == fState.selectedPeak; }), request.peaks.end());
  ReplaceRequest(request);
}

// ============== PhotoPeakSession::SetInteraction ==============
// Purpose: Switch explicit tools and cancel unfinished drags.
// Inputs: Peaks or Browse. Outputs: Mode and English guidance.
void PhotoPeakSession::SetInteraction(PhotoPeakInteraction mode) {
  if(!ValidateTarget() || fState.fitting)
    return;
  CancelDrag();
  fRangeClicks = 0;
  fState.interaction = mode;
  SetStatus(mode == PhotoPeakInteraction::Browse ? "Browse: fit picking is paused. ROOT interaction remains active." :
    "Pick peaks: click to add or select; drag a marker to move; Shift-click to set the range.");
}

// ============== PhotoPeakSession::RefreshMarkers ==============
// Purpose: Draw committed selection state in the owning pad.
// Inputs: Current state. Outputs: Updated markers.
void PhotoPeakSession::RefreshMarkers() {
  if(fManaged && PhotoPeakRootController::Instance().ActiveSession() != this) return;
  TVirtualPad::TContext context(fPad);
  if(fMarkers)
    fMarkers->Refresh(fState);
}

// ============== PhotoPeakSession::RefreshGui ==============
// Purpose: Update the non-modal window without replacing drafts.
// Inputs: Current state. Outputs: Window refresh.
void PhotoPeakSession::RefreshGui() {
  if(fWindow)
    fWindow->Refresh();
}

// ============== PhotoPeakSession::ExtractHistogram ==============
// Purpose: Capture the active fit layer at its current binning. Inputs: None. Outputs: Latest ROOT snapshot.
void PhotoPeakSession::ExtractHistogram() {
  if(!ValidateTarget() || fState.fitting) return;
  auto copy = RootPluginDetail::CopyHistogramData(*fHistogram);
  if(!copy) { SetStatus("Could not copy this histogram."); return; }
  ExtractionPreview().Show(std::move(copy));
  SetStatus("Extracted histogram drawn. Use ghist at the ROOT prompt.");
}

// ============== PhotoPeakSession::Rebin ==============
// Purpose: Rebin or undo from the session's original histogram copy.
// Inputs: Undo flag. Outputs: Changed binning, refreshed markers and stale results.
void PhotoPeakSession::Rebin(bool undo) {
  if(!ValidateTarget() || !CommitPending() || !fOriginalHistogram ||
     (undo && fState.rebinFactor <= 1) || (!undo && fHistogram->GetNbinsX() < 2))
    return;
  const auto* axis = fHistogram->GetXaxis();
  const double low = axis->GetBinLowEdge(axis->GetFirst());
  const double high = axis->GetBinUpEdge(axis->GetLast());
  Changed();
  if(undo) {
    fState.rebinFactor /= 2;
    RestoreHistogramData(*fHistogram, *fOriginalHistogram);
    if(fState.rebinFactor > 1)
      fHistogram->Rebin(fState.rebinFactor);
  } else {
    fHistogram->Rebin(2);
    fState.rebinFactor *= 2;
  }
  fHistogram->GetXaxis()->SetRangeUser(low, high);
  RemovePhotoPeakBackground(fPad, fHistogram);
  RefreshMarkers();
  RefreshGui();
  fPad->Modified();
  fPad->Update();
  if(fState.request.config.background != PhotoPeakBackgroundMode::None)
    ShowBackground();
}

// ============== PhotoPeakSession::Pan ==============
// Purpose: Move the histogram view by ten percent of its span.
// Inputs: Direction. Outputs: View and markers without invalidating fit inputs.
void PhotoPeakSession::Pan(int direction) {
  if(!ValidateTarget() || !CommitPending())
    return;
  auto* axis = fHistogram->GetXaxis();
  const double low = axis->GetBinLowEdge(axis->GetFirst());
  const double high = axis->GetBinUpEdge(axis->GetLast());
  const double shift = direction * 0.1 * (high - low);
  axis->SetRangeUser(low + shift, high + shift);
  fPad->Modified();
  fPad->Update();
  RefreshMarkers();
}

// ============== PhotoPeakSession::Unzoom ==============
// Purpose: Restore native axis extents. Inputs: None. Outputs: Updated view and markers.
void PhotoPeakSession::Unzoom() {
  if(!ValidateTarget() || !CommitPending())
    return;
  fHistogram->GetXaxis()->UnZoom();
  fHistogram->GetYaxis()->UnZoom();
  fPad->Modified();
  fPad->Update();
  RefreshMarkers();
}

// ============== PhotoPeakSession::RefreshView ==============
// Purpose: Refresh overlays after a native axis dialog without changing fit inputs.
// Inputs: Current view. Outputs: Synchronized markers and protected control drafts.
void PhotoPeakSession::RefreshView() {
  if(!ValidateTarget())
    return;
  RefreshMarkers();
  RefreshGui();
}

// ============== PhotoPeakSession::InvalidateSource ==============
// Purpose: Mark an externally supplied spectrum snapshot obsolete without changing its counts or seeds.
// Inputs: Source diagnostic. Outputs: Retained historical result and blocked fitting until explicit refresh.
void PhotoPeakSession::InvalidateSource(const std::string& message) {
  if(!ValidateTarget()) return;
  if(!fState.sourceOutOfDate) {
    if(fState.fitting) ++fState.revision;
    else Changed();
  }
  fState.sourceOutOfDate = true; fState.sourceMessage = message;
  SetStatus("Refresh the spectrum snapshot from its source.");
}

// ============== PhotoPeakSession::RefreshSnapshot ==============
// Purpose: Replace an external snapshot explicitly while retaining valid seeds, range, and model choices.
// Inputs: Same-type one-dimensional spectrum. Outputs: Updated owned baseline, stale previous fit, and refreshed view.
bool PhotoPeakSession::RefreshSnapshot(const TH1& snapshot) {
  if(!ValidateTarget() || fState.fitting || snapshot.GetDimension() != 1 || snapshot.IsA() != fHistogram->IsA() || !CommitPending()) return false;
  TVirtualPad::TContext context(fPad);
  TDirectory::TContext directory(nullptr);
  CancelDrag(); Changed(); fMarkers->Clear(); RemovePhotoPeakBackground(fPad, fHistogram);
  RestoreHistogramData(*fHistogram, snapshot);
  fOriginalHistogram = RootPluginDetail::CopyHistogramData(*fHistogram);
  while(fState.rebinFactor > fHistogram->GetNbinsX()) fState.rebinFactor /= 2;
  if(fState.rebinFactor > 1) fHistogram->Rebin(fState.rebinFactor);
  const auto* axis = fHistogram->GetXaxis();
  fState.request.fitLow = std::max(axis->GetXmin(), fState.request.fitLow);
  fState.request.fitHigh = std::min(axis->GetXmax(), fState.request.fitHigh);
  if(fState.request.fitLow >= fState.request.fitHigh) {
    fState.request.fitLow = axis->GetXmin(); fState.request.fitHigh = axis->GetXmax();
  }
  fState.sourceOutOfDate = false; fState.sourceMessage.clear();
  RefreshMarkers();
  SetStatus("Spectrum snapshot refreshed. Peak seeds and fit settings retained; choose Fit to update results.");
  fPad->Modified(); fPad->Update(); RaiseWindow();
  return true;
}

// ============== PhotoPeakSession::ShowBackground ==============
// Purpose: Show the TSpectrum background selected for fitting.
// Inputs: Committed background settings. Outputs: Visible estimate used by Fit, or disabled background.
void PhotoPeakSession::ShowBackground() {
  if(!ValidateTarget() || !CommitPending() || !ValidateRequest(fState.request))
    return;
  RemovePhotoPeakBackground(fPad, fHistogram);
  const auto& config = fState.request.config;
  if(config.background == PhotoPeakBackgroundMode::None) {
    fPad->Modified();
    fPad->Update();
    SetStatus("TSpectrum background disabled. Fit uses only its A/B/C and step background.");
    return;
  }
  TVirtualPad::TContext context(fPad);
  auto estimate = EstimatePhotoPeakBackground(fHistogram, config,
    fState.request.fitLow, fState.request.fitHigh);
  if(!estimate.error.empty()) {
    fPad->Modified();
    fPad->Update();
    SetStatus(estimate.error);
    return;
  }
  DrawPhotoPeakBackground(fPad, fHistogram, estimate);
  fPad->Modified();
  fPad->Update();
  SetStatus("Background updated (green dashed line). Fit subtracts it; displayed curves include it.");
}

// ============== PhotoPeakSession::TakeWindow ==============
// Purpose: Transfer the shared panel. Inputs: None. Outputs: Owned panel.
std::unique_ptr<PhotoPeakControlWindow> PhotoPeakSession::TakeWindow() {
  CancelDrag();
  if(fMarkers) fMarkers->Clear();
  return std::move(fWindow);
}

// ============== PhotoPeakSession::AdoptWindow ==============
// Purpose: Attach the shared panel. Inputs: Panel. Outputs: Restored target editor.
void PhotoPeakSession::AdoptWindow(std::unique_ptr<PhotoPeakControlWindow> window) {
  fWindow = std::move(window);
  if(fWindow) { fWindow->Bind(this); fWindow->Show(); }
  RefreshMarkers();
}

// ============== PhotoPeakSession::CopySettings ==============
// Purpose: Replace only this layer's settings, retaining an undo snapshot.
// Inputs: Source session. Outputs: Unfitted target with copied settings.
bool PhotoPeakSession::CopySettings(const PhotoPeakSession& source) {
  if(!ValidateTarget() || fState.fitting || source.IsClosed()) return false;
  if(fDrawing) fDrawing->CleanFitObjects();
  RemovePhotoPeakBackground(fPad, fHistogram);
  const auto* axis = source.Histogram()->GetXaxis();
  if(axis->TestBit(TAxis::kAxisRange))
    fHistogram->GetXaxis()->SetRangeUser(axis->GetBinLowEdge(axis->GetFirst()), axis->GetBinUpEdge(axis->GetLast()));
  else fHistogram->GetXaxis()->SetRange(0, 0);
  fHistogram->SetMinimum(source.Histogram()->GetMinimumStored());
  fHistogram->SetMaximum(source.Histogram()->GetMaximumStored());
  fPad->SetLogx(source.Pad()->GetLogx());
  fPad->SetLogy(source.Pad()->GetLogy());
  fState.request = source.State().request;
  fState.interaction = source.State().interaction;
  fState.rangeVisible = source.State().rangeVisible;
  fState.selectedPeak = source.State().selectedPeak;
  fState.hasResult = false;
  fState.result = PhotoPeakFitResult{};
  fState.fittedRequest = PhotoPeakFitRequest{};
  fNextPeakId = 1;
  for(const auto& peak : fState.request.peaks) fNextPeakId = std::max(fNextPeakId, peak.id + 1);
  Changed();
  CancelDrag();
  fState.status = "Settings and view copied; not fitted.";
  if(fWindow) fWindow->Refresh(true);
  RefreshMarkers();
  ValidateRequest(fState.request);
  return true;
}

// ============== ExtractedHistogram ==============
// Purpose: Expose the current extraction. Inputs: None. Outputs: Borrowed histogram or null.
TH1* PhotoPeakFit::ExtractedHistogram() { return ExtractionPreview().Histogram(); }
