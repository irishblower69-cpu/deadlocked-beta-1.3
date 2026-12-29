# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
# Source assembly shared by the renderers and the CPU-only shader compiler, on every graphics API.
include_guard(GLOBAL)
add_library(deadrac_shader_sources STATIC
  renderer/gl/shader_constants.cpp renderer/gl/shader_sources.cpp renderer/world/shader_sources.cpp)
target_include_directories(deadrac_shader_sources PUBLIC . "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(deadrac_shader_sources PUBLIC deadrac_renderer_shader_text)
deadrac_warnings(deadrac_shader_sources)
target_link_libraries(deadrac_renderer PRIVATE deadrac_shader_sources)

add_library(deadrac_enhanced_shader_sources STATIC enhanced/viewer/shader_sources.cpp)
target_link_libraries(deadrac_enhanced_shader_sources PUBLIC
  deadrac_shader_sources deadrac_enhanced_viewer_shader_text)
deadrac_warnings(deadrac_enhanced_shader_sources)
target_link_libraries(deadrac_enhanced_viewer PRIVATE deadrac_enhanced_shader_sources)
target_sources(deadrac_enhanced_viewer PRIVATE enhanced/viewer/shader_source_options.cpp)
