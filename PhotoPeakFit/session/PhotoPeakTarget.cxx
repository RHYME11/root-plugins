#include "PhotoPeakTarget.h"
#include <RootPlugins/detail/PluginCanvas.h>

#include <TCanvas.h>
#include <TH1.h>
#include <TList.h>
#include <TROOT.h>
#include <TVirtualPad.h>

namespace {

// ============== ContainsPad ==============
// Purpose: Locate a borrowed pad by identity in a live canvas hierarchy.
// Inputs: Live parent and requested pad identity.
// Outputs: True without dereferencing a missing requested pad.
bool ContainsPad(TVirtualPad* parent, TVirtualPad* requested) {
  if(parent == requested)
    return true;
  if(!parent->GetListOfPrimitives())
    return false;
  TIter next(parent->GetListOfPrimitives());
  while(TObject* object = next()) {
    auto* child = dynamic_cast<TVirtualPad*>(object);
    if(child && ContainsPad(child, requested))
      return true;
  }
  return false;
}

} // namespace

// ============== IsPhotoPeakPadAlive ==============
// Purpose: Validate borrowed canvas and pad pointers before accessing them.
// Inputs: Canvas and pad identities.
// Outputs: True only while both remain in ROOT's live canvas hierarchy.
bool IsPhotoPeakPadAlive(TCanvas* canvas, TVirtualPad* pad) {
  return pad && RootPluginDetail::CanvasAlive(canvas) && ContainsPad(canvas, pad);
}

// ============== IsPhotoPeakTargetDrawn ==============
// Purpose: Check direct target membership without dereferencing the target.
// Inputs: Live pad and histogram identity.
// Outputs: True when the histogram is still directly drawn.
bool IsPhotoPeakTargetDrawn(TVirtualPad* pad, TH1* histogram) {
  return pad && histogram && pad->GetListOfPrimitives() &&
    pad->GetListOfPrimitives()->FindObject(histogram) == histogram;
}

// ============== PhotoPeakLayers ==============
// Purpose: Enumerate selectable layers. Inputs: Live pad. Outputs: Spectra in drawing order.
std::vector<TH1*> PhotoPeakLayers(TVirtualPad* pad) {
  std::vector<TH1*> layers;
  if(!pad || !pad->GetListOfPrimitives()) return layers;
  TIter next(pad->GetListOfPrimitives());
  while(auto* object = next()) {
    auto* histogram = dynamic_cast<TH1*>(object);
    if(histogram && histogram->GetDimension() == 1 &&
       std::string(histogram->GetName()).rfind("PhotoPeakBackground_", 0) != 0)
      layers.push_back(histogram);
  }
  return layers;
}

// ============== ResolvePhotoPeakTarget ==============
// Purpose: Prefer the explicit or remembered target. Inputs: Pad and request. Outputs: Valid target or error.
TH1* ResolvePhotoPeakTarget(TVirtualPad* pad, TH1* explicitTarget, std::string& error) {
  if(explicitTarget) {
    if(IsPhotoPeakTargetDrawn(pad, explicitTarget) && explicitTarget->GetDimension() == 1)
      return explicitTarget;
    error = "the requested target must be a one-dimensional histogram drawn in the pad";
    return nullptr;
  }
  const auto layers = PhotoPeakLayers(pad);
  if(!layers.empty()) return layers.front();
  error = "draw a one-dimensional histogram in the pad first";
  return nullptr;
}
