#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace masichat {

// Persists a single test conversation's Gemini API contents + user-facing transcript
// and tool trace log to a JSON file right next to the executable for easy debugging.
class SessionHistoryStore {
public:
    explicit SessionHistoryStore(const QString &filePath = QString());

    void setFilePath(const QString &filePath);
    QString filePath() const { return m_filePath; }

    // Full Gemini-format conversation history (contents array: role + parts)
    const QJsonArray &geminiContents() const { return m_geminiContents; }

    // Clean UI-level messages [{ sender, text, timestamp }]
    const QJsonArray &uiMessages() const { return m_uiMessages; }

    // Debug trace log of executed tool calls [{ timestamp, tool, statusText, args, ok, detail, error, imagePath }]
    const QJsonArray &toolTrace() const { return m_toolTrace; }

    void appendGeminiContent(const QString &role, const QJsonArray &parts);
    void appendUiMessage(const QString &sender,
                         const QString &text,
                         const QString &timestamp,
                         const QStringList &imagePaths = {});
    void appendToolTrace(const QJsonObject &entry);

    bool load(QString *outError = nullptr);
    bool save(QString *outError = nullptr) const;
    bool clear(QString *outError = nullptr);

private:
    QString m_filePath;
    QJsonArray m_geminiContents;
    QJsonArray m_uiMessages;
    QJsonArray m_toolTrace;
};

} // namespace masichat
