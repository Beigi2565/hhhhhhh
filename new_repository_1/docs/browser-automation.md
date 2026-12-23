# Browser Automation (CDP)

Covers `BrowserAutomator` for Chromium-based browsers (Chrome / Edge) using the Chrome DevTools Protocol over WebSocket.

## Profile Discovery & Cloning

Modern Chrome restricts remote debugging on the live system `User Data` directory. `BrowserAutomator` discovers real system profiles and clones the selected profile into an isolated bot data directory (`defaultBotUserDataDir()`) with persistent cookies and storage.

```cpp
#include "masiauto/browser/browser_automator.hpp"

auto profiles = masiauto::BrowserAutomator::listProfiles();
// Each entry has .directory (e.g. "Default", "Profile 1") and .displayName

QString err;
masiauto::BrowserAutomator::cloneSystemProfileToBot(QStringLiteral("Default"), &err);
```

> **Note:** On the first run for a protected account, launch visibly once (`headless = false`) to complete any session/device verification; subsequent headless runs reuse the persisted bot profile cookies.

## Headless & Visible Control

```cpp
masiauto::BrowserAutomator browser;

if (browser.launch(/*headless=*/true, /*debugPort=*/0,
                   masiauto::BrowserAutomator::defaultBotUserDataDir(),
                   QStringLiteral("Default"), 1920, 1080)) {
    browser.navigate(QStringLiteral("https://example.com"));
    browser.moveMouseSmooth(100, 100, 420, 310, /*steps=*/10);
    browser.clickSelector(QStringLiteral("input[name='q']"));
    browser.typeTextHuman(QStringLiteral("MasiAuto CDP"), /*minDelayMs=*/45, /*maxDelayMs=*/105);
    browser.pressEnter();
    browser.captureScreenshot(QStringLiteral("result.png"));
    browser.close();
}
```

- `debugPort = 0` automatically selects a free port via `findFreeDebugPort()`.
- Launches with `--disable-blink-features=AutomationControlled` and `--headless=new`.
- All mouse, scroll, and keyboard events are dispatched inside the browser via CDP (`Input.dispatchMouseEvent` / `Input.dispatchKeyEvent`), without moving the host OS cursor.

## Hz-Based Recording & Headless Replay

Records user interactions (`mousemove` at configurable Hz, `click`, `wheel`, `change`, `keydown`) in a visible browser window and replays them with timestamp fidelity in `--headless=new` mode.

```cpp
masiauto::BrowserAutomator browser;

// 1. Start visible recording at 20 Hz
browser.startRecording(QStringLiteral("SearchFlow"), QStringLiteral("Default"), /*mouseSampleRateHz=*/20);

// Periodically poll JS events (e.g., via QTimer every 100ms)
// browser.pollRecordedEvents();
// browser.addScreenshotStep(); // Optional manual screenshot marker

// 2. Stop recording and save
masiauto::BrowserSession session = browser.stopRecording();
session.saveToFile(QStringLiteral("browser_flow.json"));

// 3. Replay in background headless mode
browser.replaySession(session, /*headless=*/true, QStringLiteral("./screenshots"), /*debugPort=*/0, /*speedMultiplier=*/1.0);
```
