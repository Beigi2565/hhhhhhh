#pragma once

#include <functional>
#include <string>

namespace masiauto {

// Native Win32 C++ System Tray icon (zero Qt::Widgets dependency).
// Works in QCoreApplication, QGuiApplication, or pure C++ processes.
class WinTrayIcon {
public:
    WinTrayIcon() = default;
    ~WinTrayIcon();

    WinTrayIcon(const WinTrayIcon&) = delete;
    WinTrayIcon& operator=(const WinTrayIcon&) = delete;

    bool show(const std::wstring& tooltip = L"MasiAuto Desktop Automator - Idle");
    void hide();
    bool isVisible() const { return m_visible; }

    void setTooltip(const std::wstring& tooltip);
    void setActive(bool active);

    void setOnShowRequested(std::function<void()> cb) { m_onShow = std::move(cb); }
    void setOnQuitRequested(std::function<void()> cb) { m_onQuit = std::move(cb); }

#ifdef _WIN32
    void handleTrayCallback(unsigned long long lParam);
#endif

private:
    void* m_hwnd = nullptr;       // HWND
    void* m_idleIcon = nullptr;   // HICON
    void* m_activeIcon = nullptr; // HICON
    bool m_visible = false;
    bool m_active = false;
    std::wstring m_tooltip;
    std::function<void()> m_onShow;
    std::function<void()> m_onQuit;

#ifdef _WIN32
    void showContextMenu();
#endif
};

} // namespace masiauto
