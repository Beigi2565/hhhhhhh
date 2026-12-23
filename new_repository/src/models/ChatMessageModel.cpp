#include "ChatMessageModel.h"
#include <QUuid>

ChatMessageModel::ChatMessageModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int ChatMessageModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return m_messages.size();
}

QVariant ChatMessageModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_messages.size())
        return {};

    const ChatMessage &msg = m_messages.at(index.row());
    switch (role) {
    case IdRole:
        return msg.id;
    case SenderRole:
        return msg.sender;
    case TextRole:
        return msg.text;
    case TimestampRole:
        return msg.timestamp;
    case IsStreamingRole:
        return msg.isStreaming;
    case ImagePathsRole:
        return msg.imagePaths;
    default:
        return {};
    }
}

QHash<int, QByteArray> ChatMessageModel::roleNames() const
{
    return {
        { IdRole, "msgId" },
        { SenderRole, "sender" },
        { TextRole, "text" },
        { TimestampRole, "timestamp" },
        { IsStreamingRole, "isStreaming" },
        { ImagePathsRole, "imagePaths" }
    };
}

void ChatMessageModel::addMessage(const QString &sender,
                                  const QString &text,
                                  bool isStreaming,
                                  const QStringList &imagePaths)
{
    const int row = m_messages.size();
    beginInsertRows(QModelIndex(), row, row);

    ChatMessage msg;
    msg.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    msg.sender = sender;
    msg.text = text;
    msg.timestamp = QDateTime::currentDateTime().toString("HH:mm");
    msg.isStreaming = isStreaming;
    msg.imagePaths = imagePaths;

    m_messages.append(msg);
    endInsertRows();
    emit countChanged();
}

void ChatMessageModel::appendToLastMessage(const QString &chunk)
{
    if (m_messages.isEmpty())
        return;

    const int lastRow = m_messages.size() - 1;
    m_messages[lastRow].text += chunk;
    const QModelIndex idx = index(lastRow);
    emit dataChanged(idx, idx, { TextRole });
}

void ChatMessageModel::finishLastMessage()
{
    if (m_messages.isEmpty())
        return;

    const int lastRow = m_messages.size() - 1;
    m_messages[lastRow].isStreaming = false;
    const QModelIndex idx = index(lastRow);
    emit dataChanged(idx, idx, { IsStreamingRole });
}

void ChatMessageModel::clear()
{
    if (m_messages.isEmpty())
        return;

    beginResetModel();
    m_messages.clear();
    endResetModel();
    emit countChanged();
}
