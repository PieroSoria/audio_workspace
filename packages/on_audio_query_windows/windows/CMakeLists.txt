cmake_minimum_required(VERSION 3.14)
set(PROJECT_NAME "on_audio_query_windows")
project(${PROJECT_NAME} LANGUAGES CXX)

set(PLUGIN_NAME "on_audio_query_windows_plugin")

add_library(${PLUGIN_NAME} SHARED
  "on_audio_query_windows_plugin.cpp"
  "on_audio_query_windows_plugin_c_api.cpp"
  "library_scanner.cpp"
  "metadata_reader.cpp"
)
apply_standard_settings(${PLUGIN_NAME})
set_target_properties(${PLUGIN_NAME} PROPERTIES
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN YES
)
target_compile_definitions(${PLUGIN_NAME} PRIVATE FLUTTER_PLUGIN_IMPL)
target_include_directories(${PLUGIN_NAME} PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/on_audio_query_windows"
)
target_include_directories(${PLUGIN_NAME} INTERFACE
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_link_libraries(${PLUGIN_NAME} PRIVATE flutter flutter_wrapper_plugin shell32 propsys ole32)
