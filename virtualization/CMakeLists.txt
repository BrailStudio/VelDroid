cmake_minimum_required(VERSION 3.24)

veldroid_add_library(
    veldroid_virtualization
    SOURCES
        src/process_manager.cpp
        src/qemu_command_builder.cpp
)

target_link_libraries(veldroid_virtualization PUBLIC veldroid_core)
add_library(VelDroid::Virtualization ALIAS veldroid_virtualization)
