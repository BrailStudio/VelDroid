cmake_minimum_required(VERSION 3.24)

veldroid_add_library(
    veldroid_protocol
    SOURCES
        src/control_channel.cpp
        src/guest_channel.cpp
        src/guest_session.cpp
)

target_link_libraries(veldroid_protocol PUBLIC veldroid_core)
add_library(VelDroid::Protocol ALIAS veldroid_protocol)
