#pragma once

#include <QImage>
#include <QString>
#include <QStringList>
#include <cstdint>
#include <vector>

namespace masiauto {

class WinParallelDesktop {
public:
    WinParallelDesktop() = default;
    ~WinParallelDesktop();

    WinParallelDesktop(const WinParallelDesktop&) = delete;
    WinParallelDesktop& operator=(const WinParallelDesktop&) = delete;

    bool create(const QString& desktopName = QStringLiteral("MasiAutoParallelDesktop"));
    void close();
    bool isOpen() const;

    QString desktopName() const { return m_desktopName; }
    QString lastError() const { return m_lastError; }

    // Launches a process (e.g. "notepad.exe") inside this parallel desktop (invisible on main desktop)
    bool launchProcess(const QString& commandLine, uint32_t* outPid = nullptr);
    void terminateLaunchedProcesses();

    // Lists top-level window titles currently running inside this parallel desktop
    QStringList listWindowTitles() const;

    // Finds a window by title substring on the parallel desktop and sends text via background WM_CHAR
    bool sendTextToWindow(const QString& titleContains, const QString& text);

    // UIA + Win32 operations inside the parallel desktop (via SetThreadDesktop)
    bool clickElementInWindow(const QString& titleContains, const QString& elementNameOrId);
    bool setTextInWindow(const QString& titleContains, const QString& elementNameOrId, const QString& text);

    // Captures a window inside the parallel desktop via PrintWindow (proof without switching desktops)
    QImage captureWindowImage(const QString& titleContains) const;

private:
    QString m_desktopName;
    QString m_lastError;
    void* m_hDesk = nullptr; // HDESK
    void* m_hJob = nullptr;  // HANDLE (Job Object with KILL_ON_JOB_CLOSE)
    std::vector<uint32_t> m_launchedPids;
};

} // namespace masiauto
