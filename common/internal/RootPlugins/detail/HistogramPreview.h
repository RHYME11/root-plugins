#ifndef ROOT_PLUGINS_HISTOGRAM_PREVIEW_H
#define ROOT_PLUGINS_HISTOGRAM_PREVIEW_H

#include <memory>
#include <TObject.h>

class TH1;

namespace RootPluginDetail {

class HistogramPreview : public TObject {
public:
  HistogramPreview();
  ~HistogramPreview() override;
  void Show(std::unique_ptr<TH1> snapshot);
  void RecursiveRemove(TObject* object) override;
  // ============== Histogram ==============
  // Purpose: Access this plugin's snapshot. Inputs: None. Outputs: Borrowed histogram or null.
  TH1* Histogram() const { return fHistogram; }

private:
  TH1* fHistogram = nullptr;
};

} // namespace RootPluginDetail

#endif
