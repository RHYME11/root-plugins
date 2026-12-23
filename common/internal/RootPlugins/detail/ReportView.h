#ifndef ROOT_PLUGIN_REPORT_VIEW_H
#define ROOT_PLUGIN_REPORT_VIEW_H

#include <TGTextView.h>
#include <string>

namespace RootPluginDetail {

class ReportView : public TGTextView {
public:
  ReportView(const TGWindow* parent, UInt_t width, UInt_t height);
  ~ReportView() override;
  Bool_t LoadBuffer(const char* text) override;
  Bool_t LoadBuffer(const char* text, bool highlightHeading);
  void Clear(Option_t* option = "") override;
protected:
  void DrawRegion(Int_t x, Int_t y, UInt_t width, UInt_t height) override;

  Pixmap_t fBuffer = 0;
  TGDimension fBufferSize;

private:
  TGGC fHeadingGC;
  std::string fReport;
  bool fHighlightHeading = false;
};

} // namespace RootPluginDetail

#endif
