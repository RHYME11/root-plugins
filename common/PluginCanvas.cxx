#include <RootPlugins/detail/PluginCanvas.h>
#include <set>
#include <TCanvas.h>
#include <KeySymbols.h>
#include <TVirtualX.h>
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

namespace RootPluginDetail {

// ============== CanvasAlive ==============
// Purpose: Check registration before dereferencing. Inputs: Borrowed canvas. Outputs: Liveness.
bool CanvasAlive(TCanvas* canvas) {
  return canvas && gROOT && gROOT->GetListOfCanvases() && gROOT->GetListOfCanvases()->FindObject(canvas);
}

// ============== InPlot ==============
// Purpose: Exclude axes and margins. Inputs: Pad and pixels. Outputs: Frame hit.
bool InPlot(TVirtualPad& pad, int px, int py) {
  return px >= pad.XtoAbsPixel(pad.GetUxmin()) && px <= pad.XtoAbsPixel(pad.GetUxmax()) &&
    py >= pad.YtoAbsPixel(pad.GetUymax()) && py <= pad.YtoAbsPixel(pad.GetUymin());
}

// ============== ToggleCrosshair ==============
// Purpose: Toggle native crosshairs. Inputs: Owning canvas. Outputs: Redrawn view.
void ToggleCrosshair(TCanvas& canvas) {
  canvas.SetCrosshair(!canvas.HasCrosshair());
  canvas.Modified();
  canvas.Update();
}

// ============== ReceivesKey ==============
// Purpose: Match native keyboard focus. Inputs: Live canvas and event. Outputs: Window match.
bool ReceivesKey(TCanvas& canvas, const Event_t& event) {
  return canvas.GetCanvasID() >= 0 && gVirtualX->GetWindowID(canvas.GetCanvasID()) == event.fWindow;
}

// ============== DecodeKey ==============
// Purpose: Recognize Shift+E and mislabeled Cocoa F9. Inputs: Native key event. Outputs: Key and flags.
CanvasKey DecodeKey(Event_t& event) {
  UInt_t symbol = 0;
  char text[8] = {};
  gVirtualX->LookupString(&event, text, sizeof(text), symbol);
  return {symbol, symbol == kKey_F8 && event.fCode == 0xf70c && gVirtualX->InheritsFrom("TGCocoa"),
    symbol == kKey_E || (symbol == kKey_e && (event.fState & kKeyShiftMask))};
}

// ============== Paint ==============
// Purpose: Span the current frame on either Y scale. Inputs: ROOT options. Outputs: Painted line.
void VerticalLine::Paint(Option_t* option) {
  if(!gPad) return;
  SetY1(gPad->PadtoY(gPad->GetUymin()));
  SetY2(gPad->PadtoY(gPad->GetUymax()));
  TLine::Paint(option);
}

} // namespace RootPluginDetail
