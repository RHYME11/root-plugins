add_library(RootPluginHistogram SHARED HistogramPreview.cxx RootObjectName.cxx PluginCanvas.cxx ReportView.cxx)
target_compile_features(RootPluginHistogram PUBLIC cxx_std_17)
target_include_directories(RootPluginHistogram PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/internal>
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_link_libraries(RootPluginHistogram PUBLIC ROOT::Core ROOT::Hist ROOT::Gpad ROOT::Gui)
install(TARGETS RootPluginHistogram LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
file(COPY include/RootPlugins DESTINATION "${CMAKE_BINARY_DIR}/${CMAKE_INSTALL_INCLUDEDIR}")
install(DIRECTORY include/RootPlugins DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
