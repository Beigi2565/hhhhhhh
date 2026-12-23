cmake_minimum_required(VERSION 3.16)

project(MasiChat VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt5 5.12 REQUIRED COMPONENTS Core Quick QuickControls2 Svg Network)

# Modular MasiAuto integration (keep MasiAuto strictly OS/automation-only)
set(MASIAUTO_DIR "" CACHE PATH "Path to MasiAuto repository root")
if(NOT MASIAUTO_DIR)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../MasiAuto/CMakeLists.txt")
        set(MASIAUTO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../MasiAuto")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../new_repository_1/CMakeLists.txt")
        set(MASIAUTO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../new_repository_1")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/MasiAuto/CMakeLists.txt")
        set(MASIAUTO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/MasiAuto")
    endif()
endif()

if(NOT MASIAUTO_DIR OR NOT EXISTS "${MASIAUTO_DIR}/CMakeLists.txt")
    message(FATAL_ERROR
        "MasiAuto not found. Set -DMASIAUTO_DIR=/path/to/MasiAuto or place it next to MasiChat.")
endif()

set(MASIAUTO_BUILD_TESTS OFF CACHE BOOL "Disable MasiAuto tests when embedded in MasiChat" FORCE)
add_subdirectory("${MASIAUTO_DIR}" "${CMAKE_BINARY_DIR}/masiauto_build" EXCLUDE_FROM_ALL)

set(PROJECT_SOURCES
    src/main.cpp
    src/models/ChatMessageModel.h
    src/models/ChatMessageModel.cpp
    src/controllers/ChatController.h
    src/controllers/ChatController.cpp
    src/agent/AgentConfig.h
    src/agent/AgentConfig.cpp
    src/agent/AgentPromptBuilder.h
    src/agent/AgentPromptBuilder.cpp
    src/agent/SessionHistoryStore.h
    src/agent/SessionHistoryStore.cpp
    src/agent/GeminiClient.h
    src/agent/GeminiClient.cpp
    src/agent/MasiToolBridge.h
    src/agent/MasiToolBridge.cpp
    src/agent/AgentOrchestrator.h
    src/agent/AgentOrchestrator.cpp
    resources.qrc
)

if(ANDROID)
    add_library(MasiChat SHARED ${PROJECT_SOURCES})
else()
    add_executable(MasiChat ${PROJECT_SOURCES})
endif()

target_include_directories(MasiChat PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(MasiChat PRIVATE
    Qt5::Core
    Qt5::Quick
    Qt5::QuickControls2
    Qt5::Svg
    Qt5::Network
    MasiAuto::DesktopAutomator
)

set_target_properties(MasiChat PROPERTIES
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

# Auto-deploy Qt, QML, MinGW runtime, and OpenSSL DLLs on Windows after build
if(WIN32)
    get_target_property(_qt_qmake_exe Qt5::qmake IMPORTED_LOCATION)
    if(_qt_qmake_exe)
        get_filename_component(_qt_bin_dir "${_qt_qmake_exe}" DIRECTORY)
        find_program(_windeployqt_exe NAMES windeployqt HINTS "${_qt_bin_dir}" NO_DEFAULT_PATH)
        if(_windeployqt_exe)
            add_custom_command(TARGET MasiChat POST_BUILD
                COMMAND "${_windeployqt_exe}"
                    --no-translations
                    --compiler-runtime
                    --dir "$<TARGET_FILE_DIR:MasiChat>"
                    --qmldir "${CMAKE_CURRENT_SOURCE_DIR}/qml"
                    "$<TARGET_FILE:MasiChat>"
                COMMENT "Deploying Qt and QML runtime dependencies for MasiChat..."
                VERBATIM
            )
        endif()

        # Explicit fallback copy for Qt5 core DLLs so Qt5Core.dll can never be missing
        foreach(_qt_dll
            Qt5Core.dll
            Qt5Gui.dll
            Qt5Network.dll
            Qt5Qml.dll
            Qt5Quick.dll
            Qt5QuickControls2.dll
            Qt5QuickTemplates2.dll
            Qt5Svg.dll
            Qt5Widgets.dll
        )
            if(EXISTS "${_qt_bin_dir}/${_qt_dll}")
                add_custom_command(TARGET MasiChat POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${_qt_bin_dir}/${_qt_dll}"
                        "$<TARGET_FILE_DIR:MasiChat>"
                    VERBATIM
                )
            endif()
        endforeach()

        if(EXISTS "${_qt_bin_dir}/../plugins/platforms/qwindows.dll")
            add_custom_command(TARGET MasiChat POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:MasiChat>/platforms"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${_qt_bin_dir}/../plugins/platforms/qwindows.dll"
                    "$<TARGET_FILE_DIR:MasiChat>/platforms"
                VERBATIM
            )
        endif()

        # Always ensure required QML modules & SVG/JPEG plugins exist next to MasiChat.exe
        # (runs on every Build even when MasiChat.exe does not need relinking)
        set(_deploy_cmds)
        foreach(_qml_mod
            QtQuick.2
            QtQuick/Controls.2
            QtQuick/Templates.2
            QtQuick/Layouts
            QtQuick/Window.2
        )
            if(EXISTS "${_qt_bin_dir}/../qml/${_qml_mod}")
                list(APPEND _deploy_cmds
                    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:MasiChat>/${_qml_mod}"
                    COMMAND ${CMAKE_COMMAND} -E copy_directory
                        "${_qt_bin_dir}/../qml/${_qml_mod}"
                        "$<TARGET_FILE_DIR:MasiChat>/${_qml_mod}"
                )
            endif()
        endforeach()

        foreach(_plugin_rel
            imageformats/qsvg.dll
            imageformats/qjpeg.dll
            iconengines/qsvgicon.dll
        )
            if(EXISTS "${_qt_bin_dir}/../plugins/${_plugin_rel}")
                get_filename_component(_plugin_dir "${_plugin_rel}" DIRECTORY)
                list(APPEND _deploy_cmds
                    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:MasiChat>/${_plugin_dir}"
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${_qt_bin_dir}/../plugins/${_plugin_rel}"
                        "$<TARGET_FILE_DIR:MasiChat>/${_plugin_dir}"
                )
            endif()
        endforeach()

        if(_deploy_cmds)
            add_custom_target(MasiChat_deploy_qml ALL
                ${_deploy_cmds}
                DEPENDS MasiChat
                COMMENT "Ensuring QML modules and SVG/JPEG plugins are deployed..."
                VERBATIM
            )
        endif()
    endif()

    # Ensure MinGW runtime DLLs are always copied next to MasiChat.exe
    get_filename_component(_cxx_bin_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(_runtime_dll
        libgcc_s_seh-1.dll
        libgcc_s_dw2-1.dll
        libstdc++-6.dll
        libwinpthread-1.dll
    )
        if(EXISTS "${_cxx_bin_dir}/${_runtime_dll}")
            add_custom_command(TARGET MasiChat POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${_cxx_bin_dir}/${_runtime_dll}"
                    "$<TARGET_FILE_DIR:MasiChat>"
                VERBATIM
            )
        endif()
    endforeach()

    # Copy OpenSSL DLLs for HTTPS (Google AI Studio API) if installed alongside Qt/MinGW
    set(_openssl_search_dirs "${_cxx_bin_dir}")
    if(_qt_bin_dir)
        list(APPEND _openssl_search_dirs
            "${_qt_bin_dir}"
            "${_qt_bin_dir}/../../../Tools/OpenSSL/Win_x64/bin"
            "${_qt_bin_dir}/../../../Tools/OpenSSL/Win_x86/bin"
            "${_qt_bin_dir}/../../../Tools/OpenSSLv3/Win_x64/bin"
        )
    endif()

    foreach(_ssl_dll
        libssl-1_1-x64.dll
        libcrypto-1_1-x64.dll
        libssl-3-x64.dll
        libcrypto-3-x64.dll
        libeay32.dll
        ssleay32.dll
    )
        set(_found_ssl_dll "")
        foreach(_ssl_dir IN LISTS _openssl_search_dirs)
            if(EXISTS "${_ssl_dir}/${_ssl_dll}")
                set(_found_ssl_dll "${_ssl_dir}/${_ssl_dll}")
                break()
            endif()
        endforeach()
        if(_found_ssl_dll)
            add_custom_command(TARGET MasiChat POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${_found_ssl_dll}"
                    "$<TARGET_FILE_DIR:MasiChat>"
                VERBATIM
            )
        endif()
    endforeach()
endif()
