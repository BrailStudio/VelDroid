cmake_minimum_required(VERSION 3.24)

veldroid_add_library(
    veldroid_gaming
    SOURCES
        src/game_profile.cpp
        src/input_state.cpp
        src/keymap_profile.cpp
        src/touch_mapper.cpp
)

target_link_libraries(veldroid_gaming PUBLIC veldroid_core)
add_library(VelDroid::Gaming ALIAS veldroid_gaming)
