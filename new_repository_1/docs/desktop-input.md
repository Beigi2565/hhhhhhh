# Desktop Input, Screen Capture & Recording

Covers `InputController`, `ScreenCapturer`, `ActionRecorder`, and `ActionPlayer` in `BackendMode::ActiveDesktop`.

## Mouse & Keyboard (`InputController`)

```cpp
#include "masiauto/input/input_controller.hpp"
#include "masiauto/platform/win_desktop_backend.hpp"

masiauto::InputController input(std::make_unique<masiauto::WinDesktopBackend>());

input.moveTo(500, 300);
input.click(masiauto::MouseButton::Left);
input.clickAt(640, 480, masiauto::MouseButton::Left, /*doubleClick=*/true);
input.scroll(-120); // Scroll down

input.typeText(QStringLiteral("Hello MasiAuto"));
input.shortcut({masiauto::KeyCode::Ctrl, masiauto::KeyCode::A});
input.tapKey(masiauto::KeyCode::Enter);
```

- `pasteText(text)` copies text to the clipboard and sends `Ctrl+V` for fast multi-line or Unicode input.
- `drag(fromX, fromY, toX, toY)` performs press, move, and release.

## Screen Capture (`ScreenCapturer`)

```cpp
#include "masiauto/capture/screen_capturer.hpp"

masiauto::ScreenCapturer capturer;

// Full primary screen (screenIndex = -1)
QImage full = capturer.captureScreen(-1);
full.save(QStringLiteral("screen.png"));

// Specific region as compressed JPEG bytes
QByteArray jpg = capturer.captureRegionAsCompressed(QRect(0, 0, 800, 600), "JPEG", 80);
```

- `ScreenCapturer::screenCount()` and `ScreenCapturer::virtualDesktopGeometry()` provide multi-monitor layout info.

## Record & Replay (`ActionRecorder` / `ActionPlayer`)

```cpp
#include "masiauto/recording/action_recorder.hpp"
#include "masiauto/recording/action_player.hpp"

masiauto::ActionRecorder recorder;
masiauto::RecordingOptions opts;
opts.mouseSampleRateHz = 30;
opts.recordMouseMove = true;
opts.recordClicks = true;
opts.recordKeyboard = true;
opts.captureUiaTargets = true; // Captures UIA metadata at click points
recorder.setOptions(opts);

recorder.start(QStringLiteral("DesktopFlow"));
// ... user performs actions ...
masiauto::RecordedSession session = recorder.stop();
session.saveToFile(QStringLiteral("flow.json"));

masiauto::ActionPlayer player;
player.play(session, masiauto::BackendMode::ActiveDesktop, /*speedMultiplier=*/1.0);
```

- `RecordedEvent::clickCount` distinguishes single clicks (`1`) from double clicks (`2`).
- `ActionRecorder` captures printable characters via `ToUnicodeEx` alongside Numpad and OEM keys.
