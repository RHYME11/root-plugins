#include "MatrixGateSession.h"
#include "MatrixGateWindow.h"
#include "MatrixGatePhotoPeakBridge.h"
#include <MatrixGate/MatrixGateRoot.h>
#include <RootPlugins/detail/PluginCanvas.h>
#include <RootPlugins/detail/RootObjectName.h>
#include <RootPlugins/detail/HistogramSnapshot.h>
#include <RootPlugins/detail/HistogramPreview.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>
#include <TCanvas.h>
#include <TColor.h>
#include <TDirectory.h>
#include <TH2.h>
#include <TLegend.h>
#include <TLine.h>
#include <TList.h>
#include <TPaveText.h>

namespace MatrixGate::Detail {
namespace {

using RootPluginDetail::CanvasAlive;

// ============== ExtractionPreview ==============
// Purpose: Share a preview across this plugin's windows. Inputs: None. Outputs: Process-local owner.
RootPluginDetail::HistogramPreview& ExtractionPreview() {
  static RootPluginDetail::HistogramPreview preview;
  return preview;
}

// ============== Copy ==============
// Purpose: Clone and group display bins, retaining shared scale covariance. Inputs: Spectrum/group size/common shifts. Outputs: Detached display.
std::unique_ptr<TH1D> Copy(const TH1D& source, int factor = 1, const std::vector<double>* commonShift = nullptr) {
  TDirectory::TContext context(nullptr);
  const auto stem = RootPluginDetail::Identifier(source.GetName());
  auto output = std::unique_ptr<TH1D>(static_cast<TH1D*>(source.Clone((stem + "_view").c_str())));
  output->SetDirectory(nullptr);
  if(factor > 1) {
    std::vector<double> edges;
    for(int bin = 1; bin <= source.GetNbinsX(); bin += factor)
      edges.push_back(source.GetXaxis()->GetBinLowEdge(bin));
    edges.push_back(source.GetXaxis()->GetBinUpEdge(source.GetNbinsX()));
    auto* grouped = static_cast<TH1D*>(output->Rebin(static_cast<int>(edges.size() - 1),
      (stem + "_grouped_view").c_str(), edges.data()));
    grouped->SetDirectory(nullptr); output.reset(grouped);
    if(commonShift) for(int group = 1; group <= output->GetNbinsX(); ++group) {
      double variance = 0.0, shift = 0.0, diagonalShift = 0.0;
      const int first = (group - 1) * factor + 1;
      for(int bin = first; bin <= std::min(first + factor - 1, source.GetNbinsX()); ++bin) {
        variance += std::pow(source.GetBinError(bin), 2);
        shift += (*commonShift)[bin]; diagonalShift += std::pow((*commonShift)[bin], 2);
      }
      output->SetBinError(group, std::sqrt(std::max(0.0, variance + shift * shift - diagonalShift)));
    }
  }
  output->SetMinimum(); output->SetMaximum();
  output->SetStats(false);
  return output;
}

// ============== CopyLayer ==============
// Purpose: Use the same bin grouping and covariance for plots, extraction and fits.
// Inputs: Projection, layer index and rebin factor. Outputs: Detached spectrum or null.
std::unique_ptr<TH1D> CopyLayer(const Projection& projection, int layer, int factor) {
  const TH1D* sources[] = {projection.raw.get(), projection.subtracted.get(), projection.net.get()};
  if(!sources[layer]) return nullptr;
  return Copy(*sources[layer], factor, layer ? &projection.systematicShift : nullptr);
}

struct View {
  bool ranged = false;
  double low = 0.0;
  double high = 0.0;
};

// ============== ReadView ==============
// Purpose: Remember native axis zoom across redraws. Inputs: Display histogram. Outputs: Physical bounds.
View ReadView(const TH1D* histogram) {
  if(!histogram) return {};
  const auto* axis = histogram->GetXaxis();
  return {axis->TestBit(TAxis::kAxisRange), axis->GetBinLowEdge(axis->GetFirst()), axis->GetBinUpEdge(axis->GetLast())};
}

// ============== RestoreView ==============
// Purpose: Restore a compatible native zoom. Inputs: Spectrum and previous bounds. Outputs: Updated axis.
void RestoreView(TH1D& histogram, const View& view) {
  if(view.ranged && view.low < view.high)
    histogram.GetXaxis()->SetRangeUser(view.low, view.high);
}

// ============== Stamp ==============
// Purpose: Place an owned status label without changing native canvas interaction.
// Inputs: Label and normalized position. Outputs: Non-pickable status object.
std::unique_ptr<TPaveText> Stamp(const char* message, double low = 0.82) {
  auto text = std::make_unique<TPaveText>(0.15, low, 0.88, low + 0.08, "NDC");
  text->SetFillStyle(0);
  text->SetBorderSize(0);
  text->SetTextColor(kRed + 1);
  text->SetTextSize(0.035);
  text->SetBit(TObject::kCannotPick);
  text->AddText(message);
  return text;
}

} // namespace

// ============== SyncView ==============
// Purpose: Observe native axis zoom after ROOT finishes processing it. Inputs: Display axis. Outputs: Synchronized gates/sliders.
bool Session::SyncView(bool redraw) {
  if(fClosed || fGesture || !fTotalDisplay || fResult.config.gateAxis != fConfig.gateAxis) return false;
  const auto view = ReadView(fTotalDisplay.get());
  const auto* axis = fResult.total->GetXaxis();
  const std::pair<double, double> range{std::max(axis->GetXmin(), view.low), std::min(axis->GetXmax(), view.high)};
  auto& previous = ActiveAxis().view;
  if(range == previous || range.first >= range.second) return false;
  const auto old = fConfig;
  ConstrainGates(fConfig, previous, range);
  previous = range;
  bool changed = false;
  for(int kind = 0; kind < 2; ++kind) {
    const auto& before = kind ? old.background.gates : old.gates;
    const auto& after = kind ? fConfig.background.gates : fConfig.gates;
    for(std::size_t i = 0; i < after.size(); ++i)
      changed = changed || before[i].low != after[i].low || before[i].high != after[i].high;
  }
  fFirstBound = false;
  if(changed) Changed();
  if(redraw) {
    Preview();
    if(fWindow) fWindow->Refresh();
  }
  return true;
}

// ============== GateColor ==============
// Purpose: Keep gate colors stable across deletions. Inputs: Stable ID. Outputs: ROOT color index.
int Session::GateColor(std::uint64_t id) const {
  static const int colors[] = {kBlue + 1, kGreen + 2, kMagenta + 1, kOrange + 7,
    kCyan + 2, kRed + 1, kViolet + 1, kTeal + 3, kPink + 7, kAzure + 7, kSpring - 5, kOrange + 2};
  return colors[(id ? id - 1 : 0) % (sizeof(colors) / sizeof(colors[0]))];
}

// ============== CopyResultLayer ==============
// Purpose: Materialize a result layer even when hidden, with the displayed grouping and covariance.
// Inputs: Valid projection and layer index. Outputs: Detached spectrum with the result plot's X range.
std::unique_ptr<TH1D> Session::CopyResultLayer(const Projection& projection, int layer) const {
  auto copy = CopyLayer(projection, layer, RebinFactor(false));
  if(copy) RestoreView(*copy, ReadView(Display(ResultCanvas())));
  return copy;
}

// ============== ExtractHistogram ==============
// Purpose: Capture the last plotted spectrum without committing pending gate edits.
// Inputs: Fit layer of the active plot. Outputs: Latest standalone histogram or a status message.
void Session::ExtractHistogram(int layer) {
  if(fClosed) return;
  std::unique_ptr<TH1> copy;
  if(fActiveTotal && fTotalDisplay) {
    copy = RootPluginDetail::CopyHistogramData(*fTotalDisplay);
  } else if(!fActiveTotal && layer >= 0 && layer < 3 && fResultIndex < fResult.projections.size()) {
    if(fDisplays[layer])
      copy = RootPluginDetail::CopyHistogramData(*fDisplays[layer]);
    else
      copy = CopyResultLayer(fResult.projections[fResultIndex], layer);
  }
  if(!copy) { SetStatus("No histogram available for the selected layer."); return; }
  ExtractionPreview().Show(std::move(copy));
  SetStatus(std::string(fCurrent ? "" : "OUT OF DATE: last displayed result. ") +
    "Extracted histogram drawn. Use ghist at the ROOT prompt.");
}

// ============== OpenPhotoPeak ==============
// Purpose: Fit an independent current projection snapshot using the optional PhotoPeakFit component.
// Inputs: Result layer (Raw/BG/Net); total target ignores layer. Outputs: Raised/refreshed native fitting window.
bool Session::OpenPhotoPeak(int layer) {
  if(fClosed || fGesture || !fWindow || !fWindow->Submit(false)) return false;
  if(!fCurrent && !Refresh()) return false;
  if(fResult.config.gateAxis != fConfig.gateAxis || !fResult.total) {
    SetStatus("Refresh this axis before opening PhotoPeakFit."); return false;
  }
  if(!fFits) fFits = std::make_unique<PhotoPeakBridge>();
  std::ostringstream key, title;
  title << "MatrixGate: " << fSource->GetName() << " | ";
  std::unique_ptr<TH1D> snapshot;
  if(fActiveTotal) {
    key << "total";
    title << "Total " << ToString(fConfig.gateAxis);
    snapshot = Copy(*fTotalDisplay);
  } else {
    if(layer < 0 || layer > 2 || fResultIndex >= fResult.projections.size()) {
      SetStatus("Choose a current gated result before opening PhotoPeakFit."); return false;
    }
    const auto& projection = fResult.projections[fResultIndex];
    const char* names[] = {"Raw", "Scaled BG", "Net"};
    key << "gated:" << layer << ':' << static_cast<int>(fResult.config.combination);
    title << names[layer] << " | " << ToString(fResult.config.combination);
    for(const auto& gate : projection.gates) { key << ':' << gate.requested.id; title << " | " << gate.requested.name; }
    snapshot = CopyResultLayer(projection, layer);
    if(!snapshot) { SetStatus("No histogram available for the selected layer."); return false; }
  }
  std::string error;
  auto* fitCanvas = fFits->Open(key.str(), title.str(), fActiveTotal, *snapshot, error);
  if(!fitCanvas) { SetStatus(error); return false; }
  SetStatus("PhotoPeakFit opened for " + title.str() + ". Select peaks in its separate canvas, then press f to fit.");
  fitCanvas->cd();
  return true;
}

// ============== Display ==============
// Purpose: Resolve the plotted histogram without using global pad focus. Inputs: Owned canvas. Outputs: Display clone.
TH1D* Session::Display(TCanvas* canvas) const {
  if(canvas == TotalCanvas()) return fTotalDisplay.get();
  if(canvas == ResultCanvas()) for(const auto& display : fDisplays) if(display) return display.get();
  return nullptr;
}

// ============== RebinFactor ==============
// Purpose: Read independent per-axis display grouping. Inputs: Total/result selector. Outputs: Original-bin group size.
int Session::RebinFactor(bool total) const {
  return ActiveAxis().rebin[total ? 0 : 1];
}

// ============== Pan ==============
// Purpose: Move only the addressed plot by ten percent of its visible span. Inputs: Canvas/direction. Outputs: Updated view.
void Session::Pan(TCanvas* canvas, int direction) {
  auto* display = Display(canvas);
  if(fClosed || !CanvasAlive(canvas) || !display || fGesture) return;
  TVirtualPad::TContext context(canvas);
  const auto view = ReadView(display);
  const auto* axis = display->GetXaxis();
  const double span = std::min(view.high - view.low, axis->GetXmax() - axis->GetXmin());
  const double low = std::clamp(view.low + direction * 0.1 * span, axis->GetXmin(), axis->GetXmax() - span);
  display->GetXaxis()->SetRangeUser(low, low + span);
  canvas->Modified(); canvas->Update();
  if(canvas == TotalCanvas()) SyncView(); else SyncResultView();
}

// ============== Unzoom ==============
// Purpose: Restore both native axes on one plot. Inputs: Owned canvas. Outputs: Full view and refreshed overlays.
void Session::Unzoom(TCanvas* canvas) {
  auto* display = Display(canvas);
  if(fClosed || !CanvasAlive(canvas) || !display || fGesture) return;
  TVirtualPad::TContext context(canvas);
  display->GetXaxis()->UnZoom(); display->GetYaxis()->UnZoom();
  display->SetMinimum(); display->SetMaximum();
  if(canvas == ResultCanvas()) { fManualResultY = false; SyncResultView(true); }
  canvas->Modified(); canvas->Update();
  if(canvas == TotalCanvas()) SyncView();
}

// ============== Rebin ==============
// Purpose: Group display bins or undo one grouping step using immutable calculation snapshots.
// Inputs: Canvas/undo flag. Outputs: Only this plot changes binning; source and gate masks remain unchanged.
void Session::Rebin(TCanvas* canvas, bool undo) {
  auto* display = Display(canvas);
  if(fClosed || !CanvasAlive(canvas) || !display || fGesture) return;
  auto& factor = ActiveAxis().rebin[canvas == TotalCanvas() ? 0 : 1];
  if(undo) { if(factor == 1) return; factor /= 2; }
  else { if(display->GetNbinsX() < 2) return; factor *= 2; }
  if(fFits && canvas == ResultCanvas()) fFits->InvalidateGated("Result display binning changed.");
  Render();
}

// ============== SyncResultView ==============
// Purpose: Fit all visible result layers to the current X range while preserving explicit native Y limits.
// Inputs: Optional redraw recalculation. Outputs: Synchronized overlays and shared Y scale.
bool Session::SyncResultView(bool force) {
  auto* display = Display(ResultCanvas());
  if(fClosed || !display || !CanvasAlive(ResultCanvas())) return false;
  const auto view = ReadView(display);
  const std::pair<double, double> range{view.low, view.high};
  const std::pair<double, double> stored{display->GetMinimumStored(), display->GetMaximumStored()};
  const bool nativeReset = stored.first == -1111 && stored.second == -1111;
  if(!force) {
    if(nativeReset) fManualResultY = false;
    else if(stored != fAutoResultY) { fManualResultY = true; fManualResultYRange = stored; }
  }
  const bool logY = ResultCanvas()->GetLogy();
  if(!force && range == fObservedResultRange && logY == fObservedLogY && !nativeReset) return false;
  fObservedResultRange = range; fObservedLogY = logY;
  double maximum = 0.0, minimum = 0.0;
  double positive = std::numeric_limits<double>::infinity();
  for(auto& layer : fDisplays) if(layer) {
    layer->GetXaxis()->SetRangeUser(view.low, view.high);
    const auto* axis = layer->GetXaxis();
    for(int bin = std::max(1, axis->GetFirst()); bin <= std::min(layer->GetNbinsX(), axis->GetLast()); ++bin) {
      const double value = layer->GetBinContent(bin);
      maximum = std::max(maximum, value); minimum = std::min(minimum, value);
      if(value > 0) positive = std::min(positive, value);
    }
  }
  const double high = maximum > 0 ? maximum * (logY ? 1.5 : 1.15) : 1.0;
  const double low = logY ? (std::isfinite(positive) ? positive * 0.5 : high * 0.01) : (minimum < 0 ? minimum * 1.15 : 0.0);
  const bool useManualY = fManualResultY && (!logY || fManualResultYRange.first > 0.0);
  if(!useManualY) fAutoResultY = {low, high};
  const auto limits = useManualY ? fManualResultYRange : fAutoResultY;
  for(auto& layer : fDisplays) if(layer) { layer->SetMinimum(limits.first); layer->SetMaximum(limits.second); }
  TVirtualPad::TContext context(ResultCanvas());
  ResultCanvas()->Modified(); ResultCanvas()->Update();
  return true;
}

// ============== ClearDrawings ==============
// Purpose: Detach primitives before deleting owned display copies. Inputs: Owned drawings. Outputs: Empty pads.
void Session::ClearDrawings() {
  if(CanvasAlive(TotalCanvas())) TotalCanvas()->Clear();
  if(CanvasAlive(ResultCanvas())) ResultCanvas()->Clear();
  fMarkers.clear(); fLegend.reset(); fLeftStatus.reset(); fRightStatus.reset();
  fTotalDisplay.reset(); fEstimateDisplay.reset();
  for(auto& display : fDisplays) display.reset();
}

// ============== Render ==============
// Purpose: Draw snapshots through isolated copies and preserve native zoom.
// Inputs: Optional view reset. Outputs: Updated result and gate canvases.
void Session::Render(bool resetView) {
  if(fClosed || fGesture || !CanvasAlive(TotalCanvas()) || !CanvasAlive(ResultCanvas())) return;
  if(!resetView) { SyncView(false); SyncResultView(); }
  else fManualResultY = false;
  const auto range = VisibleRange();
  const View gateView{true, range.first, range.second};
  const std::pair<double, double> gateY = !resetView && fTotalDisplay ?
    std::make_pair(fTotalDisplay->GetMinimumStored(), fTotalDisplay->GetMaximumStored()) : std::make_pair(-1111.0, -1111.0);
  TotalCanvas()->Clear();
  fRightStatus.reset();
  fMarkers.clear();
  fEstimateDisplay.reset();
  TVirtualPad::TContext context(TotalCanvas());
  if(!fResult.total) return;
  fTotalDisplay = Copy(*fResult.total, RebinFactor(true));
  RestoreView(*fTotalDisplay, gateView);
  fTotalDisplay->SetMinimum(gateY.first); fTotalDisplay->SetMaximum(gateY.second);
  fTotalDisplay->SetTitle((std::string("Gate axis: ") + ToString(fResult.config.gateAxis) + " - Total projection").c_str());
  fTotalDisplay->Draw("hist");
  if(fResult.estimatedBackground) {
    fEstimateDisplay = Copy(*fResult.estimatedBackground, RebinFactor(true));
    fEstimateDisplay->SetLineColor(kGreen + 2); fEstimateDisplay->SetLineStyle(7); fEstimateDisplay->SetLineWidth(2);
    fEstimateDisplay->Draw("hist same");
  }
  DrawMarkers();
  TotalCanvas()->Modified(); TotalCanvas()->Update();
  if(fFits) fFits->CheckTotal(*fTotalDisplay);
  RenderResult(resetView);
}

// ============== RenderResult ==============
// Purpose: Replace only the right-hand plot during native drags.
// Inputs: Zoom reset flag. Outputs: Synchronized visible layers and report.
void Session::RenderResult(bool resetView) {
  if(!CanvasAlive(ResultCanvas()) || !CanvasAlive(TotalCanvas())) return;
  TVirtualPad::TContext context(ResultCanvas());
  const View resultView = resetView ? View{} : ReadView(Display(ResultCanvas()));
  ResultCanvas()->Clear();
  fLeftStatus.reset();
  fLegend.reset();
  for(auto& layer : fDisplays) layer.reset();
  if(!fResult.projections.empty()) {
    fResultIndex = std::min(fResultIndex, fResult.projections.size() - 1);
    const auto& result = fResult.projections[fResultIndex];
    const bool shown[] = {fShowRaw, fShowBackground, fShowNet};
    const char* names[] = {"Raw gated", "Subtracted background", "Net gated"};
    const int colors[] = {kBlack, kRed, kBlue + 1};
    for(int layer = 0; layer < 3; ++layer) if(shown[layer]) {
      fDisplays[layer] = CopyLayer(result, layer, RebinFactor(false));
      if(fDisplays[layer]) RestoreView(*fDisplays[layer], resultView);
    }
    fLegend = std::make_unique<TLegend>(0.64, 0.74, 0.91, 0.89);
    fLegend->SetFillStyle(0); fLegend->SetBorderSize(0);
    fLegend->SetTextSize(0.035);
    bool first = true;
    for(int layer = 0; layer < 3; ++layer) if(fDisplays[layer]) {
      auto& histogram = *fDisplays[layer];
      histogram.SetTitle("Gated result");
      histogram.SetLineColor(colors[layer]); histogram.SetLineWidth(2);
      if(layer == 1) histogram.SetLineStyle(7);
      histogram.Draw(first ? "hist" : "hist same");
      first = false;
      fLegend->AddEntry(&histogram, names[layer], "l");
    }
    fLegend->Draw();
    SyncResultView(true);
  } else {
    ResultCanvas()->DrawFrame(0, 0, 1, 1, "No signal gate;Result axis;Counts");
  }
  RepaintStatus();
  ResultCanvas()->Modified(); ResultCanvas()->Update();
  if(fWindow) fWindow->Refresh();
}

// ============== RepaintStatus ==============
// Purpose: Mark historical spectra visibly without recreating dragged primitives.
// Inputs: Current/stale flag. Outputs: Non-pickable status stamps on both pads.
void Session::RepaintStatus() {
  if(!fWindow || !CanvasAlive(TotalCanvas()) || !CanvasAlive(ResultCanvas())) return;
  TVirtualPad::TContext context(TotalCanvas());
  if(fRightStatus) TotalCanvas()->GetListOfPrimitives()->Remove(fRightStatus.get());
  if(fLeftStatus) ResultCanvas()->GetListOfPrimitives()->Remove(fLeftStatus.get());
  fRightStatus.reset(); fLeftStatus.reset();
  if(!fCurrent) {
    TotalCanvas()->cd(); fRightStatus = Stamp("OUT OF DATE"); fRightStatus->Draw();
    ResultCanvas()->cd(); fLeftStatus = Stamp("OUT OF DATE"); fLeftStatus->Draw();
  } else if(fResult.projections.empty()) {
    ResultCanvas()->cd(); fLeftStatus = Stamp("Pick two edges on the total projection", 0.45); fLeftStatus->Draw();
  }
  TotalCanvas()->Modified(); ResultCanvas()->Modified();
}

// ============== DrawMarkers ==============
// Purpose: Draw stable gate boundaries on the current total view. Inputs: Configuration. Outputs: Owned vertical lines.
void Session::DrawMarkers() {
  if(!CanvasAlive(TotalCanvas()) || !fTotalDisplay || fConfig.gateAxis != fResult.config.gateAxis) return;
  TotalCanvas()->cd();
  std::vector<double> anchors{0.0};
  if(fConfig.background.selection == BackgroundTemplate::ManualRelative) {
    anchors = {Anchor()};
    if(fConfig.combination == Combination::Sum) {
      anchors.clear();
      for(const auto& gate : fConfig.gates) if(gate.enabled) anchors.push_back((gate.low + gate.high) / 2.0);
    }
  }
  auto add = [&](const Gate& gate, bool background, double anchor) {
    if(!gate.enabled) return;
    for(int edge = 0; edge < 2; ++edge) {
      Marker marker;
      marker.id = gate.id; marker.background = background; marker.upper = edge; marker.anchor = anchor;
      if(background && fConfig.background.selection == BackgroundTemplate::ManualRelative && fConfig.combination == Combination::Sum)
        for(const auto& signal : fConfig.gates)
          if(signal.enabled && (signal.low + signal.high) / 2.0 == anchor) { marker.anchorId = signal.id; break; }
      const double x = MarkerEdge(gate, anchor, edge);
      marker.line = std::make_unique<RootPluginDetail::VerticalLine>(x);
      marker.line->SetVertical();
      marker.line->SetUniqueID(kGateMarker);
      marker.line->SetBit(TObject::kMustCleanup);
      marker.line->SetLineColor(GateColor(gate.id));
      marker.line->SetLineStyle(background ? 7 : 2);
      marker.line->SetLineWidth(gate.id == fSelectedId && background == fSelectedBackground ? 3 : 2);
      marker.line->Draw();
      fMarkers.push_back(std::move(marker));
    }
  };
  for(const auto& gate : fConfig.gates) add(gate, false, 0);
  for(const auto& gate : fConfig.background.gates) for(const double anchor : anchors) add(gate, true, anchor);
}

// ============== Preview ==============
// Purpose: Reposition existing boundaries safely during a native drag. Inputs: Settings. Outputs: Marker coordinates.
void Session::Preview() {
  if(!CanvasAlive(TotalCanvas())) return;
  TVirtualPad::TContext context(TotalCanvas());
  for(auto& marker : fMarkers) {
    const auto& gates = marker.background ? fConfig.background.gates : fConfig.gates;
    if(marker.background && fConfig.background.selection == BackgroundTemplate::ManualRelative) {
      marker.anchor = Anchor();
      if(marker.anchorId) for(const auto& signal : fConfig.gates)
        if(signal.id == marker.anchorId) marker.anchor = (signal.low + signal.high) / 2.0;
    }
    for(const auto& gate : gates) if(gate.id == marker.id) {
      const double x = MarkerEdge(gate, marker.anchor, marker.upper);
      marker.line->SetX1(x); marker.line->SetX2(x);
      marker.line->SetLineWidth(gate.id == fSelectedId && marker.background == fSelectedBackground ? 3 : 2);
    }
  }
  TotalCanvas()->Modified(); TotalCanvas()->Update();
}

} // namespace MatrixGate::Detail

// ============== ExtractedHistogram ==============
// Purpose: Expose the current extraction. Inputs: None. Outputs: Borrowed histogram or null.
TH1* MatrixGate::ExtractedHistogram() { return Detail::ExtractionPreview().Histogram(); }
