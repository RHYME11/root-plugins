#include "MatrixGateSession.h"
#include <RootPlugins/detail/PluginCanvas.h>
#include "MatrixGateWindow.h"
#include "MatrixGatePhotoPeakBridge.h"
#include "MatrixGateProjection.h"
#include <MatrixGate/detail/MatrixGateRootController.h>

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <Buttons.h>
#include <KeySymbols.h>
#include <TCanvas.h>
#include <TFrame.h>
#include <TH2.h>
#include <TLegend.h>
#include <TLine.h>
#include <TPaveText.h>
#include <TSystem.h>
#include <TVirtualX.h>

namespace MatrixGate::Detail {
namespace {

constexpr const char* kEvent = "ProcessedEvent(Int_t,Int_t,Int_t,TObject*)";
constexpr const char* kReceiver = "MatrixGate::Detail::RootController";

using RootPluginDetail::CanvasAlive;

} // namespace

// ============== Session ==============
// Purpose: Own one matrix analysis without owning its source. Inputs: Source/config/result. Outputs: Live session.
Session::Session(TH2* source, Config config, Result initial, bool openWindow)
  : fSource(source), fConfig(std::move(config)), fResult(std::move(initial)) {
  if(fConfig.background.model == SubtractionModel::None) {
    fConfig.background.model = SubtractionModel::Template;
    fConfig.background.selection = BackgroundTemplate::None;
  }
  for(int index = 0; index < 2; ++index) {
    auto& state = fAxes[index];
    const auto* axis = index == 0 ? source->GetXaxis() : source->GetYaxis();
    state.config.gateAxis = index == 0 ? Axis::X : Axis::Y;
    state.config.background.model = SubtractionModel::Template;
    state.view = {axis->GetXmin(), axis->GetXmax()};
    state.edges = ReadEdges(*axis);
  }
  for(const auto* gates : {&fConfig.gates, &fConfig.background.gates})
    for(const auto& gate : *gates) fNextId = std::max(fNextId, gate.id + 1);
  if(!fConfig.gates.empty()) fSelectedId = fConfig.gates.front().id;
  fStatus = "Ready. Pick two edges or double-click a center on the total projection.";
  if(openWindow) {
    fWindow = std::make_unique<Window>(this);
    for(auto* canvas : {TotalCanvas(), ResultCanvas()})
      canvas->Connect(kEvent, kReceiver, &RootController::Instance(),
        "OnCanvasEvent(Int_t,Int_t,Int_t,TObject*)");
    fWindow->Show();
    Render();
  }
}

// ============== ~Session ==============
// Purpose: Detach callbacks before deferred native deletion. Inputs: Owned state. Outputs: Released drawings/window.
Session::~Session() {
  Close();
  ClearDrawings();
  if(fWindow) {
    auto* window = fWindow.release();
    window->Detach();
    window->DeleteWindow();
  }
}

// ============== TotalCanvas ==============
// Purpose: Locate the gate canvas. Inputs: None. Outputs: Borrowed canvas or null.
TCanvas* Session::TotalCanvas() const { return fWindow ? fWindow->TotalCanvas() : nullptr; }

// ============== ResultCanvas ==============
// Purpose: Locate the result canvas. Inputs: None. Outputs: Borrowed canvas or null.
TCanvas* Session::ResultCanvas() const { return fWindow ? fWindow->ResultCanvas() : nullptr; }

// ============== SetStatus ==============
// Purpose: Display a diagnostic without overwriting edits. Inputs: Message. Outputs: Updated status.
void Session::SetStatus(const std::string& status) {
  fStatus = status;
  if(fWindow) fWindow->Refresh();
}

// ============== Changed ==============
// Purpose: Mark the snapshot stale and schedule a bounded update. Inputs: Current settings. Outputs: Pending calculation.
void Session::Changed() {
  if(fFits) fFits->InvalidateGated("Gate or background settings changed.");
  fCurrent = false;
  fPending = true;
  if(fGesture) {
    fDragChanged = true;
    return;
  }
  SetStatus("Input changed. Last successful result is OUT OF DATE.");
  RepaintStatus();
}

// ============== DraftChanged ==============
// Purpose: Protect incomplete GUI edits from being mistaken for a current result.
// Inputs: Draft notification. Outputs: Stale result and optional deferred commit.
void Session::DraftChanged() {
  if(fClosed) return;
  Changed();
  fPending = false; // Text is committed by Enter or focus loss.
}

// ============== Configure ==============
// Purpose: Commit syntactically valid state while preserving the last successful result.
// Inputs: Candidate settings. Outputs: Acceptance or retained GUI draft and diagnostic.
bool Session::Configure(const Config& config) {
  if(fClosed || !fSource) return false;
  try {
    if(config.gateAxis != fConfig.gateAxis) throw std::invalid_argument("Use the axis selector to change axes.");
    const auto& edges = GateEdges();
    for(const auto* gates : {&config.gates, &config.background.gates}) {
      std::set<std::uint64_t> ids;
      for(const auto& gate : *gates) {
        if(!gate.id || !ids.insert(gate.id).second) throw std::invalid_argument("Gate IDs must be unique and nonzero.");
        if(!std::isfinite(gate.low) || !std::isfinite(gate.high) || gate.low >= gate.high)
          throw std::invalid_argument("Gate bounds require finite Low < High.");
        auto limits = VisibleRange();
        if(gates == &config.background.gates && config.background.selection == BackgroundTemplate::ManualRelative) {
          const auto centers = Anchors(config);
          limits.first -= *std::min_element(centers.begin(), centers.end());
          limits.second -= *std::max_element(centers.begin(), centers.end());
        }
        if(gate.low < limits.first - 1e-10 || gate.high > limits.second + 1e-10)
          throw std::invalid_argument("Every gate must stay inside the visible zoom range (including relative instances).");
        if(gates == &config.gates && gate.enabled) ResolveGate(gate, edges, config.flow);
      }
    }
    if(!std::isfinite(config.background.fraction) || config.background.fraction < 0 || config.background.fraction > 1)
      throw std::invalid_argument("Manual fraction requires 0 <= f <= 1.");
    if(fFits && (config.flow.resultUnderflow != fConfig.flow.resultUnderflow || config.flow.resultOverflow != fConfig.flow.resultOverflow))
      fFits->InvalidateAll("Projection flow-bin settings changed.");
    fReuseProjection = false;
    fConfig = config;
    Changed();
    return true;
  } catch(const std::exception& error) {
    SetStatus(error.what());
    return false;
  }
}

// ============== Refresh ==============
// Purpose: Recompute atomically, retaining stale data on failure. Inputs: Live source/settings. Outputs: Calculation status.
bool Session::Refresh(bool resetView) {
  if(fGesture) return false;
  return Recalculate(resetView, false);
}

// ============== Recalculate ==============
// Purpose: Publish only complete results. Inputs: Reset and drag flags. Outputs: Updated plots or a stale snapshot.
bool Session::Recalculate(bool resetView, bool live) {
  if(fClosed || !fSource) return false;
  if(!live && !resetView) SyncView(false);
  fPending = false;
  auto result = ComputeProjection(*fSource, fConfig, live && fReuseProjection ? &fResult : nullptr);
  if(!result.success) {
    fCurrent = false;
    SetStatus("OUT OF DATE: " + result.message);
    RepaintStatus();
    if(live && CanvasAlive(ResultCanvas())) {
      ResultCanvas()->Modified();
      ResultCanvas()->Update();
    } else Render(resetView);
    return false;
  }
  if(!live || !fReuseProjection)
    ActiveAxis().edges = ReadEdges(*result.total->GetXaxis());
  fResult = std::move(result);
  fCurrent = true;
  bool zero = !fResult.projections.empty() && fConfig.background.model == SubtractionModel::Template &&
    fConfig.background.selection != BackgroundTemplate::None;
  for(const auto& projection : fResult.projections)
    for(const auto& component : projection.components) zero = zero && component.alpha == 0.0;
  fStatus = zero ? "CURRENT: Background scale is zero; Scaled BG = 0, Net = Raw. Check Fraction / Manual f." :
    "CURRENT: Result matches the current settings. " + fResult.message;
  if(live) {
    fReuseProjection = true;
    RenderResult(false);
  } else Render(resetView);
  return true;
}

// ============== Tick ==============
// Purpose: Flush pending edits and the last coalesced drag frame.
// Inputs: Main-thread timer tick. Outputs: Safe update or closed invalid canvas session.
void Session::Tick() {
  if(fClosed) return;
  if(fWindow && (!CanvasAlive(TotalCanvas()) || !CanvasAlive(ResultCanvas()))) { Close(); return; }
  if(fWindow) fWindow->CollectRows();
  SyncView();
  SyncResultView();
  if(fGesture) UpdateDrag();
  else if(fPending && (!fWindow || !fWindow->Dirty())) Refresh();
}

// ============== Close ==============
// Purpose: Stop callbacks without touching a deleted matrix. Inputs: Deletion flag. Outputs: Closed/unmapped session.
void Session::Close(bool sourceDeleted) {
  if(fClosed) return;
  fClosed = true;
  fPending = false;
  if(fFits) fFits->Close();
  if(sourceDeleted) fSource = nullptr;
  for(auto* canvas : {TotalCanvas(), ResultCanvas()})
    if(CanvasAlive(canvas)) canvas->Disconnect(nullptr, &RootController::Instance());
  if(fWindow) fWindow->Detach();
}

// ============== Raise ==============
// Purpose: Raise an existing analysis. Inputs: None. Outputs: Visible window.
void Session::Raise() { if(fWindow && !fClosed) fWindow->Show(); }

// ============== SwitchAxis ==============
// Purpose: Keep independent axis configurations without reinterpreting energy/time coordinates.
// Inputs: New axis. Outputs: Recomputed total and restored per-axis gates.
void Session::SwitchAxis(Axis axis) {
  if(axis == fConfig.gateAxis || fClosed) return;
  if(fFits) fFits->Close();
  ActiveAxis().config = fConfig;
  fConfig = fAxes[axis == Axis::X ? 0 : 1].config;
  fSelectedId = fConfig.gates.empty() ? 0 : fConfig.gates.front().id;
  fSelectedBackground = false;
  fResultIndex = 0;
  fFirstBound = false;
  Changed();
  Refresh(true);
  if(fWindow) fWindow->Refresh(true);
}

// ============== SetBrowse ==============
// Purpose: Pause custom picking while keeping native ROOT input active.
// Inputs: Browse flag. Outputs: Cleared gesture and active tool.
void Session::SetBrowse(bool browse) {
  fBrowse = browse;
  fFirstBound = false;
  fDragging = -1;
  SetGesture(false);
  SetStatus(browse ? "Browse: native ROOT canvas interaction." : "Pick range: click two edges; drag a boundary; double-click a center.");
}

// ============== SetView ==============
// Purpose: Select independent display layers. Inputs: Layer flags. Outputs: Redrawn last result.
void Session::SetView(bool raw, bool background, bool net) {
  fShowRaw = raw; fShowBackground = background; fShowNet = net || (!raw && !background);
  Render();
}

// ============== SetResultIndex ==============
// Purpose: Browse Separate results without invalidating the calculation. Inputs: Index. Outputs: Selected spectrum.
void Session::SetResultIndex(std::size_t index) { fResultIndex = index; Render(); }

// ============== UpdateDrag ==============
// Purpose: Coalesce motion without postponing updates until release.
// Inputs: Latest gate bounds. Outputs: At most one new right-hand plot per 40 ms.
void Session::UpdateDrag() {
  if(!fPending || !fGesture || !fWindow) return;
  const auto now = static_cast<unsigned long long>(gSystem->Now());
  if(now < fNextFrame) return;
  fNextFrame = now + 40;
  Recalculate(false, true);
}

// ============== SetGesture ==============
// Purpose: Keep the picked object alive until release. Inputs: Drag state. Outputs: Final full validation.
void Session::SetGesture(bool active) {
  if(fGesture == active) return;
  fGesture = active;
  if(active) {
    fNextFrame = 0;
    fDragChanged = false;
    fReuseProjection = fCurrent && fResult.success;
    if(!fSelectedBackground && fConfig.combination == Combination::Separate) {
      std::size_t index = 0;
      for(const auto& gate : fConfig.gates) if(gate.enabled) {
        if(gate.id == fSelectedId) { fResultIndex = index; break; }
        ++index;
      }
    }
  } else {
    fReuseProjection = false;
    if(fDragChanged) Refresh();
    else Render();
  }
}

// ============== Activate ==============
// Purpose: Select and focus a canvas after a left click or explicit toolbar choice. Inputs: Canvas. Outputs: Red frame and key target.
void Session::Activate(TCanvas* canvas) {
  if(fClosed || !canvas || (canvas != TotalCanvas() && canvas != ResultCanvas())) return;
  if(gVirtualX && canvas->GetCanvasID() >= 0)
    gVirtualX->SetInputFocus(gVirtualX->GetWindowID(canvas->GetCanvasID()));
  const bool total = canvas == TotalCanvas();
  if(total == fActiveTotal) return;
  fActiveTotal = total;
  if(fWindow) fWindow->RefreshActive();
}

// ============== ActiveCanvas ==============
// Purpose: Resolve the shared toolbar target without consulting gPad. Inputs: None. Outputs: Owned canvas.
TCanvas* Session::ActiveCanvas() const { return fActiveTotal ? TotalCanvas() : ResultCanvas(); }

// ============== CanvasEvent ==============
// Purpose: Apply gate gestures after ROOT input, preserving native drags on other objects.
// Inputs: Canvas-local event and selected object. Outputs: Stable gate edits or Browse behavior.
void Session::CanvasEvent(TCanvas* canvas, int event, int px, int py, TObject* selected) {
  if(fClosed || (canvas != TotalCanvas() && canvas != ResultCanvas())) return;
  if(fWindow) fWindow->UpdateEventStatus(canvas, event, px, py, selected);
  if(event == kKeyPress || event == kArrowKeyPress) {
    const int key = py ? py : px;
    if(key == kKey_Left) { Pan(canvas, -1); return; }
    if(key == kKey_Right) { Pan(canvas, 1); return; }
    if(key == kKey_o) { Unzoom(canvas); return; }
    if(key == kKey_w) { Rebin(canvas, false); return; }
    if(key == kKey_q) { Rebin(canvas, true); return; }
    if(key == kKey_F9) {
      RootPluginDetail::ToggleCrosshair(*canvas);
      return;
    }
    if(key == kKey_l) {
      if(!Display(canvas)) return;
      TVirtualPad::TContext context(canvas);
      canvas->SetLogy(!canvas->GetLogy());
      if(canvas == TotalCanvas()) canvas->Update();
      else SyncResultView();
      return;
    }
    if(canvas != TotalCanvas()) return;
    if(key == kKey_Escape) { SetBrowse(true); return; }
    if(fBrowse) return;
    if(key == kKey_Delete) DeleteSelected();
    if((key == kKey_Return || key == kKey_Enter) && fWindow) fWindow->Submit(true);
    return;
  }
  if(canvas == ResultCanvas()) { SyncResultView(); return; }
  if(!fGesture) SyncView();
  if(fBrowse || !fTotalDisplay) return;
  const bool inPlot = RootPluginDetail::InPlot(*canvas, px, py);
  const double x = canvas->PadtoX(canvas->AbsPixeltoX(px));
  const bool allowed = selected == fTotalDisplay.get() || dynamic_cast<TFrame*>(selected) ||
    (selected && selected->GetUniqueID() == kGateMarker);
  if(event == kButton1Double && inPlot && allowed) {
    if(fWindow && !fWindow->Submit(false)) return;
    fFirstBound = false; fIgnoreUp = true;
    auto* gate = SelectedGate();
    if(!gate) AddGate(false, x, true);
    else {
      const double offset = fSelectedBackground && fConfig.background.selection == BackgroundTemplate::ManualRelative ? Anchor() : 0.0;
      const double width = gate->high - gate->low;
      const auto limits = GateLimits(fSelectedBackground);
      const double low = std::clamp(x - offset - width / 2.0, limits.first, limits.second - width);
      SetBounds(low, low + width);
    }
    return;
  }
  if(event == kButton1Down && inPlot && allowed) {
    if(fWindow && !fWindow->Submit(false)) return;
    fClick = true; fDownX = px; fDownY = py; fDragging = -1;
    for(std::size_t index = 0; index < fMarkers.size(); ++index) {
      auto& marker = fMarkers[index];
      if(selected == marker.line.get()) {
        Select(marker.background, marker.id);
        fDragging = static_cast<int>(index);
        SetGesture(true);
        break;
      }
    }
  } else if(event == kButton1Motion && fDragging >= 0) {
    auto& marker = fMarkers[fDragging];
    const auto limits = GateLimits(marker.background);
    const double point = std::clamp(x - marker.anchor, limits.first, limits.second);
    auto* gate = SelectedGate();
    if(!gate) return;
    double low = marker.upper ? gate->low : point;
    double high = marker.upper ? point : gate->high;
    if(low > high) {
      std::swap(low, high);
      for(auto& other : fMarkers)
        if(other.id == marker.id && other.background == marker.background) other.upper = !other.upper;
    }
    if(low < high) SetBounds(low, high, true);
  } else if(event == kButton1Up) {
    if(fIgnoreUp) { fIgnoreUp = false; fClick = false; return; }
    if(fDragging >= 0) {
      fDragging = -1; fClick = false; SetGesture(false); return;
    }
    if(fClick && inPlot && std::abs(px - fDownX) <= 4 && std::abs(py - fDownY) <= 4) {
      if(!fFirstBound) { fFirstX = x; fFirstBound = true; SetStatus("First edge selected. Click the second edge."); }
      else {
        fFirstBound = false;
        const double low = std::min(x, fFirstX);
        const double high = std::max(x, fFirstX);
        if(low < high) {
          if(!SelectedGate()) AddGate(false, (low + high) / 2.0, true);
          const double anchor = fSelectedBackground && fConfig.background.selection == BackgroundTemplate::ManualRelative ? Anchor() : 0.0;
          SetBounds(low - anchor, high - anchor);
        }
      }
    }
    fClick = false;
  }
}

} // namespace MatrixGate::Detail
