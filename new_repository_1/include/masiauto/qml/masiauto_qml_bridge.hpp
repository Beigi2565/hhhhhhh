#pragma once

#include "masiauto/browser/browser_automator.hpp"
#include "masiauto/capture/screen_capturer.hpp"
#include "masiauto/core/automation_engine.hpp"
#include "masiauto/input/input_controller.hpp"
#include "masiauto/recording/action_player.hpp"
#include "masiauto/recording/action_recorder.hpp"

#include <QObject>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QStringList>
#include <atomic>
#include <thread>

namespace masiauto {

class MasiAutoQmlBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)
    Q_PROPERTY(bool recording READ isRecording NOTIFY recordingChanged)
    Q_PROPERTY(bool browserRecording READ isBrowserRecording NOTIFY browserRecordingChanged)
    Q_PROPERTY(int recordedEventCount READ recordedEventCount NOTIFY recordedEventCountChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)

public:
    explicit MasiAutoQmlBridge(QObject* parent = nullptr);
    ~MasiAutoQmlBridge() override;

    bool isActive() const { return m_active; }
    bool isRecording() const { return m_recorder.isRecording(); }
    bool isBrowserRecording() const { return m_browser.isRecording(); }
    int recordedEventCount() const { return m_recorder.eventCount(); }
    QString statusText() const { return m_statusText; }

    // Capability & OS Permission Probe
    Q_INVOKABLE QString probeCapabilities();
    Q_INVOKABLE QStringList listTopWindows() const;
    Q_INVOKABLE QString inspectWindowElementsJson(const QString& windowTitleContains,
                                                  bool interactiveOnly = true,
                                                  int maxElements = 200) const;

    // Single-command Desktop API
    Q_INVOKABLE QPoint cursorPosition() const;
    Q_INVOKABLE QRect screenGeometry(int screenIndex = -1) const;
    Q_INVOKABLE bool moveMouse(int x, int y);
    Q_INVOKABLE bool clickAt(int x, int y, int button = 0, bool doubleClick = false);
    Q_INVOKABLE bool typeText(const QString& text);
    Q_INVOKABLE bool pasteText(const QString& text);
    Q_INVOKABLE bool sendShortcut(const QStringList& keyNames);

    // Screenshot API (saves right next to executable by default)
    Q_INVOKABLE int captureScreenBytesSize(const QString& format = QStringLiteral("JPEG"),
                                           int quality = 75,
                                           int screenIndex = -1);
    Q_INVOKABLE QString saveScreenshotNextToExe(const QString& fileName = QString(),
                                                const QString& format = QStringLiteral("PNG"),
                                                int quality = 90,
                                                int screenIndex = -1);

    // Recording & Playback API (ActiveDesktop + Background UIA + AutoSwitch - non-blocking)
    Q_INVOKABLE void startRecording(int mouseHz = 20, bool recordMoves = true, bool captureUia = true);
    Q_INVOKABLE QString stopRecordingAndSave(const QString& fileName = QStringLiteral("last_session.json"));
    Q_INVOKABLE bool replayVisible(double speedMultiplier = 1.0);
    Q_INVOKABLE bool replayVisibleUia();
    Q_INVOKABLE bool replayBackgroundUia();
    Q_INVOKABLE bool replayAutoSwitch(bool allowVisibleFallback = true, double speedMultiplier = 1.0);
    Q_INVOKABLE void stopReplay();
    Q_INVOKABLE bool testParallelDesktopHiddenRun();

    // Parallel Browser Automation (Chrome/Edge CDP - 1920x1080, real profile sync + record & headless replay)
    Q_INVOKABLE QStringList listSystemChromeProfiles();
    Q_INVOKABLE bool syncSystemProfileToBot(const QString& profileDirectory);
    Q_INVOKABLE QStringList listBrowserProfiles() const;
    Q_INVOKABLE bool launchBrowser(bool headless = true,
                                   int debugPort = 9222,
                                   const QString& profileDirectory = QStringLiteral("Default"));
    Q_INVOKABLE bool startBrowserRecording(const QString& profileDirectory = QStringLiteral("Default"),
                                           int mouseHz = 20);
    Q_INVOKABLE void addBrowserScreenshotStep();
    Q_INVOKABLE QString stopBrowserRecordingAndSave(const QString& fileName = QStringLiteral("last_browser_session.json"));
    Q_INVOKABLE bool replayBrowserSession(bool headless = true,
                                          const QString& profileDirectory = QStringLiteral("Default"),
                                          double speedMultiplier = 1.0);
    Q_INVOKABLE bool browserSearchAndCapture(const QString& query);
    Q_INVOKABLE void closeBrowser();

signals:
    void activeChanged();
    void recordingChanged();
    void browserRecordingChanged();
    void recordedEventCountChanged();
    void statusTextChanged();
    void logMessage(const QString& message);

private:
    void setBusy(bool active, const QString& status);
    void postLog(const QString& msg);
    void postStatus(bool active, const QString& status);
    void joinWorker();

    AutomationEngine m_engine;
    InputController m_input;
    ScreenCapturer m_capturer;
    ActionRecorder m_recorder;
    ActionPlayer m_player;
    BrowserAutomator m_browser;
    RecordedSession m_lastSession;
    BrowserSession m_lastBrowserSession;
    bool m_active = false;
    QString m_statusText = QStringLiteral("Ready");
    std::atomic<bool> m_workerRunning{false};
    std::thread m_workerThread;
};

} // namespace masiauto
