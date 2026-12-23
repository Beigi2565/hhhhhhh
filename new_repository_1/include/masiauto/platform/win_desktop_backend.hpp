#pragma once

#include "masiauto/core/desktop_backend.hpp"

#include <cstdint>

namespace masiauto {

class WinDesktopBackend final : public IDesktopBackend {
public:
    WinDesktopBackend() = default;
    ~WinDesktopBackend() override = default;

    BackendMode mode() const override { return BackendMode::ActiveDesktop; }
    bool isSupported() const override;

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

    static uint16_t toWinVirtualKey(KeyCode key);
};

} // namespace masiauto
