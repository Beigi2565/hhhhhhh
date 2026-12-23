#pragma once

#include "AgentConfig.h"

#include "masiauto/browser/browser_automator.hpp"
#include "masiauto/capture/screen_capturer.hpp"
#include "masiauto/core/agent_tool_router.hpp"
#include "masiauto/input/input_controller.hpp"

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>

namespace masichat {

struct ToolExecutionResult {
    bool ok = false;
    QString toolName;
    QString statusText;
    QJsonObject responseJson;

    // Optional inline image to attach back to Gemini for visual inspection
    bool hasInlineImage = false;
    QByteArray imageBytes;
    QString imageMimeType;
    QString savedImagePath;
    // Optional image explicitly selected by the agent to be shown to the user alongside text
    bool attachImageToReply = false;
    QString attachedImagePath;
};

// App-level adapter between MasiChat's Gemini agent loop and MasiAuto.
// Keeps MasiAuto strictly focused on OS/system automation while adding:
// - Gemini schema normalization + short constrained status_text property
// - Async wait/timeout support (handled in AgentOrchestrator without blocking UI)
// - Multimodal screen/browser capture with JPEG inline attachment + organized media folders
// - Agent-controlled image attachment/management for user-facing replies
class MasiToolBridge {
public:
    MasiToolBridge();
    ~MasiToolBridge();

    // Returns Gemini-compatible functionDeclarations array (all MasiAuto + bridge tools).
    QJsonArray geminiFunctionDeclarations() const;

    // Returns short user-facing status text extracted from args or a predefined fallback.
    static QString resolveStatusText(const QString &toolName,
                                     const QJsonObject &args,
                                     int maxLength = 90);

    // Executes any non-wait tool synchronously and returns structured result (+ optional image).
    ToolExecutionResult executeTool(const QString &toolName,
                                    const QJsonObject &rawArgs,
                                    const AgentConfig &config);

    // Helper for the orchestrator to recognize async wait tool.
    static bool isWaitTool(const QString &toolName);
    static int extractWaitDurationMs(const QJsonObject &args, const AgentConfig &config);

private:
    static QJsonObject normalizeSchemaTypes(const QJsonObject &schema);
    static QJsonObject injectStatusTextProperty(const QJsonObject &schema);
    static QJsonObject makeBridgeSchema(const QString &name,
                                        const QString &description,
                                        const QJsonObject &properties,
                                        const QStringList &required = {});

    static bool isPathInsideDir(const QString &candidatePath, const QString &baseDir);
    static bool hasNonAsciiOrMultiline(const QString &text);
    static QPoint resolveTargetPoint(const QJsonObject &args,
                                     const QRect &targetRect,
                                     QJsonObject *outCoordMeta = nullptr);

    QString saveCapturedImage(const QByteArray &bytes,
                              const QString &prefix,
                              const QString &ext) const;

    ToolExecutionResult executeMediaListImages(const QJsonObject &args);
    ToolExecutionResult executeMediaAttachImage(const QJsonObject &args);
    ToolExecutionResult executeMediaDeleteImage(const QJsonObject &args);

    ToolExecutionResult executeDesktopCapture(const QJsonObject &args);
    ToolExecutionResult executeDesktopClick(const QJsonObject &args);
    ToolExecutionResult executeDesktopMove(const QJsonObject &args);
    ToolExecutionResult executeDesktopType(const QJsonObject &args);
    ToolExecutionResult executeDesktopPaste(const QJsonObject &args);
    ToolExecutionResult executeDesktopKey(const QJsonObject &args);
    ToolExecutionResult executeDesktopScroll(const QJsonObject &args);
    ToolExecutionResult executeUiaInspectWindow(const QJsonObject &args);

    ToolExecutionResult executeBrowserLaunch(const QJsonObject &args);
    ToolExecutionResult executeBrowserNavigate(const QJsonObject &args, const AgentConfig &config);
    ToolExecutionResult executeBrowserClickSelector(const QJsonObject &args);
    ToolExecutionResult executeBrowserClickAt(const QJsonObject &args);
    ToolExecutionResult executeBrowserType(const QJsonObject &args);
    ToolExecutionResult executeBrowserScroll(const QJsonObject &args);
    ToolExecutionResult executeBrowserPressEnter();
    ToolExecutionResult executeBrowserScreenshot(const QJsonObject &args);
    ToolExecutionResult executeBrowserEvalJs(const QJsonObject &args);
    ToolExecutionResult executeBrowserClose();

    masiauto::AgentToolRouter m_router;
    masiauto::ScreenCapturer m_capturer;
    masiauto::InputController m_input;
    masiauto::BrowserAutomator m_browser;

    // Last captured coordinate spaces used to accurately denormalize [0..1000] coords
    QRect m_lastDesktopRect;
    QSize m_lastBrowserViewport = QSize(1280, 800);
};

} // namespace masichat
