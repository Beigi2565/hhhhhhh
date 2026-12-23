#pragma once

#include "masiauto/core/desktop_backend.hpp"
#include "masiauto/recording/action_types.hpp"

#include <QJsonArray>
#include <QJsonObject>
#include <QRect>
#include <QString>
#include <vector>

namespace masiauto {

struct WindowSummary {
    qint64 hwnd = 0;
    QString title;
    QString className;
    uint32_t processId = 0;
    bool isVisible = true;

    QJsonObject toJson() const;
};

struct UiaElementSnapshot {
    UiaTargetInfo target;
    QString controlTypeName;
    QString value;
    QRect boundingRect;
    bool isEnabled = true;
    bool isOffscreen = false;

    QJsonObject toJson() const;
};

class WinUiaBackend final : public IDesktopBackend {
public:
    WinUiaBackend() = default;
    ~WinUiaBackend() override = default;

    BackendMode mode() const override { return BackendMode::VirtualDesktopUIA; }
    bool isSupported() const override;

    // Note: UIA background backend tracks target element rather than stealing physical cursor
    QPoint cursorPosition() const override;
    bool moveMouse(int x, int y) override;
    bool clickMouse(MouseButton button, bool doubleClick = false) override;
    bool mouseDown(MouseButton button) override;
    bool mouseUp(MouseButton button) override;
    bool scrollMouse(int deltaY, int deltaX = 0) override;

    bool sendKey(KeyCode key, bool pressed) override;
    bool tapKey(KeyCode key) override;
    bool sendShortcut(const std::vector<KeyCode>& keys) override;
    bool typeText(const QString& text) override;
    bool pasteText(const QString& text) override;

    // Background & Visible UIA target operations
    static bool isUiaAvailable();
    static QString controlTypeToString(int controlTypeId);
    static std::vector<WindowSummary> listTopWindows(bool visibleOnly = true);
    static UiaTargetInfo inspectPoint(int x, int y);
    static std::vector<UiaElementSnapshot> inspectWindowElements(const QString& windowTitleContains,
                                                                 qint64 hwnd = 0,
                                                                 bool interactiveOnly = true,
                                                                 int maxElements = 300);
    static QJsonArray inspectWindowElementsJson(const QString& windowTitleContains,
                                                qint64 hwnd = 0,
                                                bool interactiveOnly = true,
                                                int maxElements = 300);

    bool waitForTarget(const UiaTargetInfo& target, int timeoutMs = 4000, const volatile bool* stopFlag = nullptr);
    bool getElementCenter(const UiaTargetInfo& target, QPoint& outCenter, bool bringWindowToFront = false);
    bool focusTarget(const UiaTargetInfo& target, bool bringWindowToFront = false);
    bool invokeTarget(const UiaTargetInfo& target, int clickCount = 1);
    bool setTargetText(const UiaTargetInfo& target, const QString& text, bool allowHwndFallback = true);
    bool sendTargetKey(const UiaTargetInfo& target, KeyCode key);

private:
    QPoint m_virtualCursor;
    UiaTargetInfo m_lastTarget;
};

} // namespace masiauto
