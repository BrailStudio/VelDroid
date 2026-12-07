cmake_minimum_required(VERSION 3.24)

project(
    VelDroid
    VERSION 0.1.0
    DESCRIPTION "Windows Android emulator with performance profiles and keymapping"
    LANGUAGES CXX
)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(VELDROID_BUILD_TESTS "Build unit tests" ON)
option(VELDROID_BUILD_DESKTOP "Build the Qt 6 Quick desktop application" OFF)
option(VELDROID_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CompilerWarnings)

include(FetchContent)

FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
    GIT_SHALLOW TRUE
    SYSTEM
)
FetchContent_MakeAvailable(nlohmann_json)

add_subdirectory(core)
add_subdirectory(virtualization)
add_subdirectory(graphics)
add_subdirectory(gaming)
add_subdirectory(protocol)
add_subdirectory(packages)

if(VELDROID_BUILD_DESKTOP)
    add_subdirectory(apps/desktop)
endif()

if(VELDROID_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

message(STATUS "VelDroid ${PROJECT_VERSION}")
message(STATUS "  tests:   ${VELDROID_BUILD_TESTS}")
message(STATUS "  desktop: ${VELDROID_BUILD_DESKTOP}")
