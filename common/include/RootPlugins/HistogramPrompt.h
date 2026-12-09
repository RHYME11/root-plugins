#ifndef ROOT_PLUGINS_HISTOGRAM_PROMPT_H
#define ROOT_PLUGINS_HISTOGRAM_PROMPT_H

#include <TH1.h>

namespace RootPlugins {
// ============== LatestHistogram ==============
// Purpose: Track extractions across plugins. Inputs: None. Outputs: Live reference to the latest pointer.
TH1* const& LatestHistogram();
}

inline TH1* const& ghist = RootPlugins::LatestHistogram();
inline TH1* const& extracted_hist = ghist;

#endif
