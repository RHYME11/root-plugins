include(GNUInstallDirs)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${CMAKE_INSTALL_LIBDIR}")

if(NOT TARGET RootPluginHistogram)
  add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../common" "${CMAKE_BINARY_DIR}/root-plugin-common")
endif()

set(ROOT_PLUGIN_LOADER "${CMAKE_CURRENT_LIST_DIR}/LoadPlugin.C.in")

# ============== root_plugin_loader ==============
# Purpose: Generate a ROOT macro. Inputs: Name and targets. Outputs: Build and install loaders.
function(root_plugin_loader name)
  set(plugin_names "")
  set(headers "#include <RootPlugins/HistogramPrompt.h>")
  foreach(plugin IN LISTS ARGN)
    get_target_property(header ${plugin} ROOT_PLUGIN_HEADER)
    list(APPEND plugin_names "\"${plugin}\"")
    string(APPEND headers "\\n#include <${header}>")
  endforeach()
  list(JOIN plugin_names ", " libraries)
  set(signature "")
  if(NOT name STREQUAL "Load")
    set(signature "void ${name}() ")
  endif()
  configure_file("${ROOT_PLUGIN_LOADER}" "${CMAKE_BINARY_DIR}/${name}.C" @ONLY)
  install(FILES "${CMAKE_BINARY_DIR}/${name}.C" DESTINATION .)
endfunction()

# ============== register_root_plugin ==============
# Purpose: Share build rules. Inputs: Target and API stem. Outputs: Dictionary, headers and macro.
function(register_root_plugin plugin stem)
  set_property(TARGET ${plugin} PROPERTY ROOT_PLUGIN_HEADER "${plugin}/${stem}Root.h")
  set_property(GLOBAL APPEND PROPERTY ROOT_PLUGIN_TARGETS ${plugin})
  target_compile_features(${plugin} PUBLIC cxx_std_17)
  target_include_directories(${plugin} PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE common gui session
  )
  target_link_libraries(${plugin} PUBLIC $<BUILD_INTERFACE:RootPluginHistogram>
    ROOT::Core ROOT::RIO ROOT::Hist ROOT::Graf ROOT::Gpad ROOT::Gui
    ROOT::Matrix ROOT::MathCore ROOT::Spectrum
  )
  set_target_properties(${plugin} PROPERTIES
    CXX_EXTENSIONS OFF
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_LIBRARY_OUTPUT_DIRECTORY}"
  )

  if(APPLE)
    set_property(TARGET ${plugin} APPEND PROPERTY INSTALL_RPATH "@loader_path")
  elseif(UNIX)
    set_property(TARGET ${plugin} APPEND PROPERTY INSTALL_RPATH "$ORIGIN")
  endif()

  ROOT_GENERATE_DICTIONARY(G__${plugin}
    ${plugin}/${stem}Root.h
    ${plugin}/detail/${stem}RootController.h
    MODULE ${plugin}
    LINKDEF root/${stem}LinkDef.h
    NOINSTALL
  )

  file(COPY include/${plugin} DESTINATION "${CMAKE_BINARY_DIR}/${CMAKE_INSTALL_INCLUDEDIR}")
  add_custom_command(TARGET ${plugin} POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
      "${CMAKE_CURRENT_SOURCE_DIR}/include/${plugin}"
      "${CMAKE_BINARY_DIR}/${CMAKE_INSTALL_INCLUDEDIR}/${plugin}"
    COMMENT "Synchronizing ${plugin} interpreter headers"
  )
  install(TARGETS ${plugin} LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
  install(DIRECTORY include/${plugin} DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
  install(FILES
    "${CMAKE_LIBRARY_OUTPUT_DIRECTORY}/lib${plugin}_rdict.pcm"
    "${CMAKE_LIBRARY_OUTPUT_DIRECTORY}/lib${plugin}.rootmap"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}
  )
  root_plugin_loader(Load${plugin} ${plugin})
endfunction()
