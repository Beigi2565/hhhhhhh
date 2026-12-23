#pragma once

#include "masiauto/core/types.hpp"

#include <QJsonObject>
#include <QPoint>
#include <QString>
#include <vector>

namespace masiauto {

enum class RecordedEventType {
    MouseMove,
    MouseDown,
    MouseUp,
    MouseWheel,
    KeyDown,
    KeyUp,
    TextInput,
    PasteText,
    Shortcut
};

struct UiaTargetInfo {
    QString windowTitle;
    QString windowClass;
    QString elementName;
    QString automationId;
    QString className;
    int controlType = 0;
    qint64 nativeWindowHandle = 0;

    bool isValid() const;
    QJsonObject toJson() const;
    static UiaTargetInfo fromJson(const QJsonObject& obj);
};

struct RecordedEvent {
    qint64 timestampMs = 0;
    RecordedEventType type = RecordedEventType::MouseMove;
    QPoint position;
    MouseButton mouseButton = MouseButton::Left;
    int clickCount = 1;
    int wheelDelta = 0;
    KeyCode key = KeyCode::Space;
    QString text;
    std::vector<KeyCode> shortcutKeys;
    UiaTargetInfo uiaTarget;

    QJsonObject toJson() const;
    static RecordedEvent fromJson(const QJsonObject& obj);
};

struct RecordingOptions {
    int mouseSampleRateHz = 30;     // 0 = do not sample mouse moves (clicks only)
    bool recordMouseMove = true;
    bool recordClicks = true;
    bool recordKeyboard = true;
    bool captureUiaTargets = true;  // Inspect UIA element at click coordinates
};

struct RecordedSession {
    QString name = QStringLiteral("Session");
    qint64 durationMs = 0;
    std::vector<RecordedEvent> events;

    QJsonObject toJson() const;
    static RecordedSession fromJson(const QJsonObject& obj);

    bool saveToFile(const QString& filePath) const;
    static RecordedSession loadFromFile(const QString& filePath, bool* ok = nullptr);
};

} // namespace masiauto
