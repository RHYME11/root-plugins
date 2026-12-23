#include "MatrixGateSession.h"
#include "MatrixGateWindow.h"
#include "MatrixGatePhotoPeakBridge.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <TLine.h>

namespace MatrixGate::Detail {

// ============== SelectedGate ==============
// Purpose: Resolve stable selection after edits or sorting. Inputs: None. Outputs: Borrowed gate.
Gate* Session::SelectedGate() {
  auto& gates = fSelectedBackground ? fConfig.background.gates : fConfig.gates;
  for(auto& gate : gates) if(gate.id == fSelectedId) return &gate;
  return nullptr;
}

// ============== SelectedGate ==============
// Purpose: Read stable selection. Inputs: None. Outputs: Borrowed const gate.
const Gate* Session::SelectedGate() const { return const_cast<Session*>(this)->SelectedGate(); }

// ============== GateEdges ==============
// Purpose: Read the active source grid. Inputs: None. Outputs: Gate-axis edges.
const std::vector<double>& Session::GateEdges() const {
  return ActiveAxis().edges;
}

// ============== Anchor ==============
// Purpose: Position relative background windows for the shown selection. Inputs: None. Outputs: Physical midpoint.
double Session::Anchor() const {
  double low = std::numeric_limits<double>::infinity();
  double high = -low;
  std::size_t index = 0;
  for(const auto& gate : fConfig.gates) {
    if(!gate.enabled) continue;
    if(fConfig.combination == Combination::Separate && index++ == fResultIndex)
      return (gate.low + gate.high) / 2.0;
    low = std::min(low, gate.low);
    high = std::max(high, gate.high);
  }
  if(std::isfinite(low) && std::isfinite(high)) return (low + high) / 2.0;
  const auto range = VisibleRange();
  return (range.first + range.second) / 2.0;
}

// ============== VisibleRange ==============
// Purpose: Read the remembered physical zoom. Inputs: None. Outputs: Visible low/high edges.
std::pair<double, double> Session::VisibleRange() const {
  return ActiveAxis().view;
}

// ============== Anchors ==============
// Purpose: Locate every physical instance of relative windows. Inputs: Config. Outputs: Signal centers.
std::vector<double> Session::Anchors(const Config& config) const {
  std::vector<double> centers;
  double low = std::numeric_limits<double>::infinity();
  double high = -low;
  for(const auto& gate : config.gates) if(gate.enabled) {
    centers.push_back((gate.low + gate.high) / 2.0);
    low = std::min(low, gate.low); high = std::max(high, gate.high);
  }
  if(config.combination == Combination::Union && !centers.empty()) centers = {(low + high) / 2.0};
  if(centers.empty()) {
    const auto range = VisibleRange();
    centers = {(range.first + range.second) / 2.0};
  }
  return centers;
}

// ============== GateLimits ==============
// Purpose: Bound absolute or relative edits by all physical gate instances. Inputs: Gate kind. Outputs: Allowed coordinates.
std::pair<double, double> Session::GateLimits(bool background) const {
  auto range = VisibleRange();
  if(background && fConfig.background.selection == BackgroundTemplate::ManualRelative) {
    const auto centers = Anchors(fConfig);
    range.first -= *std::min_element(centers.begin(), centers.end());
    range.second -= *std::max_element(centers.begin(), centers.end());
  }
  return range;
}

// ============== ConstrainGates ==============
// Purpose: Preserve visible gates and proportionally remap only out-of-view gates.
// Inputs: Mutable config and old/new zoom. Outputs: Every physical gate remains visible.
void Session::ConstrainGates(Config& config, std::pair<double, double> oldRange,
  std::pair<double, double> newRange) const {
  auto oldCenters = Anchors(config);
  const bool hasSignal = std::any_of(config.gates.begin(), config.gates.end(), [](const Gate& gate) { return gate.enabled; });
  if(!hasSignal) oldCenters = {(oldRange.first + oldRange.second) / 2.0};
  auto constrain = [](Gate& gate, std::pair<double, double> from, std::pair<double, double> to) {
    if(gate.low >= to.first && gate.high <= to.second) return;
    const double scale = (to.second - to.first) / (from.second - from.first);
    double low = to.first + (gate.low - from.first) * scale;
    double high = to.first + (gate.high - from.first) * scale;
    const double width = std::min(high - low, to.second - to.first);
    low = std::clamp(low, to.first, to.second - width);
    gate.low = low; gate.high = low + width;
  };
  for(auto& gate : config.gates) constrain(gate, oldRange, newRange);
  if(config.background.selection == BackgroundTemplate::ManualRelative) {
    auto centers = Anchors(config);
    if(!hasSignal) centers = {(newRange.first + newRange.second) / 2.0};
    oldRange.first -= *std::min_element(oldCenters.begin(), oldCenters.end());
    oldRange.second -= *std::max_element(oldCenters.begin(), oldCenters.end());
    newRange.first -= *std::min_element(centers.begin(), centers.end());
    newRange.second -= *std::max_element(centers.begin(), centers.end());
  }
  for(auto& gate : config.background.gates) constrain(gate, oldRange, newRange);
}

// ============== Select ==============
// Purpose: Change selection without invalidating numerical results. Inputs: Kind/ID. Outputs: Highlight and editor.
void Session::Select(bool background, std::uint64_t id) {
  fSelectedBackground = background;
  fSelectedId = id;
  fFirstBound = false;
  if(fWindow) fWindow->Refresh(true);
  Preview();
}

// ============== AddGate ==============
// Purpose: Add a stable signal/background window on the active grid. Inputs: Kind/optional center. Outputs: Selected gate.
void Session::AddGate(bool background, double center, bool explicitCenter) {
  if(fClosed) return;
  const auto& edges = GateEdges();
  if(edges.size() < 2) return;
  SyncView();
  if(background && fConfig.background.model == SubtractionModel::RadWareStandard) {
    SetStatus("Manual BG gates require Model = Template subtraction."); return;
  }
  if(background && fConfig.background.selection != BackgroundTemplate::ManualRelative)
    fConfig.background.selection = BackgroundTemplate::Manual;
  const auto range = GateLimits(background);
  const double span = range.second - range.first;
  const double width = std::min(span, std::max(span / 20.0, edges[1] - edges[0]));
  const double anchor = background && fConfig.background.selection == BackgroundTemplate::ManualRelative ? Anchor() : 0.0;
  if(!explicitCenter) center = (range.first + range.second) / 2.0 + anchor;
  center = std::clamp(center - anchor, range.first + width / 2.0, range.second - width / 2.0);
  auto used = [&](std::uint64_t id) {
    if(!id) return true;
    for(const auto* list : {&fConfig.gates, &fConfig.background.gates})
      for(const auto& gate : *list) if(gate.id == id) return true;
    return false;
  };
  while(used(fNextId)) ++fNextId;
  const auto id = fNextId++;
  double low = center - width / 2.0;
  double high = center + width / 2.0;

  auto& gates = background ? fConfig.background.gates : fConfig.gates;
  gates.push_back({id, background ? "Background" : "Signal", low, high, true});
  SnapGate(gates.back(), anchor, true);
  const auto visible = VisibleRange();
  ConstrainGates(fConfig, visible, visible);
  Changed();
  Select(background, id);
  Render();
}

// ============== DeleteSelected ==============
// Purpose: Purge one gate and its historical products. Inputs: None. Outputs: Recomputed or empty affected results.
void Session::DeleteSelected() {
  const auto deleted = fSelectedId;
  const bool background = fSelectedBackground;
  auto erase = [&](Config& config) {
    auto& list = background ? config.background.gates : config.gates;
    list.erase(std::remove_if(list.begin(), list.end(), [&](const Gate& gate) { return gate.id == deleted; }), list.end());
    if(background && list.empty() && (config.background.selection == BackgroundTemplate::Manual ||
      config.background.selection == BackgroundTemplate::ManualRelative)) config.background.selection = BackgroundTemplate::None;
  };
  auto& gates = background ? fConfig.background.gates : fConfig.gates;
  if(!SelectedGate()) return;
  if(fFits) fFits->Close(true);
  erase(fConfig);
  const auto range = VisibleRange();
  ConstrainGates(fConfig, range, range);
  erase(ActiveAxis().config);
  if(fWindow) fWindow->ForgetGate(fConfig.gateAxis, background, deleted);
  fSelectedId = gates.empty() ? 0 : gates.front().id;
  auto total = std::move(fResult.total);
  fResult = Result{};
  fResult.total = std::move(total);
  fResult.config = fConfig;
  fResultIndex = 0;
  Changed();
  if(fWindow) fWindow->Refresh(true);
  Refresh();
}

// ============== SnapGate ==============
// Purpose: Snap pointer edits to source edges and expand typed ranges to full bins.
// Inputs: Gate, physical offset and input mode. Outputs: Nonempty half-open bounds.
void Session::SnapGate(Gate& gate, double anchor, bool nearest) const {
  const auto& edges = GateEdges();
  const double low = gate.low + anchor;
  const double high = gate.high + anchor;
  if(!(edges.front() <= low && low < high && high <= edges.back())) return;
  auto first = std::upper_bound(edges.begin(), edges.end(), low) - 1;
  auto last = std::lower_bound(edges.begin(), edges.end(), high);
  if(nearest) {
    auto left = low - *first < *(first + 1) - low ? first : first + 1;
    auto right = high - *(last - 1) < *last - high ? last - 1 : last;
    if(left >= right) {
      const auto middle = std::upper_bound(edges.begin(), edges.end() - 1, low + (high - low) / 2);
      left = middle - 1;
      right = middle;
    }
    first = left;
    last = right;
  }
  gate.low = *first - anchor;
  gate.high = *last - anchor;
}

// ============== MarkerEdge ==============
// Purpose: Show actual bin coverage even for imported or shared relative gates.
// Inputs: Gate, physical offset and side. Outputs: Source-axis edge.
double Session::MarkerEdge(const Gate& gate, double anchor, bool upper) const {
  auto actual = gate;
  SnapGate(actual, anchor, false);
  return (upper ? actual.high : actual.low) + anchor;
}

// ============== SetBounds ==============
// Purpose: Move selected boundaries without changing identity. Inputs: Coordinates/preview flag. Outputs: Accepted bounds.
bool Session::SetBounds(double low, double high, bool preview) {
  auto* gate = SelectedGate();
  if(!gate || !std::isfinite(low) || !std::isfinite(high) || low >= high) return false;
  const auto limits = GateLimits(fSelectedBackground);
  const bool relative = fSelectedBackground && fConfig.background.selection == BackgroundTemplate::ManualRelative;
  const double anchor = relative ? (fDragging >= 0 ? fMarkers[fDragging].anchor : Anchor()) : 0.0;
  Gate snapped{gate->id, {}, low, high};
  SnapGate(snapped, anchor, true);
  low = snapped.low;
  high = snapped.high;
  if(low == gate->low && high == gate->high) {
    if(preview) Preview();
    return true;
  }
  if(low < limits.first || high > limits.second) {
    SetStatus("Gate bounds must stay inside the visible zoom range."); return false;
  }
  gate->low = low;
  gate->high = high;
  const auto range = VisibleRange();
  ConstrainGates(fConfig, range, range);
  Changed();
  if(preview) {
    Preview();
    UpdateDrag();
  } else if(fWindow) {
    Refresh();
  }
  return true;
}

} // namespace MatrixGate::Detail
