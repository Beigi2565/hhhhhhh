#include "masiauto/recording/action_types.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>

namespace masiauto {

namespace {

QString eventTypeToString(RecordedEventType type)
{
    switch (type) {
    case RecordedEventType::MouseMove:  return QStringLiteral("MouseMove");
    case RecordedEventType::MouseDown:  return QStringLiteral("MouseDown");
    case RecordedEventType::MouseUp:    return QStringLiteral("MouseUp");
    case RecordedEventType::MouseWheel: return QStringLiteral("MouseWheel");
    case RecordedEventType::KeyDown:    return QStringLiteral("KeyDown");
    case RecordedEventType::KeyUp:      return QStringLiteral("KeyUp");
    case RecordedEventType::TextInput:  return QStringLiteral("TextInput");
    case RecordedEventType::PasteText:  return QStringLiteral("PasteText");
    case RecordedEventType::Shortcut:   return QStringLiteral("Shortcut");
    }
    return QStringLiteral("MouseMove");
}

RecordedEventType stringToEventType(const QString& s)
{
    if (s == QLatin1String("MouseDown"))  return RecordedEventType::MouseDown;
    if (s == QLatin1String("MouseUp"))    return RecordedEventType::MouseUp;
    if (s == QLatin1String("MouseWheel")) return RecordedEventType::MouseWheel;
    if (s == QLatin1String("KeyDown"))    return RecordedEventType::KeyDown;
    if (s == QLatin1String("KeyUp"))      return RecordedEventType::KeyUp;
    if (s == QLatin1String("TextInput"))  return RecordedEventType::TextInput;
    if (s == QLatin1String("PasteText"))  return RecordedEventType::PasteText;
    if (s == QLatin1String("Shortcut"))   return RecordedEventType::Shortcut;
    return RecordedEventType::MouseMove;
}

} // namespace

bool UiaTargetInfo::isValid() const
{
    return !automationId.isEmpty() || !elementName.isEmpty() ||
           !className.isEmpty() || nativeWindowHandle != 0;
}

QJsonObject UiaTargetInfo::toJson() const
{
    QJsonObject obj;
    if (!windowTitle.isEmpty()) obj[QStringLiteral("windowTitle")] = windowTitle;
    if (!windowClass.isEmpty()) obj[QStringLiteral("windowClass")] = windowClass;
    if (!elementName.isEmpty()) obj[QStringLiteral("elementName")] = elementName;
    if (!automationId.isEmpty()) obj[QStringLiteral("automationId")] = automationId;
    if (!className.isEmpty()) obj[QStringLiteral("className")] = className;
    if (controlType != 0) obj[QStringLiteral("controlType")] = controlType;
    if (nativeWindowHandle != 0) obj[QStringLiteral("hwnd")] = nativeWindowHandle;
    return obj;
}

UiaTargetInfo UiaTargetInfo::fromJson(const QJsonObject& obj)
{
    UiaTargetInfo info;
    info.windowTitle = obj.value(QStringLiteral("windowTitle")).toString();
    info.windowClass = obj.value(QStringLiteral("windowClass")).toString();
    info.elementName = obj.value(QStringLiteral("elementName")).toString();
    info.automationId = obj.value(QStringLiteral("automationId")).toString();
    info.className = obj.value(QStringLiteral("className")).toString();
    info.controlType = obj.value(QStringLiteral("controlType")).toInt(0);
    info.nativeWindowHandle = static_cast<qint64>(obj.value(QStringLiteral("hwnd")).toDouble(0));
    return info;
}

QJsonObject RecordedEvent::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("ts")] = timestampMs;
    obj[QStringLiteral("type")] = eventTypeToString(type);
    obj[QStringLiteral("x")] = position.x();
    obj[QStringLiteral("y")] = position.y();
    obj[QStringLiteral("button")] = static_cast<int>(mouseButton);
    if (clickCount > 1) obj[QStringLiteral("clickCount")] = clickCount;

    if (wheelDelta != 0) obj[QStringLiteral("wheel")] = wheelDelta;
    if (type == RecordedEventType::KeyDown || type == RecordedEventType::KeyUp) {
        obj[QStringLiteral("key")] = static_cast<int>(key);
    }
    if (!text.isEmpty()) obj[QStringLiteral("text")] = text;

    if (!shortcutKeys.empty()) {
        QJsonArray arr;
        for (KeyCode k : shortcutKeys) {
            arr.append(static_cast<int>(k));
        }
        obj[QStringLiteral("shortcut")] = arr;
    }

    if (uiaTarget.isValid()) {
        obj[QStringLiteral("uia")] = uiaTarget.toJson();
    }
    return obj;
}

RecordedEvent RecordedEvent::fromJson(const QJsonObject& obj)
{
    RecordedEvent ev;
    ev.timestampMs = static_cast<qint64>(obj.value(QStringLiteral("ts")).toDouble(0));
    ev.type = stringToEventType(obj.value(QStringLiteral("type")).toString());
    ev.position = QPoint(obj.value(QStringLiteral("x")).toInt(0),
                         obj.value(QStringLiteral("y")).toInt(0));
    ev.mouseButton = static_cast<MouseButton>(obj.value(QStringLiteral("button")).toInt(0));
    ev.clickCount = obj.value(QStringLiteral("clickCount")).toInt(1);
    ev.wheelDelta = obj.value(QStringLiteral("wheel")).toInt(0);
    ev.key = static_cast<KeyCode>(obj.value(QStringLiteral("key")).toInt(static_cast<int>(KeyCode::Space)));
    ev.text = obj.value(QStringLiteral("text")).toString();

    const QJsonArray arr = obj.value(QStringLiteral("shortcut")).toArray();
    for (const QJsonValue& v : arr) {
        ev.shortcutKeys.push_back(static_cast<KeyCode>(v.toInt()));
    }

    if (obj.contains(QStringLiteral("uia"))) {
        ev.uiaTarget = UiaTargetInfo::fromJson(obj.value(QStringLiteral("uia")).toObject());
    }
    return ev;
}

QJsonObject RecordedSession::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("name")] = name;
    obj[QStringLiteral("durationMs")] = durationMs;

    QJsonArray arr;
    for (const RecordedEvent& ev : events) {
        arr.append(ev.toJson());
    }
    obj[QStringLiteral("events")] = arr;
    return obj;
}

RecordedSession RecordedSession::fromJson(const QJsonObject& obj)
{
    RecordedSession session;
    session.name = obj.value(QStringLiteral("name")).toString(QStringLiteral("Session"));
    session.durationMs = static_cast<qint64>(obj.value(QStringLiteral("durationMs")).toDouble(0));

    const QJsonArray arr = obj.value(QStringLiteral("events")).toArray();
    session.events.reserve(static_cast<size_t>(arr.size()));
    for (const QJsonValue& v : arr) {
        session.events.push_back(RecordedEvent::fromJson(v.toObject()));
    }
    return session;
}

bool RecordedSession::saveToFile(const QString& filePath) const
{
    const QFileInfo fi(filePath);
    QDir().mkpath(fi.absolutePath());
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    const QJsonDocument doc(toJson());
    return file.write(doc.toJson(QJsonDocument::Indented)) != -1;
}

RecordedSession RecordedSession::loadFromFile(const QString& filePath, bool* ok)
{
    if (ok) *ok = false;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return RecordedSession();
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        return RecordedSession();
    }
    if (ok) *ok = true;
    return fromJson(doc.object());
}

} // namespace masiauto
