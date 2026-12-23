#include "masiauto/platform/win_parallel_desktop.hpp"
#include "masiauto/platform/win_uia_backend.hpp"

#include <functional>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 0x00000002
#endif
#endif

namespace masiauto {

#ifdef _WIN32
namespace {

QString formatWinError(DWORD err)
{
    if (err == 0) {
        return QStringLiteral("No error");
    }
    wchar_t* buf = nullptr;
    const DWORD len = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr,
        err,
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPWSTR>(&buf),
        0,
        nullptr);
    QString msg;
    if (len > 0 && buf) {
        msg = QString::fromWCharArray(buf, static_cast<int>(len)).trimmed();
        LocalFree(buf);
    } else {
        msg = QStringLiteral("Win32 error %1").arg(err);
    }
    return QStringLiteral("%1 (code %2)").arg(msg).arg(err);
}

template <typename Fn>
bool runOnDesktopThread(HDESK hDesk, Fn&& fn, QString* outError = nullptr)
{
    bool ok = false;
    QString err;
    std::thread worker([&]() {
        if (!SetThreadDesktop(hDesk)) {
            err = QStringLiteral("SetThreadDesktop failed: %1").arg(formatWinError(GetLastError()));
            ok = false;
            return;
        }
        ok = fn();
    });
    worker.join();
    if (outError && !err.isEmpty()) {
        *outError = err;
    }
    return ok;
}

struct WindowMatch {
    QString titleContains;
    HWND hwnd = nullptr;
};

BOOL CALLBACK enumWindowsMatchProc(HWND hwnd, LPARAM lParam)
{
    auto* match = reinterpret_cast<WindowMatch*>(lParam);
    if (!IsWindowVisible(hwnd)) {
        return TRUE;
    }
    wchar_t title[512] = {};
    if (GetWindowTextW(hwnd, title, 511) > 0) {
        const QString titleStr = QString::fromWCharArray(title);
        if (match->titleContains.isEmpty() ||
            titleStr.contains(match->titleContains, Qt::CaseInsensitive)) {
            match->hwnd = hwnd;
            return FALSE;
        }
    }
    return TRUE;
}

BOOL CALLBACK enumChildTextTargetProc(HWND hwnd, LPARAM lParam)
{
    auto* outChild = reinterpret_cast<HWND*>(lParam);
    wchar_t cls[128] = {};
    if (GetClassNameW(hwnd, cls, 127) > 0) {
        const QString clsStr = QString::fromWCharArray(cls);
        if (clsStr.contains(QStringLiteral("Edit"), Qt::CaseInsensitive) ||
            clsStr.contains(QStringLiteral("RichEdit"), Qt::CaseInsensitive)) {
            *outChild = hwnd;
            return FALSE;
        }
    }
    return TRUE;
}

bool sendTextOnCurrentDesktop(const QString& titleContains, const QString& text, QString* outError)
{
    WindowMatch match;
    match.titleContains = titleContains;
    EnumWindows(enumWindowsMatchProc, reinterpret_cast<LPARAM>(&match));
    if (!match.hwnd) {
        if (outError) {
            *outError = QStringLiteral("No visible window matching '%1' found on parallel desktop.").arg(titleContains);
        }
        return false;
    }

    HWND targetHwnd = match.hwnd;
    HWND childEdit = nullptr;
    EnumChildWindows(match.hwnd, enumChildTextTargetProc, reinterpret_cast<LPARAM>(&childEdit));
    if (childEdit) {
        targetHwnd = childEdit;
    }

    const ushort* utf16 = text.utf16();
    for (int i = 0; i < text.length(); ++i) {
        if (!PostMessageW(targetHwnd, WM_CHAR, static_cast<WPARAM>(utf16[i]), 1)) {
            if (outError) {
                *outError = QStringLiteral("PostMessageW(WM_CHAR) failed: %1").arg(formatWinError(GetLastError()));
            }
            return false;
        }
    }
    return true;
}

} // namespace
#endif

WinParallelDesktop::~WinParallelDesktop()
{
    close();
}

bool WinParallelDesktop::create(const QString& desktopName)
{
#ifdef _WIN32
    close();
    m_desktopName = desktopName;
    m_lastError.clear();

    const ACCESS_MASK access = DESKTOP_CREATEWINDOW | DESKTOP_ENUMERATE |
                               DESKTOP_WRITEOBJECTS | DESKTOP_READOBJECTS |
                               DESKTOP_SWITCHDESKTOP | GENERIC_ALL;

    HDESK hDesk = CreateDesktopW(
        reinterpret_cast<const wchar_t*>(desktopName.utf16()),
        nullptr,
        nullptr,
        0,
        access,
        nullptr);

    if (!hDesk) {
        const DWORD err = GetLastError();
        m_lastError = QStringLiteral("CreateDesktopW('%1') failed: %2")
                          .arg(desktopName, formatWinError(err));
        return false;
    }

    HANDLE hJob = CreateJobObjectW(nullptr, nullptr);
    if (hJob) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli{};
        jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!SetInformationJobObject(hJob, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli))) {
            CloseHandle(hJob);
            hJob = nullptr;
        }
    }

    m_hDesk = hDesk;
    m_hJob = hJob;
    return true;
#else
    Q_UNUSED(desktopName);
    m_lastError = QStringLiteral("WinParallelDesktop is only supported on Windows.");
    return false;
#endif
}

void WinParallelDesktop::close()
{
#ifdef _WIN32
    terminateLaunchedProcesses();
    if (m_hDesk) {
        CloseDesktop(static_cast<HDESK>(m_hDesk));
        m_hDesk = nullptr;
    }
    if (m_hJob) {
        CloseHandle(static_cast<HANDLE>(m_hJob));
        m_hJob = nullptr;
    }
#endif
}

bool WinParallelDesktop::isOpen() const
{
    return m_hDesk != nullptr;
}

bool WinParallelDesktop::launchProcess(const QString& commandLine, uint32_t* outPid)
{
#ifdef _WIN32
    if (!m_hDesk) {
        m_lastError = QStringLiteral("Parallel desktop is not open.");
        return false;
    }

    QString desktopPath = QStringLiteral("WinSta0\\") + m_desktopName;
    std::vector<wchar_t> desktopBuf(static_cast<size_t>(desktopPath.length()) + 1, 0);
    desktopPath.toWCharArray(desktopBuf.data());

    std::vector<wchar_t> cmdBuf(static_cast<size_t>(commandLine.length()) + 1, 0);
    commandLine.toWCharArray(cmdBuf.data());

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.lpDesktop = desktopBuf.data();

    PROCESS_INFORMATION pi{};
    const DWORD creationFlags = CREATE_NEW_CONSOLE | CREATE_SUSPENDED;
    const BOOL ok = CreateProcessW(
        nullptr,
        cmdBuf.data(),
        nullptr,
        nullptr,
        FALSE,
        creationFlags,
        nullptr,
        nullptr,
        &si,
        &pi);

    if (!ok) {
        m_lastError = QStringLiteral("CreateProcessW('%1') on '%2' failed: %3")
                          .arg(commandLine, desktopPath, formatWinError(GetLastError()));
        return false;
    }

    if (m_hJob) {
        AssignProcessToJobObject(static_cast<HANDLE>(m_hJob), pi.hProcess);
    }
    ResumeThread(pi.hThread);

    m_launchedPids.push_back(static_cast<uint32_t>(pi.dwProcessId));
    if (outPid) {
        *outPid = static_cast<uint32_t>(pi.dwProcessId);
    }

    // Wait briefly until the process initializes its message loop
    WaitForInputIdle(pi.hProcess, 2000);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
#else
    Q_UNUSED(commandLine);
    Q_UNUSED(outPid);
    return false;
#endif
}

void WinParallelDesktop::terminateLaunchedProcesses()
{
#ifdef _WIN32
    if (m_hJob) {
        TerminateJobObject(static_cast<HANDLE>(m_hJob), 0);
    }

    std::vector<DWORD> pidsToKill;
    pidsToKill.reserve(m_launchedPids.size() + 4);
    for (uint32_t pid : m_launchedPids) {
        if (pid != 0) {
            pidsToKill.push_back(static_cast<DWORD>(pid));
        }
    }

    // Also sweep any windows currently alive on this parallel desktop (catches child/aliased processes)
    if (m_hDesk) {
        const DWORD selfPid = GetCurrentProcessId();
        struct PidCollector {
            std::vector<DWORD>* pids;
            DWORD selfPid;
        } col{ &pidsToKill, selfPid };

        EnumDesktopWindows(static_cast<HDESK>(m_hDesk), [](HWND hwnd, LPARAM lParam) -> BOOL {
            auto* c = reinterpret_cast<PidCollector*>(lParam);
            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            if (pid != 0 && pid != c->selfPid) {
                if (std::find(c->pids->begin(), c->pids->end(), pid) == c->pids->end()) {
                    c->pids->push_back(pid);
                }
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&col));
    }

    for (DWORD pid : pidsToKill) {
        HANDLE hProc = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid);
        if (hProc) {
            TerminateProcess(hProc, 0);
            WaitForSingleObject(hProc, 3000);
            CloseHandle(hProc);
        }
    }
    m_launchedPids.clear();
#endif
}

QStringList WinParallelDesktop::listWindowTitles() const
{
    QStringList titles;
#ifdef _WIN32
    if (!m_hDesk) {
        return titles;
    }

    struct Collector {
        QStringList* list;
    } col{ &titles };

    EnumDesktopWindows(static_cast<HDESK>(m_hDesk), [](HWND hwnd, LPARAM lParam) -> BOOL {
        auto* c = reinterpret_cast<Collector*>(lParam);
        if (IsWindowVisible(hwnd)) {
            wchar_t buf[512] = {};
            if (GetWindowTextW(hwnd, buf, 511) > 0) {
                c->list->append(QString::fromWCharArray(buf));
            }
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&col));
#endif
    return titles;
}

bool WinParallelDesktop::sendTextToWindow(const QString& titleContains, const QString& text)
{
#ifdef _WIN32
    if (!m_hDesk) {
        m_lastError = QStringLiteral("Parallel desktop is not open.");
        return false;
    }

    QString threadErr;
    const bool ok = runOnDesktopThread(static_cast<HDESK>(m_hDesk), [&]() -> bool {
        return sendTextOnCurrentDesktop(titleContains, text, &m_lastError);
    }, &threadErr);

    if (!threadErr.isEmpty()) {
        m_lastError = threadErr;
    }
    return ok;
#else
    Q_UNUSED(titleContains);
    Q_UNUSED(text);
    return false;
#endif
}

bool WinParallelDesktop::clickElementInWindow(const QString& titleContains, const QString& elementNameOrId)
{
#ifdef _WIN32
    if (!m_hDesk) {
        m_lastError = QStringLiteral("Parallel desktop is not open.");
        return false;
    }

    QString threadErr;
    const bool ok = runOnDesktopThread(static_cast<HDESK>(m_hDesk), [&]() -> bool {
        WindowMatch match;
        match.titleContains = titleContains;
        EnumWindows(enumWindowsMatchProc, reinterpret_cast<LPARAM>(&match));
        if (!match.hwnd) {
            m_lastError = QStringLiteral("No visible window matching '%1' found on parallel desktop.").arg(titleContains);
            return false;
        }

        UiaTargetInfo target;
        target.nativeWindowHandle = reinterpret_cast<qint64>(match.hwnd);
        target.automationId = elementNameOrId;
        target.elementName = elementNameOrId;

        WinUiaBackend uia;
        if (uia.invokeTarget(target)) {
            return true;
        }

        // Fallback: try matching by elementName only
        target.automationId.clear();
        if (uia.invokeTarget(target)) {
            return true;
        }

        m_lastError = QStringLiteral("UIA could not invoke '%1' inside '%2' on parallel desktop.")
                          .arg(elementNameOrId, titleContains);
        return false;
    }, &threadErr);

    if (!threadErr.isEmpty()) {
        m_lastError = threadErr;
    }
    return ok;
#else
    Q_UNUSED(titleContains);
    Q_UNUSED(elementNameOrId);
    return false;
#endif
}

bool WinParallelDesktop::setTextInWindow(const QString& titleContains,
                                         const QString& elementNameOrId,
                                         const QString& text)
{
#ifdef _WIN32
    if (!m_hDesk) {
        m_lastError = QStringLiteral("Parallel desktop is not open.");
        return false;
    }

    QString threadErr;
    const bool ok = runOnDesktopThread(static_cast<HDESK>(m_hDesk), [&]() -> bool {
        WindowMatch match;
        match.titleContains = titleContains;
        EnumWindows(enumWindowsMatchProc, reinterpret_cast<LPARAM>(&match));
        if (!match.hwnd) {
            m_lastError = QStringLiteral("No visible window matching '%1' found on parallel desktop.").arg(titleContains);
            return false;
        }

        UiaTargetInfo target;
        target.nativeWindowHandle = reinterpret_cast<qint64>(match.hwnd);
        target.automationId = elementNameOrId;
        target.elementName = elementNameOrId;

        WinUiaBackend uia;
        if (uia.setTargetText(target, text)) {
            return true;
        }

        target.automationId.clear();
        if (uia.setTargetText(target, text)) {
            return true;
        }

        // Fallback to direct Edit control WM_CHAR on parallel desktop
        return sendTextOnCurrentDesktop(titleContains, text, &m_lastError);
    }, &threadErr);

    if (!threadErr.isEmpty()) {
        m_lastError = threadErr;
    }
    return ok;
#else
    Q_UNUSED(titleContains);
    Q_UNUSED(elementNameOrId);
    Q_UNUSED(text);
    return false;
#endif
}

QImage WinParallelDesktop::captureWindowImage(const QString& titleContains) const
{
    QImage result;
#ifdef _WIN32
    if (!m_hDesk) {
        return result;
    }

    runOnDesktopThread(static_cast<HDESK>(m_hDesk), [&]() -> bool {
        WindowMatch match;
        match.titleContains = titleContains;
        EnumWindows(enumWindowsMatchProc, reinterpret_cast<LPARAM>(&match));
        if (!match.hwnd) {
            return false;
        }

        RECT rc{};
        if (!GetWindowRect(match.hwnd, &rc)) {
            return false;
        }
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        if (w <= 0 || h <= 0) {
            return false;
        }

        HDC screenDc = GetDC(nullptr);
        if (!screenDc) {
            return false;
        }
        HDC memDc = CreateCompatibleDC(screenDc);
        HBITMAP hBmp = memDc ? CreateCompatibleBitmap(screenDc, w, h) : nullptr;
        if (!memDc || !hBmp) {
            if (hBmp) DeleteObject(hBmp);
            if (memDc) DeleteDC(memDc);
            ReleaseDC(nullptr, screenDc);
            return false;
        }

        HGDIOBJ oldObj = SelectObject(memDc, hBmp);

        BOOL printed = PrintWindow(match.hwnd, memDc, PW_RENDERFULLCONTENT);
        if (!printed) {
            printed = PrintWindow(match.hwnd, memDc, 0);
        }

        if (printed) {
            BITMAPINFO bmi{};
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = w;
            bmi.bmiHeader.biHeight = -h; // top-down
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;

            QImage img(w, h, QImage::Format_ARGB32);
            if (GetDIBits(memDc, hBmp, 0, static_cast<UINT>(h), img.bits(), &bmi, DIB_RGB_COLORS)) {
                result = img;
            }
        }

        SelectObject(memDc, oldObj);
        DeleteObject(hBmp);
        DeleteDC(memDc);
        ReleaseDC(nullptr, screenDc);
        return !result.isNull();
    });
#else
    Q_UNUSED(titleContains);
#endif
    return result;
}

} // namespace masiauto
