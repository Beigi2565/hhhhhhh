#pragma once

#include "masiauto/core/types.hpp"

#include <QPoint>
#include <QString>
#include <vector>

namespace masiauto {

class IDesktopBackend {
public:
    virtual ~IDesktopBackend() = default;

    virtual BackendMode mode() const = 0;
    virtual bool isSupported() const = 0;

    // Mouse operations (global desktop coordinates)
    virtual QPoint cursorPosition() const = 0;
    virtual bool moveMouse(int x, int y) = 0;
    virtual bool clickMouse(MouseButton button, bool doubleClick = false) = 0;
    virtual bool mouseDown(MouseButton button) = 0;
    virtual bool mouseUp(MouseButton button) = 0;
    virtual bool scrollMouse(int deltaY, int deltaX = 0) = 0;

    // Keyboard & text operations
    virtual bool sendKey(KeyCode key, bool pressed) = 0;
    virtual bool tapKey(KeyCode key) = 0;
    virtual bool sendShortcut(const std::vector<KeyCode>& keys) = 0;
    virtual bool typeText(const QString& text) = 0;
    virtual bool pasteText(const QString& text) = 0;
};

} // namespace masiauto
