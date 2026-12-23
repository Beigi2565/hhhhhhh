#pragma once

#include "masiauto/core/desktop_backend.hpp"

#include <memory>

namespace masiauto {

class InputController {
public:
    explicit InputController(std::unique_ptr<IDesktopBackend> backend = nullptr);
    ~InputController();

    void setBackend(std::unique_ptr<IDesktopBackend> backend);
    IDesktopBackend* backend() const;

    bool isReady() const;
    BackendMode activeMode() const;

    // Mouse
    QPoint cursorPosition() const;
    bool moveTo(int x, int y);
    bool click(MouseButton button = MouseButton::Left, bool doubleClick = false);
    bool clickAt(int x, int y, MouseButton button = MouseButton::Left, bool doubleClick = false);
    bool drag(int fromX, int fromY, int toX, int toY, MouseButton button = MouseButton::Left);
    bool scroll(int deltaY, int deltaX = 0);

    // Keyboard & Text
    bool tapKey(KeyCode key);
    bool shortcut(const std::vector<KeyCode>& keys);
    bool typeText(const QString& text);
    bool pasteText(const QString& text);

private:
    std::unique_ptr<IDesktopBackend> m_backend;
};

} // namespace masiauto
