#ifndef ROOT_PLUGINS_ROOT_OBJECT_NAME_H
#define ROOT_PLUGINS_ROOT_OBJECT_NAME_H

#include <string>

namespace RootPluginDetail {
std::string Identifier(std::string name);
std::string AvailableObjectName(const std::string& base,
  bool (*isPromptBinding)(const std::string&) = nullptr);
}

#endif
