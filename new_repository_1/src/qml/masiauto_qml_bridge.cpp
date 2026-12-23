#include "masiauto/qml/masiauto_qml_bridge.hpp"

#include "masiauto/diagnostics/capability_checker.hpp"
#include "masiauto/platform/win_parallel_desktop.hpp"
#include "masiauto/platform/win_uia_backend.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QMetaObject>
#include <QThread>
#include <QUrl>

namespace masiauto {

namespace {

KeyCode parseKeyName(const QString& rawName)
{
    const QString name = rawName.trimmed().toUpper();
    if (name == QLatin1String("CTRL") || name == QLatin1String("CONTROL")) return KeyCode::Ctrl;
    if (name == QLatin1String("SHIFT")) return KeyCode::Shift;
    if (name == QLatin1String("ALT")) return KeyCode::Alt;
    if (name == QLatin1String("WIN") || name == QLatin1String("META")) return KeyCode::Meta;
    if (name == QLatin1String("ENTER") || name == QLatin1String("RETURN")) return KeyCode::Enter;
    if (name == QLatin1String("TAB")) return KeyCode::Tab;
    if (name == QLatin1String("ESC") || name == QLatin1String("ESCAPE")) return KeyCode::Escape;
    if (name == QLatin1String("BACKSPACE")) return KeyCode::Backspace;
    if (name == QLatin1String("DEL") || name == QLatin1String("DELETE")) return KeyCode::Delete;
    if (name == QLatin1String("SPACE")) return KeyCode::Space;
    if (name == QLatin1String("UP")) return KeyCode::Up;
    if (name == QLatin1String("DOWN")) return KeyCode::Down;
    if (name == QLatin1String("LEFT")) return KeyCode::Left;
    if (name == QLatin1String("RIGHT")) return KeyCode::Right;
    if (name == QLatin1String("HOME")) return KeyCode::Home;
    if (name == QLatin1String("END")) return KeyCode::End;

    if (name.length() == 1) {
        const QChar c = name.at(0);
        if (c >= QLatin1Char('A') && c <= QLatin1Char('Z')) {
            return static_cast<KeyCode>(c.unicode());
        }
        if (c >= QLatin1Char('0') && c <= QLatin1Char('9')) {
            return static_cast<KeyCode>(c.unicode());
        }
    }
    return KeyCode::Space;
}

} // namespace

MasiAutoQmlBridge::MasiAutoQmlBridge(QObject* parent)
    : QObject(parent)
{
    connect(&m_recorder, &ActionRecorder::recordingChanged, this, &MasiAutoQmlBridge::recordingChanged);
    connect(&m_recorder, &ActionRecorder::eventCountChanged, this, &MasiAutoQmlBridge::recordedEventCountChanged);
    connect(&m_player, &ActionPlayer::stepLog, this, [this](const QString& msg) {
        postLog(msg);
    }, Qt::DirectConnection);
    connect(&m_engine, &AutomationEngine::logMessage, this, [this](const QString& msg) {
        postLog(msg);
    }, Qt::DirectConnection);
    connect(&m_browser, &BrowserAutomator::browserLog, this, [this](const QString& msg) {
        postLog(msg);
    }, Qt::DirectConnection);
    connect(&m_browser, &BrowserAutomator::recordingChanged, this, &MasiAutoQmlBridge::browserRecordingChanged);
}

MasiAutoQmlBridge::~MasiAutoQmlBridge()
{
    m_player.stop();
    m_engine.player().stop();
    joinWorker();
    m_browser.close();
}

void MasiAutoQmlBridge::joinWorker()
{
    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }
}

void MasiAutoQmlBridge::postLog(const QString& msg)
{
    QMetaObject::invokeMethod(this, [this, msg]() {
        emit logMessage(msg);
    }, Qt::QueuedConnection);
}

void MasiAutoQmlBridge::postStatus(bool active, const QString& status)
{
    QMetaObject::invokeMethod(this, [this, active, status]() {
        setBusy(active, status);
    }, Qt::QueuedConnection);
}

void MasiAutoQmlBridge::setBusy(bool active, const QString& status)
{
    if (m_active != active) {
        m_active = active;
        emit activeChanged();
    }
    if (m_statusText != status) {
        m_statusText = status;
        emit statusTextChanged();
    }
}

QString MasiAutoQmlBridge::probeCapabilities()
{
    const CapabilityReport report = CapabilityChecker::probeAll();
    const QString summary = report.summaryText();
    setBusy(false, report.allCoreCapabilitiesAvailable()
                       ? QStringLiteral("All core OS capabilities available")
                       : QStringLiteral("Some capabilities restricted"));
    emit logMessage(summary);
    return summary;
}

QStringList MasiAutoQmlBridge::listTopWindows() const
{
    QStringList out;
    const auto windows = WinUiaBackend::listTopWindows(true);
    for (const auto& w : windows) {
        out.append(QStringLiteral("%1 (hwnd=%2, class=%3)")
                       .arg(w.title)
                       .arg(w.hwnd)
                       .arg(w.className));
    }
    return out;
}

QString MasiAutoQmlBridge::inspectWindowElementsJson(const QString& windowTitleContains,
                                                      bool interactiveOnly,
                                                      int maxElements) const
{
    const QJsonArray arr = WinUiaBackend::inspectWindowElementsJson(
        windowTitleContains, 0, interactiveOnly, maxElements);
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Indented));
}

QPoint MasiAutoQmlBridge::cursorPosition() const
{
    return m_input.cursorPosition();
}

QRect MasiAutoQmlBridge::screenGeometry(int screenIndex) const
{
    return ScreenCapturer::screenGeometry(screenIndex);
}

bool MasiAutoQmlBridge::moveMouse(int x, int y)
{
    setBusy(true, QStringLiteral("Moving mouse..."));
    const bool ok = m_input.moveTo(x, y);
    setBusy(false, ok ? QStringLiteral("Mouse moved") : QStringLiteral("Move failed"));
    return ok;
}

bool MasiAutoQmlBridge::clickAt(int x, int y, int button, bool doubleClick)
{
    MouseButton btn = MouseButton::Left;
    if (button == 1) btn = MouseButton::Right;
    else if (button == 2) btn = MouseButton::Middle;

    setBusy(true, QStringLiteral("Clicking..."));
    const bool ok = m_input.clickAt(x, y, btn, doubleClick);
    setBusy(false, ok ? QStringLiteral("Click done") : QStringLiteral("Click failed"));
    return ok;
}

bool MasiAutoQmlBridge::typeText(const QString& text)
{
    setBusy(true, QStringLiteral("Typing text..."));
    const bool ok = m_input.typeText(text);
    setBusy(false, ok ? QStringLiteral("Text typed") : QStringLiteral("Type failed"));
    return ok;
}

bool MasiAutoQmlBridge::pasteText(const QString& text)
{
    setBusy(true, QStringLiteral("Pasting text..."));
    const bool ok = m_input.pasteText(text);
    setBusy(false, ok ? QStringLiteral("Text pasted") : QStringLiteral("Paste failed"));
    return ok;
}

bool MasiAutoQmlBridge::sendShortcut(const QStringList& keyNames)
{
    std::vector<KeyCode> keys;
    keys.reserve(static_cast<size_t>(keyNames.size()));
    for (const QString& k : keyNames) {
        keys.push_back(parseKeyName(k));
    }
    setBusy(true, QStringLiteral("Sending shortcut..."));
    const bool ok = m_input.shortcut(keys);
    setBusy(false, ok ? QStringLiteral("Shortcut sent") : QStringLiteral("Shortcut failed"));
    return ok;
}

int MasiAutoQmlBridge::captureScreenBytesSize(const QString& format, int quality, int screenIndex)
{
    setBusy(true, QStringLiteral("Capturing screen..."));
    const QByteArray bytes = m_capturer.captureAsCompressed(format.toLatin1().constData(), quality, screenIndex);
    setBusy(false, bytes.isEmpty() ? QStringLiteral("Capture failed")
                                   : QStringLiteral("Captured %1 KB").arg(bytes.size() / 1024));
    return bytes.size();
}

QString MasiAutoQmlBridge::saveScreenshotNextToExe(const QString& fileName, const QString& format, int quality, int screenIndex)
{
    setBusy(true, QStringLiteral("Saving screenshot..."));
    const QImage img = m_capturer.captureScreen(screenIndex);
    if (img.isNull()) {
        setBusy(false, QStringLiteral("Capture failed"));
        return QString();
    }

    const QString dirPath = QCoreApplication::applicationDirPath() + QStringLiteral("/screenshots");
    QDir().mkpath(dirPath);
    const QString actualName = fileName.trimmed().isEmpty()
        ? QStringLiteral("capture_%1.png").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz")))
        : fileName;
    const QString fullPath = dirPath + QLatin1Char('/') + actualName;

    const bool ok = img.save(fullPath, format.toLatin1().constData(), quality);
    setBusy(false, ok ? QStringLiteral("Saved: %1").arg(fullPath) : QStringLiteral("Save failed"));
    if (ok) {
        emit logMessage(QStringLiteral("Screenshot saved to: %1").arg(fullPath));
    }
    return ok ? fullPath : QString();
}

void MasiAutoQmlBridge::startRecording(int mouseHz, bool recordMoves, bool captureUia)
{
    RecordingOptions opts;
    opts.mouseSampleRateHz = mouseHz;
    opts.recordMouseMove = recordMoves;
    opts.recordClicks = true;
    opts.recordKeyboard = true;
    opts.captureUiaTargets = captureUia;

    m_recorder.setOptions(opts);
    setBusy(true, QStringLiteral("Recording (%1 Hz)...").arg(mouseHz));
    m_recorder.start(QStringLiteral("InteractiveSession"));
    emit logMessage(QStringLiteral("Recording started (mouseHz=%1, moves=%2, uia=%3)")
                        .arg(mouseHz)
                        .arg(recordMoves ? QStringLiteral("on") : QStringLiteral("off"))
                        .arg(captureUia ? QStringLiteral("on") : QStringLiteral("off")));
}

QString MasiAutoQmlBridge::stopRecordingAndSave(const QString& fileName)
{
    m_lastSession = m_recorder.stop();
    const QString path = QCoreApplication::applicationDirPath() + QStringLiteral("/recordings/") + fileName;
    m_lastSession.saveToFile(path);

    setBusy(false, QStringLiteral("Recorded %1 events (%2 ms)").arg(m_lastSession.events.size()).arg(m_lastSession.durationMs));
    emit logMessage(QStringLiteral("Recording stopped: %1 events saved to %2").arg(m_lastSession.events.size()).arg(path));
    return path;
}

bool MasiAutoQmlBridge::replayVisible(double speedMultiplier)
{
    if (m_lastSession.events.empty()) {
        setBusy(false, QStringLiteral("No recorded session to replay"));
        return false;
    }
    if (m_workerRunning.load()) {
        emit logMessage(QStringLiteral("Another background task is already running."));
        return false;
    }

    joinWorker();
    m_workerRunning = true;
    setBusy(true, QStringLiteral("Replaying on Active Desktop..."));

    const RecordedSession sessionCopy = m_lastSession;
    m_workerThread = std::thread([this, sessionCopy, speedMultiplier]() {
        const bool ok = m_player.play(sessionCopy, BackendMode::ActiveDesktop, speedMultiplier);
        m_workerRunning = false;
        postStatus(false, ok ? QStringLiteral("Visible replay finished")
                             : QStringLiteral("Visible replay stopped/failed"));
    });
    return true;
}

bool MasiAutoQmlBridge::replayVisibleUia()
{
    if (m_lastSession.events.empty()) {
        setBusy(false, QStringLiteral("No recorded session to replay"));
        return false;
    }
    if (m_workerRunning.load()) {
        emit logMessage(QStringLiteral("Another background task is already running."));
        return false;
    }

    joinWorker();
    m_workerRunning = true;
    setBusy(true, QStringLiteral("Replaying via Visible UIA (watch cursor & steps)..."));

    const RecordedSession sessionCopy = m_lastSession;
    m_workerThread = std::thread([this, sessionCopy]() {
        const bool ok = m_player.play(sessionCopy, BackendMode::VisibleUIA, 1.0);
        m_workerRunning = false;
        postStatus(false, ok ? QStringLiteral("Visible UIA replay finished")
                             : QStringLiteral("Visible UIA replay stopped/failed"));
    });
    return true;
}

bool MasiAutoQmlBridge::replayBackgroundUia()
{
    if (m_lastSession.events.empty()) {
        setBusy(false, QStringLiteral("No recorded session to replay"));
        return false;
    }
    if (m_workerRunning.load()) {
        emit logMessage(QStringLiteral("Another background task is already running."));
        return false;
    }

    joinWorker();
    m_workerRunning = true;
    setBusy(true, QStringLiteral("Replaying via Background UIA (non-blocking)..."));

    const RecordedSession sessionCopy = m_lastSession;
    m_workerThread = std::thread([this, sessionCopy]() {
        const bool ok = m_player.play(sessionCopy, BackendMode::VirtualDesktopUIA, 1.0);
        m_workerRunning = false;
        postStatus(false, ok ? QStringLiteral("Background UIA replay finished")
                             : QStringLiteral("UIA replay finished with warnings"));
    });
    return true;
}

bool MasiAutoQmlBridge::replayAutoSwitch(bool allowVisibleFallback, double speedMultiplier)
{
    if (m_lastSession.events.empty()) {
        setBusy(false, QStringLiteral("No recorded session to replay"));
        return false;
    }
    if (m_workerRunning.load()) {
        emit logMessage(QStringLiteral("Another background task is already running."));
        return false;
    }

    joinWorker();
    m_workerRunning = true;
    const ExecutionPolicy policy = allowVisibleFallback ? ExecutionPolicy::AutoSwitch
                                                        : ExecutionPolicy::BackgroundOnly;
    setBusy(true, allowVisibleFallback ? QStringLiteral("Replaying (Auto-Switch Policy)...")
                                       : QStringLiteral("Replaying (Strict Background Only)..."));

    const RecordedSession sessionCopy = m_lastSession;
    m_workerThread = std::thread([this, sessionCopy, policy, speedMultiplier]() {
        const TaskResult res = m_engine.executeSession(sessionCopy, policy, speedMultiplier);
        postLog(QStringLiteral("[Engine Result] mode=%1 | ok=%2 | %3")
                    .arg(res.usedMode, res.success ? QStringLiteral("YES") : QStringLiteral("NO"), res.detail));
        m_workerRunning = false;
        postStatus(false, res.detail);
    });
    return true;
}

void MasiAutoQmlBridge::stopReplay()
{
    m_player.stop();
    m_engine.player().stop();
}

bool MasiAutoQmlBridge::testParallelDesktopHiddenRun()
{
    if (m_workerRunning.load()) {
        emit logMessage(QStringLiteral("Another background task is already running."));
        return false;
    }

    joinWorker();
    m_workerRunning = true;
    setBusy(true, QStringLiteral("Testing Parallel Desktop (async HDESK)..."));

    const QString screenshotsDir = QCoreApplication::applicationDirPath() + QStringLiteral("/screenshots");
    m_workerThread = std::thread([this, screenshotsDir]() {
        WinParallelDesktop desk;
        if (!desk.create(QStringLiteral("MasiAutoParallelDesktop"))) {
            postLog(QStringLiteral("[FAIL] Parallel Desktop create error: %1").arg(desk.lastError()));
            m_workerRunning = false;
            postStatus(false, QStringLiteral("Parallel Desktop creation failed"));
            return;
        }
        postLog(QStringLiteral("[OK] Parallel Desktop created: MasiAutoParallelDesktop"));

        uint32_t pid = 0;
        if (!desk.launchProcess(QStringLiteral("notepad.exe"), &pid)) {
            postLog(QStringLiteral("[FAIL] Launch on Parallel Desktop failed: %1").arg(desk.lastError()));
            m_workerRunning = false;
            postStatus(false, QStringLiteral("Parallel Desktop launch failed"));
            return;
        }
        postLog(QStringLiteral("[OK] Launched hidden notepad.exe (PID=%1) on Parallel Desktop").arg(pid));

        QThread::msleep(600);
        const QStringList windows = desk.listWindowTitles();
        postLog(QStringLiteral("Parallel Desktop windows: %1").arg(windows.join(QStringLiteral(", "))));

        const bool typed = desk.sendTextToWindow(QStringLiteral("Notepad"),
                                                 QStringLiteral("MasiAuto Parallel Desktop Test OK!"));
        postLog(typed
            ? QStringLiteral("[OK] Typed text inside Parallel Desktop without touching user desktop")
            : QStringLiteral("[WARN] Typing on Parallel Desktop: %1").arg(desk.lastError()));

        QThread::msleep(250);
        const QImage proof = desk.captureWindowImage(QStringLiteral("Notepad"));
        if (!proof.isNull()) {
            QDir().mkpath(screenshotsDir);
            const QString outPath = screenshotsDir + QStringLiteral("/parallel_desktop_proof.png");
            proof.save(outPath, "PNG");
            postLog(QStringLiteral("[OK] Parallel Desktop window captured & saved: %1").arg(outPath));
        } else {
            postLog(QStringLiteral("[WARN] Could not capture hidden window via PrintWindow"));
        }

        desk.terminateLaunchedProcesses();
        desk.close();
        m_workerRunning = false;
        postStatus(false, typed ? QStringLiteral("Parallel Desktop test passed")
                                : QStringLiteral("Parallel Desktop test finished with warnings"));
    });
    return true;
}

QStringList MasiAutoQmlBridge::listSystemChromeProfiles()
{
    QStringList out;
    const QString sysDir = BrowserAutomator::systemChromeUserDataDir();
    if (sysDir.isEmpty()) {
        emit logMessage(QStringLiteral("[Browser] System Chrome/Edge User Data directory not found."));
        return out;
    }
    const auto profiles = BrowserAutomator::listProfiles(sysDir);
    for (const auto& p : profiles) {
        const QString line = QStringLiteral("%1 -> %2").arg(p.directory, p.displayName);
        out.append(line);
        emit logMessage(QStringLiteral("[Chrome Profile] %1").arg(line));
    }
    if (out.isEmpty()) {
        emit logMessage(QStringLiteral("[Browser] No profiles found in %1").arg(sysDir));
    }
    return out;
}

bool MasiAutoQmlBridge::syncSystemProfileToBot(const QString& profileDirectory)
{
    const QString prof = profileDirectory.trimmed().isEmpty() ? QStringLiteral("Default") : profileDirectory.trimmed();
    QString err;
    const bool ok = BrowserAutomator::cloneSystemProfileToBot(prof, &err);
    if (ok) {
        emit logMessage(QStringLiteral("[OK] Synced Chrome profile '%1' to bot profile store.").arg(prof));
        if (!err.isEmpty()) {
            emit logMessage(QStringLiteral("[WARN] %1").arg(err));
        }
        setBusy(false, QStringLiteral("Profile '%1' synced").arg(prof));
    } else {
        emit logMessage(QStringLiteral("[FAIL] Sync profile '%1': %2").arg(prof, err));
        setBusy(false, QStringLiteral("Profile sync failed"));
    }
    return ok;
}

QStringList MasiAutoQmlBridge::listBrowserProfiles() const
{
    QStringList out;
    const auto profiles = BrowserAutomator::listProfiles();
    for (const auto& p : profiles) {
        out.append(QStringLiteral("%1 -> %2").arg(p.directory, p.displayName));
    }
    if (out.isEmpty()) {
        out.append(QStringLiteral("Default (no saved profiles yet)"));
    }
    return out;
}

bool MasiAutoQmlBridge::launchBrowser(bool headless, int debugPort, const QString& profileDirectory)
{
    setBusy(true, QStringLiteral("Launching Chrome/Edge (1920x1080)..."));
    const QString prof = profileDirectory.trimmed().isEmpty() ? QStringLiteral("Default") : profileDirectory.trimmed();
    const bool ok = m_browser.launch(headless, debugPort, QString(), prof, 1920, 1080);
    if (ok) {
        emit logMessage(QStringLiteral("[OK] Browser launched (%1, 1920x1080, profile='%2', CDP port %3)")
                            .arg(headless ? QStringLiteral("Headless/Parallel") : QStringLiteral("Visible"))
                            .arg(prof)
                            .arg(m_browser.activeDebugPort()));
        setBusy(false, QStringLiteral("Browser ready (CDP connected)"));
    } else {
        emit logMessage(QStringLiteral("[FAIL] Browser launch: %1").arg(m_browser.lastError()));
        setBusy(false, QStringLiteral("Browser launch failed"));
    }
    return ok;
}

bool MasiAutoQmlBridge::startBrowserRecording(const QString& profileDirectory, int mouseHz)
{
    const QString prof = profileDirectory.trimmed().isEmpty() ? QStringLiteral("Default") : profileDirectory.trimmed();
    if (!m_browser.isRunning()) {
        if (!launchBrowser(false, 0, prof)) {
            return false;
        }
    }
    const bool ok = m_browser.startRecording(QStringLiteral("BrowserWorkflow"), prof, mouseHz);
    if (ok) {
        setBusy(true, QStringLiteral("Recording browser actions (%1 Hz)...").arg(mouseHz));
        emit logMessage(QStringLiteral("[OK] Browser recording started (%1 Hz)! Interact inside Chrome, click '+ Screenshot Step' if needed, then 'Stop Browser Rec'.").arg(mouseHz));
    } else {
        emit logMessage(QStringLiteral("[FAIL] Start browser recording: %1").arg(m_browser.lastError()));
    }
    return ok;
}

void MasiAutoQmlBridge::addBrowserScreenshotStep()
{
    m_browser.addScreenshotStep();
}

QString MasiAutoQmlBridge::stopBrowserRecordingAndSave(const QString& fileName)
{
    m_lastBrowserSession = m_browser.stopRecording();
    const QString path = QCoreApplication::applicationDirPath() + QStringLiteral("/recordings/") + fileName;
    m_lastBrowserSession.saveToFile(path);
    setBusy(false, QStringLiteral("Browser recorded %1 actions").arg(m_lastBrowserSession.actions.size()));
    emit logMessage(QStringLiteral("[OK] Browser recording stopped: %1 actions saved to %2")
                        .arg(m_lastBrowserSession.actions.size())
                        .arg(path));
    return path;
}

bool MasiAutoQmlBridge::replayBrowserSession(bool headless,
                                            const QString& profileDirectory,
                                            double speedMultiplier)
{
    if (m_lastBrowserSession.actions.empty()) {
        emit logMessage(QStringLiteral("[WARN] No browser session recorded yet."));
        return false;
    }
    if (m_workerRunning.load()) {
        emit logMessage(QStringLiteral("Another background task is already running."));
        return false;
    }

    // Close visible recording browser first so headless session can reuse the same profile cleanly
    m_browser.close();
    joinWorker();
    m_workerRunning = true;
    setBusy(true, headless ? QStringLiteral("Replaying Browser Hidden (Headless 1920x1080)...")
                           : QStringLiteral("Replaying Browser (Visible 1920x1080)..."));

    BrowserSession sessionCopy = m_lastBrowserSession;
    if (!profileDirectory.trimmed().isEmpty()) {
        sessionCopy.profileDirectory = profileDirectory.trimmed();
    }
    const QString screenshotsDir = QCoreApplication::applicationDirPath() + QStringLiteral("/screenshots");

    m_workerThread = std::thread([this, sessionCopy, headless, screenshotsDir, speedMultiplier]() {
        const bool ok = m_browser.replaySession(sessionCopy, headless, screenshotsDir, 0, speedMultiplier);
        m_workerRunning = false;
        postStatus(false, ok ? QStringLiteral("Browser replay finished")
                             : QStringLiteral("Browser replay finished with warnings"));
    });
    return true;
}

bool MasiAutoQmlBridge::browserSearchAndCapture(const QString& query)
{
    if (!m_browser.isRunning()) {
        emit logMessage(QStringLiteral("[WARN] Browser is not running. Click 'Launch Browser' first."));
        return false;
    }
    if (m_workerRunning.load()) {
        emit logMessage(QStringLiteral("Another background task is already running."));
        return false;
    }

    joinWorker();
    m_workerRunning = true;
    setBusy(true, QStringLiteral("Browser searching & capturing in parallel..."));

    const QString outPath = QCoreApplication::applicationDirPath() +
        QStringLiteral("/screenshots/browser_%1.png")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz")));

    m_workerThread = std::thread([this, query, outPath]() {
        postLog(QStringLiteral("[Browser] Navigating to DuckDuckGo..."));
        if (!m_browser.navigate(QStringLiteral("https://duckduckgo.com/"), 1800)) {
            postLog(QStringLiteral("[FAIL] Browser navigate: %1").arg(m_browser.lastError()));
            m_workerRunning = false;
            postStatus(false, QStringLiteral("Browser navigate failed"));
            return;
        }

        // Click search input via CDP simulated mouse click, type query with human cadence, press Enter
        bool clicked = m_browser.clickSelector(QStringLiteral("input[name='q']"), 960, 540);
        if (!clicked) {
            clicked = m_browser.clickSelector(QStringLiteral("#searchbox_input"), 960, 540);
        }
        postLog(clicked ? QStringLiteral("[Browser] Clicked search box via CDP mouse")
                        : QStringLiteral("[WARN] Search box selector fallback: %1").arg(m_browser.lastError()));

        const bool typed = m_browser.typeTextHuman(query);
        const bool enterOk = m_browser.pressEnter();
        postLog(QStringLiteral("[Browser] Typed query='%1' (typed=%2, enter=%3)")
                    .arg(query, typed ? QStringLiteral("OK") : QStringLiteral("FAIL"),
                         enterOk ? QStringLiteral("OK") : QStringLiteral("FAIL")));

        QThread::msleep(2200);
        const bool shotOk = m_browser.captureScreenshot(outPath);
        postLog(shotOk ? QStringLiteral("[OK] Browser screenshot saved next to .exe: %1").arg(outPath)
                       : QStringLiteral("[FAIL] Browser screenshot: %1").arg(m_browser.lastError()));

        m_workerRunning = false;
        postStatus(false, shotOk ? QStringLiteral("Browser search & screenshot done")
                                 : QStringLiteral("Browser task finished with warnings"));
    });
    return true;
}

void MasiAutoQmlBridge::closeBrowser()
{
    m_browser.close();
    emit logMessage(QStringLiteral("[OK] Browser closed."));
    setBusy(false, QStringLiteral("Browser closed"));
}

} // namespace masiauto
