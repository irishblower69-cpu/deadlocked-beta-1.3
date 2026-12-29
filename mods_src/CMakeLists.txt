# The same as "Build code mods.cmd", for CMake: each add_rac4_mod makes one .dll in the mods folder.
#   cmake -S mods_src -B mods_src/build -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_BUILD_TYPE=Release
#   cmake --build mods_src/build
cmake_minimum_required(VERSION 3.20)
# CMake on Windows asks for a resource compiler and does not look beside clang.
if(CMAKE_HOST_WIN32 AND NOT CMAKE_RC_COMPILER)
  find_program(CMAKE_RC_COMPILER NAMES llvm-rc rc PATHS "$ENV{ProgramFiles}/LLVM/bin")
endif()
project(rac4_mods LANGUAGES C)
set(CMAKE_C_STANDARD 11)
set(RAC4_MODS_DIR "${CMAKE_CURRENT_LIST_DIR}/../mods" CACHE PATH "Where the .dll files go")

function(add_rac4_mod name)
  add_library(${name} MODULE ${ARGN})
  target_include_directories(${name} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../DeadRAC-merged/sdk/include")
  target_compile_definitions(${name} PRIVATE _CRT_SECURE_NO_WARNINGS)
  # The generator expression keeps some generators from adding a folder per configuration.
  set_target_properties(${name} PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY "$<1:${RAC4_MODS_DIR}>")
endfunction()

file(GLOB sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/*.c")
foreach(source ${sources})
  get_filename_component(name "${source}" NAME_WE)
  add_rac4_mod(${name} "${source}")
endforeach()
