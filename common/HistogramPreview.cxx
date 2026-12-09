#include "HistogramPreview.h"
#include <RootPlugins/HistogramPrompt.h>
#include <TCanvas.h>
#include <TList.h>
#include <TROOT.h>
#include <string>

namespace {
TH1* latest = nullptr;
}

// ============== LatestHistogram ==============
// Purpose: Supply both prompt aliases. Inputs: None. Outputs: Reference updated on publication and deletion.
TH1* const& RootPlugins::LatestHistogram() { return latest; }

namespace RootPluginDetail {

// ============== HistogramPreview ==============
// Purpose: Observe native deletions. Inputs: None. Outputs: An empty preview.
HistogramPreview::HistogramPreview() {
  gROOT->GetListOfCleanups()->Add(this);
}

// ============== ~HistogramPreview ==============
// Purpose: Release the preview window and data. Inputs: None. Outputs: Cleared ROOT references.
HistogramPreview::~HistogramPreview() {
  if(latest == fHistogram.get()) latest = nullptr;
  if(gROOT && gROOT->GetListOfCleanups()) gROOT->GetListOfCleanups()->Remove(this);
}

// ============== Show ==============
// Purpose: Draw an independent spectrum and publish it to Cling.
// Inputs: Owned snapshot and source pad. Outputs: A focused preview with the new histogram.
void HistogramPreview::Show(std::unique_ptr<TH1> snapshot, TVirtualPad* sourcePad) {
  snapshot->SetName("extracted_hist");

  // A user can start a fit on a previous extraction and extract from that canvas in turn.
  // Keep that source alive under native pad ownership while replacing the plugin's slot.
  if(sourcePad && fHistogram && sourcePad->GetListOfPrimitives()->FindObject(fHistogram.get()) == fHistogram.get()) {
    if(fCanvas && fCanvas.get() != sourcePad && fCanvas->GetListOfPrimitives())
      fCanvas->GetListOfPrimitives()->Remove(fHistogram.get());
    fHistogram->SetBit(kCanDelete);
    fHistogram.release();
  }
  if(sourcePad && sourcePad->GetCanvas() == fCanvas.get())
    fCanvas.release();

  if(!fCanvas || !gROOT->GetListOfCanvases()->FindObject(fCanvas.get()) || !*fCanvas->GetName()) {
    fCanvas = std::make_unique<TCanvas>();
    fCanvas->SetBit(kMustCleanup);
  }
  fCanvas->cd();
  fCanvas->Clear();
  fHistogram = std::move(snapshot);
  latest = fHistogram.get();
  fCanvas->SetTitle((std::string("Extracted histogram - ") + latest->GetTitle()).c_str());
  latest->Draw("hist");
  fCanvas->Modified();
  fCanvas->Update();
  fCanvas->RaiseWindow();
  fCanvas->cd();
}

// ============== RecursiveRemove ==============
// Purpose: Respect native deletes and file closures. Inputs: Removed ROOT object. Outputs: Cleared borrowed addresses.
void HistogramPreview::RecursiveRemove(TObject* object) {
  if(object == latest) latest = nullptr;
  if(object == fHistogram.get()) fHistogram.release();
  if(object == fCanvas.get()) fCanvas.release();
}

} // namespace RootPluginDetail
