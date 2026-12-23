#pragma once

#include <cstdint>

namespace masiauto {

enum class BackendMode {
    ActiveDesktop,      // Current visible user desktop (SendInput + QScreen/DXGI)
    VisibleUIA,         // Visible user desktop driven by UIA elements + Smart Wait
    VirtualDesktopUIA,  // Background Windows UI Automation (no cursor/focus steal)
    HeadlessBrowser     // Headless/Parallel browser automation via CDP
};

enum class MouseButton {
    Left,
    Right,
    Middle
};

enum class KeyCode : uint16_t {
    // Modifiers
    Ctrl,
    Shift,
    Alt,
    Meta, // Windows key / Command key

    // Navigation & Editing
    Enter,
    Tab,
    Escape,
    Backspace,
    Delete,
    Space,
    Up,
    Down,
    Left,
    Right,
    Home,
    End,
    PageUp,
    PageDown,

    // Function keys
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,

    // Alphanumeric (ASCII uppercase mapping)
    A = 'A', B = 'B', C = 'C', D = 'D', E = 'E', F = 'F', G = 'G',
    H = 'H', I = 'I', J = 'J', K = 'K', L = 'L', M = 'M', N = 'N',
    O = 'O', P = 'P', Q = 'Q', R = 'R', S = 'S', T = 'T', U = 'U',
    V = 'V', W = 'W', X = 'X', Y = 'Y', Z = 'Z',

    Num0 = '0', Num1 = '1', Num2 = '2', Num3 = '3', Num4 = '4',
    Num5 = '5', Num6 = '6', Num7 = '7', Num8 = '8', Num9 = '9'
};

} // namespace masiauto
