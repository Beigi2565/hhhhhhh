#include "masiauto/core/automation_engine.hpp"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QProcess>
#include <QTextStream>

namespace masiauto {

AutomationEngine::AutomationEngine(QObject* parent)
    : QObject(parent)
{
    connect(&m_player, &ActionPlayer::stepLog, this, &AutomationEngine::logMessage);
}

TaskResult AutomationEngine::createFolder(const QString& path)
{
    TaskResult res;
    res.usedMode = QStringLiteral("NativeOS::FileSystem");
    QDir dir;
    if (dir.mkpath(path)) {
        res.success = true;
        res.detail = QStringLiteral("Folder ready: %1").arg(path);
    } else {
        res.success = false;
        res.detail = QStringLiteral("Failed to create folder: %1").arg(path);
    }
    return res;
}

TaskResult AutomationEngine::writeTextFile(const QString& filePath, const QString& content, bool append)
{
    TaskResult res;
    res.usedMode = QStringLiteral("NativeOS::FileSystem");
    const QFileInfo fi(filePath);
    QDir().mkpath(fi.absolutePath());

    QFile file(filePath);
    const QIODevice::OpenMode mode = QIODevice::WriteOnly | QIODevice::Text |
                                     (append ? QIODevice::Append : QIODevice::Truncate);
    if (!file.open(mode)) {
        res.success = false;
        res.detail = QStringLiteral("Cannot open file '%1': %2").arg(filePath, file.errorString());
        return res;
    }

    QTextStream out(&file);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    out.setCodec("UTF-8");
#endif
    out << content;
    file.close();

    res.success = true;
    res.detail = QStringLiteral("Wrote %1 chars to %2").arg(content.size()).arg(filePath);
    return res;
}

TaskResult AutomationEngine::replaceTextInFile(const QString& filePath,
                                               const QString& findText,
                                               const QString& replaceWith)
{
    TaskResult res;
    res.usedMode = QStringLiteral("NativeOS::FileSystem");
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        res.success = false;
        res.detail = QStringLiteral("Cannot read file '%1': %2").arg(filePath, file.errorString());
        return res;
    }

    QTextStream in(&file);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    in.setCodec("UTF-8");
#endif
    QString text = in.readAll();
    file.close();

    if (!text.contains(findText)) {
        res.success = false;
        res.detail = QStringLiteral("Text '%1' not found in %2").arg(findText, filePath);
        return res;
    }

    text.replace(findText, replaceWith);
    return writeTextFile(filePath, text, false);
}

TaskResult AutomationEngine::readTextFile(const QString& filePath, qint64 maxBytes)
{
    TaskResult res;
    res.usedMode = QStringLiteral("NativeOS::FileSystem");
    QFile file(filePath);
    if (!file.exists()) {
        res.success = false;
        res.detail = QStringLiteral("File does not exist: %1").arg(filePath);
        return res;
    }
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        res.success = false;
        res.detail = QStringLiteral("Cannot open file '%1': %2").arg(filePath, file.errorString());
        return res;
    }

    const qint64 totalSize = file.size();
    const qint64 limit = (maxBytes > 0) ? maxBytes : totalSize;
    const QByteArray raw = file.read(limit);
    const bool truncated = (maxBytes > 0) && !file.atEnd();
    file.close();

    const QString content = QString::fromUtf8(raw);
    res.success = true;
    res.detail = QStringLiteral("Read %1 bytes from %2%3")
                     .arg(raw.size())
                     .arg(filePath)
                     .arg(truncated ? QStringLiteral(" (truncated)") : QString());
    res.data.insert(QStringLiteral("path"), QFileInfo(filePath).absoluteFilePath());
    res.data.insert(QStringLiteral("sizeBytes"), totalSize);
    res.data.insert(QStringLiteral("truncated"), truncated);
    res.data.insert(QStringLiteral("content"), content);
    return res;
}

TaskResult AutomationEngine::listDirectory(const QString& dirPath,
                                           bool recursive,
                                           const QStringList& nameFilters,
                                           int maxEntries)
{
    TaskResult res;
    res.usedMode = QStringLiteral("NativeOS::FileSystem");
    const QFileInfo dirInfo(dirPath);
    if (!dirInfo.exists() || !dirInfo.isDir()) {
        res.success = false;
        res.detail = QStringLiteral("Directory does not exist: %1").arg(dirPath);
        return res;
    }

    const QDir::Filters filters = QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden;
    const QDirIterator::IteratorFlags flags = recursive
        ? QDirIterator::Subdirectories
        : QDirIterator::NoIteratorFlags;

    QDirIterator it(dirInfo.absoluteFilePath(),
                    nameFilters.isEmpty() ? QStringList() : nameFilters,
                    filters,
                    flags);

    QJsonArray entries;
    bool truncated = false;
    while (it.hasNext()) {
        if (maxEntries > 0 && entries.size() >= maxEntries) {
            truncated = true;
            break;
        }
        it.next();
        const QFileInfo fi = it.fileInfo();
        QJsonObject obj;
        obj.insert(QStringLiteral("name"), fi.fileName());
        obj.insert(QStringLiteral("path"), fi.absoluteFilePath());
        obj.insert(QStringLiteral("isDir"), fi.isDir());
        obj.insert(QStringLiteral("sizeBytes"), fi.isDir() ? 0 : fi.size());
        obj.insert(QStringLiteral("modifiedUtc"), fi.lastModified().toUTC().toString(Qt::ISODate));
        entries.append(obj);
    }

    res.success = true;
    res.detail = QStringLiteral("Listed %1 entries in %2").arg(entries.size()).arg(dirInfo.absoluteFilePath());
    res.data.insert(QStringLiteral("path"), dirInfo.absoluteFilePath());
    res.data.insert(QStringLiteral("count"), entries.size());
    res.data.insert(QStringLiteral("truncated"), truncated);
    res.data.insert(QStringLiteral("entries"), entries);
    return res;
}

TaskResult AutomationEngine::pathInfo(const QString& path)
{
    TaskResult res;
    res.usedMode = QStringLiteral("NativeOS::FileSystem");
    const QFileInfo fi(path);
    res.success = true;
    res.detail = fi.exists() ? QStringLiteral("Path exists: %1").arg(fi.absoluteFilePath())
                             : QStringLiteral("Path does not exist: %1").arg(path);
    res.data.insert(QStringLiteral("exists"), fi.exists());
    res.data.insert(QStringLiteral("absolutePath"), fi.absoluteFilePath());
    res.data.insert(QStringLiteral("isFile"), fi.isFile());
    res.data.insert(QStringLiteral("isDir"), fi.isDir());
    res.data.insert(QStringLiteral("sizeBytes"), fi.isFile() ? fi.size() : 0);
    res.data.insert(QStringLiteral("suffix"), fi.suffix());
    if (fi.exists()) {
        res.data.insert(QStringLiteral("modifiedUtc"), fi.lastModified().toUTC().toString(Qt::ISODate));
    }
    return res;
}

TaskResult AutomationEngine::copyFile(const QString& srcPath, const QString& dstPath, bool overwrite)
{
    TaskResult res;
    res.usedMode = QStringLiteral("NativeOS::FileSystem");
    if (!QFileInfo::exists(srcPath)) {
        res.success = false;
        res.detail = QStringLiteral("Source file does not exist: %1").arg(srcPath);
        return res;
    }
    QDir().mkpath(QFileInfo(dstPath).absolutePath());
    if (QFile::exists(dstPath)) {
        if (!overwrite) {
            res.success = false;
            res.detail = QStringLiteral("Destination already exists: %1").arg(dstPath);
            return res;
        }
        QFile::remove(dstPath);
    }
    res.success = QFile::copy(srcPath, dstPath);
    res.detail = res.success ? QStringLiteral("Copied '%1' to '%2'").arg(srcPath, dstPath)
                             : QStringLiteral("Failed to copy '%1' to '%2'").arg(srcPath, dstPath);
    return res;
}

TaskResult AutomationEngine::moveFile(const QString& srcPath, const QString& dstPath, bool overwrite)
{
    TaskResult res;
    res.usedMode = QStringLiteral("NativeOS::FileSystem");
    if (!QFileInfo::exists(srcPath)) {
        res.success = false;
        res.detail = QStringLiteral("Source path does not exist: %1").arg(srcPath);
        return res;
    }
    QDir().mkpath(QFileInfo(dstPath).absolutePath());
    if (QFile::exists(dstPath)) {
        if (!overwrite) {
            res.success = false;
            res.detail = QStringLiteral("Destination already exists: %1").arg(dstPath);
            return res;
        }
        QFile::remove(dstPath);
    }
    res.success = QFile::rename(srcPath, dstPath);
    res.detail = res.success ? QStringLiteral("Moved '%1' to '%2'").arg(srcPath, dstPath)
                             : QStringLiteral("Failed to move '%1' to '%2'").arg(srcPath, dstPath);
    return res;
}

TaskResult AutomationEngine::deletePath(const QString& path, bool recursive)
{
    TaskResult res;
    res.usedMode = QStringLiteral("NativeOS::FileSystem");
    const QFileInfo fi(path);
    if (!fi.exists()) {
        res.success = false;
        res.detail = QStringLiteral("Path does not exist: %1").arg(path);
        return res;
    }
    if (fi.isDir()) {
        if (recursive) {
            res.success = QDir(path).removeRecursively();
        } else {
            res.success = QDir().rmdir(path);
        }
    } else {
        res.success = QFile::remove(path);
    }
    res.detail = res.success ? QStringLiteral("Deleted: %1").arg(path)
                             : QStringLiteral("Failed to delete: %1").arg(path);
    return res;
}

TaskResult AutomationEngine::launchApplication(const QString& program, const QStringList& args)
{
    TaskResult res;
    res.usedMode = QStringLiteral("NativeOS::Process");
    const bool ok = QProcess::startDetached(program, args);
    res.success = ok;
    res.detail = ok ? QStringLiteral("Launched: %1").arg(program)
                    : QStringLiteral("Failed to launch: %1").arg(program);
    return res;
}

TaskResult AutomationEngine::executeSession(const RecordedSession& session,
                                            ExecutionPolicy policy,
                                            double speedMultiplier)
{
    TaskResult res;
    if (session.events.empty()) {
        res.success = false;
        res.detail = QStringLiteral("Recorded session is empty.");
        return res;
    }

    if (policy == ExecutionPolicy::VisibleOnly) {
        res.usedMode = QStringLiteral("ActiveDesktop");
        res.success = m_player.play(session, BackendMode::ActiveDesktop, speedMultiplier);
        res.detail = res.success ? QStringLiteral("Completed on ActiveDesktop.")
                                 : QStringLiteral("ActiveDesktop replay failed/stopped.");
        return res;
    }

    if (policy == ExecutionPolicy::BackgroundOnly) {
        res.usedMode = QStringLiteral("VirtualDesktopUIA");
        res.success = m_player.play(session, BackendMode::VirtualDesktopUIA, speedMultiplier);
        res.detail = res.success ? QStringLiteral("Completed in background UIA mode.")
                                 : QStringLiteral("Background UIA completed with warnings (visible fallback disabled).");
        return res;
    }

    // ExecutionPolicy::AutoSwitch: try background UIA first; if it fails, switch to ActiveDesktop
    emit logMessage(QStringLiteral("[Engine] AutoSwitch: attempting Background UIA first..."));
    if (m_player.play(session, BackendMode::VirtualDesktopUIA, speedMultiplier)) {
        res.usedMode = QStringLiteral("VirtualDesktopUIA");
        res.success = true;
        res.detail = QStringLiteral("Completed in background UIA without disturbing user.");
        return res;
    }

    emit logMessage(QStringLiteral("[Engine] AutoSwitch: Background UIA incomplete; switching to ActiveDesktop..."));
    res.usedMode = QStringLiteral("ActiveDesktop (Auto-Switched)");
    res.success = m_player.play(session, BackendMode::ActiveDesktop, speedMultiplier);
    res.detail = res.success ? QStringLiteral("Auto-switched and completed on ActiveDesktop.")
                             : QStringLiteral("Auto-switched ActiveDesktop replay failed/stopped.");
    return res;
}

TaskResult AutomationEngine::clickAndTypeUia(const UiaTargetInfo& target,
                                             const QString& text,
                                             int clickCount,
                                             ExecutionPolicy policy)
{
    RecordedSession session;
    session.name = QStringLiteral("ClickAndTypeUIA");

    RecordedEvent clickEv;
    clickEv.timestampMs = 0;
    clickEv.type = RecordedEventType::MouseDown;
    clickEv.mouseButton = MouseButton::Left;
    clickEv.clickCount = std::max(1, clickCount);
    clickEv.uiaTarget = target;
    session.events.push_back(clickEv);

    if (!text.isEmpty()) {
        RecordedEvent textEv;
        textEv.timestampMs = 80;
        textEv.type = RecordedEventType::TextInput;
        textEv.text = text;
        textEv.uiaTarget = target;
        session.events.push_back(textEv);
    }

    TaskResult res;
    if (policy == ExecutionPolicy::BackgroundOnly) {
        res.usedMode = QStringLiteral("VirtualDesktopUIA");
        res.success = m_player.play(session, BackendMode::VirtualDesktopUIA, 1.0);
        res.detail = res.success ? QStringLiteral("UIA click+type completed in background.")
                                 : QStringLiteral("Background UIA click+type failed.");
        return res;
    }

    if (policy == ExecutionPolicy::VisibleOnly) {
        res.usedMode = QStringLiteral("VisibleUIA");
        res.success = m_player.play(session, BackendMode::VisibleUIA, 1.0);
        res.detail = res.success ? QStringLiteral("Visible UIA click+type completed.")
                                 : QStringLiteral("Visible UIA click+type failed.");
        return res;
    }

    if (m_player.play(session, BackendMode::VirtualDesktopUIA, 1.0)) {
        res.usedMode = QStringLiteral("VirtualDesktopUIA");
        res.success = true;
        res.detail = QStringLiteral("UIA click+type completed in background.");
        return res;
    }

    res.usedMode = QStringLiteral("VisibleUIA (Auto-Switched)");
    res.success = m_player.play(session, BackendMode::VisibleUIA, 1.0);
    res.detail = res.success ? QStringLiteral("Auto-switched to VisibleUIA and completed click+type.")
                             : QStringLiteral("VisibleUIA fallback click+type failed.");
    return res;
}

} // namespace masiauto
