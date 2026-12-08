cmake_minimum_required(VERSION 3.24)

veldroid_add_library(
    veldroid_gaming
    SOURCES
        src/game_library.cpp
        src/game_profile.cpp
        src/input_capture.cpp
        src/input_state.cpp
        src/keymap_editor.cpp
        src/keymap_profile.cpp
        src/keymap_store.cpp
        src/touch_mapper.cpp
        src/win32_raw_input.cpp
)

target_link_libraries(veldroid_gaming PUBLIC veldroid_core veldroid_packages)

if(WIN32)
    target_link_libraries(veldroid_gaming PRIVATE user32)
endif()

add_library(VelDroid::Gaming ALIAS veldroid_gaming)
