#pragma once

#include <QObject>
#include <QStringList>
#include "agent/AgentOrchestrator.h"
#include "models/ChatMessageModel.h"

class ChatController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(ChatMessageModel* messageModel READ messageModel CONSTANT)
    Q_PROPERTY(bool isGenerating READ isGenerating NOTIFY isGeneratingChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(QStringList conversations READ conversations NOTIFY conversationsChanged)
    Q_PROPERTY(int activeConversationIndex READ activeConversationIndex NOTIFY activeConversationIndexChanged)

    // Agent / Gemini API settings (persisted in agent_config.json next to executable)
    Q_PROPERTY(QString apiKey READ apiKey NOTIFY settingsChanged)
    Q_PROPERTY(QString modelName READ modelName NOTIFY settingsChanged)
    Q_PROPERTY(int maxToolSteps READ maxToolSteps NOTIFY settingsChanged)
    Q_PROPERTY(bool showStatusText READ showStatusText NOTIFY settingsChanged)
    Q_PROPERTY(QString configFilePath READ configFilePath CONSTANT)
    Q_PROPERTY(QString historyFilePath READ historyFilePath CONSTANT)

public:
    explicit ChatController(QObject *parent = nullptr);

    ChatMessageModel *messageModel() const;
    bool isGenerating() const;
    QString statusText() const;
    QStringList conversations() const;
    int activeConversationIndex() const;

    QString apiKey() const;
    QString modelName() const;
    int maxToolSteps() const;
    bool showStatusText() const;
    QString configFilePath() const;
    QString historyFilePath() const;

    Q_INVOKABLE void sendMessage(const QString &text);
    Q_INVOKABLE void stopGeneration();
    Q_INVOKABLE void startNewChat();
    Q_INVOKABLE void selectConversation(int index);
    Q_INVOKABLE void saveAgentSettings(const QString &apiKey,
                                       const QString &modelName,
                                       int maxToolSteps,
                                       bool showStatusText);

signals:
    void isGeneratingChanged();
    void statusTextChanged();
    void conversationsChanged();
    void activeConversationIndexChanged();
    void settingsChanged();

private:
    void loadHistoryIntoModel();

    ChatMessageModel *m_messageModel;
    masichat::AgentOrchestrator m_orchestrator;
    bool m_isGenerating = false;
    QString m_statusText;
    QStringList m_conversations;
    int m_activeConversationIndex = 0;
};
