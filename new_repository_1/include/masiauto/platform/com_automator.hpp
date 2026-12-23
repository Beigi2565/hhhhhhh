#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>

namespace masiauto {

// RAII wrapper around a Windows COM IDispatch pointer.
// Thread-safe with respect to STA COM initialization on each call.
class ComObject {
public:
    ComObject() = default;
    explicit ComObject(void* dispatchPtr, bool addRef = false);
    ~ComObject();

    ComObject(const ComObject&) = delete;
    ComObject& operator=(const ComObject&) = delete;

    ComObject(ComObject&& other) noexcept;
    ComObject& operator=(ComObject&& other) noexcept;

    bool isValid() const { return m_disp != nullptr; }
    void* rawDispatch() const { return m_disp; }
    QString lastError() const { return m_lastError; }
    void reset();

    QVariant getProperty(const QString& name, const QVariantList& args = {}) const;
    bool setProperty(const QString& name, const QVariant& value);
    ComObject getObjectProperty(const QString& name, const QVariantList& args = {}) const;

    QVariant callMethod(const QString& name, const QVariantList& args = {});
    ComObject callObjectMethod(const QString& name, const QVariantList& args = {});

private:
    void* m_disp = nullptr; // IDispatch*
    mutable QString m_lastError;
};

// Generic Windows COM + QProcess automation foundation.
// Supports attaching to running COM servers (GetActiveObject), launching hidden/background
// COM servers (CoCreateInstance), or launching an executable via QProcess (e.g. AutoCAD)
// and attaching to its COM ProgID once ready.
class ComAutomator {
public:
    ComAutomator() = default;
    ~ComAutomator();

    ComAutomator(const ComAutomator&) = delete;
    ComAutomator& operator=(const ComAutomator&) = delete;

    static bool isProgIdAvailable(const QString& progId);

    bool attachRunning(const QString& progId);
    bool createInstance(const QString& progId, bool visible = false);
    bool launchAndAttach(const QString& exePath,
                         const QStringList& args,
                         const QString& progId,
                         int timeoutMs = 15000,
                         bool hideWindow = true);

    bool isAttached() const { return m_root.isValid(); }
    bool isOwnedByUs() const { return m_ownedByUs; }
    QString lastError() const { return m_lastError; }

    ComObject& root() { return m_root; }
    const ComObject& root() const { return m_root; }

    // Dotted-path helpers, e.g. "ActiveDocument.Name", "Documents.Item(1).Name",
    // or "Worksheets(\"Ledger\").Range(\"A1\").Value"
    ComObject resolveObject(const QString& dottedPath) const;
    QVariant getProperty(const QString& dottedPath) const;
    bool setProperty(const QString& dottedPath, const QVariant& value);
    QVariant call(const QString& dottedPath, const QVariantList& args = {});

    // Generic JSON/string command-list executor for any COM application.
    // Supports ops: attachRunning, createInstance, attachOrCreate, get, set, call, close
    // and "$var" object handles via "saveAs".
    QJsonObject executeBatch(const QJsonArray& steps);

    void close(bool quitComApp = true, const QString& quitMethod = QStringLiteral("Quit"));

private:
    bool attachRunningInternal(const QString& progId);
    ComObject resolveParentObject(const QString& dottedPath, QString& outLeafName) const;

    ComObject m_root;
    QProcess m_process;
    bool m_ownedByUs = false;
    QString m_progId;
    mutable QString m_lastError;
};

} // namespace masiauto
