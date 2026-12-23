#pragma once

#include <QAbstractListModel>
#include <QDateTime>
#include <QString>
#include <QVector>

struct ChatMessage {
    QString id;
    QString sender; // "user" or "agent"
    QString text;
    QString timestamp;
    bool isStreaming = false;
    QStringList imagePaths;
};

class ChatMessageModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        SenderRole,
        TextRole,
        TimestampRole,
        IsStreamingRole,
        ImagePathsRole
    };

    explicit ChatMessageModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void addMessage(const QString &sender,
                    const QString &text,
                    bool isStreaming = false,
                    const QStringList &imagePaths = {});
    void appendToLastMessage(const QString &chunk);
    void finishLastMessage();
    void clear();

signals:
    void countChanged();

private:
    QVector<ChatMessage> m_messages;
};
