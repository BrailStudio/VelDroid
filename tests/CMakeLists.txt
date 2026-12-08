cmake_minimum_required(VERSION 3.24)

include(FetchContent)

FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.14.0
    GIT_SHALLOW TRUE
    SYSTEM
)
FetchContent_MakeAvailable(googletest)

add_executable(
    veldroid_tests
    test_android_manifest.cpp
    test_apk_inspector.cpp
    test_atomic_file.cpp
    test_control_channel.cpp
    test_config_store.cpp
    test_diagnostics.cpp
    test_file_lock.cpp
    test_fps_meter.cpp
    test_game_library.cpp
    test_game_profile.cpp
    test_guest_channel.cpp
    test_guest_session.cpp
    test_input_capture.cpp
    test_input_state.cpp
    test_instance_config.cpp
    test_keymap_editor.cpp
    test_keymap_profile.cpp
    test_keymap_store.cpp
    test_log.cpp
    test_process_manager.cpp
    test_profile_advisor.cpp
    test_qemu_command_builder.cpp
    test_renderer_manager.cpp
    test_resource_table.cpp
    test_touch_mapper.cpp
    test_zip_archive.cpp
)

if(WIN32)
    add_executable(veldroid_test_child support/test_child.cpp)
    veldroid_apply_warnings(veldroid_test_child)
    add_dependencies(veldroid_tests veldroid_test_child)
endif()

target_link_libraries(
    veldroid_tests
    PRIVATE
        GTest::gtest_main
        veldroid_core
        veldroid_gaming
        veldroid_graphics
        veldroid_packages
        veldroid_protocol
        veldroid_virtualization
)

veldroid_apply_warnings(veldroid_tests)

include(GoogleTest)
gtest_discover_tests(veldroid_tests DISCOVERY_TIMEOUT 60)
