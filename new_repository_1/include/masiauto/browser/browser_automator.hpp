#pragma once

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QTimer>
#include <atomic>
#include <vector>

namespace masiauto {

struct BrowserProfileInfo {
    QString directory;
    QString displayName;
};

enum class BrowserActionType {
    Navigate,
    MouseMove,
    Click,
    Scroll,
    InputText,
    KeyPress,
    Screenshot
};

struct BrowserAction {
    qint64 timestampMs = 0;
    BrowserActionType type = BrowserActionType::Navigate;
    QString url;
    QString cssSelector;
    QString text;
    QString key;
    int x = 0;
    int y = 0;

    QJsonObject toJson() const;
    static BrowserAction fromJson(const QJsonObject& obj);
};

struct BrowserSession {
    QString name = QStringLiteral("BrowserSession");
    QString profileDirectory = QStringLiteral("Default");
    int mouseSampleRateHz = 20;
    std::vector<BrowserAction> actions;

    QJsonObject toJson() const;
    static BrowserSession fromJson(const QJsonObject& obj);
    bool saveToFile(const QString& filePath) const;
    static BrowserSession loadFromFile(const QString& filePath, bool* ok = nullptr);
};

// Parallel Browser Automation via Chrome DevTools Protocol (CDP).
// Supports discovering & cloning real Chrome/Edge profiles, visible Hz-based recording,
// human-like mouse trajectory & keystroke cadence, and hidden --headless=new (1920x1080) replay.
class BrowserAutomator : public QObject {
    Q_OBJECT

public:
    explicit BrowserAutomator(QObject* parent = nullptr);
    ~BrowserAutomator() override;

    static QString findBrowserExecutable();
    static QString systemChromeUserDataDir();
    static QString defaultBotUserDataDir();
    static quint16 findFreeDebugPort();
    static std::vector<BrowserProfileInfo> listProfiles(const QString& userDataDir = QString());
    static bool cloneSystemProfileToBot(const QString& profileDirectory, QString* outError = nullptr);

    bool launch(bool headless = true,
                int debugPort = 0,
                const QString& userDataDir = QString(),
                const QString& profileDirectory = QStringLiteral("Default"),
                int width = 1920,
                int height = 1080);
    bool connectToExisting(int debugPort);
    void close();

    bool isRunning() const;
    bool isRecording() const { return m_recording; }
    int activeDebugPort() const { return static_cast<int>(m_wsPort); }
    QString lastError() const { return m_lastError; }

    // CDP Page, Input & Screenshot commands (isolated inside browser)
    bool navigate(const QString& url, int waitMsAfter = 1800);
    bool moveMouse(int x, int y);
    bool moveMouseSmooth(int fromX, int fromY, int toX, int toY, int steps = 8);
    bool clickAt(int x, int y);
    bool scrollAt(int x, int y, int deltaY);
    bool clickSelector(const QString& cssSelector, int fromX = -1, int fromY = -1);
    bool typeText(const QString& text);
    bool typeTextHuman(const QString& text, int minDelayMs = 45, int maxDelayMs = 105);
    bool setSelectorValue(const QString& cssSelector, const QString& text, bool humanTyping = true);
    bool pressEnter();
    bool evaluateJs(const QString& expression, QJsonObject* outResult = nullptr);
    bool captureScreenshot(const QString& savePngPath);

    // Browser workflow recording (Visible, configurable Hz) & background replay (Headless)
    bool startRecording(const QString& sessionName = QStringLiteral("BrowserWorkflow"),
                        const QString& profileDirectory = QStringLiteral("Default"),
                        int mouseSampleRateHz = 20);
    void pollRecordedEvents();
    void addScreenshotStep();
    BrowserSession stopRecording();
    bool replaySession(const BrowserSession& session,
                       bool headless,
                       const QString& screenshotDir,
                       int debugPort = 0,
                       double speedMultiplier = 1.0);

signals:
    void browserLog(const QString& message);
    void recordingChanged();

private:
    bool injectRecorderScript(int mouseSampleRateHz);
    bool sendCdpCommand(const QString& method,
                        const QJsonObject& params = QJsonObject(),
                        QJsonObject* outResponse = nullptr,
                        int timeoutMs = 10000);
    bool fetchFirstPageWebSocketUrl(int debugPort, QString& outHost, quint16& outPort, QString& outPath);

    QProcess m_process;
    QString m_wsHost = QStringLiteral("127.0.0.1");
    quint16 m_wsPort = 9222;
    QString m_wsPath;
    std::atomic<int> m_nextId{1};
    QString m_lastError;

    bool m_recording = false;
    std::atomic<bool> m_stopReplay{false};
    BrowserSession m_recordedSession;
    QString m_lastRecordedUrl;
    QElapsedTimer m_recordTimer;
    QTimer m_recordPollTimer;
};

} // namespace masiauto
