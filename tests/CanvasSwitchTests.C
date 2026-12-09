#include <PhotoPeakFit/PhotoPeakSession.h>
#include <PhotoPeakFit/detail/PhotoPeakRootController.h>
#include <MatrixGate/detail/MatrixGateRootController.h>
#include "../MatrixGate/session/MatrixGateSession.h"
#include <Buttons.h>
#include <TCanvas.h>
#include <TH2D.h>
#include <TROOT.h>
#include <TSystem.h>

namespace {

// ============== Require ==============
// Purpose: Report a failed regression. Inputs: Assertion and description. Outputs: Test status.
void Require(bool ok, const char* description) {
  if(!ok) {
    Error("CanvasSwitchTests", "%s", description);
    gSystem->Exit(1);
  }
}

// ============== ClickSpectrum ==============
// Purpose: Deliver a ROOT plot click. Inputs: Pad and selected histogram. Outputs: Canvas signals.
void ClickSpectrum(TVirtualPad* pad, TH1* hist) {
  auto* canvas = pad->GetCanvas();
  canvas->Update();
  const int x = pad->XtoAbsPixel((pad->GetUxmin() + pad->GetUxmax()) / 2);
  const int y = pad->YtoAbsPixel((pad->GetUymin() + pad->GetUymax()) / 2);
  if(!gROOT->IsBatch()) {
    canvas->HandleInput(kButton1Down, x, y);
    canvas->HandleInput(kButton1Up, x, y);
    return;
  }
  canvas->SetSelectedPad(static_cast<TPad*>(pad));
  canvas->SetSelected(hist);
  canvas->ProcessedEvent(kButton1Down, x, y, hist);
  canvas->ProcessedEvent(kButton1Up, x, y, hist);
}

} // namespace

// ============== CanvasSwitchTests ==============
// Purpose: Exercise one editor across canvases loaded through the combined macro.
// Inputs: Load.C already executed. Set native for the MatrixGate GUI checks. Outputs: Test status.
void CanvasSwitchTests(bool native = false) {
  auto& editor = PhotoPeakRootController::Instance();
  TH1D first("beforeStart", "Before Start", 100, 0, 100);
  TH1D sixth("sixth", "Sixth pad", 100, 0, 100);
  TH1D second("second", "Second pad", 100, 0, 100);
  TH1D late("afterStart", "After Start", 100, 0, 100);
  for(auto* hist : {&first, &sixth, &second, &late})
    hist->Fill(38, 10);
  TCanvas existing("existingCanvas", "Existing canvas");
  first.Draw();
  TCanvas divided("dividedCanvas", "Divided canvas");
  divided.Divide(3, 2);
  Require(gPad == &divided, "Divide preserves the current parent pad");
  auto* pad2 = divided.cd(2);
  second.Draw();
  auto* pad6 = divided.cd(6);
  sixth.Draw();
  Require(PhotoPeakFit::Start() && editor.ActiveSession()->Pad() == pad6, "start on gPad");
  auto* initial = editor.ActiveSession();
  initial->AddPeak(38);
  ClickSpectrum(pad2, &second);
  Require(editor.ActiveSession()->Pad() == pad2, "switch to another subpad");
  ClickSpectrum(&existing, &first);
  Require(editor.ActiveSession()->Canvas() == &existing, "switch to a pre-existing canvas");
  TCanvas created("MatrixGateTotal", "Ordinary canvas with an internal-looking name");
  late.Draw();
  ClickSpectrum(&created, &late);
  Require(editor.ActiveSession()->Histogram() == &late && editor.ActiveSession()->State().request.peaks.empty(),
    "first click on a newly created canvas selects its spectrum without adding a peak");
  created.ProcessedEvent(kKeyPress, 'l', 0, &late);
  Require(created.GetLogy() && !pad6->GetLogy(), "keyboard shortcuts follow the clicked canvas");
  ClickSpectrum(pad6, &sixth);
  Require(editor.ActiveSession() == initial && initial->State().request.peaks.size() == 1,
    "returning to pad 6 restores the original target and peak");

  if(native) {
    Require(!gROOT->IsBatch(), "native ROOT required for MatrixGate");
    TH2D matrix("matrixSwitch", "Matrix", 100, 0, 100, 100, 0, 100);
    matrix.Fill(50, 50, 10);
    MatrixGate::Config config;
    config.gates = {{1, "Signal", 45, 55, true}};
    Require(MatrixGate::Start(&matrix, config), "start MatrixGate");
    auto* gate = MatrixGate::Detail::RootController::Instance().Find(&matrix);
    gate->SetBrowse(true);
    for(auto* canvas : {gate->TotalCanvas(), gate->ResultCanvas()}) {
      canvas->SetName("renamedGatePlot");
      auto* hist = gate->Display(canvas);
      ClickSpectrum(canvas, hist);
      Require(gate->ActiveCanvas() == canvas && editor.ActiveSession() == initial,
        "MatrixGate alone handles clicks on its embedded canvas");
      Require(!PhotoPeakFit::Start(hist, canvas), "explicit startup respects the same exclusion");
    }
    Require(gate->OpenPhotoPeak(2), "open the gated spectrum with the MatrixGate Fit action");
    auto* snapshot = editor.ActiveSession();
    Require(snapshot && snapshot != initial && snapshot->Histogram() != gate->Display(gate->ResultCanvas()),
      "Fit activates an independent spectrum");
    ClickSpectrum(pad6, &sixth);
    Require(editor.ActiveSession() == initial, "switch from snapshot to ordinary pad");
    ClickSpectrum(snapshot->Pad(), snapshot->Histogram());
    Require(editor.ActiveSession() == snapshot, "switch back to the same snapshot");
    ClickSpectrum(pad6, &sixth);
    gate->Select(false, 1);
    Require(gate->SetBounds(46, 54) && snapshot->State().sourceOutOfDate,
      "editing the gate marks its previous fit snapshot stale");
    Require(gate->OpenPhotoPeak(2) && editor.ActiveSession() == snapshot && !snapshot->State().sourceOutOfDate,
      "Fit refreshes the existing snapshot and brings the shared editor back to it");
    Require(MatrixGate::Stop(&matrix), "close MatrixGate");
  }

  PhotoPeakFit::StopAll();
  ClickSpectrum(&existing, &first);
  Require(!editor.ActiveSession(), "StopAll disables canvas switching");
  Require(PhotoPeakFit::Start(&late, &created), "restart the mode");
  created.Close();
  editor.Poll();
  ClickSpectrum(&existing, &first);
  Require(editor.ActiveSession() && editor.ActiveSession()->Histogram() == &first,
    "closing the only visited canvas leaves the mode available on other canvases");
  Require(PhotoPeakFit::Stop(&existing), "explicitly stop the last target");
  ClickSpectrum(pad2, &second);
  Require(!editor.ActiveSession(), "stopping the last target disables canvas switching");
  Printf("PASS PhotoPeakFit cross-canvas switching");
}
