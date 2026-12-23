#include "masiauto/platform/win_tray_icon.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <cstring>
#include <vector>

namespace {

constexpr UINT kTrayCallbackMsg = WM_APP + 101;
constexpr UINT kTrayIconId = 1;
constexpr UINT kMenuIdOpen = 1001;
constexpr UINT kMenuIdQuit = 1002;
const wchar_t* kTrayWndClass = L"MasiAutoNativeTrayWindowClass";

HICON createCircleStatusIcon(COLORREF color)
{
    const int size = 16;
    BITMAPV5HEADER bi{};
    bi.bV5Size = sizeof(BITMAPV5HEADER);
    bi.bV5Width = size;
    bi.bV5Height = -size;
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask = 0x00FF0000;
    bi.bV5GreenMask = 0x0000FF00;
    bi.bV5BlueMask = 0x000000FF;
    bi.bV5AlphaMask = 0xFF000000;

    void* bits = nullptr;
    HDC hdc = GetDC(nullptr);
    HBITMAP hColor = CreateDIBSection(hdc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, hdc);

    if (!hColor || !bits) {
        if (hColor) DeleteObject(hColor);
        return LoadIconW(nullptr, reinterpret_cast<LPCWSTR>(IDI_APPLICATION));
    }

    auto* pixels = static_cast<DWORD*>(bits);
    const double cx = (size - 1) / 2.0;
    const double cy = (size - 1) / 2.0;
    const double r = 6.5;
    const DWORD rByte = GetRValue(color);
    const DWORD gByte = GetGValue(color);
    const DWORD bByte = GetBValue(color);

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const double dx = x - cx;
            const double dy = y - cy;
            const double distSq = dx * dx + dy * dy;
            if (distSq <= r * r) {
                pixels[y * size + x] = (0xFFu << 24) | (rByte << 16) | (gByte << 8) | bByte;
            } else {
                pixels[y * size + x] = 0;
            }
        }
    }

    HBITMAP hMask = CreateBitmap(size, size, 1, 1, nullptr);
    ICONINFO ii{};
    ii.fIcon = TRUE;
    ii.hbmMask = hMask;
    ii.hbmColor = hColor;
    HICON hIcon = CreateIconIndirect(&ii);

    DeleteObject(hMask);
    DeleteObject(hColor);
    return hIcon ? hIcon : LoadIconW(nullptr, reinterpret_cast<LPCWSTR>(IDI_APPLICATION));
}

} // namespace
#endif

namespace masiauto {

WinTrayIcon::~WinTrayIcon()
{
    hide();
#ifdef _WIN32
    if (m_hwnd) {
        DestroyWindow(static_cast<HWND>(m_hwnd));
        m_hwnd = nullptr;
    }
    if (m_idleIcon) {
        DestroyIcon(static_cast<HICON>(m_idleIcon));
        m_idleIcon = nullptr;
    }
    if (m_activeIcon) {
        DestroyIcon(static_cast<HICON>(m_activeIcon));
        m_activeIcon = nullptr;
    }
#endif
}

bool WinTrayIcon::show(const std::wstring& tooltip)
{
#ifdef _WIN32
    m_tooltip = tooltip;
    if (!m_idleIcon) {
        m_idleIcon = createCircleStatusIcon(RGB(166, 227, 161));   // Green = Idle
    }
    if (!m_activeIcon) {
        m_activeIcon = createCircleStatusIcon(RGB(243, 139, 168)); // Red = Active
    }

    if (!m_hwnd) {
        extern LRESULT CALLBACK masiautoTrayWndProc(HWND, UINT, WPARAM, LPARAM);
        HINSTANCE hInst = GetModuleHandleW(nullptr);
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = masiautoTrayWndProc;
        wc.hInstance = hInst;
        wc.lpszClassName = kTrayWndClass;
        RegisterClassExW(&wc);

        HWND hwnd = CreateWindowExW(
            0,
            kTrayWndClass,
            L"MasiAutoTrayHidden",
            WS_OVERLAPPED,
            0, 0, 0, 0,
            nullptr,
            nullptr,
            hInst,
            this);
        if (!hwnd) {
            return false;
        }
        m_hwnd = hwnd;
    }

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = static_cast<HWND>(m_hwnd);
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = kTrayCallbackMsg;
    nid.hIcon = static_cast<HICON>(m_active ? m_activeIcon : m_idleIcon);
    wcsncpy_s(nid.szTip, sizeof(nid.szTip) / sizeof(nid.szTip[0]), m_tooltip.c_str(), _TRUNCATE);

    if (!Shell_NotifyIconW(m_visible ? NIM_MODIFY : NIM_ADD, &nid)) {
        return false;
    }
    m_visible = true;
    return true;
#else
    Q_UNUSED(tooltip);
    return false;
#endif
}

void WinTrayIcon::hide()
{
#ifdef _WIN32
    if (m_visible && m_hwnd) {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = static_cast<HWND>(m_hwnd);
        nid.uID = kTrayIconId;
        Shell_NotifyIconW(NIM_DELETE, &nid);
        m_visible = false;
    }
#endif
}

void WinTrayIcon::setTooltip(const std::wstring& tooltip)
{
    m_tooltip = tooltip;
#ifdef _WIN32
    if (!m_visible || !m_hwnd) {
        return;
    }
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = static_cast<HWND>(m_hwnd);
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_TIP;
    wcsncpy_s(nid.szTip, sizeof(nid.szTip) / sizeof(nid.szTip[0]), m_tooltip.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
#endif
}

void WinTrayIcon::setActive(bool active)
{
    m_active = active;
#ifdef _WIN32
    if (!m_visible || !m_hwnd) {
        return;
    }
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = static_cast<HWND>(m_hwnd);
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_ICON;
    nid.hIcon = static_cast<HICON>(m_active ? m_activeIcon : m_idleIcon);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
#endif
}

#ifdef _WIN32
void WinTrayIcon::showContextMenu()
{
    if (!m_hwnd) {
        return;
    }
    HWND hwnd = static_cast<HWND>(m_hwnd);
    HMENU hMenu = CreatePopupMenu();
    if (!hMenu) {
        return;
    }
    AppendMenuW(hMenu, MF_STRING, kMenuIdOpen, L"Open MasiAuto Window");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, kMenuIdQuit, L"Quit MasiAuto");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    const UINT cmd = TrackPopupMenu(
        hMenu,
        TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
        pt.x,
        pt.y,
        0,
        hwnd,
        nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(hMenu);

    if (cmd == kMenuIdOpen && m_onShow) {
        m_onShow();
    } else if (cmd == kMenuIdQuit && m_onQuit) {
        m_onQuit();
    }
}

void WinTrayIcon::handleTrayCallback(unsigned long long lParam)
{
    const UINT event = LOWORD(static_cast<DWORD>(lParam));
    if (event == WM_RBUTTONUP || event == WM_CONTEXTMENU) {
        showContextMenu();
    } else if (event == WM_LBUTTONDBLCLK || event == WM_LBUTTONUP) {
        if (m_onShow) {
            m_onShow();
        }
    }
}

LRESULT CALLBACK masiautoTrayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    auto* self = reinterpret_cast<WinTrayIcon*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self && msg == kTrayCallbackMsg) {
        self->handleTrayCallback(static_cast<unsigned long long>(lParam));
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
#endif

} // namespace masiauto
