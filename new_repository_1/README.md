# MasiAuto

A modular C++17 / Qt (Qt 5.12+ & Qt 6) automation toolkit ("Agent Tools Arm") for Windows desktop, UI Automation (UIA), Generic COM + OLE/COM TypeLib inspection, Excel/Word Office automation, screen recording, filesystem operations, and Chrome DevTools Protocol (CDP) browser automation.

> **Platform Support:** MasiAuto currently targets **Windows** (Win32 `SendInput`, UI Automation COM, Generic `IDispatch` COM + `ITypeInfo`, Parallel Win32 Desktop, `QXlsx`, and Chromium CDP). Linux and macOS backends are planned for upcoming releases.

## Features

- **LLM Agent Tool Router & FileSystem (`AgentToolRouter`, `AutomationEngine`):** Unified JSON tool schemas (`toolSchemas()`) and `executeTool(name, args)` dispatcher with structured `QJsonObject` results across FileSystem (`fs_list_dir`, `fs_read_file`, `fs_write_file`, `fs_replace_text`, `fs_path_info`, `fs_copy_file`, `fs_move_file`, `fs_delete_path`), Excel, COM, and OS inspection.
- **Generic Windows COM & OLE/COM Viewer (`ComAutomator`, `ComInspector`):** Zero-ActiveQt `IDispatch` + `QProcess` automation for any COM-capable app (AutoCAD, CorelDRAW, SolidWorks, Outlook, Windows Scripting Host, etc.), supporting Registry `ProgID` discovery (`discoverProgIds`), recursive `ITypeInfo` object-tree inspection (`inspectProgIdTree`), indexed dotted paths (`Documents.Item(1).Name`), and JSON batch scripts (`executeBatch`) with `$var` object handles.
- **Office & Spreadsheet Automation (`OfficeAutomator`):** Direct offline `.xlsx` read/write/dimension discovery via `QXlsx` (no Excel required) plus live/background Excel & Word COM automation (`SAFEARRAY` range transfer, find & replace, save/close ownership safety).
- **Active Desktop Input, Capture & Recording (`InputController`, `ScreenCapturer`, `ScreenRecorder`):** Hardware-level mouse/keyboard injection (`SendInput`), shortcuts, Unicode text/clipboard paste, multi-monitor screen capture (`QScreen`), and zero-dependency MJPEG-in-AVI screen recording.
- **Windows UI Automation (UIA) & Parallel Desktop (`WinUiaBackend`, `WinParallelDesktop`):** Background (`VirtualDesktopUIA`) and foreground (`VisibleUIA`) element targeting with Smart Wait polling, multi-click (`clickCount`), whole-string typing with OS fallback, and isolated parallel Win32 desktops (`HDESK`).
- **Browser Automation (CDP) (`BrowserAutomator`):** Headless (`--headless=new`) and visible Chromium/Edge automation via WebSocket CDP, system profile discovery/cloning, configurable Hz mouse/input recording, human-like trajectory & typing cadence, and timestamp-accurate replay.
- **Session Recording & Policy Routing (`ActionRecorder`, `ActionPlayer`, `AutomationEngine`):** Configurable Hz desktop + UIA recording and replay with `ExecutionPolicy` (`AutoSwitch`, `BackgroundOnly`, `VisibleOnly`).

## Project Structure

```text
MasiAuto/
├── CMakeLists.txt
├── README.md
├── docs/
│   ├── agent-tools.md
│   ├── browser-automation.md
│   ├── com-automation.md
│   ├── desktop-input.md
│   ├── office-automation.md
│   ├── screen-recording.md
│   └── uia-automation.md
├── include/masiauto/
│   ├── browser/browser_automator.hpp
│   ├── capture/{screen_capturer.hpp,screen_recorder.hpp}
│   ├── core/{agent_tool_router.hpp,automation_engine.hpp,desktop_backend.hpp,types.hpp}
│   ├── diagnostics/capability_checker.hpp
│   ├── input/input_controller.hpp
│   ├── office/office_automator.hpp
│   ├── platform/{com_automator.hpp,com_inspector.hpp,win_desktop_backend.hpp,win_parallel_desktop.hpp,win_tray_icon.hpp,win_uia_backend.hpp}
│   ├── qml/masiauto_qml_bridge.hpp
│   └── recording/{action_player.hpp,action_recorder.hpp,action_types.hpp}
├── src/
└── tests/
    ├── test_desktop_automator.cpp
    ├── test_com_and_inspector.cpp
    ├── test_agent_router_and_office.cpp
    └── test_visual_verification.cpp
```

## Build & Integration

### Requirements

- CMake 3.16+
- C++17 compiler (MSVC or MinGW-w64 on Windows; **MSVC or Qt 6 / MinGW 11+ is recommended for full Windows UIA**, as older MinGW 7.3.0 ships an incomplete `<uiautomation.h>`)
- Qt 5.12+ or Qt 6 (`Core`, `Gui`, `Quick`, `Network`, `Widgets`, `Test`)

### Standalone Build

```bash
cmake -B build -DMASIAUTO_BUILD_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### CMake Subdirectory Integration

```cmake
add_subdirectory(MasiAuto)
target_link_libraries(your_app PRIVATE MasiAuto::DesktopAutomator)
```

## Documentation

- [LLM Agent Tool Router & FileSystem Tools](docs/agent-tools.md)
- [Generic COM Automation & OLE/COM Inspector](docs/com-automation.md)
- [Office & Spreadsheet Automation](docs/office-automation.md)
- [Desktop Input, Screen Capture & Recording](docs/desktop-input.md)
- [Screen Recording (MJPEG-in-AVI)](docs/screen-recording.md)
- [Windows UIA & Parallel Desktop Automation](docs/uia-automation.md)
- [Browser Automation (CDP)](docs/browser-automation.md)
