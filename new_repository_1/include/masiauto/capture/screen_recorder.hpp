#pragma once

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QString>
#include <QTimer>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <thread>

namespace masiauto {

struct ScreenRecordingOptions {
    int fps = 10;                             // 1..30 FPS
    int jpegQuality = 75;                     // 10..100
    int screenIndex = -1;                     // -1 = primary screen
    int maxWidth = 0;                         // 0 = native resolution, >0 = downscale preserving aspect
    int maxQueueFrames = 15;                  // Bounded queue to keep RAM flat under disk backpressure
    qint64 maxDurationMs = 0;                 // 0 = unlimited
    qint64 maxFileSizeBytes = 0;              // 0 = unlimited
};

// Zero-dependency MJPEG-in-AVI screen recorder built on Qt Core/Gui.
// Captures frames on the GUI thread via QScreen and encodes/writes asynchronously
// on a dedicated worker thread with bounded memory.
class ScreenRecorder : public QObject {
    Q_OBJECT

public:
    explicit ScreenRecorder(QObject* parent = nullptr);
    ~ScreenRecorder() override;

    bool start(const QString& outputAviPath, const ScreenRecordingOptions& options = ScreenRecordingOptions());
    bool stop();

    bool isRecording() const { return m_recording.load(); }
    QString outputPath() const { return m_outputPath; }
    QString lastError() const;
    qint64 frameCount() const { return m_writtenFrames.load(); }
    qint64 droppedFrames() const { return m_droppedFrames.load(); }
    qint64 elapsedMs() const;

signals:
    void recordingChanged();
    void recordingStopped(const QString& outputPath, qint64 framesWritten);
    void errorOccurred(const QString& error);

private slots:
    void captureTick();

private:
    void writerLoop();
    void setError(const QString& err);

    ScreenRecordingOptions m_options;
    QString m_outputPath;
    QTimer m_captureTimer;
    QElapsedTimer m_elapsed;

    std::atomic<bool> m_recording{false};
    std::atomic<bool> m_stopWorker{false};
    std::atomic<qint64> m_writtenFrames{0};
    std::atomic<qint64> m_droppedFrames{0};
    std::atomic<qint64> m_bytesWritten{0};

    mutable std::mutex m_errMutex;
    QString m_lastError;

    std::mutex m_queueMutex;
    std::condition_variable m_queueCv;
    std::deque<QImage> m_frameQueue;
    std::thread m_writerThread;
};

} // namespace masiauto
