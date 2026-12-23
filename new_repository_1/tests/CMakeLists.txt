add_executable(MasiAutoTests
    test_desktop_automator.cpp
)

target_link_libraries(MasiAutoTests
    PRIVATE
        MasiAuto::DesktopAutomator
        Qt${QT_VERSION_MAJOR}::Test
)

add_test(NAME MasiAutoTests COMMAND MasiAutoTests)

add_executable(MasiAutoComTests
    test_com_and_inspector.cpp
)

target_link_libraries(MasiAutoComTests
    PRIVATE
        MasiAuto::DesktopAutomator
        Qt${QT_VERSION_MAJOR}::Test
)

add_test(NAME MasiAutoComTests COMMAND MasiAutoComTests)

add_executable(MasiAutoAgentOfficeTests
    test_agent_router_and_office.cpp
)

target_link_libraries(MasiAutoAgentOfficeTests
    PRIVATE
        MasiAuto::DesktopAutomator
        Qt${QT_VERSION_MAJOR}::Test
)

add_test(NAME MasiAutoAgentOfficeTests COMMAND MasiAutoAgentOfficeTests)

add_executable(MasiAutoVisualVerification
    test_visual_verification.cpp
)

target_link_libraries(MasiAutoVisualVerification
    PRIVATE
        MasiAuto::DesktopAutomator
        Qt${QT_VERSION_MAJOR}::Test
)

add_test(NAME MasiAutoVisualVerification COMMAND MasiAutoVisualVerification)

add_executable(MasiAutoInteractiveTest WIN32
    interactive_main.cpp
    interactive.qrc
)

target_link_libraries(MasiAutoInteractiveTest
    PRIVATE
        MasiAuto::DesktopAutomator
        Qt${QT_VERSION_MAJOR}::Quick
        Qt${QT_VERSION_MAJOR}::Widgets
)
