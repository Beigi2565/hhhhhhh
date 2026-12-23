#include "masiauto/platform/win_desktop_backend.hpp"

#include <QClipboard>
#include <QGuiApplication>
#include <QThread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef MOUSEEVENTF_HWHEEL
#define MOUSEEVENTF_HWHEEL 0x01000
#endif
#endif

namespace masiauto {

bool WinDesktopBackend::isSupported() const
{
#ifdef _WIN32
    return true;
#else
    return false;
#endif
}

uint16_t WinDesktopBackend::toWinVirtualKey(KeyCode key)
{
#ifdef _WIN32
    switch (key) {
    case KeyCode::Ctrl:      return VK_CONTROL;
    case KeyCode::Shift:     return VK_SHIFT;
    case KeyCode::Alt:       return VK_MENU;
    case KeyCode::Meta:      return VK_LWIN;
    case KeyCode::Enter:     return VK_RETURN;
    case KeyCode::Tab:       return VK_TAB;
    case KeyCode::Escape:    return VK_ESCAPE;
    case KeyCode::Backspace: return VK_BACK;
    case KeyCode::Delete:    return VK_DELETE;
    case KeyCode::Space:     return VK_SPACE;
    case KeyCode::Up:        return VK_UP;
    case KeyCode::Down:      return VK_DOWN;
    case KeyCode::Left:      return VK_LEFT;
    case KeyCode::Right:     return VK_RIGHT;
    case KeyCode::Home:      return VK_HOME;
    case KeyCode::End:       return VK_END;
    case KeyCode::PageUp:    return VK_PRIOR;
    case KeyCode::PageDown:  return VK_NEXT;
    case KeyCode::F1:        return VK_F1;
    case KeyCode::F2:        return VK_F2;
    case KeyCode::F3:        return VK_F3;
    case KeyCode::F4:        return VK_F4;
    case KeyCode::F5:        return VK_F5;
    case KeyCode::F6:        return VK_F6;
    case KeyCode::F7:        return VK_F7;
    case KeyCode::F8:        return VK_F8;
    case KeyCode::F9:        return VK_F9;
    case KeyCode::F10:       return VK_F10;
    case KeyCode::F11:       return VK_F11;
    case KeyCode::F12:       return VK_F12;
    default:
        return static_cast<uint16_t>(key);
    }
#else
    Q_UNUSED(key);
    return 0;
#endif
}

QPoint WinDesktopBackend::cursorPosition() const
{
#ifdef _WIN32
    POINT pt{};
    if (GetCursorPos(&pt)) {
        return QPoint(static_cast<int>(pt.x), static_cast<int>(pt.y));
    }
#endif
    return QPoint();
}

bool WinDesktopBackend::moveMouse(int x, int y)
{
#ifdef _WIN32
    const int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    const int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);

    if (vw <= 1 || vh <= 1) {
        return SetCursorPos(x, y) != FALSE;
    }

    const double normX = ((static_cast<double>(x - vx) * 65535.0) / static_cast<double>(vw - 1));
    const double normY = ((static_cast<double>(y - vy) * 65535.0) / static_cast<double>(vh - 1));

    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dx = static_cast<LONG>(normX + 0.5);
    input.mi.dy = static_cast<LONG>(normY + 0.5);
    input.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;

    return SendInput(1, &input, sizeof(INPUT)) == 1;
#else
    Q_UNUSED(x);
    Q_UNUSED(y);
    return false;
#endif
}

bool WinDesktopBackend::mouseDown(MouseButton button)
{
#ifdef _WIN32
    INPUT input{};
    input.type = INPUT_MOUSE;
    switch (button) {
    case MouseButton::Left:   input.mi.dwFlags = MOUSEEVENTF_LEFTDOWN; break;
    case MouseButton::Right:  input.mi.dwFlags = MOUSEEVENTF_RIGHTDOWN; break;
    case MouseButton::Middle: input.mi.dwFlags = MOUSEEVENTF_MIDDLEDOWN; break;
    }
    return SendInput(1, &input, sizeof(INPUT)) == 1;
#else
    Q_UNUSED(button);
    return false;
#endif
}

bool WinDesktopBackend::mouseUp(MouseButton button)
{
#ifdef _WIN32
    INPUT input{};
    input.type = INPUT_MOUSE;
    switch (button) {
    case MouseButton::Left:   input.mi.dwFlags = MOUSEEVENTF_LEFTUP; break;
    case MouseButton::Right:  input.mi.dwFlags = MOUSEEVENTF_RIGHTUP; break;
    case MouseButton::Middle: input.mi.dwFlags = MOUSEEVENTF_MIDDLEUP; break;
    }
    return SendInput(1, &input, sizeof(INPUT)) == 1;
#else
    Q_UNUSED(button);
    return false;
#endif
}

bool WinDesktopBackend::clickMouse(MouseButton button, bool doubleClick)
{
#ifdef _WIN32
    if (!mouseDown(button) || !mouseUp(button)) {
        return false;
    }
    if (doubleClick) {
        QThread::msleep(40);
        if (!mouseDown(button) || !mouseUp(button)) {
            return false;
        }
    }
    return true;
#else
    Q_UNUSED(button);
    Q_UNUSED(doubleClick);
    return false;
#endif
}

bool WinDesktopBackend::scrollMouse(int deltaY, int deltaX)
{
#ifdef _WIN32
    bool ok = true;
    if (deltaY != 0) {
        INPUT input{};
        input.type = INPUT_MOUSE;
        input.mi.dwFlags = MOUSEEVENTF_WHEEL;
        input.mi.mouseData = static_cast<DWORD>(deltaY);
        ok = ok && (SendInput(1, &input, sizeof(INPUT)) == 1);
    }
    if (deltaX != 0) {
        INPUT input{};
        input.type = INPUT_MOUSE;
        input.mi.dwFlags = MOUSEEVENTF_HWHEEL;
        input.mi.mouseData = static_cast<DWORD>(deltaX);
        ok = ok && (SendInput(1, &input, sizeof(INPUT)) == 1);
    }
    return ok;
#else
    Q_UNUSED(deltaY);
    Q_UNUSED(deltaX);
    return false;
#endif
}

bool WinDesktopBackend::sendKey(KeyCode key, bool pressed)
{
#ifdef _WIN32
    const WORD vk = static_cast<WORD>(toWinVirtualKey(key));
    if (vk == 0) {
        return false;
    }

    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = vk;
    input.ki.dwFlags = pressed ? 0 : KEYEVENTF_KEYUP;

    // Extended keys (arrows, home/end/pgup/pgdn/delete/win)
    if (vk == VK_LWIN || vk == VK_DELETE || vk == VK_HOME || vk == VK_END ||
        vk == VK_PRIOR || vk == VK_NEXT || vk == VK_LEFT || vk == VK_RIGHT ||
        vk == VK_UP || vk == VK_DOWN) {
        input.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    }

    return SendInput(1, &input, sizeof(INPUT)) == 1;
#else
    Q_UNUSED(key);
    Q_UNUSED(pressed);
    return false;
#endif
}

bool WinDesktopBackend::tapKey(KeyCode key)
{
    return sendKey(key, true) && sendKey(key, false);
}

bool WinDesktopBackend::sendShortcut(const std::vector<KeyCode>& keys)
{
    if (keys.empty()) {
        return false;
    }
    for (KeyCode k : keys) {
        if (!sendKey(k, true)) {
            return false;
        }
    }
    QThread::msleep(15);
    for (auto it = keys.rbegin(); it != keys.rend(); ++it) {
        if (!sendKey(*it, false)) {
            return false;
        }
    }
    return true;
}

bool WinDesktopBackend::typeText(const QString& text)
{
#ifdef _WIN32
    if (text.isEmpty()) {
        return true;
    }

    const ushort* utf16 = text.utf16();
    const int len = text.length();

    std::vector<INPUT> inputs;
    inputs.reserve(static_cast<size_t>(len) * 2);

    for (int i = 0; i < len; ++i) {
        INPUT down{};
        down.type = INPUT_KEYBOARD;
        down.ki.wVk = 0;
        down.ki.wScan = static_cast<WORD>(utf16[i]);
        down.ki.dwFlags = KEYEVENTF_UNICODE;
        inputs.push_back(down);

        INPUT up = down;
        up.ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
        inputs.push_back(up);
    }

    const UINT sent = SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
    return sent == inputs.size();
#else
    Q_UNUSED(text);
    return false;
#endif
}

bool WinDesktopBackend::pasteText(const QString& text)
{
    QClipboard* clipboard = QGuiApplication::clipboard();
    if (!clipboard) {
        return false;
    }
    clipboard->setText(text);
    QThread::msleep(30);
    return sendShortcut({KeyCode::Ctrl, KeyCode::V});
}

} // namespace masiauto
