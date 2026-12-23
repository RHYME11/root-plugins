cmake_minimum_required(VERSION 3.13)

project(root_plugins
  VERSION 0.2.0
  DESCRIPTION "Optional plugins for ROOT-based applications"
  LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()
add_subdirectory(PhotoPeakFit)
add_subdirectory(MatrixGate)

include(cmake/RootPlugin.cmake)
get_property(plugins GLOBAL PROPERTY ROOT_PLUGIN_TARGETS)
root_plugin_loader(Load ${plugins})
