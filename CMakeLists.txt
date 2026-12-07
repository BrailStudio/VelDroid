cmake_minimum_required(VERSION 3.24)

project(
    VelDroid
    VERSION 0.1.0
    DESCRIPTION "Windows Android emulator with performance profiles and keymapping"
    LANGUAGES C CXX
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

# zlib is built from the official release tarball as a plain static library.
# zlib 1.3.1 still declares a CMake compatibility minimum below 3.5, which
# current CMake releases reject, so its sources are used without its
# CMakeLists.txt.
set(VELDROID_ZLIB_VERSION 1.3.1)
set(VELDROID_ZLIB_SHA256 9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23)
set(VELDROID_ZLIB_SOURCE_DIR "${CMAKE_BINARY_DIR}/_deps/zlib-${VELDROID_ZLIB_VERSION}")

if(NOT EXISTS "${VELDROID_ZLIB_SOURCE_DIR}/zlib.h")
    set(VELDROID_ZLIB_ARCHIVE "${CMAKE_BINARY_DIR}/_deps/zlib-${VELDROID_ZLIB_VERSION}.tar.gz")
    message(STATUS "Downloading zlib ${VELDROID_ZLIB_VERSION}")
    file(DOWNLOAD
        "https://zlib.net/fossils/zlib-${VELDROID_ZLIB_VERSION}.tar.gz"
        "${VELDROID_ZLIB_ARCHIVE}"
        EXPECTED_HASH "SHA256=${VELDROID_ZLIB_SHA256}"
        TLS_VERIFY ON
        STATUS VELDROID_ZLIB_DOWNLOAD
    )
    list(GET VELDROID_ZLIB_DOWNLOAD 0 VELDROID_ZLIB_DOWNLOAD_CODE)
    if(NOT VELDROID_ZLIB_DOWNLOAD_CODE EQUAL 0)
        message(FATAL_ERROR "Cannot download zlib: ${VELDROID_ZLIB_DOWNLOAD}")
    endif()
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/_deps")
    file(ARCHIVE_EXTRACT
        INPUT "${VELDROID_ZLIB_ARCHIVE}"
        DESTINATION "${CMAKE_BINARY_DIR}/_deps"
    )
endif()

add_library(veldroid_zlib STATIC
    "${VELDROID_ZLIB_SOURCE_DIR}/adler32.c"
    "${VELDROID_ZLIB_SOURCE_DIR}/compress.c"
    "${VELDROID_ZLIB_SOURCE_DIR}/crc32.c"
    "${VELDROID_ZLIB_SOURCE_DIR}/deflate.c"
    "${VELDROID_ZLIB_SOURCE_DIR}/infback.c"
    "${VELDROID_ZLIB_SOURCE_DIR}/inffast.c"
    "${VELDROID_ZLIB_SOURCE_DIR}/inflate.c"
    "${VELDROID_ZLIB_SOURCE_DIR}/inftrees.c"
    "${VELDROID_ZLIB_SOURCE_DIR}/trees.c"
    "${VELDROID_ZLIB_SOURCE_DIR}/uncompr.c"
    "${VELDROID_ZLIB_SOURCE_DIR}/zutil.c"
)
target_include_directories(veldroid_zlib SYSTEM PUBLIC "${VELDROID_ZLIB_SOURCE_DIR}")
if(MSVC)
    target_compile_definitions(veldroid_zlib PRIVATE _CRT_SECURE_NO_WARNINGS
                                                     _CRT_NONSTDC_NO_DEPRECATE)
endif()
set_target_properties(veldroid_zlib PROPERTIES FOLDER "libraries")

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
