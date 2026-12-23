#include "GeminiClient.h"

#include <QJsonDocument>
#include <QNetworkRequest>
#include <QUrl>

namespace masichat {

GeminiClient::GeminiClient(QObject *parent)
    : QObject(parent)
{
    m_timeoutTimer.setSingleShot(true);
    connect(&m_timeoutTimer, &QTimer::timeout, this, [this]() {
        if (m_activeReply) {
            QNetworkReply *reply = m_activeReply;
            m_activeReply = nullptr;
            reply->abort();
            reply->deleteLater();

            GeminiResponse resp;
            resp.ok = false;
            resp.errorMessage = QStringLiteral("Gemini API request timed out.");
            emit finished(resp);
        }
    });
}

GeminiClient::~GeminiClient()
{
    abort();
}

void GeminiClient::abort()
{
    m_timeoutTimer.stop();
    if (m_activeReply) {
        QNetworkReply *reply = m_activeReply;
        m_activeReply = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void GeminiClient::sendGenerateContent(const AgentConfig &config,
                                       const QString &systemInstruction,
                                       const QJsonArray &contents,
                                       const QJsonArray &functionDeclarations)
{
    abort();

    if (config.apiKey.trimmed().isEmpty()) {
        GeminiResponse resp;
        resp.ok = false;
        resp.errorMessage = QStringLiteral("Missing Gemini API key. Set it in Settings or agent_config.json.");
        emit finished(resp);
        return;
    }

    QString baseUrl = config.apiBaseUrl.trimmed();
    while (baseUrl.endsWith(QLatin1Char('/')))
        baseUrl.chop(1);

    const QUrl url(QStringLiteral("%1/models/%2:generateContent").arg(baseUrl, config.model.trimmed()));
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("x-goog-api-key", config.apiKey.trimmed().toUtf8());

    QJsonObject payload;
    payload.insert(QStringLiteral("contents"), contents);

    if (!systemInstruction.trimmed().isEmpty()) {
        QJsonObject sysPart;
        sysPart.insert(QStringLiteral("text"), systemInstruction);
        QJsonObject sysInst;
        sysInst.insert(QStringLiteral("parts"), QJsonArray{ sysPart });
        payload.insert(QStringLiteral("systemInstruction"), sysInst);
    }

    if (!config.structuredTextActions && !functionDeclarations.isEmpty()) {
        QJsonObject toolObj;
        toolObj.insert(QStringLiteral("functionDeclarations"), functionDeclarations);
        payload.insert(QStringLiteral("tools"), QJsonArray{ toolObj });
    }

    QJsonObject genConfig;
    genConfig.insert(QStringLiteral("temperature"), config.temperature);
    if (config.structuredTextActions) {
        genConfig.insert(QStringLiteral("responseMimeType"), QStringLiteral("application/json"));
    }
    payload.insert(QStringLiteral("generationConfig"), genConfig);

    const QByteArray jsonBody = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    m_activeReply = m_nam.post(request, jsonBody);
    m_timeoutTimer.start(config.requestTimeoutMs);

    connect(m_activeReply, &QNetworkReply::finished, this, [this]() {
        m_timeoutTimer.stop();
        QNetworkReply *reply = m_activeReply;
        if (!reply)
            return;
        m_activeReply = nullptr;

        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        const QNetworkReply::NetworkError netErr = reply->error();
        const QString netErrStr = reply->errorString();
        reply->deleteLater();

        if (netErr != QNetworkReply::NoError && body.isEmpty()) {
            GeminiResponse resp;
            resp.ok = false;
            resp.errorMessage = QStringLiteral("Network error (%1): %2").arg(httpStatus).arg(netErrStr);
            emit finished(resp);
            return;
        }

        GeminiResponse resp = parseResponseJson(body, httpStatus);
        if (!resp.ok && resp.errorMessage.isEmpty() && netErr != QNetworkReply::NoError) {
            resp.errorMessage = QStringLiteral("HTTP %1: %2").arg(httpStatus).arg(netErrStr);
        }
        emit finished(resp);
    });
}

GeminiResponse GeminiClient::parseResponseJson(const QByteArray &body, int httpStatus)
{
    GeminiResponse resp;

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        resp.ok = false;
        resp.errorMessage = QStringLiteral("Invalid JSON from Gemini API (HTTP %1): %2")
                                .arg(httpStatus)
                                .arg(QString::fromUtf8(body.left(400)));
        return resp;
    }

    const QJsonObject root = doc.object();
    if (root.contains(QStringLiteral("error"))) {
        const QJsonObject errObj = root.value(QStringLiteral("error")).toObject();
        resp.ok = false;
        resp.errorMessage = QStringLiteral("Gemini API error (%1): %2")
                                .arg(errObj.value(QStringLiteral("code")).toInt(httpStatus))
                                .arg(errObj.value(QStringLiteral("message")).toString());
        return resp;
    }

    const QJsonArray candidates = root.value(QStringLiteral("candidates")).toArray();
    if (candidates.isEmpty()) {
        resp.ok = false;
        const QJsonObject feedback = root.value(QStringLiteral("promptFeedback")).toObject();
        const QString blockReason = feedback.value(QStringLiteral("blockReason")).toString();
        resp.errorMessage = blockReason.isEmpty()
                                ? QStringLiteral("Gemini returned no candidates.")
                                : QStringLiteral("Gemini blocked prompt: %1").arg(blockReason);
        return resp;
    }

    const QJsonObject firstCandidate = candidates.at(0).toObject();
    resp.finishReason = firstCandidate.value(QStringLiteral("finishReason")).toString();
    const QJsonObject content = firstCandidate.value(QStringLiteral("content")).toObject();
    const QJsonArray parts = content.value(QStringLiteral("parts")).toArray();
    resp.rawModelParts = parts;

    QStringList textChunks;
    for (const QJsonValue &val : parts) {
        if (!val.isObject())
            continue;
        const QJsonObject part = val.toObject();
        if (part.contains(QStringLiteral("text")) && part.value(QStringLiteral("text")).isString()) {
            const QString t = part.value(QStringLiteral("text")).toString();
            if (!t.isEmpty())
                textChunks.append(t);
        }
        if (part.contains(QStringLiteral("functionCall")) && part.value(QStringLiteral("functionCall")).isObject()) {
            const QJsonObject fc = part.value(QStringLiteral("functionCall")).toObject();
            GeminiFunctionCall call;
            call.id = fc.value(QStringLiteral("id")).toString();
            call.name = fc.value(QStringLiteral("name")).toString();
            call.args = fc.value(QStringLiteral("args")).toObject();
            if (!call.name.isEmpty())
                resp.functionCalls.append(call);
        }
    }

    resp.text = textChunks.join(QStringLiteral("\n")).trimmed();
    resp.ok = true;
    return resp;
}

} // namespace masichat
