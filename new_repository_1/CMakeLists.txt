cmake_minimum_required(VERSION 3.16)

project(MasiAuto VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Qt 5.12+ and Qt 6 compatible discovery (core library only needs Core, Gui, Quick, Network)
find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Gui Quick Network)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui Quick Network)

add_library(desktop_automator STATIC
    include/masiauto/core/types.hpp
    include/masiauto/core/desktop_backend.hpp
    include/masiauto/core/automation_engine.hpp
    include/masiauto/core/agent_tool_router.hpp
    include/masiauto/input/input_controller.hpp
    include/masiauto/capture/screen_capturer.hpp
    include/masiauto/capture/screen_recorder.hpp
    include/masiauto/diagnostics/capability_checker.hpp
    include/masiauto/browser/browser_automator.hpp
    include/masiauto/office/office_automator.hpp
    include/masiauto/platform/com_automator.hpp
    include/masiauto/platform/com_inspector.hpp
    include/masiauto/platform/win_desktop_backend.hpp
    include/masiauto/platform/win_uia_backend.hpp
    include/masiauto/platform/win_parallel_desktop.hpp
    include/masiauto/platform/win_tray_icon.hpp
    include/masiauto/recording/action_types.hpp
    include/masiauto/recording/action_recorder.hpp
    include/masiauto/recording/action_player.hpp
    include/masiauto/qml/masiauto_qml_bridge.hpp
    src/core/automation_engine.cpp
    src/core/agent_tool_router.cpp
    src/input/input_controller.cpp
    src/capture/screen_capturer.cpp
    src/capture/screen_recorder.cpp
    src/diagnostics/capability_checker.cpp
    src/browser/browser_automator.cpp
    src/office/office_automator.cpp
    src/platform/com_automator.cpp
    src/platform/com_inspector.cpp
    src/platform/win_desktop_backend.cpp
    src/platform/win_uia_backend.cpp
    src/platform/win_parallel_desktop.cpp
    src/platform/win_tray_icon.cpp
    src/recording/action_types.cpp
    src/recording/action_recorder.cpp
    src/recording/action_player.cpp
    src/qml/masiauto_qml_bridge.cpp
)

add_library(MasiAuto::DesktopAutomator ALIAS desktop_automator)

target_include_directories(desktop_automator
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(desktop_automator
    PUBLIC
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Quick
        Qt${QT_VERSION_MAJOR}::Network
)

option(MASIAUTO_ENABLE_QXLSX "Enable QXlsx for direct .xlsx read/write without Excel" ON)
option(MASIAUTO_FETCH_QXLSX "Auto-fetch QXlsx via CMake FetchContent if not preinstalled" ON)

if(MASIAUTO_ENABLE_QXLSX)
    find_package(QXlsxQt${QT_VERSION_MAJOR} QUIET)
    if(TARGET QXlsx::QXlsx)
        target_link_libraries(desktop_automator PRIVATE QXlsx::QXlsx)
        target_compile_definitions(desktop_automator PRIVATE MASIAUTO_HAS_QXLSX=1)
    elseif(MASIAUTO_FETCH_QXLSX)
        include(FetchContent)
        FetchContent_Declare(
            QXlsx
            URL https://github.com/QtExcel/QXlsx/archive/refs/tags/v1.4.10.tar.gz
        )
        FetchContent_GetProperties(QXlsx)
        if(NOT qxlsx_POPULATED)
            FetchContent_Populate(QXlsx)
        endif()
        # Qt 5.12.1 compatibility patch for QXlsx v1.4.9
        if(EXISTS "${qxlsx_SOURCE_DIR}/QXlsx/CMakeLists.txt")
            file(READ "${qxlsx_SOURCE_DIR}/QXlsx/CMakeLists.txt" _qxlsx_cmake)
            string(REPLACE "QT_NO_CAST_FROM_ASCII" "" _qxlsx_cmake "${_qxlsx_cmake}")
            file(WRITE "${qxlsx_SOURCE_DIR}/QXlsx/CMakeLists.txt" "${_qxlsx_cmake}")
        endif()
        if(EXISTS "${qxlsx_SOURCE_DIR}/QXlsx/source/xlsxworkbook.cpp")
            file(READ "${qxlsx_SOURCE_DIR}/QXlsx/source/xlsxworkbook.cpp" _qxlsx_wb)
            string(REPLACE "startsWith(\"/\")" "startsWith(QLatin1String(\"/\"))" _qxlsx_wb "${_qxlsx_wb}")
            file(WRITE "${qxlsx_SOURCE_DIR}/QXlsx/source/xlsxworkbook.cpp" "${_qxlsx_wb}")
        endif()
        if(NOT TARGET QXlsx)
            add_subdirectory(${qxlsx_SOURCE_DIR}/QXlsx ${qxlsx_BINARY_DIR} EXCLUDE_FROM_ALL)
        endif()
        if(TARGET QXlsx::QXlsx)
            target_link_libraries(desktop_automator PRIVATE QXlsx::QXlsx)
            target_compile_definitions(desktop_automator PRIVATE MASIAUTO_HAS_QXLSX=1)
        elseif(TARGET QXlsx)
            target_link_libraries(desktop_automator PRIVATE QXlsx)
            target_compile_definitions(desktop_automator PRIVATE MASIAUTO_HAS_QXLSX=1)
        endif()
    endif()
endif()

if(WIN32)
    target_link_libraries(desktop_automator PRIVATE user32 gdi32 shell32 ole32 oleaut32 uuid advapi32)
    target_compile_definitions(desktop_automator PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(_masiauto_default_tests ON)
else()
    set(_masiauto_default_tests OFF)
endif()
option(MASIAUTO_BUILD_TESTS "Build MasiAuto automated and interactive tests" ${_masiauto_default_tests})

if(MASIAUTO_BUILD_TESTS)
    find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Test Widgets)
    enable_testing()
    add_subdirectory(tests)
endif()
