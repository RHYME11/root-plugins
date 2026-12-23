#ifndef PHOTOPEAK_RESULT_VIEW_H
#define PHOTOPEAK_RESULT_VIEW_H

#include <RootPlugins/detail/ReportView.h>

class PhotoPeakResultView : public RootPluginDetail::ReportView {
public:
  using ReportView::ReportView;
  Bool_t Copy() override;
  Bool_t SelectAll() override;
  Bool_t CopyAll();
  Bool_t HandleButton(Event_t* event) override;
  Bool_t HandleKey(Event_t* event) override;
  Bool_t ProcessMessage(Longptr_t message, Longptr_t position, Longptr_t data) override;

private:
  bool fSelecting = false;
};

#endif
