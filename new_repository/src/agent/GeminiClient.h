#pragma once

#include "AgentConfig.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVector>

namespace masichat {

struct GeminiFunctionCall {
    QString id;
    QString name;
    QJsonObject args;
};

struct GeminiResponse {
    bool ok = false;
    QString errorMessage;
    QString text;
    QVector<GeminiFunctionCall> functionCalls;
    QJsonArray rawModelParts;
    QString finishReason;
};

class GeminiClient : public QObject {
    Q_OBJECT

public:
    explicit GeminiClient(QObject *parent = nullptr);
    ~GeminiClient() override;

    void sendGenerateContent(const AgentConfig &config,
                             const QString &systemInstruction,
                             const QJsonArray &contents,
                             const QJsonArray &functionDeclarations);

    void abort();
    bool isBusy() const { return m_activeReply != nullptr; }

signals:
    void finished(const masichat::GeminiResponse &response);

private:
    static GeminiResponse parseResponseJson(const QByteArray &body, int httpStatus);

    QNetworkAccessManager m_nam;
    QNetworkReply *m_activeReply = nullptr;
    QTimer m_timeoutTimer;
};

} // namespace masichat
