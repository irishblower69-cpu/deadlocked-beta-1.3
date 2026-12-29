# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
cmake_minimum_required(VERSION 3.24)
project(deadrac_runtime LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

option(OPENRAC_RUNTIME_WINDOW "Build the programs that open a window (needs SDL3)" ON)

add_compile_options(-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion)
# The console multiplies and then adds; a fused multiply-add rounds differently.
add_compile_options(-ffp-contract=off)

# The hardware contract the games draw through: no dependencies.
add_library(deadrac_ps2 STATIC
  src/ps2/dma.cpp
  src/ps2/ee.cpp
  src/ps2/ee_mmi.cpp
  src/ps2/gif.cpp
  src/ps2/gs.cpp
  src/ps2/gs_memory.cpp
  src/ps2/memory.cpp
  src/ps2/vif.cpp
  src/ps2/vu.cpp
  src/ps2/vu_programs.cpp
)
target_include_directories(deadrac_ps2 PUBLIC src/ps2 src)

# The renderer tests' PS2 model: the port's display lists (OPENRAC_LIST_STREAM) drawn tick by tick
# (docs/port/RENDER_ORACLE.md).
add_library(deadrac_oracle STATIC src/oracle/oracle.cpp src/oracle/calls.cpp)
target_include_directories(deadrac_oracle PUBLIC src)
target_link_libraries(deadrac_oracle PUBLIC deadrac_ps2)
add_executable(deadrac-gsref src/app/gsref.cpp)
target_link_libraries(deadrac-gsref PRIVATE deadrac_oracle)

# The games' sound library, sound effect side: banks, scripts, voices.
add_library(deadrac_snd STATIC
  src/snd/bank.cpp
  src/snd/envelope.cpp
  src/snd/player.cpp
  src/snd/sfx.cpp
  src/snd/tuning.cpp
  src/snd/voice.cpp
)
target_include_directories(deadrac_snd PUBLIC src)
target_link_libraries(deadrac_snd PUBLIC deadrac_ps2)

# The machine around the hardware model: kernel services, the disc, the
# library functions answered by the runtime.
add_library(deadrac_sys STATIC
  src/sys/disc.cpp
  src/sys/drawing.cpp
  src/sys/machine.cpp
  src/sys/memcard.cpp
  src/sys/native.cpp
  src/sys/services.cpp
  src/sys/snapshot.cpp
  src/sys/sound.cpp
)
target_include_directories(deadrac_sys PUBLIC src)
find_package(ZLIB REQUIRED)
target_link_libraries(deadrac_sys PUBLIC deadrac_ps2 deadrac_snd ZLIB::ZLIB)

# Checks a function written in C against the retail one by what they do (tools/fcheck.py).
add_executable(deadrac-fcheck src/app/fcheck.cpp)
target_link_libraries(deadrac-fcheck PRIVATE deadrac_sys)

if(OPENRAC_RUNTIME_WINDOW)
  find_package(SDL3 REQUIRED CONFIG)
  add_library(deadrac_host STATIC src/host/window.cpp)
  target_include_directories(deadrac_host PUBLIC src)
  target_link_libraries(deadrac_host PUBLIC deadrac_ps2 SDL3::SDL3)

  add_executable(deadrac-gsdemo src/app/gsdemo.cpp)
  target_link_libraries(deadrac-gsdemo PRIVATE deadrac_host)
  add_executable(deadrac-boot src/app/boot.cpp)
  target_link_libraries(deadrac-boot PRIVATE deadrac_sys deadrac_host)
else()
  add_executable(deadrac-boot src/app/boot.cpp)
  target_compile_definitions(deadrac-boot PRIVATE OPENRAC_NO_WINDOW)
  target_link_libraries(deadrac-boot PRIVATE deadrac_sys)
  add_executable(deadrac-gsdemo src/app/gsdemo.cpp)
  target_compile_definitions(deadrac-gsdemo PRIVATE OPENRAC_NO_WINDOW)
  target_link_libraries(deadrac-gsdemo PRIVATE deadrac_ps2)
endif()

# Tools that read a file from your own disc and report on it.
add_executable(deadrac-vuscan src/app/vuscan.cpp)
target_link_libraries(deadrac-vuscan PRIVATE deadrac_ps2)

add_executable(deadrac-vubench src/app/vubench.cpp)
target_link_libraries(deadrac-vubench PRIVATE deadrac_ps2)

add_executable(deadrac-sndbank src/app/sndbank.cpp)
target_link_libraries(deadrac-sndbank PRIVATE deadrac_sys)

enable_testing()
add_executable(deadrac-ps2-tests tests/test_ps2.cpp)
target_link_libraries(deadrac-ps2-tests PRIVATE deadrac_ps2)
add_test(NAME ps2 COMMAND deadrac-ps2-tests)
add_executable(deadrac-vu-tests tests/test_vu.cpp)
target_link_libraries(deadrac-vu-tests PRIVATE deadrac_ps2)
add_test(NAME vu COMMAND deadrac-vu-tests)
add_executable(deadrac-snd-tests tests/test_snd.cpp)
target_link_libraries(deadrac-snd-tests PRIVATE deadrac_snd)
add_test(NAME snd COMMAND deadrac-snd-tests)
add_executable(deadrac-oracle-tests tests/test_oracle.cpp)
target_link_libraries(deadrac-oracle-tests PRIVATE deadrac_oracle)
add_test(NAME oracle COMMAND deadrac-oracle-tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
add_executable(deadrac-fcheck-tests tests/test_fcheck.cpp)
target_link_libraries(deadrac-fcheck-tests PRIVATE deadrac_sys)
add_test(NAME fcheck COMMAND deadrac-fcheck-tests $<TARGET_FILE:deadrac-fcheck> ${CMAKE_CURRENT_BINARY_DIR}/fcheck-tests)
