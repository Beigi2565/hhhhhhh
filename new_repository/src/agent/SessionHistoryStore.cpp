#include "SessionHistoryStore.h"
#include "AgentConfig.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>

namespace masichat {

SessionHistoryStore::SessionHistoryStore(const QString &filePath)
    : m_filePath(filePath.isEmpty() ? AgentConfig::defaultHistoryPath() : filePath)
{
}

void SessionHistoryStore::setFilePath(const QString &filePath)
{
    if (!filePath.isEmpty())
        m_filePath = filePath;
}

void SessionHistoryStore::appendGeminiContent(const QString &role, const QJsonArray &parts)
{
    if (parts.isEmpty())
        return;

    QJsonObject content;
    content.insert(QStringLiteral("role"), role);
    content.insert(QStringLiteral("parts"), parts);
    m_geminiContents.append(content);
}

void SessionHistoryStore::appendUiMessage(const QString &sender,
                                          const QString &text,
                                          const QString &timestamp,
                                          const QStringList &imagePaths)
{
    QJsonObject msg;
    msg.insert(QStringLiteral("sender"), sender);
    msg.insert(QStringLiteral("text"), text);
    msg.insert(QStringLiteral("timestamp"), timestamp);
    if (!imagePaths.isEmpty()) {
        QJsonArray arr;
        for (const QString &p : imagePaths)
            arr.append(p);
        msg.insert(QStringLiteral("imagePaths"), arr);
    }
    m_uiMessages.append(msg);
}

void SessionHistoryStore::appendToolTrace(const QJsonObject &entry)
{
    QJsonObject withTime = entry;
    if (!withTime.contains(QStringLiteral("timestamp"))) {
        withTime.insert(QStringLiteral("timestamp"),
                        QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    }
    m_toolTrace.append(withTime);
}

bool SessionHistoryStore::load(QString *outError)
{
    QFile file(m_filePath);
    if (!file.exists()) {
        m_geminiContents = QJsonArray();
        m_uiMessages = QJsonArray();
        m_toolTrace = QJsonArray();
        return true;
    }

    if (!file.open(QIODevice::ReadOnly)) {
        if (outError)
            *outError = QStringLiteral("Failed to open history file: %1").arg(file.errorString());
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    file.close();

    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (outError)
            *outError = QStringLiteral("Invalid JSON in history file: %1").arg(parseError.errorString());
        return false;
    }

    const QJsonObject root = doc.object();
    m_geminiContents = root.value(QStringLiteral("geminiContents")).toArray();
    m_uiMessages = root.value(QStringLiteral("uiMessages")).toArray();
    m_toolTrace = root.value(QStringLiteral("toolTrace")).toArray();
    return true;
}

bool SessionHistoryStore::save(QString *outError) const
{
    QDir().mkpath(QFileInfo(m_filePath).absolutePath());
    QFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (outError)
            *outError = QStringLiteral("Failed to write history file: %1").arg(file.errorString());
        return false;
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("updatedAtUtc"), QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));
    root.insert(QStringLiteral("uiMessages"), m_uiMessages);
    root.insert(QStringLiteral("toolTrace"), m_toolTrace);
    root.insert(QStringLiteral("geminiContents"), m_geminiContents);

    const QJsonDocument doc(root);
    file.write(doc.toJson(QJsonDocument::Indented));
    file.close();
    return true;
}

bool SessionHistoryStore::clear(QString *outError)
{
    m_geminiContents = QJsonArray();
    m_uiMessages = QJsonArray();
    m_toolTrace = QJsonArray();
    return save(outError);
}

} // namespace masichat
