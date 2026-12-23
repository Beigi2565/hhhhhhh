# Windows UIA & Parallel Desktop Automation

Covers `WinUiaBackend`, `AutomationEngine`, and `WinParallelDesktop`.

## UIA Backend Modes

| Mode | Behavior | Use Case |
| --- | --- | --- |
| `BackendMode::VisibleUIA` | Polls for element (`waitForTarget`), clicks/focuses on visible desktop, types whole strings with `SendInput` fallback. | Complex desktop apps (e.g. Excel, Electron, Win32 dialogs) where background COM patterns are insufficient. |
| `BackendMode::VirtualDesktopUIA` | Invokes COM UIA patterns (`Invoke`, `Value`, `ExpandCollapse`) without moving the physical cursor. | Background UI automation on standard Win32/UWP/WPF controls. |

## Direct UIA Operations (`WinUiaBackend`)

```cpp
#include "masiauto/platform/win_uia_backend.hpp"

masiauto::WinUiaBackend uia;

// Inspect element at screen coordinates
masiauto::UiaTargetInfo target = masiauto::WinUiaBackend::inspectPoint(400, 250);

// Wait up to 4000ms for target availability
if (uia.waitForTarget(target, 4000)) {
    uia.invokeTarget(target, /*clickCount=*/2);
    uia.setTargetText(target, QStringLiteral("42.5"), /*allowHwndFallback=*/true);
}
```

- `getElementCenter(target, outCenter, bringWindowToFront)` resolves clickable coordinates while guarding against oversized unnamed container bounds.

## High-Level Orchestration (`AutomationEngine`)

```cpp
#include "masiauto/core/automation_engine.hpp"

masiauto::AutomationEngine engine;

// Click a UIA target (1=single, 2=double) and enter a whole string
masiauto::TaskResult res = engine.clickAndTypeUia(
    target,
    QStringLiteral("Quarterly Report"),
    /*clickCount=*/2,
    masiauto::ExecutionPolicy::AutoSwitch
);

// Replay a recorded session with policy-based routing
engine.executeSession(session, masiauto::ExecutionPolicy::AutoSwitch, 1.0);
```

`ExecutionPolicy`:
- `AutoSwitch`: Prefers background/UIA/headless; falls back to `VisibleUIA` / `ActiveDesktop` when required.
- `BackgroundOnly`: Never disturbs user cursor, keyboard, or active window.
- `VisibleOnly`: Forces execution on `ActiveDesktop`.

## Isolated Parallel Desktop (`WinParallelDesktop`)

Creates a hidden Win32 desktop (`CreateDesktopW`) to launch and drive Win32 processes off-screen.

```cpp
#include "masiauto/platform/win_parallel_desktop.hpp"

masiauto::WinParallelDesktop parallel;
if (parallel.create(QStringLiteral("MasiAutoParallelDesktop"))) {
    parallel.launchProcess(QStringLiteral("notepad.exe"));
    parallel.sendTextToWindow(QStringLiteral("Notepad"), QStringLiteral("Background text"));
    QImage proof = parallel.captureWindowImage(QStringLiteral("Notepad"));
    parallel.terminateLaunchedProcesses();
    parallel.close();
}
```

> `WinParallelDesktop` binds launched processes to a Win32 Job Object (`JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`) and performs a synchronous desktop window PID sweep on `terminateLaunchedProcesses()` / `close()` so child processes do not linger.

## AI-Ready Window & Element Discovery (`IUIAutomationCacheRequest`)

For reading all buttons, text inputs, combo boxes, check boxes, and table/list items of an application without API access (e.g., accounting software):

```cpp
// 1. Discover visible top-level windows
const auto windows = masiauto::WinUiaBackend::listTopWindows(/*visibleOnly=*/true);

// 2. Batch-fetch interactive elements in a single cached UIA call
const auto elements = masiauto::WinUiaBackend::inspectWindowElements(
    QStringLiteral("Accounting"),
    /*hwnd=*/0,
    /*interactiveOnly=*/true,
    /*maxElements=*/300
);

// Or export directly to JSON for AI agents:
const QJsonArray json = masiauto::WinUiaBackend::inspectWindowElementsJson(
    QStringLiteral("Accounting")
);
```

- Uses `IUIAutomationCacheRequest` + `FindAllBuildCache(TreeScope_Descendants, ...)` to fetch `Name`, `AutomationId`, `ClassName`, `ControlType`, `BoundingRectangle`, `IsEnabled`, `IsOffscreen`, `NativeWindowHandle`, and `Value.Value` in one cross-process batch.
- Each `UiaElementSnapshot::target` can be passed directly to `WinUiaBackend::invokeTarget()` or `WinUiaBackend::setTargetText()`.

