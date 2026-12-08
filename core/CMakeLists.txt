cmake_minimum_required(VERSION 3.24)

set(SOURCES
    src/atomic_file.cpp
    src/config_store.cpp
    src/diagnostics.cpp
    src/file_lock.cpp
    src/hardware_info.cpp
    src/hardware_probe.cpp
    src/instance_config.cpp
    src/log.cpp
    src/profile_advisor.cpp
)

if(WIN32)
    list(APPEND SOURCES src/platform_probe_win.cpp)
else()
    list(APPEND SOURCES src/platform_probe_stub.cpp)
endif()

veldroid_add_library(veldroid_core SOURCES ${SOURCES})

if(WIN32)
    target_link_libraries(veldroid_core PRIVATE advapi32 user32)
endif()

add_library(VelDroid::Core ALIAS veldroid_core)
