#ifndef ROOT_PLUGINS_PLUGIN_CANVAS_H
#define ROOT_PLUGINS_PLUGIN_CANVAS_H

#include <TLine.h>
#include <GuiTypes.h>

class TCanvas;
class TVirtualPad;

namespace RootPluginDetail {
bool CanvasAlive(TCanvas* canvas);
bool InPlot(TVirtualPad& pad, int px, int py);
void ToggleCrosshair(TCanvas& canvas);
bool ReceivesKey(TCanvas& canvas, const Event_t& event);

struct CanvasKey {
  UInt_t symbol;
  bool cocoaF9;
  bool range;
};
CanvasKey DecodeKey(Event_t& event);

struct PendingKeys {
  TCanvas* arrowCanvas = nullptr;
  UInt_t arrowKey = 0;
  TCanvas* rangeCanvas = nullptr;
  TCanvas* escapeCanvas = nullptr;
  TCanvas* fallbackCanvas = nullptr;
  int fallbackKey = 0;
};

class VerticalLine : public TLine {
public:
  // ============== VerticalLine ==============
  // Purpose: Anchor a marker to the X axis. Inputs: Physical X. Outputs: Unpainted line.
  explicit VerticalLine(double x) : TLine(x, 0.0, x, 0.0) {}
  void Paint(Option_t* option) override;
};

void ReservePluginCanvas(TCanvas& canvas);
bool IsReservedPluginCanvas(const TCanvas& canvas);
}

#endif
