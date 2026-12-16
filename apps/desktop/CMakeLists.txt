cmake_minimum_required(VERSION 3.24)

find_package(Qt6 6.5 REQUIRED COMPONENTS Quick QuickControls2)

# REQUIRES 6.5 enables QTP0001: QML module resources go under :/qt/qml/, the
# engine's default import path. Without it loadFromModule cannot see "VelDroid".
qt_standard_project_setup(REQUIRES 6.5)

# qt_add_qml_module keeps the source subdirectory in the resource path unless
# an alias is given. Putting every QML file at the module root makes them
# reachable as direct types of "VelDroid" (loadFromModule, Theme singleton) and
# keeps the implicit same-directory imports between pages and components.
set_source_files_properties(qml/Theme.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE
    QT_RESOURCE_ALIAS Theme.qml
)
foreach(qml_file
    Main.qml
    SetupWizard.qml
    components/Card.qml
    components/FpsOverlay.qml
    components/NavButton.qml
    components/StatTile.qml
    pages/HomePage.qml
    pages/KeymappingPage.qml
    pages/MyGamesPage.qml
    pages/PerformancePage.qml
    pages/SettingsPage.qml
)
    get_filename_component(qml_name "${qml_file}" NAME)
    set_source_files_properties(qml/${qml_file} PROPERTIES
        QT_RESOURCE_ALIAS ${qml_name}
    )
endforeach()

qt_add_executable(
    veldroid_desktop
    src/main.cpp
    src/app_controller.cpp
    src/app_controller.hpp
    src/desktop_paths.hpp
    src/instance_controller.cpp
    src/instance_controller.hpp
    src/keymap_controller.cpp
    src/keymap_controller.hpp
    src/library_controller.cpp
    src/library_controller.hpp
)

qt_add_qml_module(
    veldroid_desktop
    URI VelDroid
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/Theme.qml
        qml/SetupWizard.qml
        qml/components/Card.qml
        qml/components/FpsOverlay.qml
        qml/components/NavButton.qml
        qml/components/StatTile.qml
        qml/pages/HomePage.qml
        qml/pages/KeymappingPage.qml
        qml/pages/MyGamesPage.qml
        qml/pages/PerformancePage.qml
        qml/pages/SettingsPage.qml
)

target_link_libraries(
    veldroid_desktop
    PRIVATE
        Qt6::Quick
        Qt6::QuickControls2
        veldroid_core
        veldroid_gaming
        veldroid_graphics
)

set_target_properties(
    veldroid_desktop
    PROPERTIES
        WIN32_EXECUTABLE TRUE
        MACOSX_BUNDLE FALSE
)
