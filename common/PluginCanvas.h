#ifndef ROOT_PLUGINS_PLUGIN_CANVAS_H
#define ROOT_PLUGINS_PLUGIN_CANVAS_H

class TCanvas;

namespace RootPluginDetail {
void ReservePluginCanvas(TCanvas& canvas);
bool IsReservedPluginCanvas(const TCanvas& canvas);
}

#endif
