#include "ChatController.h"

#include <QJsonArray>
#include <QJsonObject>

ChatController::ChatController(QObject *parent)
    : QObject(parent)
    , m_messageModel(new ChatMessageModel(this))
{
    m_conversations << QStringLiteral("Current Session");

    m_orchestrator.initialize();

    connect(&m_orchestrator, &masichat::AgentOrchestrator::runningChanged, this, [this](bool running) {
        if (m_isGenerating != running) {
            m_isGenerating = running;
            emit isGeneratingChanged();
        }
    });

    connect(&m_orchestrator, &masichat::AgentOrchestrator::statusChanged, this, [this](const QString &status) {
        if (m_statusText != status) {
            m_statusText = status;
            emit statusTextChanged();
        }
    });

    connect(&m_orchestrator, &masichat::AgentOrchestrator::finalReplyReady,
            this, [this](const QString &reply, const QStringList &imagePaths) {
        m_messageModel->addMessage(QStringLiteral("agent"), reply, false, imagePaths);
    });

    connect(&m_orchestrator, &masichat::AgentOrchestrator::errorOccurred, this, [this](const QString &errorText) {
        m_messageModel->addMessage(
            QStringLiteral("agent"),
            QStringLiteral("**خطا:** %1").arg(errorText));
    });

    loadHistoryIntoModel();
}

ChatMessageModel *ChatController::messageModel() const
{
    return m_messageModel;
}

bool ChatController::isGenerating() const
{
    return m_isGenerating;
}

QString ChatController::statusText() const
{
    return m_statusText;
}

QStringList ChatController::conversations() const
{
    return m_conversations;
}

int ChatController::activeConversationIndex() const
{
    return m_activeConversationIndex;
}

QString ChatController::apiKey() const
{
    return m_orchestrator.config().apiKey;
}

QString ChatController::modelName() const
{
    return m_orchestrator.config().model;
}

int ChatController::maxToolSteps() const
{
    return m_orchestrator.config().maxToolSteps;
}

bool ChatController::showStatusText() const
{
    return m_orchestrator.config().showStatusText;
}

QString ChatController::configFilePath() const
{
    return masichat::AgentConfig::defaultConfigPath();
}

QString ChatController::historyFilePath() const
{
    return masichat::AgentConfig::defaultHistoryPath();
}

void ChatController::sendMessage(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty() || m_isGenerating)
        return;

    m_messageModel->addMessage(QStringLiteral("user"), trimmed);
    m_orchestrator.startTurn(trimmed);
}

void ChatController::stopGeneration()
{
    m_orchestrator.cancel();
}

void ChatController::startNewChat()
{
    m_orchestrator.resetSession();
    m_messageModel->clear();
    m_messageModel->addMessage(
        QStringLiteral("agent"),
        QStringLiteral("سلام! من **Masi** هستم. این نشست تکی آماده است؛ کافیست دستورتان را بنویسید (سابقه در `agent_history.json` کنار فایل اجرایی ذخیره می‌شود)."));
}

void ChatController::selectConversation(int index)
{
    if (index < 0 || index >= m_conversations.size() || index == m_activeConversationIndex)
        return;

    m_activeConversationIndex = index;
    emit activeConversationIndexChanged();
}

void ChatController::saveAgentSettings(const QString &apiKey,
                                       const QString &modelName,
                                       int maxToolSteps,
                                       bool showStatusText)
{
    auto &cfg = m_orchestrator.config();
    cfg.apiKey = apiKey.trimmed();
    const QString trimmedModel = modelName.trimmed();
    if (!trimmedModel.isEmpty())
        cfg.model = trimmedModel;
    cfg.maxToolSteps = qBound(1, maxToolSteps, 100);
    cfg.showStatusText = showStatusText;
    cfg.save();
    emit settingsChanged();
}

void ChatController::loadHistoryIntoModel()
{
    m_messageModel->clear();
    const QJsonArray &uiMsgs = m_orchestrator.history().uiMessages();
    if (uiMsgs.isEmpty()) {
        m_messageModel->addMessage(
            QStringLiteral("agent"),
            QStringLiteral("سلام! من **Masi** هستم. کلید API جمینای را در **Settings** (یا فایل `agent_config.json` کنار فایل اجرایی) وارد کنید تا تست ابزارهای دسکتاپ و مرورگر را شروع کنیم."));
        return;
    }

    for (const QJsonValue &val : uiMsgs) {
        if (!val.isObject())
            continue;
        const QJsonObject obj = val.toObject();
        QStringList imagePaths;
        const QJsonArray imgArr = obj.value(QStringLiteral("imagePaths")).toArray();
        for (const QJsonValue &imgVal : imgArr) {
            const QString p = imgVal.toString().trimmed();
            if (!p.isEmpty())
                imagePaths.append(p);
        }
        m_messageModel->addMessage(
            obj.value(QStringLiteral("sender")).toString(QStringLiteral("agent")),
            obj.value(QStringLiteral("text")).toString(),
            false,
            imagePaths);
    }
}
