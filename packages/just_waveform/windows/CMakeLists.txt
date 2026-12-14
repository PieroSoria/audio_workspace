cmake_minimum_required(VERSION 3.14)
set(PROJECT_NAME "just_waveform")
project(${PROJECT_NAME} LANGUAGES CXX)

set(PLUGIN_NAME "just_waveform_plugin")

set(WAVEFORM_EXTRACTOR
  "${CMAKE_CURRENT_SOURCE_DIR}/../native/waveform_extractor.cc"
)

add_library(${PLUGIN_NAME} SHARED
  "just_waveform_plugin.cpp"
  "just_waveform_plugin_c_api.cpp"
  ${WAVEFORM_EXTRACTOR}
)
apply_standard_settings(${PLUGIN_NAME})
set_target_properties(${PLUGIN_NAME} PROPERTIES
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN YES
)
target_compile_definitions(${PLUGIN_NAME} PRIVATE FLUTTER_PLUGIN_IMPL)
target_include_directories(${PLUGIN_NAME} PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/just_waveform"
  "${CMAKE_CURRENT_SOURCE_DIR}/../native"
)
target_include_directories(${PLUGIN_NAME} INTERFACE
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_link_libraries(${PLUGIN_NAME} PRIVATE flutter flutter_wrapper_plugin)
