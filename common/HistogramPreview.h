#ifndef ROOT_PLUGINS_HISTOGRAM_PREVIEW_H
#define ROOT_PLUGINS_HISTOGRAM_PREVIEW_H

#include <memory>
#include <TObject.h>

class TCanvas;
class TH1;
class TVirtualPad;

namespace RootPluginDetail {

class HistogramPreview : public TObject {
public:
  HistogramPreview();
  ~HistogramPreview() override;
  void Show(std::unique_ptr<TH1> snapshot, TVirtualPad* sourcePad);
  void RecursiveRemove(TObject* object) override;
  // ============== Histogram ==============
  // Purpose: Access this plugin's snapshot. Inputs: None. Outputs: Borrowed histogram or null.
  TH1* Histogram() const { return fHistogram.get(); }

private:
  std::unique_ptr<TCanvas> fCanvas;
  std::unique_ptr<TH1> fHistogram;
};

} // namespace RootPluginDetail

#endif
