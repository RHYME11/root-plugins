#include <RootPlugins/detail/HistogramPreview.h>
#include <RootPlugins/detail/RootObjectName.h>
#include <RootPlugins/HistogramPrompt.h>
#include <TCanvas.h>
#include <TInterpreter.h>
#include <TList.h>
#include <TROOT.h>
#include <map>
#include <string>
#include <unordered_map>

namespace {
TH1* latest = nullptr;
std::unordered_map<TObject*, RootPluginDetail::HistogramPreview*> publishers;
// Map nodes give Cling a stable pointer slot even as later extractions add names.
std::map<std::string, TH1*> bindings;

// ============== IsPromptBinding ==============
// Purpose: Allow reuse of our own generated variables. Inputs: Identifier. Outputs: Ownership flag.
bool IsPromptBinding(const std::string& name) { return bindings.count(name) != 0; }
}

// ============== LatestHistogram ==============
// Purpose: Supply the ghist prompt alias. Inputs: None. Outputs: Reference updated on publication and deletion.
TH1* const& RootPlugins::LatestHistogram() { return latest; }

namespace RootPlugins {

// ============== HistogramBinding ==============
// Purpose: Bind a generated Cling variable with a stable TH1 pointer type.
// Inputs: Generated identifier. Outputs: Reference valid across extractions of different concrete types.
TH1* const& HistogramBinding(const char* name) { return bindings.at(name); }

} // namespace RootPlugins

namespace RootPluginDetail {

// ============== HistogramPreview ==============
// Purpose: Observe native deletions. Inputs: None. Outputs: An empty preview.
HistogramPreview::HistogramPreview() {
  gROOT->GetListOfCleanups()->Add(this);
}

// ============== ~HistogramPreview ==============
// Purpose: Release this plugin's published spectra. Inputs: None. Outputs: Cleared ROOT references.
HistogramPreview::~HistogramPreview() {
  if(!gROOT || !gROOT->GetListOfCleanups()) return;
  gROOT->GetListOfCleanups()->Remove(this);
  for(auto it = publishers.begin(); it != publishers.end();) {
    auto [object, owner] = *it++;
    if(owner == this) {
      RecursiveRemove(object);
      delete object;
    }
  }
}

// ============== Show ==============
// Purpose: Publish a detached spectrum by name and draw it in a new ROOT canvas.
// Inputs: Owned snapshot. Outputs: Independent window and a prompt-accessible histogram.
void HistogramPreview::Show(std::unique_ptr<TH1> snapshot) {
  const auto name = AvailableObjectName("extracted_hist", IsPromptBinding);
  if(bindings.try_emplace(name, nullptr).second) {
    // Cling caches the concrete type of a native object name. Use TH1 even when a
    // recycled name previously addressed a TProfile or another histogram subclass.
    const auto declaration = "class TH1; namespace RootPlugins { TH1* const& HistogramBinding(const char*); } "
      "TH1* const& " + name + " = RootPlugins::HistogramBinding(\"" + name + "\");";
    if(!gInterpreter->Declare(declaration.c_str())) bindings.erase(name);
  }
  const auto canvasName = AvailableObjectName("extracted_canvas");
  const auto title = std::string("Extracted histogram - ") + snapshot->GetTitle() + " [" + name + "]";
  auto* canvas = new TCanvas(canvasName.c_str(), title.c_str(), 900, 600);
  snapshot->SetName(name.c_str());
  snapshot->SetBit(kMustCleanup);
  snapshot->ResetBit(kCanDelete);
  canvas->cd();
  snapshot->Draw("hist");
  // ROOT's specials list supports native prompt lookup even after SetName or a pad change.
  publishers.emplace(snapshot.get(), this);
  gROOT->GetListOfSpecials()->Add(snapshot.get());
  latest = fHistogram = snapshot.release();
  // A previous extraction may have been renamed at the prompt since the last click.
  for(auto& entry : bindings) entry.second = nullptr;
  for(const auto& published : publishers) {
    const auto it = bindings.find(published.first->GetName());
    if(it != bindings.end()) it->second = static_cast<TH1*>(published.first);
  }
  canvas->Modified();
  canvas->Update();
  canvas->RaiseWindow();
  canvas->cd();
}

// ============== RecursiveRemove ==============
// Purpose: Retire a deleted spectrum's name. Inputs: Removed ROOT object. Outputs: Updated prompt lookup.
void HistogramPreview::RecursiveRemove(TObject* object) {
  auto it = publishers.find(object);
  if(it == publishers.end() || it->second != this) return;
  publishers.erase(it);
  gROOT->GetListOfSpecials()->Remove(object);
  for(auto& entry : bindings) if(entry.second == object) entry.second = nullptr;
  if(object == latest) latest = nullptr;
  if(object == fHistogram) fHistogram = nullptr;
}

} // namespace RootPluginDetail
