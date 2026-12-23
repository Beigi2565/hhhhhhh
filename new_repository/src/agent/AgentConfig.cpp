#include "AgentConfig.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QtGlobal>

namespace masichat {

QString AgentConfig::defaultConfigPath()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("agent_config.json"));
}

QString AgentConfig::defaultHistoryPath()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("agent_history.json"));
}

QString AgentConfig::defaultMediaDir()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("media"));
}

QString AgentConfig::defaultCapturesDir()
{
    return QDir(defaultMediaDir()).filePath(QStringLiteral("captures"));
}

QString AgentConfig::defaultOutgoingMediaDir()
{
    return QDir(defaultMediaDir()).filePath(QStringLiteral("outgoing"));
}

QJsonObject AgentConfig::toJson() const
{
    QJsonObject obj;
    obj.insert(QStringLiteral("apiKey"), apiKey);
    obj.insert(QStringLiteral("model"), model);
    obj.insert(QStringLiteral("apiBaseUrl"), apiBaseUrl);
    obj.insert(QStringLiteral("maxToolSteps"), maxToolSteps);
    obj.insert(QStringLiteral("defaultWaitMs"), defaultWaitMs);
    obj.insert(QStringLiteral("maxWaitMs"), maxWaitMs);
    obj.insert(QStringLiteral("requestTimeoutMs"), requestTimeoutMs);
    obj.insert(QStringLiteral("temperature"), temperature);
    obj.insert(QStringLiteral("showStatusText"), showStatusText);
    obj.insert(QStringLiteral("maxStatusLength"), maxStatusLength);
    obj.insert(QStringLiteral("structuredTextActions"), structuredTextActions);
    obj.insert(QStringLiteral("includeToolCatalog"), includeToolCatalog);
    obj.insert(QStringLiteral("includeImagePolicy"), includeImagePolicy);
    obj.insert(QStringLiteral("includeActionHistory"), includeActionHistory);
    obj.insert(QStringLiteral("maxPromptHistoryItems"), maxPromptHistoryItems);
    return obj;
}

AgentConfig AgentConfig::fromJson(const QJsonObject &obj)
{
    AgentConfig cfg;
    if (obj.contains(QStringLiteral("apiKey")))
        cfg.apiKey = obj.value(QStringLiteral("apiKey")).toString().trimmed();
    if (obj.contains(QStringLiteral("model"))) {
        const QString m = obj.value(QStringLiteral("model")).toString().trimmed();
        if (!m.isEmpty())
            cfg.model = m;
    }
    if (obj.contains(QStringLiteral("apiBaseUrl"))) {
        const QString u = obj.value(QStringLiteral("apiBaseUrl")).toString().trimmed();
        if (!u.isEmpty())
            cfg.apiBaseUrl = u;
    }
    if (obj.contains(QStringLiteral("maxToolSteps")))
        cfg.maxToolSteps = qBound(1, obj.value(QStringLiteral("maxToolSteps")).toInt(cfg.maxToolSteps), 100);
    if (obj.contains(QStringLiteral("defaultWaitMs")))
        cfg.defaultWaitMs = qBound(100, obj.value(QStringLiteral("defaultWaitMs")).toInt(cfg.defaultWaitMs), 30000);
    if (obj.contains(QStringLiteral("maxWaitMs")))
        cfg.maxWaitMs = qBound(1000, obj.value(QStringLiteral("maxWaitMs")).toInt(cfg.maxWaitMs), 60000);
    if (obj.contains(QStringLiteral("requestTimeoutMs")))
        cfg.requestTimeoutMs = qBound(5000, obj.value(QStringLiteral("requestTimeoutMs")).toInt(cfg.requestTimeoutMs), 180000);
    if (obj.contains(QStringLiteral("temperature")))
        cfg.temperature = qBound(0.0, obj.value(QStringLiteral("temperature")).toDouble(cfg.temperature), 2.0);
    if (obj.contains(QStringLiteral("showStatusText")))
        cfg.showStatusText = obj.value(QStringLiteral("showStatusText")).toBool(cfg.showStatusText);
    if (obj.contains(QStringLiteral("maxStatusLength")))
        cfg.maxStatusLength = qBound(20, obj.value(QStringLiteral("maxStatusLength")).toInt(cfg.maxStatusLength), 240);
    if (obj.contains(QStringLiteral("structuredTextActions")))
        cfg.structuredTextActions = obj.value(QStringLiteral("structuredTextActions")).toBool(cfg.structuredTextActions);
    if (obj.contains(QStringLiteral("includeToolCatalog")))
        cfg.includeToolCatalog = obj.value(QStringLiteral("includeToolCatalog")).toBool(cfg.includeToolCatalog);
    if (obj.contains(QStringLiteral("includeImagePolicy")))
        cfg.includeImagePolicy = obj.value(QStringLiteral("includeImagePolicy")).toBool(cfg.includeImagePolicy);
    if (obj.contains(QStringLiteral("includeActionHistory")))
        cfg.includeActionHistory = obj.value(QStringLiteral("includeActionHistory")).toBool(cfg.includeActionHistory);
    if (obj.contains(QStringLiteral("maxPromptHistoryItems")))
        cfg.maxPromptHistoryItems = qBound(0, obj.value(QStringLiteral("maxPromptHistoryItems")).toInt(cfg.maxPromptHistoryItems), 50);
    return cfg;
}

bool AgentConfig::load(const QString &filePath, QString *outError)
{
    QFile file(filePath);
    if (!file.exists()) {
        const QString envKey = qEnvironmentVariable("GEMINI_API_KEY").trimmed();
        if (!envKey.isEmpty())
            apiKey = envKey;
        return save(filePath, outError);
    }

    if (!file.open(QIODevice::ReadOnly)) {
        if (outError)
            *outError = QStringLiteral("Failed to open config file: %1").arg(file.errorString());
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    file.close();

    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (outError)
            *outError = QStringLiteral("Invalid JSON in config file: %1").arg(parseError.errorString());
        return false;
    }

    *this = fromJson(doc.object());
    if (apiKey.isEmpty()) {
        const QString envKey = qEnvironmentVariable("GEMINI_API_KEY").trimmed();
        if (!envKey.isEmpty())
            apiKey = envKey;
    }
    return true;
}

bool AgentConfig::save(const QString &filePath, QString *outError) const
{
    QDir().mkpath(QFileInfo(filePath).absolutePath());
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (outError)
            *outError = QStringLiteral("Failed to write config file: %1").arg(file.errorString());
        return false;
    }

    const QJsonDocument doc(toJson());
    file.write(doc.toJson(QJsonDocument::Indented));
    file.close();
    return true;
}

} // namespace masichat
