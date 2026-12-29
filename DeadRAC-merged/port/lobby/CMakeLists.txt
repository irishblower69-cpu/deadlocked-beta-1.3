# The online lobby's screens for Deadlocked: mpui/ draws them, host/ and lib/ join them to the game and
# the server. A library of its own, because the older menus in port/mpui have files of the same names.
file(GLOB_RECURSE lobby_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.c"
     "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")
add_library(deadrac_lobby STATIC ${lobby_sources})
# This folder first: its mpui/ goes before the older one.
target_include_directories(deadrac_lobby BEFORE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}/host")
target_include_directories(deadrac_lobby PRIVATE "${PROJECT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/game/common" "${PROJECT_SOURCE_DIR}/game/rac4-ntsc/host"
  "${PROJECT_SOURCE_DIR}/../sdk/include")
target_link_libraries(deadrac_lobby PUBLIC deadrac_game_common PRIVATE deadrac_nanosvg)
target_compile_options(deadrac_lobby PRIVATE ${OPENRAC_GAME_C_FLAGS} -w)
