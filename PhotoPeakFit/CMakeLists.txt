cmake_minimum_required(VERSION 3.13)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(PhotoPeakFit VERSION 0.2.0 LANGUAGES CXX)
endif()

find_package(ROOT REQUIRED COMPONENTS Core RIO Hist Graf Gpad Gui Matrix MathCore Spectrum)
include(../cmake/RootPlugin.cmake)

add_library(PhotoPeakFit SHARED
  common/PhotoPeakConfig.cxx
  common/PhotoPeakBackground.cxx
  common/PhotoPeakFitResult.cxx
  common/PhotoPeakFitter.cxx
  session/PhotoPeakSession.cxx
  session/PhotoPeakTarget.cxx
  session/PhotoPeakMarkerController.cxx
  session/PhotoPeakDrawController.cxx
  gui/PhotoPeakControlWindow.cxx
  gui/PhotoPeakParameterRow.cxx
  gui/PhotoPeakResultView.cxx
  root/PhotoPeakRoot.cxx
  root/PhotoPeakBridge.cxx
)
register_root_plugin(PhotoPeakFit PhotoPeak)
if(APPLE)
  target_link_libraries(PhotoPeakFit PRIVATE "-framework ApplicationServices")
endif()

option(PHOTOPEAK_BUILD_TESTS "Build PhotoPeakFit ROOT integration tests" OFF)
if(PHOTOPEAK_BUILD_TESTS)
  enable_testing()
  add_executable(photopeak_shared_targets_tests
    "${CMAKE_CURRENT_SOURCE_DIR}/../tests/photopeak/PhotoPeakSharedTargetsTests.cxx")
  target_link_libraries(photopeak_shared_targets_tests PRIVATE PhotoPeakFit)
  add_test(NAME photopeak_shared_targets COMMAND photopeak_shared_targets_tests)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../tests/photopeak/CMakeLists.txt")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../tests/photopeak"
      "${CMAKE_BINARY_DIR}/photopeak-tests")
  endif()
endif()
