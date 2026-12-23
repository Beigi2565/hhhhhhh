#pragma once

#include "masiauto/recording/action_types.hpp"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <array>

namespace masiauto {

class ActionRecorder : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool recording READ isRecording NOTIFY recordingChanged)
    Q_PROPERTY(int eventCount READ eventCount NOTIFY eventCountChanged)

public:
    explicit ActionRecorder(QObject* parent = nullptr);
    ~ActionRecorder() override;

    bool isRecording() const { return m_recording; }
    int eventCount() const { return static_cast<int>(m_session.events.size()); }

    void setOptions(const RecordingOptions& options);
    RecordingOptions options() const { return m_options; }

    RecordedSession currentSession() const { return m_session; }

public slots:
    void start(const QString& sessionName = QStringLiteral("RecordedSession"));
    RecordedSession stop();
    void appendManualEvent(const RecordedEvent& event);

signals:
    void recordingChanged();
    void eventCountChanged();
    void eventRecorded(const masiauto::RecordedEvent& event);
    void recordingStopped(const masiauto::RecordedSession& session);

private slots:
    void pollInputState();

private:
    RecordingOptions m_options;
    RecordedSession m_session;
    bool m_recording = false;
    QTimer m_pollTimer;
    QElapsedTimer m_elapsed;
    qint64 m_lastMouseSampleMs = -1000;
    QPoint m_lastCursorPos;

    bool m_prevLeftDown = false;
    bool m_prevRightDown = false;
    bool m_prevMiddleDown = false;
    qint64 m_lastLeftDownMs = -10000;
    QPoint m_lastLeftDownPos;
    std::array<bool, 256> m_prevKeyStates{};
};

} // namespace masiauto
