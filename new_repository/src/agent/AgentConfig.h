#pragma once

#include <QJsonObject>
#include <QString>

namespace masichat {

struct AgentConfig {
    QString apiKey;
    QString model = QStringLiteral("gemini-3.5-flash-lite");
    QString apiBaseUrl = QStringLiteral("https://generativelanguage.googleapis.com/v1beta");
    int maxToolSteps = 20;
    int defaultWaitMs = 2500;
    int maxWaitMs = 30000;
    int requestTimeoutMs = 60000;
    double temperature = 0.2;
    bool showStatusText = true;
    int maxStatusLength = 90;

    // When true, do NOT send provider-native `tools` declarations; instruct the model
    // to output standard structured JSON action objects in text (parsed locally).
    bool structuredTextActions = true;

    // Removable prompt-builder flags (easy to disable later when moving to agent server)
    bool includeToolCatalog = true;
    bool includeImagePolicy = true;
    bool includeActionHistory = true;
    int maxPromptHistoryItems = 15;

    static QString defaultConfigPath();
    static QString defaultHistoryPath();
    static QString defaultMediaDir();
    static QString defaultCapturesDir();
    static QString defaultOutgoingMediaDir();

    QJsonObject toJson() const;
    static AgentConfig fromJson(const QJsonObject &obj);

    bool load(const QString &filePath = defaultConfigPath(), QString *outError = nullptr);
    bool save(const QString &filePath = defaultConfigPath(), QString *outError = nullptr) const;
};

} // namespace masichat
