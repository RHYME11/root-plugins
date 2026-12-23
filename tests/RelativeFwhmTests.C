#include <PhotoPeakFit/PhotoPeakControlWindow.h>
#include <PhotoPeakFit/PhotoPeakSession.h>
#include <TCanvas.h>
#include <TGClient.h>
#include <TGTextEntry.h>
#include <TH1D.h>
#include <TSystem.h>
#include <cmath>

namespace {

// ============== FindEntry ==============
// Purpose: Locate an editor field. Inputs: Frame and widget ID. Outputs: Entry or null.
TGTextEntry* FindEntry(TGCompositeFrame* parent, int id) {
  TIter next(parent->GetList());
  while(auto* child = dynamic_cast<TGFrameElement*>(next())) {
    if(auto* entry = dynamic_cast<TGTextEntry*>(child->fFrame))
      if(entry->WidgetId() == id)
        return entry;
    if(auto* frame = dynamic_cast<TGCompositeFrame*>(child->fFrame))
      if(auto* entry = FindEntry(frame, id))
        return entry;
  }
  return nullptr;
}

// ============== CheckWidth ==============
// Purpose: Stop on a regression. Inputs: Condition and description. Outputs: Failure status.
void CheckWidth(bool ok, const char* message) {
  if(!ok) {
    Error("RelativeFwhmTests", "%s", message);
    gSystem->Exit(1);
  }
}

} // namespace

// ============== RelativeFwhmTests ==============
// Purpose: Verify live previews and committed widths using native ROOT controls.
// Inputs: Run after LoadPhotoPeakFit.C in desktop ROOT. Outputs: Test status.
void RelativeFwhmTests() {
  TCanvas canvas("widthTest", "Width test");
  TH1D hist("widthTestHist", "", 2500, 0, 2500);
  hist.Draw();
  canvas.Update();
  PhotoPeakSession session(&canvas, &canvas, &hist);
  session.SetRange(500, 2200);
  session.AddPeak(1000);
  session.AddPeak(2000);
  PhotoPeakControlWindow* panel = nullptr;
  TIter next(gClient->GetListOfWindows());
  while(auto* object = next())
    if(auto* candidate = dynamic_cast<PhotoPeakControlWindow*>(object))
      panel = candidate;
  CheckWidth(panel, "missing panel");
  auto* f = FindEntry(panel, 20);
  auto* g = FindEntry(panel, 21);
  auto* h = FindEntry(panel, 22);
  auto* width = FindEntry(panel, 1020);
  CheckWidth(f && g && h && width, "missing fields");
  auto near = [](double a, double b) { return std::abs(a - b) < 1e-9; };
  auto preview = [&](double squared) {
    gSystem->ProcessEvents();
    return near(std::stod(width->GetText()), std::sqrt(squared));
  };
  const auto& peaks = session.State().request.peaks;
  CheckWidth(preview(17), "initial width");
  f->SetText("4.");
  CheckWidth(preview(24) && std::string(f->GetText()) == "4.", "live F preview preserves decimal");
  f->SetText("4.5");
  CheckWidth(preview(28.25), "fractional F preview");
  Event_t focus{};
  focus.fType = kFocusOut;
  f->HandleFocusChange(&focus);
  gSystem->ProcessEvents();
  CheckWidth(near(peaks[0].fwhm.value, std::sqrt(24.25)) &&
    near(peaks[1].fwhm.value, std::sqrt(28.25)), "focus loss updates both peaks");
  g->SetText("3");
  CheckWidth(preview(38.25), "live G preview");
  panel->ProcessMessage(MK_MSG(kC_TEXTENTRY, kTE_ENTER), 21, 0);
  CheckWidth(near(peaks[0].fwhm.value, std::sqrt(29.25)), "Enter updates unselected peak");
  const auto revision = session.State().revision;
  h->SetText("-");
  CheckWidth(preview(38.25) && !panel->CommitEdits() && session.State().revision == revision,
    "incomplete H cannot change the request");
  h->SetText("2");
  CheckWidth(preview(54.25), "live H preview");
  session.SelectPeak(peaks.front().id);
  CheckWidth(preview(33.25) && near(peaks[1].fwhm.value, std::sqrt(54.25)),
    "selecting another peak commits the curve");
  auto request = session.State().request;
  request.peaks.front().fwhm.value = 6.5;
  CheckWidth(session.ReplaceRequest(request), "set a stored width distinct from the curve");
  f->SetText("5");
  CheckWidth(preview(38), "preview replaces stored width");
  f->SetText("4.5");
  CheckWidth(preview(42.25) && panel->CommitEdits() && near(peaks.front().fwhm.value, 6.5),
    "undoing an edit restores the stored width");
  request.config.relativeWidth[1] = 3.123456789012345;
  CheckWidth(session.ReplaceRequest(request), "set a coefficient beyond display precision");
  auto* height = FindEntry(panel, 1010);
  CheckWidth(height, "missing height field");
  height->SetText("20");
  gSystem->ProcessEvents();
  CheckWidth(panel->CommitEdits() && peaks.front().height.value == 20 &&
    near(peaks.front().fwhm.value, 6.5), "height edits preserve fitted widths");
  Info("RelativeFwhmTests", "PASS");
}
