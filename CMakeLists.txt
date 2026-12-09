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

include(GNUInstallDirs)
configure_file(Load.C.in "${CMAKE_BINARY_DIR}/Load.C" @ONLY)
install(FILES "${CMAKE_BINARY_DIR}/Load.C" DESTINATION .)
