#ifndef ROOT_PLUGINS_HISTOGRAM_SNAPSHOT_H
#define ROOT_PLUGINS_HISTOGRAM_SNAPSHOT_H

#include <memory>
#include "RootObjectName.h"
#include <TClass.h>
#include <TDirectory.h>
#include <TH1.h>

namespace RootPluginDetail {

// ============== CopyHistogramData ==============
// Purpose: Copy the concrete spectrum without cloning its attached fits or canvas annotations.
// Inputs: Selected histogram. Outputs: Detached, independently owned snapshot, or null.
inline std::unique_ptr<TH1> CopyHistogramData(const TH1& source) {
  TDirectory::TContext directory(nullptr);
  auto* type = source.IsA();
  auto* object = type->New();
  if(!object) return nullptr;
  auto copy = std::unique_ptr<TH1>(static_cast<TH1*>(type->DynamicCast(TH1::Class(), object)));
  source.Copy(*copy);
  copy->SetDirectory(nullptr);
  copy->SetName(Identifier(source.GetName()).c_str());
  copy->ResetBit(TObject::kCanDelete);
  return copy;
}

} // namespace RootPluginDetail

#endif
