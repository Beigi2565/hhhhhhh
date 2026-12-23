# Screen Recording (`ScreenRecorder`)

`ScreenRecorder` provides zero-dependency, bounded-memory desktop video recording (`.avi` with `MJPG` frames) using only `Qt::Core` and `Qt::Gui`.

## Architecture & Memory Safety

- **GUI-Thread Capture (`QTimer` + `ScreenCapturer`)**: Captures `QImage` frames at the configured FPS (1–30 FPS).
- **Dedicated Writer Thread**: JPEG-encodes frames and writes 2-byte-aligned `00dc` chunks + `idx1` index to disk asynchronously so disk I/O never stalls the UI.
- **Bounded Frame Queue (`maxQueueFrames`)**: Default `15` frames. If disk encoding falls behind, new frames are dropped (`droppedFrames()`) instead of growing RAM unboundedly during long recordings.
- **Safety Caps**: Optional `maxDurationMs` and `maxFileSizeBytes` stop recording automatically.

## Usage

```cpp
#include "masiauto/capture/screen_recorder.hpp"

masiauto::ScreenRecorder recorder;
masiauto::ScreenRecordingOptions opts;
opts.fps = 10;
opts.jpegQuality = 75;
opts.maxWidth = 1280; // optional downscale

if (recorder.start(QStringLiteral("recordings/session.avi"), opts)) {
    // ... run automation ...
    recorder.stop();
}
```
