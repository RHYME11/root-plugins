#ifndef PHOTOPEAK_TARGET_H
#define PHOTOPEAK_TARGET_H

#include <string>
#include <vector>

class TCanvas;
class TH1;
class TObject;
class TVirtualPad;

bool IsPhotoPeakPadAlive(TCanvas* canvas, TVirtualPad* pad);
bool IsPhotoPeakTargetDrawn(TVirtualPad* pad, TH1* histogram);
inline constexpr unsigned int kPhotoPeakMarkerObject = 0x50500001;
std::vector<TH1*> PhotoPeakLayers(TVirtualPad* pad);
TH1* ResolvePhotoPeakTarget(TVirtualPad* pad, TH1* explicitTarget, std::string& error);

#endif
