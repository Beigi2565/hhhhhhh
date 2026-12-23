#pragma once

#include "masiauto/browser/browser_automator.hpp"
#include "masiauto/capture/screen_capturer.hpp"
#include "masiauto/core/types.hpp"
#include "masiauto/input/input_controller.hpp"
#include "masiauto/office/office_automator.hpp"
#include "masiauto/recording/action_player.hpp"
#include "masiauto/recording/action_types.hpp"

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>

namespace masiauto {

enum class ExecutionPolicy {
    AutoSwitch,     // Prefer background/UIA/headless; switch to ActiveDesktop only if needed
    BackgroundOnly, // Never disturb user's mouse/keyboard/screen
    VisibleOnly     // Always run on ActiveDesktop
};

struct TaskResult {
    bool success = false;
    QString usedMode;
    QString detail;
    QJsonObject data;
};

// High-level production orchestrator inside the MasiAuto package.
// Automatically routes tasks to native OS APIs, UIA, Parallel Desktop, Browser CDP, or ActiveDesktop
// according to the caller's ExecutionPolicy.
class AutomationEngine : public QObject {
    Q_OBJECT

public:
    explicit AutomationEngine(QObject* parent = nullptr);
    ~AutomationEngine() override = default;

    InputController& input() { return m_input; }
    ScreenCapturer& capturer() { return m_capturer; }
    BrowserAutomator& browser() { return m_browser; }
    OfficeAutomator& office() { return m_office; }
    ActionPlayer& player() { return m_player; }

    // Native OS / File / App tasks (always silent, instant, zero UI interference)
    TaskResult createFolder(const QString& path);
    TaskResult writeTextFile(const QString& filePath, const QString& content, bool append = false);
    TaskResult readTextFile(const QString& filePath, qint64 maxBytes = 1048576);
    TaskResult replaceTextInFile(const QString& filePath, const QString& findText, const QString& replaceWith);
    TaskResult listDirectory(const QString& dirPath,
                             bool recursive = false,
                             const QStringList& nameFilters = QStringList(),
                             int maxEntries = 500);
    TaskResult pathInfo(const QString& path);
    TaskResult copyFile(const QString& srcPath, const QString& dstPath, bool overwrite = true);
    TaskResult moveFile(const QString& srcPath, const QString& dstPath, bool overwrite = true);
    TaskResult deletePath(const QString& path, bool recursive = false);
    TaskResult launchApplication(const QString& program, const QStringList& args = QStringList());

    // Smart session replay with policy-based auto-switching
    TaskResult executeSession(const RecordedSession& session,
                              ExecutionPolicy policy = ExecutionPolicy::AutoSwitch,
                              double speedMultiplier = 1.0);

    // Click a UIA target clickCount times (1=single, 2=double, etc.) and enter a whole text string
    TaskResult clickAndTypeUia(const UiaTargetInfo& target,
                               const QString& text,
                               int clickCount = 1,
                               ExecutionPolicy policy = ExecutionPolicy::AutoSwitch);

signals:
    void logMessage(const QString& message);

private:
    InputController m_input;
    ScreenCapturer m_capturer;
    BrowserAutomator m_browser;
    OfficeAutomator m_office;
    ActionPlayer m_player;
};

} // namespace masiauto
