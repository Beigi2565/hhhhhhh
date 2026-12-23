#include "masiauto/diagnostics/capability_checker.hpp"

#include "masiauto/capture/screen_capturer.hpp"
#include "masiauto/platform/win_desktop_backend.hpp"
#include "masiauto/platform/win_parallel_desktop.hpp"
#include "masiauto/platform/win_uia_backend.hpp"

#include <QClipboard>
#include <QGuiApplication>
#include <QStringList>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace masiauto {

bool CapabilityReport::allCoreCapabilitiesAvailable() const
{
    return screenCapture.supported &&
           mouseControl.supported &&
           keyboardControl.supported &&
           clipboardAccess.supported;
}

QString CapabilityReport::summaryText() const
{
    const auto formatLine = [](const CapabilityStatus& st) {
        return QStringLiteral("[%1] %2: %3")
            .arg(st.supported ? QStringLiteral("OK") : QStringLiteral("FAIL"),
                 st.name,
                 st.detail);
    };

    QStringList lines;
    lines << formatLine(screenCapture)
          << formatLine(mouseControl)
          << formatLine(keyboardControl)
          << formatLine(clipboardAccess)
          << formatLine(uiaBackground)
          << formatLine(parallelDesktop)
          << formatLine(processElevation);
    return lines.join(QLatin1Char('\n'));
}

CapabilityStatus CapabilityChecker::probeScreenCapture()
{
    CapabilityStatus st;
    st.name = QStringLiteral("Screen Capture");

    if (ScreenCapturer::screenCount() < 1) {
        st.supported = false;
        st.detail = QStringLiteral("No active screens detected.");
        return st;
    }

    ScreenCapturer capturer;
    const QImage img = capturer.captureScreen(-1);
    if (img.isNull()) {
        st.supported = false;
        st.detail = QStringLiteral("QScreen::grabWindow returned null image (check OS screen recording permission).");
        return st;
    }

    st.supported = true;
    st.detail = QStringLiteral("Captured %1x%2 across %3 screen(s).")
                    .arg(img.width())
                    .arg(img.height())
                    .arg(ScreenCapturer::screenCount());
    return st;
}

CapabilityStatus CapabilityChecker::probeMouseControl()
{
    CapabilityStatus st;
    st.name = QStringLiteral("Mouse Control");

#ifdef _WIN32
    WinDesktopBackend backend;
    const QPoint before = backend.cursorPosition();
    if (before.isNull() && GetLastError() != 0) {
        st.supported = false;
        st.detail = QStringLiteral("GetCursorPos failed.");
        return st;
    }
    const bool ok = backend.moveMouse(before.x(), before.y());
    st.supported = ok;
    st.detail = ok
        ? QStringLiteral("SendInput mouse control active (cursor at %1,%2).").arg(before.x()).arg(before.y())
        : QStringLiteral("SendInput mouse failed (blocked by UIPI or desktop lock).");
#else
    st.supported = false;
    st.detail = QStringLiteral("ActiveDesktop mouse backend not implemented for this OS yet.");
#endif
    return st;
}

CapabilityStatus CapabilityChecker::probeKeyboardControl()
{
    CapabilityStatus st;
    st.name = QStringLiteral("Keyboard Control");

#ifdef _WIN32
    // Send a zero-impact key-up for a non-intrusive virtual key or check SendInput readiness
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = VK_NONAME;
    input.ki.dwFlags = KEYEVENTF_KEYUP;
    const UINT sent = SendInput(1, &input, sizeof(INPUT));
    st.supported = (sent == 1);
    st.detail = st.supported
        ? QStringLiteral("SendInput keyboard & Unicode injection available.")
        : QStringLiteral("SendInput keyboard blocked (error %1).").arg(GetLastError());
#else
    st.supported = false;
    st.detail = QStringLiteral("Keyboard backend not implemented for this OS yet.");
#endif
    return st;
}

CapabilityStatus CapabilityChecker::probeClipboardAccess()
{
    CapabilityStatus st;
    st.name = QStringLiteral("Clipboard Access");
    QClipboard* cb = QGuiApplication::clipboard();
    if (!cb) {
        st.supported = false;
        st.detail = QStringLiteral("QGuiApplication::clipboard() is null.");
        return st;
    }
    st.supported = true;
    st.detail = QStringLiteral("System clipboard accessible.");
    return st;
}

CapabilityStatus CapabilityChecker::probeUiaBackground()
{
    CapabilityStatus st;
    st.name = QStringLiteral("Windows UI Automation (Background)");
    st.supported = WinUiaBackend::isUiaAvailable();
    st.detail = st.supported
        ? QStringLiteral("IUIAutomation COM initialized and root element accessible.")
        : QStringLiteral("UI Automation unavailable on this platform/build.");
    return st;
}

CapabilityStatus CapabilityChecker::probeParallelDesktop()
{
    CapabilityStatus st;
    st.name = QStringLiteral("Parallel Desktop (Win32 HDESK)");
#ifdef _WIN32
    WinParallelDesktop desk;
    if (desk.create(QStringLiteral("MasiAutoProbeDesktop"))) {
        st.supported = true;
        st.detail = QStringLiteral("CreateDesktopW('MasiAutoProbeDesktop') succeeded (isolated hidden desktop ready).");
        desk.close();
    } else {
        st.supported = false;
        st.detail = desk.lastError();
    }
#else
    st.supported = false;
    st.detail = QStringLiteral("Parallel HDESK desktop is Windows-only (use Xvfb on Linux).");
#endif
    return st;
}

CapabilityStatus CapabilityChecker::probeProcessElevation()
{
    CapabilityStatus st;
    st.name = QStringLiteral("Process Elevation (Admin/UIPI)");
#ifdef _WIN32
    BOOL isElevated = FALSE;
    HANDLE token = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        TOKEN_ELEVATION elevation{};
        DWORD size = sizeof(TOKEN_ELEVATION);
        if (GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size)) {
            isElevated = elevation.TokenIsElevated;
        }
        CloseHandle(token);
    }
    st.supported = true;
    st.detail = isElevated
        ? QStringLiteral("Running as Administrator (can automate elevated & normal windows).")
        : QStringLiteral("Running as Standard User (can automate normal windows; elevated windows blocked by UIPI).");
#else
    st.supported = true;
    st.detail = QStringLiteral("Standard user session.");
#endif
    return st;
}

CapabilityReport CapabilityChecker::probeAll()
{
    CapabilityReport report;
    report.screenCapture = probeScreenCapture();
    report.mouseControl = probeMouseControl();
    report.keyboardControl = probeKeyboardControl();
    report.clipboardAccess = probeClipboardAccess();
    report.uiaBackground = probeUiaBackground();
    report.parallelDesktop = probeParallelDesktop();
    report.processElevation = probeProcessElevation();
    return report;
}

} // namespace masiauto
