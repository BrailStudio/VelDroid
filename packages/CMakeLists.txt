cmake_minimum_required(VERSION 3.24)

veldroid_add_library(
    veldroid_packages
    SOURCES
        src/android_manifest.cpp
        src/apk_inspector.cpp
        src/res_chunk.cpp
        src/resource_table.cpp
        src/zip_archive.cpp
)

target_link_libraries(veldroid_packages PUBLIC veldroid_core veldroid_zlib)

add_library(VelDroid::Packages ALIAS veldroid_packages)
