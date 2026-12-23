#include "PhotoPeakFitDrawing.h"

#include <vector>
#include <TH1.h>
#include <TList.h>
#include <TString.h>
#include <TVirtualPad.h>

// ============== RemovePhotoPeakFitObjects ==============
// Purpose: Remove previous minimal PhotoPeakFit curves for one histogram.
// Inputs: Target pad and histogram.
// Outputs: Pad without prior plugin-owned fit functions.
void RemovePhotoPeakFitObjects(TVirtualPad* pad, TH1* hist) {
  if(!pad || !hist || !pad->GetListOfPrimitives())
    return;
  const TString prefix = TString::Format("PhotoPeak_%p_", static_cast<void*>(hist));
  std::vector<TObject*> remove;
  TIter next(pad->GetListOfPrimitives());
  while(TObject* object = next()) {
    if(TString(object->GetName()).BeginsWith(prefix))
      remove.push_back(object);
  }
  for(TObject* object : remove) {
    pad->GetListOfPrimitives()->Remove(object);
    delete object;
  }
}
