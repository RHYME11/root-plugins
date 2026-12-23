cmake_minimum_required(VERSION 3.13)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(MatrixGate VERSION 0.3.0 LANGUAGES CXX)
endif()

find_package(ROOT REQUIRED COMPONENTS Core RIO Hist Matrix MathCore Spectrum Minuit2 Graf Gpad Gui)
include(../cmake/RootPlugin.cmake)

add_library(MatrixGate SHARED
  common/MatrixGateConfig.cxx
  common/MatrixGateBackground.cxx
  common/MatrixGateProjection.cxx
  common/MatrixGateResult.cxx
  session/MatrixGateSession.cxx
  session/MatrixGateGates.cxx
  session/MatrixGatePlot.cxx
  gui/MatrixGateWindow.cxx
  connectors/photopeakfit/MatrixGatePhotoPeakBridge.cxx
  root/MatrixGateRoot.cxx
  root/MatrixGateRootController.cxx
)
register_root_plugin(MatrixGate MatrixGate)
target_include_directories(MatrixGate PRIVATE connectors/photopeakfit)
target_link_libraries(MatrixGate PUBLIC ROOT::Minuit2 PRIVATE ${CMAKE_DL_LIBS})

option(MATRIXGATE_BUILD_TESTS "Build local MatrixGate projection and loader tests" OFF)
if(MATRIXGATE_BUILD_TESTS)
  enable_testing()
  if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../tests/matrixgate/CMakeLists.txt")
    message(FATAL_ERROR "MATRIXGATE_BUILD_TESTS requires local tests/matrixgate sources.")
  endif()
  add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../tests/matrixgate"
    "${CMAKE_BINARY_DIR}/matrixgate-tests")
  if(TARGET PhotoPeakFit AND PHOTOPEAK_BUILD_TESTS)
    add_test(NAME plugin_canvas_switch COMMAND "${ROOT_BINDIR}/root" -n -l -b -q
      "${CMAKE_BINARY_DIR}/Load.C" "${CMAKE_BINARY_DIR}/Load.C"
      "${CMAKE_CURRENT_SOURCE_DIR}/../tests/CanvasSwitchTests.C")
  endif()
endif()
