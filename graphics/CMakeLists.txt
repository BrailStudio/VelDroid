cmake_minimum_required(VERSION 3.24)

veldroid_add_library(
    veldroid_graphics
    SOURCES
        src/fps_meter.cpp
        src/renderer_manager.cpp
)

target_link_libraries(veldroid_graphics PUBLIC veldroid_core)
add_library(VelDroid::Graphics ALIAS veldroid_graphics)
