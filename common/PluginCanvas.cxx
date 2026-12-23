#include <RootPlugins/detail/PluginCanvas.h>
#include <set>
#include <TCanvas.h>
#include <TList.h>
#include <TROOT.h>

namespace {

class ReservedCanvases : public TObject {
public:
  // ============== ReservedCanvases ==============
  // Purpose: Observe canvas destruction. Inputs: None. Outputs: Registered observer.
  ReservedCanvases() { gROOT->GetListOfCleanups()->Add(this); }

  // ============== ~ReservedCanvases ==============
  // Purpose: Release the observer. Inputs: None. Outputs: Detached registry.
  ~ReservedCanvases() override {
    if(gROOT && gROOT->GetListOfCleanups()) gROOT->GetListOfCleanups()->Remove(this);
  }

  // ============== RecursiveRemove ==============
  // Purpose: Retire a destroyed identity. Inputs: Removed object. Outputs: Updated registry.
  void RecursiveRemove(TObject* object) override { canvases.erase(object); }

  std::set<const TObject*> canvases;
};

// ============== Registry ==============
// Purpose: Share live canvas identities across plugins. Inputs: None. Outputs: Registry.
ReservedCanvases& Registry() {
  static ReservedCanvases registry;
  return registry;
}

} // namespace

// ============== ReservePluginCanvas ==============
// Purpose: Keep interaction in the owning plugin. Inputs: Its canvas. Outputs: Reserved identity.
void RootPluginDetail::ReservePluginCanvas(TCanvas& canvas) {
  canvas.SetBit(TObject::kMustCleanup);
  Registry().canvases.insert(&canvas);
}

// ============== IsReservedPluginCanvas ==============
// Purpose: Check canvas ownership. Inputs: Live canvas. Outputs: True for an internal plugin plot.
bool RootPluginDetail::IsReservedPluginCanvas(const TCanvas& canvas) {
  return Registry().canvases.count(&canvas) != 0;
}
