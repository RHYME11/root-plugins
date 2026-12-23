#ifndef PHOTOPEAK_FIT_DRAWING_H
#define PHOTOPEAK_FIT_DRAWING_H

class TF1;
struct PhotoPeakBackgroundEstimate;
struct PhotoPeakFitResult;
class TH1;
class TVirtualPad;

void RemovePhotoPeakFitObjects(TVirtualPad* pad, TH1* hist);

void DrawSinglePeak(TVirtualPad* pad, TH1* hist, TF1* total,
  const PhotoPeakBackgroundEstimate& estimate, const PhotoPeakFitResult& output);
void DrawMultiplePeaks(TVirtualPad* pad, TH1* hist, TF1* total,
  const PhotoPeakBackgroundEstimate& estimate, const PhotoPeakFitResult& output,
  bool useStep, bool useTail);

#endif
