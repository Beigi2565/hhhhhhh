#include "AgentOrchestrator.h"
#include "AgentPromptBuilder.h"

#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>

namespace masichat {

AgentOrchestrator::AgentOrchestrator(QObject *parent)
    : QObject(parent)
{
    connect(&m_gemini, &GeminiClient::finished, this, &AgentOrchestrator::onGeminiFinished);
    m_waitTimer.setSingleShot(true);
}

void AgentOrchestrator::initialize()
{
    m_config.load();
    QDir().mkpath(AgentConfig::defaultCapturesDir());
    QDir().mkpath(AgentConfig::defaultOutgoingMediaDir());
    m_history.setFilePath(AgentConfig::defaultHistoryPath());
    m_history.load();
}

bool AgentOrchestrator::parseStructuredResponse(const QString &rawText,
                                                bool *outIsFinal,
                                                QString *outFinalMessage,
                                                GeminiFunctionCall *outActionCall)
{
    QString trimmed = rawText.trimmed();
    if (trimmed.isEmpty())
        return false;

    // Strip optional markdown code fences (```json ... ```)
    if (trimmed.startsWith(QStringLiteral("```"))) {
        const int firstNewline = trimmed.indexOf(QLatin1Char('\n'));
        if (firstNewline != -1)
            trimmed = trimmed.mid(firstNewline + 1);
        const int lastFence = trimmed.lastIndexOf(QStringLiteral("```"));
        if (lastFence != -1)
            trimmed = trimmed.left(lastFence);
        trimmed = trimmed.trimmed();
    }

    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(trimmed.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        // Fallback: try slicing outermost { ... }
        const int firstBrace = trimmed.indexOf(QLatin1Char('{'));
        const int lastBrace = trimmed.lastIndexOf(QLatin1Char('}'));
        if (firstBrace != -1 && lastBrace > firstBrace) {
            const QString sliced = trimmed.mid(firstBrace, lastBrace - firstBrace + 1);
            doc = QJsonDocument::fromJson(sliced.toUtf8(), &err);
        }
    }

    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return false;

    const QJsonObject obj = doc.object();
    const QString type = obj.value(QStringLiteral("type")).toString().trimmed().toLower();
    const QString actionName = obj.value(QStringLiteral("action")).toString().trimmed();

    if (type == QStringLiteral("action") || (!actionName.isEmpty() && type != QStringLiteral("final"))) {
        if (actionName.isEmpty())
            return false;
        if (outIsFinal)
            *outIsFinal = false;
        if (outActionCall) {
            outActionCall->id.clear();
            outActionCall->name = actionName;
            QJsonObject args = obj.value(QStringLiteral("args")).toObject();
            const QString topStatus = obj.value(QStringLiteral("status_text")).toString().trimmed();
            if (!topStatus.isEmpty() && !args.contains(QStringLiteral("status_text"))) {
                args.insert(QStringLiteral("status_text"), topStatus);
            }
            outActionCall->args = args;
        }
        return true;
    }

    if (type == QStringLiteral("final") || obj.contains(QStringLiteral("message"))) {
        if (outIsFinal)
            *outIsFinal = true;
        if (outFinalMessage) {
            QString msg = obj.value(QStringLiteral("message")).toString().trimmed();
            if (msg.isEmpty())
                msg = obj.value(QStringLiteral("text")).toString().trimmed();
            *outFinalMessage = msg;
        }
        return true;
    }

    return false;
}

void AgentOrchestrator::startTurn(const QString &userMessage)
{
    if (m_running)
        return;

    const QString trimmed = userMessage.trimmed();
    if (trimmed.isEmpty())
        return;

    m_cancelled = false;
    m_running = true;
    m_stepCount = 0;
    m_pendingCalls.clear();
    m_pendingCallIndex = 0;
    m_pendingResponseParts = QJsonArray();
    m_pendingReplyImages.clear();
    emit runningChanged(true);

    if (m_config.showStatusText)
        emit statusChanged(QStringLiteral("در حال تحلیل درخواست..."));

    QJsonObject textPart;
    textPart.insert(QStringLiteral("text"), trimmed);
    m_history.appendGeminiContent(QStringLiteral("user"), QJsonArray{ textPart });
    m_history.appendUiMessage(QStringLiteral("user"), trimmed, QDateTime::currentDateTime().toString(QStringLiteral("HH:mm")));
    m_history.save();

    sendNextGeminiRequest();
}

void AgentOrchestrator::cancel()
{
    if (!m_running)
        return;

    m_cancelled = true;
    m_waitTimer.stop();
    m_waitTimer.disconnect(this);
    m_gemini.abort();
    m_pendingCalls.clear();
    m_pendingResponseParts = QJsonArray();
    m_pendingReplyImages.clear();
    m_running = false;
    emit runningChanged(false);
    emit statusChanged(QString());
}

void AgentOrchestrator::resetSession()
{
    cancel();
    m_history.clear();
}

void AgentOrchestrator::sendNextGeminiRequest()
{
    if (m_cancelled)
        return;

    const QString systemInstruction =
        AgentPromptBuilder::buildSystemInstruction(m_config, m_history.toolTrace());

    const QJsonArray toolDecls = m_config.structuredTextActions
                                     ? QJsonArray()
                                     : m_toolBridge.geminiFunctionDeclarations();

    m_gemini.sendGenerateContent(
        m_config,
        systemInstruction,
        m_history.geminiContents(),
        toolDecls);
}

void AgentOrchestrator::onGeminiFinished(const GeminiResponse &response)
{
    if (m_cancelled)
        return;

    if (!response.ok) {
        stopWithError(response.errorMessage);
        return;
    }

    if (!response.rawModelParts.isEmpty()) {
        m_history.appendGeminiContent(QStringLiteral("model"), response.rawModelParts);
        m_history.save();
    }

    // Structured JSON text mode (no provider-native `tools` API)
    if (m_config.structuredTextActions && response.functionCalls.isEmpty()) {
        bool isFinal = false;
        QString finalMessage;
        GeminiFunctionCall parsedCall;

        if (parseStructuredResponse(response.text, &isFinal, &finalMessage, &parsedCall)) {
            if (!isFinal) {
                m_stepCount += 1;
                if (m_stepCount > m_config.maxToolSteps) {
                    stopWithError(QStringLiteral("Reached maximum action steps (%1).").arg(m_config.maxToolSteps));
                    return;
                }
                m_pendingCalls = QVector<GeminiFunctionCall>{ parsedCall };
                m_pendingCallIndex = 0;
                m_pendingResponseParts = QJsonArray();
                processPendingToolCalls();
                return;
            }

            const QString finalText = finalMessage.isEmpty() ? QStringLiteral("انجام شد.") : finalMessage;
            const QStringList replyImages = m_pendingReplyImages;
            m_pendingReplyImages.clear();

            m_history.appendUiMessage(QStringLiteral("agent"),
                                      finalText,
                                      QDateTime::currentDateTime().toString(QStringLiteral("HH:mm")),
                                      replyImages);
            m_history.save();

            m_running = false;
            emit runningChanged(false);
            emit statusChanged(QString());
            emit finalReplyReady(finalText, replyImages);
            return;
        }

        // If the model replied with plain text (not JSON), treat it gracefully as final reply
        const QString finalText = response.text.isEmpty() ? QStringLiteral("انجام شد.") : response.text;
        const QStringList replyImages = m_pendingReplyImages;
        m_pendingReplyImages.clear();

        m_history.appendUiMessage(QStringLiteral("agent"),
                                  finalText,
                                  QDateTime::currentDateTime().toString(QStringLiteral("HH:mm")),
                                  replyImages);
        m_history.save();

        m_running = false;
        emit runningChanged(false);
        emit statusChanged(QString());
        emit finalReplyReady(finalText, replyImages);
        return;
    }

    // Native function-calling fallback mode (when structuredTextActions == false)
    if (response.functionCalls.isEmpty()) {
        const QString finalText = response.text.isEmpty()
                                      ? QStringLiteral("انجام شد.")
                                      : response.text;
        const QStringList replyImages = m_pendingReplyImages;
        m_pendingReplyImages.clear();

        m_history.appendUiMessage(QStringLiteral("agent"),
                                  finalText,
                                  QDateTime::currentDateTime().toString(QStringLiteral("HH:mm")),
                                  replyImages);
        m_history.save();

        m_running = false;
        emit runningChanged(false);
        emit statusChanged(QString());
        emit finalReplyReady(finalText, replyImages);
        return;
    }

    m_stepCount += response.functionCalls.size();
    if (m_stepCount > m_config.maxToolSteps) {
        stopWithError(QStringLiteral("Reached maximum tool steps (%1).").arg(m_config.maxToolSteps));
        return;
    }

    m_pendingCalls = response.functionCalls;
    m_pendingCallIndex = 0;
    m_pendingResponseParts = QJsonArray();
    processPendingToolCalls();
}

void AgentOrchestrator::processPendingToolCalls()
{
    if (m_cancelled)
        return;

    if (m_pendingCallIndex >= m_pendingCalls.size()) {
        m_history.appendGeminiContent(QStringLiteral("user"), m_pendingResponseParts);
        m_history.save();
        m_pendingCalls.clear();
        m_pendingResponseParts = QJsonArray();

        if (m_config.showStatusText)
            emit statusChanged(QStringLiteral("در حال بررسی نتیجه..."));
        sendNextGeminiRequest();
        return;
    }

    const GeminiFunctionCall call = m_pendingCalls.at(m_pendingCallIndex);
    const QString statusText = MasiToolBridge::resolveStatusText(call.name, call.args, m_config.maxStatusLength);
    if (m_config.showStatusText)
        emit statusChanged(statusText);

    if (MasiToolBridge::isWaitTool(call.name)) {
        const int waitMs = MasiToolBridge::extractWaitDurationMs(call.args, m_config);
        m_waitTimer.disconnect(this);
        connect(&m_waitTimer, &QTimer::timeout, this, [this, call, statusText, waitMs]() {
            if (m_cancelled)
                return;
            ToolExecutionResult waitRes;
            waitRes.ok = true;
            waitRes.toolName = call.name;
            waitRes.statusText = statusText;
            QJsonObject resp;
            resp.insert(QStringLiteral("ok"), true);
            resp.insert(QStringLiteral("tool"), call.name);
            resp.insert(QStringLiteral("waitedMs"), waitMs);
            resp.insert(QStringLiteral("detail"), QStringLiteral("Waited %1 ms.").arg(waitMs));
            waitRes.responseJson = resp;
            finishPendingToolStep(call, waitRes);
        });
        m_waitTimer.start(waitMs);
        return;
    }

    const ToolExecutionResult result = m_toolBridge.executeTool(call.name, call.args, m_config);
    finishPendingToolStep(call, result);
}

void AgentOrchestrator::finishPendingToolStep(const GeminiFunctionCall &call,
                                              const ToolExecutionResult &result)
{
    if (m_cancelled)
        return;

    if (result.attachImageToReply && !result.attachedImagePath.isEmpty()) {
        if (!m_pendingReplyImages.contains(result.attachedImagePath))
            m_pendingReplyImages.append(result.attachedImagePath);
    }

    QJsonObject trace;
    trace.insert(QStringLiteral("tool"), call.name);
    trace.insert(QStringLiteral("statusText"), result.statusText);
    trace.insert(QStringLiteral("args"), call.args);
    trace.insert(QStringLiteral("ok"), result.ok);
    trace.insert(QStringLiteral("detail"), result.responseJson.value(QStringLiteral("detail")).toString());
    if (result.responseJson.contains(QStringLiteral("error")))
        trace.insert(QStringLiteral("error"), result.responseJson.value(QStringLiteral("error")).toString());
    if (!result.savedImagePath.isEmpty())
        trace.insert(QStringLiteral("imagePath"), result.savedImagePath);
    if (result.attachImageToReply && !result.attachedImagePath.isEmpty())
        trace.insert(QStringLiteral("attachedToReply"), result.attachedImagePath);
    m_history.appendToolTrace(trace);

    if (m_config.structuredTextActions) {
        // Plain JSON text result (works without native functionResponse API)
        const QString resultText = QStringLiteral("TOOL_RESULT: %1")
                                       .arg(QString::fromUtf8(QJsonDocument(result.responseJson).toJson(QJsonDocument::Compact)));
        QJsonObject textPart;
        textPart.insert(QStringLiteral("text"), resultText);
        m_pendingResponseParts.append(textPart);
    } else {
        QJsonObject fnRespObj;
        fnRespObj.insert(QStringLiteral("name"), call.name);
        if (!call.id.isEmpty())
            fnRespObj.insert(QStringLiteral("id"), call.id);
        fnRespObj.insert(QStringLiteral("response"), QJsonObject{
            { QStringLiteral("result"), result.responseJson }
        });
        QJsonObject fnPart;
        fnPart.insert(QStringLiteral("functionResponse"), fnRespObj);
        m_pendingResponseParts.append(fnPart);
    }

    // Attach screenshot inlineData right after the tool result so the model visually inspects it
    if (result.hasInlineImage && !result.imageBytes.isEmpty()) {
        QJsonObject inlineData;
        inlineData.insert(QStringLiteral("mimeType"), result.imageMimeType);
        inlineData.insert(QStringLiteral("data"), QString::fromLatin1(result.imageBytes.toBase64()));
        QJsonObject imgPart;
        imgPart.insert(QStringLiteral("inlineData"), inlineData);
        m_pendingResponseParts.append(imgPart);
    }

    m_pendingCallIndex++;
    processPendingToolCalls();
}

void AgentOrchestrator::stopWithError(const QString &message)
{
    m_running = false;
    m_pendingCalls.clear();
    m_pendingResponseParts = QJsonArray();
    m_pendingReplyImages.clear();
    emit runningChanged(false);
    emit statusChanged(QString());
    emit errorOccurred(message);
}

} // namespace masichat
