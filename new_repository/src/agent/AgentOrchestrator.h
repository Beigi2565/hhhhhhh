#pragma once

#include "AgentConfig.h"
#include "GeminiClient.h"
#include "MasiToolBridge.h"
#include "SessionHistoryStore.h"

#include <QJsonArray>
#include <QObject>
#include <QTimer>
#include <QVector>

namespace masichat {

class AgentOrchestrator : public QObject {
    Q_OBJECT

public:
    explicit AgentOrchestrator(QObject *parent = nullptr);

    AgentConfig &config() { return m_config; }
    const AgentConfig &config() const { return m_config; }

    SessionHistoryStore &history() { return m_history; }
    const SessionHistoryStore &history() const { return m_history; }

    bool isRunning() const { return m_running; }

    void initialize();
    void startTurn(const QString &userMessage);
    void cancel();
    void resetSession();

signals:
    void runningChanged(bool running);
    void statusChanged(const QString &statusText);
    void finalReplyReady(const QString &replyText, const QStringList &imagePaths);
    void errorOccurred(const QString &errorText);

private:
    static bool parseStructuredResponse(const QString &rawText,
                                        bool *outIsFinal,
                                        QString *outFinalMessage,
                                        GeminiFunctionCall *outActionCall);
    void sendNextGeminiRequest();
    void onGeminiFinished(const GeminiResponse &response);
    void processPendingToolCalls();
    void finishPendingToolStep(const GeminiFunctionCall &call,
                               const ToolExecutionResult &result);
    void stopWithError(const QString &message);

    AgentConfig m_config;
    SessionHistoryStore m_history;
    GeminiClient m_gemini;
    MasiToolBridge m_toolBridge;

    bool m_running = false;
    bool m_cancelled = false;
    int m_stepCount = 0;

    QVector<GeminiFunctionCall> m_pendingCalls;
    int m_pendingCallIndex = 0;
    QJsonArray m_pendingResponseParts;
    QStringList m_pendingReplyImages;
    QTimer m_waitTimer;
};

} // namespace masichat
