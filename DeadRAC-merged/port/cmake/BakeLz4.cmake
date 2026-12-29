# SPDX-License-Identifier: GPL-3.0-or-later
include(FetchContent)
FetchContent_Declare(deadrac_lz4
  URL https://codeload.github.com/lz4/lz4/tar.gz/refs/tags/v1.10.0
  URL_HASH SHA256=537512904744b35e232912055ccf8ec66d768639ff3abe5788d90d792ec5f48b
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  SOURCE_SUBDIR deadrac-codec-sources-only)
FetchContent_MakeAvailable(deadrac_lz4)
set(_lz4_lib "${deadrac_lz4_SOURCE_DIR}/lib")
add_library(deadrac_bake_lz4 STATIC
  "${_lz4_lib}/lz4.c" "${_lz4_lib}/lz4frame.c" "${_lz4_lib}/lz4hc.c" "${_lz4_lib}/xxhash.c")
target_include_directories(deadrac_bake_lz4 SYSTEM PUBLIC "${_lz4_lib}")
configure_file("${_lz4_lib}/LICENSE" "${CMAKE_BINARY_DIR}/licenses/lz4/LICENSE.txt" COPYONLY)
