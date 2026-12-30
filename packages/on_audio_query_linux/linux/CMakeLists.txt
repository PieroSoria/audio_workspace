cmake_minimum_required(VERSION 3.14)
set(PROJECT_NAME "on_audio_query_linux")
project(${PROJECT_NAME} LANGUAGES CXX)

set(PLUGIN_NAME "on_audio_query_linux_plugin")

add_library(${PLUGIN_NAME} SHARED
  "on_audio_query_linux_plugin.cc"
)
apply_standard_settings(${PLUGIN_NAME})
# TagLib 2.x requires C++17; keep the plugin compatible with both 1.x and 2.x.
target_compile_features(${PLUGIN_NAME} PUBLIC cxx_std_17)
set_target_properties(${PLUGIN_NAME} PROPERTIES
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN YES
)
target_compile_definitions(${PLUGIN_NAME} PRIVATE FLUTTER_PLUGIN_IMPL)

target_include_directories(${PLUGIN_NAME} INTERFACE
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_include_directories(${PLUGIN_NAME} PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

find_package(PkgConfig REQUIRED)
if(NOT TARGET PkgConfig::GTK)
  pkg_check_modules(GTK REQUIRED IMPORTED_TARGET gtk+-3.0)
endif()
target_link_libraries(${PLUGIN_NAME} PRIVATE flutter PkgConfig::GTK)

# TagLib is optional: when it is present the plugin reads real tags, otherwise
# it falls back to file names. This avoids a hard dependency on libtag.
pkg_check_modules(TAGLIB IMPORTED_TARGET taglib)
if(TAGLIB_FOUND)
  target_compile_definitions(${PLUGIN_NAME} PRIVATE ONAQ_HAVE_TAGLIB)
  target_link_libraries(${PLUGIN_NAME} PRIVATE PkgConfig::TAGLIB)
endif()
