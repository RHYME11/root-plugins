#include <RootPlugins/detail/RootObjectName.h>

#include <TDirectory.h>
#include <TList.h>
#include <TROOT.h>

namespace RootPluginDetail {

// ============== Identifier ==============
// Purpose: Build an ASCII ROOT object name usable at the C++ prompt.
// Inputs: Generated name, possibly derived from a user label. Outputs: Identifier.
std::string Identifier(std::string name) {
  for(char& ch : name) {
    if(!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
         (ch >= '0' && ch <= '9') || ch == '_')) ch = '_';
  }
  if(name.empty() || (name.front() >= '0' && name.front() <= '9'))
    name.insert(0, "obj_");
  return name;
}

// ============== AvailableObjectName ==============
// Purpose: Choose the first unused spelling across ROOT objects and interpreter variables.
// Inputs: Generated base name. Outputs: Base or base followed by a positive decimal suffix.
std::string AvailableObjectName(const std::string& base, bool (*isPromptBinding)(const std::string&)) {
  const auto stem = Identifier(base);
  TDirectory* current = gDirectory;
  // Check file keys without reading their objects into memory during the name search.
  TDirectory::TContext directory(nullptr);
  for(std::size_t suffix = 0; ; ++suffix) {
    auto name = suffix ? stem + std::to_string(suffix) : stem;
    const char* key = name.c_str();
    if(gROOT->FindObject(key) || gROOT->GetList()->FindObject(key)) continue;
    if((!isPromptBinding || !isPromptBinding(name)) && gROOT->GetGlobal(key)) continue;
    if(current && (current->GetList()->FindObject(key) ||
       (current->GetListOfKeys() && current->GetListOfKeys()->FindObject(key)))) continue;
    bool inOpenFile = false;
    for(auto* item : *gROOT->GetListOfFiles()) {
      auto* file = dynamic_cast<TDirectory*>(item);
      if(file && file->TDirectory::FindObjectAny(key)) { inOpenFile = true; break; }
    }
    if(inOpenFile) continue;
    bool drawn = false;
    for(auto* canvas : *gROOT->GetListOfCanvases()) {
      if(canvas->FindObject(key)) { drawn = true; break; }
    }
    if(!drawn) return name;
  }
}

}
