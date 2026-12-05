cmake_minimum_required(VERSION 3.25)
project(MouseSplit VERSION 0.5.0 LANGUAGES CXX)

if(NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "MouseSplit requires Windows and the MSVC toolchain.")
endif()

option(MOUSESPLIT_QT "Build the Qt Quick interface" ON)
option(MOUSESPLIT_LEGACY_GUI "Build the Win32 interface for comparison" OFF)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(mousesplit_core STATIC
    src/desktop.cpp src/engine.cpp src/input_model.cpp src/inventory.cpp
    src/interceptor.cpp src/overlay.cpp src/preferences.cpp src/session.cpp)
target_compile_definitions(mousesplit_core PUBLIC
    UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00)
target_compile_options(mousesplit_core PUBLIC /utf-8 /permissive-)
target_compile_options(mousesplit_core PRIVATE /W4 /WX)
target_link_libraries(mousesplit_core PUBLIC user32 gdi32 wtsapi32 shell32 ole32 advapi32 uuid)

add_library(mousesplit_controller STATIC src/controller.cpp src/diagnostic_log.cpp)
target_compile_options(mousesplit_controller PRIVATE /W4 /WX)
target_link_libraries(mousesplit_controller PUBLIC mousesplit_core)

function(mousesplit_manifest target name)
    set(manifest "${CMAKE_CURRENT_SOURCE_DIR}/src/${name}.manifest")
    target_sources(${target} PRIVATE "${manifest}")
    target_link_options(${target} PRIVATE /MANIFESTUAC:NO)
endfunction()

add_executable(MouseSplit-cli src/main.cpp src/replay.cpp)
target_compile_definitions(MouseSplit-cli PRIVATE MOUSESPLIT_CLI)
target_link_libraries(MouseSplit-cli PRIVATE mousesplit_core)
mousesplit_manifest(MouseSplit-cli MouseSplit)

if(MOUSESPLIT_LEGACY_GUI)
    add_executable(MouseSplit-legacy WIN32 src/gui.cpp)
    target_link_libraries(MouseSplit-legacy PRIVATE mousesplit_controller comctl32 comdlg32 dwmapi)
    mousesplit_manifest(MouseSplit-legacy MouseSplit)
endif()

if(MOUSESPLIT_QT)
    add_library(mousesplit_workspace STATIC src/workspace.cpp)
    target_link_libraries(mousesplit_workspace PUBLIC mousesplit_controller shcore)
    target_compile_options(mousesplit_workspace PRIVATE /W4 /WX)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2)
    qt_standard_project_setup(REQUIRES 6.8)
    qt_add_executable(MouseSplit WIN32 src/qt_main.cpp)
    target_include_directories(MouseSplit PRIVATE src)
    target_link_libraries(MouseSplit PRIVATE mousesplit_workspace Qt6::Quick Qt6::QuickControls2 comdlg32)
    mousesplit_manifest(MouseSplit MouseSplitQt)

    file(GLOB_RECURSE qml_files CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "qml/*.qml")
    foreach(qml_file IN LISTS qml_files)
        string(REGEX REPLACE "^qml/" "" qml_alias "${qml_file}")
        set_source_files_properties("${qml_file}" PROPERTIES QT_RESOURCE_ALIAS "${qml_alias}")
    endforeach()
    qt_add_qml_module(MouseSplit URI MouseSplit VERSION 1.0 QML_FILES ${qml_files}
        SOURCES src/qt_bridge.cpp src/qt_bridge.hpp)

    install(TARGETS MouseSplit RUNTIME DESTINATION .)
    qt_generate_deploy_qml_app_script(TARGET MouseSplit OUTPUT_SCRIPT deploy_qml
        NO_TRANSLATIONS NO_COMPILER_RUNTIME DEPLOY_TOOL_OPTIONS --skip-plugin-types qmltooling)
    install(CODE [[set(QT_DEPLOY_BIN_DIR ".")]])
    install(SCRIPT "${deploy_qml}")
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ".")
    file(TO_CMAKE_PATH "$ENV{VCToolsRedistDir}" msvc_redist_dir)
    file(GLOB msvc_app_local "${msvc_redist_dir}/x64/Microsoft.VC*.CRT/*.dll")
    if(msvc_app_local)
        install(FILES ${msvc_app_local} DESTINATION .)
    else()
        include(InstallRequiredSystemLibraries)
    endif()
    install(FILES license-qt/LGPL-3.0-only.txt license-qt/GPL-3.0-only.txt DESTINATION licenses)
    get_target_property(qt_core_dll Qt6::Core IMPORTED_LOCATION_RELEASE)
    get_filename_component(qt_bin "${qt_core_dll}" DIRECTORY)
    file(GLOB qt_notices "${qt_bin}/../sbom/*.spdx.json")
    if(qt_notices)
        install(FILES ${qt_notices} DESTINATION licenses/qt-sbom)
    endif()
    file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/qt-version.txt" CONTENT "${Qt6_VERSION}\n")
endif()

install(TARGETS MouseSplit-cli RUNTIME DESTINATION .)
install(FILES LICENSE README.md CHANGELOG.md SECURITY.md CONTRIBUTING.md DESTINATION .)
install(DIRECTORY docs/ DESTINATION docs)

include(CTest)
if(BUILD_TESTING)
    set(CMAKE_AUTOMOC OFF)
    set(CMAKE_AUTOUIC OFF)
    add_executable(engine-test tests/engine_test.cpp)
    target_link_libraries(engine-test PRIVATE mousesplit_core)
    add_test(NAME engine COMMAND engine-test)

    add_executable(replay-test tests/replay_test.cpp src/replay.cpp)
    target_link_libraries(replay-test PRIVATE mousesplit_core)
    add_test(NAME replay COMMAND replay-test)

    add_executable(platform-test tests/platform_test.cpp)
    target_link_libraries(platform-test PRIVATE mousesplit_controller)
    add_test(NAME platform COMMAND platform-test)

    add_executable(controller-test tests/controller_test.cpp)
    target_link_libraries(controller-test PRIVATE mousesplit_controller)
    add_test(NAME controller COMMAND controller-test)

    if(MOUSESPLIT_LEGACY_GUI)
        add_test(NAME legacy-gui COMMAND MouseSplit-legacy --smoke)
    endif()
    if(MOUSESPLIT_QT)
        add_test(NAME qt-gui COMMAND MouseSplit --smoke)
        set_tests_properties(qt-gui PROPERTIES
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
    endif()
endif()
