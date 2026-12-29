# A mod for DeadRAC's native port, and the top of its repository (docs/port/MODS.md, section 10):
# copy this folder, rename the target and the id, write your code.
#
#   python3 tools/fetch_sdk.py                     # the SDK sdk.lock pins, into .sdk/
#   cmake -S . -B build -G Ninja
#   cmake --build build
#   python3 .sdk/deadrac-mod-sdk-*/tools/package_mod.py build/package/my_mod   # dist/my-mod-0.1.0-<platform>.zip
#
# Push a tag v0.1.0 and the workflow (.github/workflows/build.yml) publishes the release the
# launcher installs from.
cmake_minimum_required(VERSION 3.20)
project(my_mod LANGUAGES C CXX)

# The SDK: the release sdk.lock pins (tools/fetch_sdk.py puts it in .sdk/); OPENRAC_SDK=<dir> (an
# unpacked SDK, or sdk/ in a checkout of DeadRAC) or DeadRACMod_DIR=<dir>/cmake for another.
if(NOT DeadRACMod_DIR)
  if(DEFINED OPENRAC_SDK)
    set(DeadRACMod_DIR "${OPENRAC_SDK}/cmake")
  elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/sdk.lock")
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/sdk.lock" lock)
    string(JSON sdk_version GET "${lock}" version)
    set(DeadRACMod_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.sdk/deadrac-mod-sdk-${sdk_version}/cmake")
    if(NOT EXISTS "${DeadRACMod_DIR}/DeadRACModConfig.cmake")
      message(FATAL_ERROR "No DeadRAC mod SDK ${sdk_version}: run python3 tools/fetch_sdk.py first "
                          "(or pass -DOPENRAC_SDK=<an unpacked SDK>)")
    endif()
  endif()
endif()
find_package(DeadRACMod 1.20 REQUIRED)

deadrac_add_mod(my_mod MANIFEST openrac-mod.json SOURCES src/mod.cpp)
