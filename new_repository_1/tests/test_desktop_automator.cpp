#include "masiauto/browser/browser_automator.hpp"
#include "masiauto/capture/screen_capturer.hpp"
#include "masiauto/capture/screen_recorder.hpp"
#include "masiauto/core/agent_tool_router.hpp"
#include "masiauto/core/automation_engine.hpp"
#include "masiauto/diagnostics/capability_checker.hpp"
#include "masiauto/input/input_controller.hpp"
#include "masiauto/office/office_automator.hpp"
#include "masiauto/platform/com_automator.hpp"
#include "masiauto/platform/com_inspector.hpp"
#include "masiauto/platform/win_desktop_backend.hpp"
#include "masiauto/platform/win_parallel_desktop.hpp"
#include "masiauto/platform/win_uia_backend.hpp"
#include "masiauto/recording/action_player.hpp"
#include "masiauto/recording/action_recorder.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTest>
#include <QThread>
#include <atomic>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <oleauto.h>
#endif

using namespace masiauto;

class TestDesktopAutomator : public QObject {
    Q_OBJECT

private slots:
    void testCapabilityProbeAndReport()
    {
        const CapabilityReport report = CapabilityChecker::probeAll();
        qInfo().noquote() << "\n=== MasiAuto OS Capability Report ===\n"
                          << report.summaryText()
                          << "\n=====================================";

        QVERIFY(report.clipboardAccess.supported);
#ifdef _WIN32
        QVERIFY(report.screenCapture.supported);
        QVERIFY(report.mouseControl.supported);
        QVERIFY(report.keyboardControl.supported);
        if (WinUiaBackend::isUiaAvailable()) {
            QVERIFY(report.uiaBackground.supported);
        }
        QVERIFY(report.parallelDesktop.supported);
#endif
    }

    void testScreenCaptureAndSaveNextToExe()
    {
        QVERIFY(ScreenCapturer::screenCount() >= 1);

        const QRect geo = ScreenCapturer::screenGeometry(-1);
        QVERIFY(geo.isValid());
        QVERIFY(geo.width() > 0);
        QVERIFY(geo.height() > 0);

        ScreenCapturer capturer;
        const QImage img = capturer.captureScreen(-1);
        QVERIFY(!img.isNull());

        const QString outDir = QCoreApplication::applicationDirPath() + QStringLiteral("/screenshots");
        QDir().mkpath(outDir);

        const QString pngPath = outDir + QStringLiteral("/autotest_desktop.png");
        QVERIFY(img.save(pngPath, "PNG"));
        QVERIFY(QFileInfo::exists(pngPath));
        QVERIFY(QFileInfo(pngPath).size() > 0);

        const QByteArray jpeg = capturer.captureAsCompressed("JPEG", 75, -1);
        QVERIFY(!jpeg.isEmpty());
    }

    void testKeyMapping()
    {
#ifdef _WIN32
        QCOMPARE(WinDesktopBackend::toWinVirtualKey(KeyCode::A), static_cast<uint16_t>('A'));
        QCOMPARE(WinDesktopBackend::toWinVirtualKey(KeyCode::Num5), static_cast<uint16_t>('5'));
        QVERIFY(WinDesktopBackend::toWinVirtualKey(KeyCode::Ctrl) != 0);
        QVERIFY(WinDesktopBackend::toWinVirtualKey(KeyCode::Enter) != 0);
#else
        QSKIP("Windows-specific virtual key mapping test");
#endif
    }

    void testDesktopCursorMoveAndRestore()
    {
        InputController controller;
        if (!controller.isReady()) {
            QSKIP("Desktop backend not supported on this platform");
        }

        const QPoint originalPos = controller.cursorPosition();
#ifdef _WIN32
        const int targetX = GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN) / 2;
        const int targetY = GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN) / 2;
#else
        const QRect geo = ScreenCapturer::screenGeometry(-1);
        const int targetX = geo.x() + geo.width() / 2;
        const int targetY = geo.y() + geo.height() / 2;
#endif

        QVERIFY(controller.moveTo(targetX, targetY));
        QThread::msleep(60);

        const QPoint movedPos = controller.cursorPosition();
        QVERIFY(qAbs(movedPos.x() - targetX) <= 4);
        QVERIFY(qAbs(movedPos.y() - targetY) <= 4);

        // Restore original cursor position
        QVERIFY(controller.moveTo(originalPos.x(), originalPos.y()));
    }

    void testRecorderOptionsAndJsonSerialization()
    {
        ActionRecorder recorder;
        RecordingOptions opts;
        opts.mouseSampleRateHz = 20;
        opts.recordMouseMove = true;
        opts.captureUiaTargets = true;
        recorder.setOptions(opts);

        recorder.start(QStringLiteral("UnitTestSession"));
        QVERIFY(recorder.isRecording());

        RecordedEvent ev1;
        ev1.timestampMs = 50;
        ev1.type = RecordedEventType::MouseDown;
        ev1.position = QPoint(120, 240);
        ev1.mouseButton = MouseButton::Left;
        ev1.uiaTarget.windowTitle = QStringLiteral("Notepad");
        ev1.uiaTarget.automationId = QStringLiteral("15");
        recorder.appendManualEvent(ev1);

        RecordedEvent ev2;
        ev2.timestampMs = 150;
        ev2.type = RecordedEventType::TextInput;
        ev2.text = QStringLiteral("MasiAuto Test");
        recorder.appendManualEvent(ev2);

        const RecordedSession session = recorder.stop();
        QVERIFY(!recorder.isRecording());
        QVERIFY(session.events.size() >= 2);

        const QString jsonPath = QCoreApplication::applicationDirPath() + QStringLiteral("/recordings/unit_test.json");
        QVERIFY(session.saveToFile(jsonPath));

        bool loadedOk = false;
        const RecordedSession loaded = RecordedSession::loadFromFile(jsonPath, &loadedOk);
        QVERIFY(loadedOk);
        QCOMPARE(loaded.name, session.name);
        QCOMPARE(loaded.events.size(), session.events.size());
        QCOMPARE(loaded.events[0].uiaTarget.automationId, QStringLiteral("15"));
    }

    void testUiaPointInspection()
    {
#ifdef _WIN32
        if (!WinUiaBackend::isUiaAvailable()) {
            QSKIP("Windows UIA not available in this compiler/SDK build (MinGW 7.3.0)");
        }
        const QRect geo = ScreenCapturer::screenGeometry(-1);
        const UiaTargetInfo info = WinUiaBackend::inspectPoint(geo.x() + 10, geo.y() + 10);
        QVERIFY(info.isValid());
#else
        QSKIP("Windows UIA test");
#endif
    }

    void testAutomationEngineNativeFileTasks()
    {
        AutomationEngine engine;
        const QString testDir = QCoreApplication::applicationDirPath() + QStringLiteral("/engine_test_tmp");
        QVERIFY(engine.createFolder(testDir).success);

        const QString filePath = testDir + QStringLiteral("/sample.txt");
        QVERIFY(engine.writeTextFile(filePath, QStringLiteral("Hello MasiAuto World")).success);
        QVERIFY(engine.replaceTextInFile(filePath, QStringLiteral("MasiAuto"), QStringLiteral("Production")).success);

        QFile f(filePath);
        QVERIFY(f.open(QIODevice::ReadOnly | QIODevice::Text));
        const QString content = QString::fromUtf8(f.readAll());
        QCOMPARE(content, QStringLiteral("Hello Production World"));
    }

    void testBrowserSessionSerialization()
    {
        BrowserSession s;
        s.name = QStringLiteral("SearchWorkflow");
        s.profileDirectory = QStringLiteral("Profile 1");
        s.mouseSampleRateHz = 30;

        BrowserAction nav;
        nav.timestampMs = 10;
        nav.type = BrowserActionType::Navigate;
        nav.url = QStringLiteral("https://example.com");
        s.actions.push_back(nav);

        BrowserAction move;
        move.timestampMs = 45;
        move.type = BrowserActionType::MouseMove;
        move.x = 320;
        move.y = 240;
        s.actions.push_back(move);

        BrowserAction scroll;
        scroll.timestampMs = 120;
        scroll.type = BrowserActionType::Scroll;
        scroll.x = 320;
        scroll.y = 240;
        scroll.text = QStringLiteral("240");
        s.actions.push_back(scroll);

        BrowserAction shot;
        shot.timestampMs = 500;
        shot.type = BrowserActionType::Screenshot;
        s.actions.push_back(shot);

        const QString jsonPath = QCoreApplication::applicationDirPath() + QStringLiteral("/recordings/browser_unit.json");
        QVERIFY(s.saveToFile(jsonPath));

        bool ok = false;
        const BrowserSession loaded = BrowserSession::loadFromFile(jsonPath, &ok);
        QVERIFY(ok);
        QCOMPARE(loaded.profileDirectory, QStringLiteral("Profile 1"));
        QCOMPARE(loaded.mouseSampleRateHz, 30);
        QCOMPARE(loaded.actions.size(), static_cast<size_t>(4));
        QCOMPARE(loaded.actions[0].url, QStringLiteral("https://example.com"));
        QCOMPARE(loaded.actions[1].type, BrowserActionType::MouseMove);
        QCOMPARE(loaded.actions[1].x, 320);
        QCOMPARE(loaded.actions[2].type, BrowserActionType::Scroll);
        QCOMPARE(loaded.actions[2].text, QStringLiteral("240"));
    }

    void testParallelDesktopCleanup()
    {
#ifdef _WIN32
        WinParallelDesktop desk;
        QVERIFY2(desk.create(QStringLiteral("MasiAutoUnitTestDesktop")),
                 qPrintable(desk.lastError()));
        QVERIFY(desk.isOpen());

        uint32_t pid = 0;
        QVERIFY2(desk.launchProcess(QStringLiteral("notepad.exe"), &pid),
                 qPrintable(desk.lastError()));
        QVERIFY(pid != 0);

        QThread::msleep(600);
        desk.sendTextToWindow(QStringLiteral("Notepad"), QStringLiteral("Cleanup Verification"));

        desk.terminateLaunchedProcesses();
        desk.close();
        QVERIFY(!desk.isOpen());

        // Confirm the launched process has completely exited and is not lingering
        HANDLE hProc = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
        if (hProc) {
            const DWORD waitRes = WaitForSingleObject(hProc, 1000);
            CloseHandle(hProc);
            QCOMPARE(waitRes, static_cast<DWORD>(WAIT_OBJECT_0));
        }
#else
        QSKIP("Windows Parallel Desktop test");
#endif
    }

    void testUiaWindowDiscoveryAndStress()
    {
#ifdef _WIN32
        const auto windows = WinUiaBackend::listTopWindows(true);
        QVERIFY(!windows.empty());

        // Stress-test COM CacheRequest / FindAllBuildCache across 25 rapid iterations
        for (int iter = 0; iter < 25; ++iter) {
            const auto& win = windows[static_cast<size_t>(iter) % windows.size()];
            const auto elems = WinUiaBackend::inspectWindowElements(QString(), win.hwnd, true, 50);
            Q_UNUSED(elems);
        }

        const QJsonArray jsonArr = WinUiaBackend::inspectWindowElementsJson(
            QString(), windows.front().hwnd, true, 20);
        QVERIFY(jsonArr.size() <= 20);
#else
        QSKIP("Windows UIA window discovery stress test");
#endif
    }

    void testOfficeXlsxAndComStress()
    {
        const QString xlsxPath = QCoreApplication::applicationDirPath() + QStringLiteral("/office_test/sample.xlsx");
        if (OfficeAutomator::isXlsxFileSupported()) {
            QString err;
            QList<QVariantList> rows = {
                { QStringLiteral("AccountCode"), QStringLiteral("Amount"), QStringLiteral("Note") },
                { 1010, 250000.5, QStringLiteral("Invoice #1") },
                { 1020, 99000, QStringLiteral("Invoice #2") }
            };
            QVERIFY2(OfficeAutomator::xlsxWriteRange(xlsxPath, QStringLiteral("Ledger"), 1, 1, rows, &err),
                     qPrintable(err));

            const QStringList sheets = OfficeAutomator::xlsxListSheets(xlsxPath, &err);
            QVERIFY(sheets.contains(QStringLiteral("Ledger")));

            const QJsonArray readArr = OfficeAutomator::xlsxReadRangeJson(xlsxPath, QStringLiteral("Ledger"), 1, 1, 3, 3, &err);
            QCOMPARE(readArr.size(), 3);
            QCOMPARE(readArr.at(1).toArray().at(0).toInt(), 1010);

            // Stress test: 200-row batch write + 5 repeated read/write cycles
            const QString stressXlsx = QCoreApplication::applicationDirPath() + QStringLiteral("/office_test/stress_200.xlsx");
            QList<QVariantList> bigRows;
            bigRows.reserve(200);
            for (int r = 1; r <= 200; ++r) {
                bigRows.append({ r, QStringLiteral("Account_%1").arg(r), r * 125.5 });
            }
            for (int cycle = 0; cycle < 5; ++cycle) {
                QVERIFY2(OfficeAutomator::xlsxWriteRange(stressXlsx, QStringLiteral("Stress"), 1, 1, bigRows, &err),
                         qPrintable(err));
                const QJsonArray check = OfficeAutomator::xlsxReadRangeJson(stressXlsx, QStringLiteral("Stress"), 1, 1, 200, 3, &err);
                QCOMPARE(check.size(), 200);
                QCOMPARE(check.at(199).toArray().at(0).toInt(), 200);
            }
        }

#ifdef _WIN32
        // Verify COM availability probe never crashes even if Office is not installed
        const bool hasExcel = OfficeAutomator::isExcelComAvailable();
        const bool hasWord = OfficeAutomator::isWordComAvailable();
        qInfo() << "Excel COM available:" << hasExcel << "Word COM available:" << hasWord;

        if (hasExcel) {
            OfficeAutomator office;
            const QString comPath = QCoreApplication::applicationDirPath() + QStringLiteral("/office_test/com_test.xlsx");
            if (office.openExcelWorkbook(comPath, false, false)) {
                QJsonArray batch;
                batch.append(QJsonArray{ QStringLiteral("Code"), QStringLiteral("Total") });
                for (int r = 1; r <= 50; ++r) {
                    batch.append(QJsonArray{ 500 + r, r * 10.5 });
                }
                QVERIFY(office.excelWriteRangeJson(QString(), QStringLiteral("A1"), batch));

                const QJsonArray verifyArr = office.excelReadRangeJson(QString(), QStringLiteral("A1:B51"));
                QCOMPARE(verifyArr.size(), 51);
                QCOMPARE(verifyArr.at(50).toArray().at(0).toInt(), 550);
                office.closeExcel(true);
            }
        }
#endif
    }

    void testScreenRecorderAndStress()
    {
        const QString aviPath = QCoreApplication::applicationDirPath() + QStringLiteral("/recordings/stress_capture.avi");
        ScreenRecorder recorder;
        ScreenRecordingOptions opts;
        opts.fps = 10;
        opts.jpegQuality = 60;
        opts.maxWidth = 640;

        // Stress test 3 rapid start/stop cycles
        for (int cycle = 0; cycle < 3; ++cycle) {
            QVERIFY2(recorder.start(aviPath, opts), qPrintable(recorder.lastError()));
            QVERIFY(recorder.isRecording());
            QTest::qWait(280);
            QVERIFY(recorder.stop());
            QVERIFY(!recorder.isRecording());
            QVERIFY(recorder.frameCount() >= 1);
        }

        QFile f(aviPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray bytes = f.readAll();
        QVERIFY(bytes.size() > 256);
        QVERIFY(bytes.startsWith("RIFF"));
        QCOMPARE(bytes.mid(8, 4), QByteArray("AVI "));
        QVERIFY(bytes.contains("idx1"));
    }

    void testComAutomatorAndStress()
    {
#ifdef _WIN32
        QVERIFY(ComAutomator::isProgIdAvailable(QStringLiteral("Scripting.Dictionary")));

        ComAutomator com;
        QVERIFY2(com.createInstance(QStringLiteral("Scripting.Dictionary"), false),
                 qPrintable(com.lastError()));
        QVERIFY(com.isAttached());

        com.call(QStringLiteral("Add"), { QStringLiteral("k1"), QStringLiteral("MasiAutoCOM") });
        QCOMPARE(com.getProperty(QStringLiteral("Count")).toInt(), 1);
        QCOMPARE(com.root().getProperty(QStringLiteral("Item"), { QStringLiteral("k1") }).toString(),
                 QStringLiteral("MasiAutoCOM"));
        com.close(false);
        QVERIFY(!com.isAttached());

        // Stress test 50 rapid create/invoke/close cycles for zero COM leaks
        for (int i = 0; i < 50; ++i) {
            ComAutomator iterCom;
            QVERIFY(iterCom.createInstance(QStringLiteral("Scripting.Dictionary"), false));
            iterCom.call(QStringLiteral("Add"), { QStringLiteral("idx"), i });
            QCOMPARE(iterCom.getProperty(QStringLiteral("Count")).toInt(), 1);
            iterCom.close(false);
        }
#else
        QSKIP("Windows COM Automator stress test");
#endif
    }

    void testAutomationEngineFileSystemTools()
    {
        AutomationEngine engine;
        const QString rootDir = QCoreApplication::applicationDirPath() + QStringLiteral("/fs_tool_sim");
        engine.deletePath(rootDir, true);

        QVERIFY(engine.createFolder(rootDir + QStringLiteral("/nested")).success);
        const QString txtPath = rootDir + QStringLiteral("/nested/notes.txt");
        QVERIFY(engine.writeTextFile(txtPath, QStringLiteral("Line1\nLine2\n")).success);
        QVERIFY(engine.writeTextFile(txtPath, QStringLiteral("Line3"), true).success);

        const TaskResult readRes = engine.readTextFile(txtPath);
        QVERIFY(readRes.success);
        QCOMPARE(readRes.data.value(QStringLiteral("content")).toString(),
                 QStringLiteral("Line1\nLine2\nLine3"));
        QVERIFY(!readRes.data.value(QStringLiteral("truncated")).toBool());

        const TaskResult infoRes = engine.pathInfo(txtPath);
        QVERIFY(infoRes.success);
        QVERIFY(infoRes.data.value(QStringLiteral("exists")).toBool());
        QVERIFY(infoRes.data.value(QStringLiteral("isFile")).toBool());
        QCOMPARE(infoRes.data.value(QStringLiteral("suffix")).toString(), QStringLiteral("txt"));

        const QString copiedPath = rootDir + QStringLiteral("/notes_copy.txt");
        QVERIFY(engine.copyFile(txtPath, copiedPath, true).success);

        const TaskResult listRes = engine.listDirectory(rootDir, true, { QStringLiteral("*.txt") });
        QVERIFY(listRes.success);
        QCOMPARE(listRes.data.value(QStringLiteral("count")).toInt(), 2);

        const QString movedPath = rootDir + QStringLiteral("/notes_moved.txt");
        QVERIFY(engine.moveFile(copiedPath, movedPath, true).success);
        QVERIFY(!engine.pathInfo(copiedPath).data.value(QStringLiteral("exists")).toBool());
        QVERIFY(engine.pathInfo(movedPath).data.value(QStringLiteral("exists")).toBool());

        QVERIFY(engine.deletePath(rootDir, true).success);
        QVERIFY(!engine.pathInfo(rootDir).data.value(QStringLiteral("exists")).toBool());
    }

    void testExcelWorkflowSimulation()
    {
        if (!OfficeAutomator::isXlsxFileSupported()) {
            QSKIP("QXlsx disabled in this build");
        }

        const QString simDir = QCoreApplication::applicationDirPath() + QStringLiteral("/excel_sim");
        QDir(simDir).removeRecursively();
        QDir().mkpath(simDir);
        const QString xlsxPath = simDir + QStringLiteral("/agent_ledger_sim.xlsx");

        QString err;
        // 1. Simulate LLM writing multi-sheet workbook with mixed types & formula
        const QList<QVariantList> invoiceRows = {
            { QStringLiteral("ID"), QStringLiteral("Customer"), QStringLiteral("Amount"), QStringLiteral("Paid") },
            { 1, QStringLiteral("Acme Corp"), 1250.75, true },
            { 2, QStringLiteral("Sample Corp (Üñîçødé)"), 3400.0, false },
            { 3, QStringLiteral("Beta LLC"), 890.25, true },
            { QStringLiteral("TOTAL"), QString(), QStringLiteral("=SUM(C2:C4)"), QVariant() }
        };
        QVERIFY2(OfficeAutomator::xlsxWriteRange(xlsxPath, QStringLiteral("Invoices"), 1, 1, invoiceRows, &err),
                 qPrintable(err));

        const QList<QVariantList> summaryRows = {
            { QStringLiteral("Metric"), QStringLiteral("Value") },
            { QStringLiteral("Currency"), QStringLiteral("IRR/USD") },
            { QStringLiteral("RowCount"), 3 }
        };
        QVERIFY2(OfficeAutomator::xlsxWriteRange(xlsxPath, QStringLiteral("Summary"), 1, 1, summaryRows, &err),
                 qPrintable(err));

        // 2. Simulate LLM updating a single cell
        QVERIFY2(OfficeAutomator::xlsxWriteCell(xlsxPath, QStringLiteral("Invoices"), 3, 4, true, &err),
                 qPrintable(err));

        // 3. Simulate LLM discovering sheets & dimensions dynamically
        const QStringList sheets = OfficeAutomator::xlsxListSheets(xlsxPath, &err);
        QVERIFY(sheets.contains(QStringLiteral("Invoices")));
        QVERIFY(sheets.contains(QStringLiteral("Summary")));

        int rows = 0, cols = 0;
        QVERIFY2(OfficeAutomator::xlsxGetSheetDimensions(xlsxPath, QStringLiteral("Invoices"), &rows, &cols, &err),
                 qPrintable(err));
        QCOMPARE(rows, 5);
        QCOMPARE(cols, 4);

        // 4. Read back and verify exact data & Unicode preservation
        const QJsonArray readBack = OfficeAutomator::xlsxReadRangeJson(xlsxPath, QStringLiteral("Invoices"), 1, 1, rows, cols, &err);
        QCOMPARE(readBack.size(), 5);
        QCOMPARE(readBack.at(1).toArray().at(1).toString(), QStringLiteral("Acme Corp"));
        QCOMPARE(readBack.at(1).toArray().at(2).toDouble(), 1250.75);
        QCOMPARE(readBack.at(2).toArray().at(1).toString(), QStringLiteral("Sample Corp (Üñîçødé)"));
        QCOMPARE(readBack.at(2).toArray().at(3).toBool(), true);
        QCOMPARE(readBack.at(4).toArray().at(2).toString(), QStringLiteral("=SUM(C2:C4)"));

        // 5. Negative tests: missing sheet & missing file
        QVERIFY(!OfficeAutomator::xlsxGetSheetDimensions(xlsxPath, QStringLiteral("NoSuchSheet"), &rows, &cols, &err));
        QVERIFY(!err.isEmpty());
        QVERIFY(OfficeAutomator::xlsxListSheets(simDir + QStringLiteral("/missing.xlsx"), &err).isEmpty());
        QVERIFY(!err.isEmpty());

        QDir(simDir).removeRecursively();
    }

    void testComMultiServerAndMockSimulation()
    {
#ifdef _WIN32
        // Part A: Real built-in Windows COM servers (no external software needed)
        QVERIFY(!ComAutomator::isProgIdAvailable(QStringLiteral("MasiAuto.NonExistent.Server.999")));

        if (ComAutomator::isProgIdAvailable(QStringLiteral("Scripting.FileSystemObject"))) {
            ComAutomator fso;
            QVERIFY2(fso.createInstance(QStringLiteral("Scripting.FileSystemObject"), false),
                     qPrintable(fso.lastError()));
            const QString tmpDir = QDir::toNativeSeparators(QCoreApplication::applicationDirPath());
            QVERIFY(fso.call(QStringLiteral("FolderExists"), { tmpDir }).toBool());
            ComObject folder = fso.root().callObjectMethod(QStringLiteral("GetFolder"), { tmpDir });
            QVERIFY(folder.isValid());
            QVERIFY(!folder.getProperty(QStringLiteral("Name")).toString().isEmpty());
            fso.close(false);
        }

        if (ComAutomator::isProgIdAvailable(QStringLiteral("WScript.Shell"))) {
            ComAutomator shell;
            QVERIFY2(shell.createInstance(QStringLiteral("WScript.Shell"), false),
                     qPrintable(shell.lastError()));
            const QString expanded = shell.call(QStringLiteral("ExpandEnvironmentStrings"),
                                                { QStringLiteral("%SystemRoot%") }).toString();
            QVERIFY(!expanded.isEmpty());
            QVERIFY(!expanded.contains(QStringLiteral("%SystemRoot%")));
            shell.close(false);
        }

        // Part B: In-process Mock IDispatch COM server (simulates AutoCAD / CAD / App COM model)
        class MockDocDispatch final : public IDispatch {
        public:
            std::atomic<ULONG> refs{1};
            QString docName = QStringLiteral("Drawing1.dwg");
            QString lastCommand;

            HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
            {
                if (!ppv) return E_POINTER;
                if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IDispatch)) {
                    *ppv = static_cast<IDispatch*>(this);
                    AddRef();
                    return S_OK;
                }
                *ppv = nullptr;
                return E_NOINTERFACE;
            }
            ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
            ULONG STDMETHODCALLTYPE Release() override
            {
                const ULONG r = --refs;
                if (r == 0) delete this;
                return r;
            }
            HRESULT STDMETHODCALLTYPE GetTypeInfoCount(UINT* pctinfo) override
            {
                if (pctinfo) *pctinfo = 0;
                return S_OK;
            }
            HRESULT STDMETHODCALLTYPE GetTypeInfo(UINT, LCID, ITypeInfo**) override { return E_NOTIMPL; }
            HRESULT STDMETHODCALLTYPE GetIDsOfNames(REFIID, LPOLESTR* rgszNames, UINT cNames, LCID, DISPID* rgDispId) override
            {
                if (cNames == 0 || !rgszNames || !rgDispId) return E_INVALIDARG;
                const wchar_t* name = rgszNames[0];
                if (_wcsicmp(name, L"Name") == 0) { rgDispId[0] = 1; return S_OK; }
                if (_wcsicmp(name, L"SendCommand") == 0) { rgDispId[0] = 2; return S_OK; }
                if (_wcsicmp(name, L"GetCoordinates") == 0) { rgDispId[0] = 3; return S_OK; }
                return DISP_E_UNKNOWNNAME;
            }
            HRESULT STDMETHODCALLTYPE Invoke(DISPID id, REFIID, LCID, WORD wFlags, DISPPARAMS* dp,
                                             VARIANT* res, EXCEPINFO*, UINT*) override
            {
                if (id == 1) {
                    if ((wFlags & DISPATCH_PROPERTYPUT) && dp && dp->cArgs >= 1) {
                        if (dp->rgvarg[0].vt == VT_BSTR && dp->rgvarg[0].bstrVal) {
                            docName = QString::fromWCharArray(dp->rgvarg[0].bstrVal);
                        }
                        return S_OK;
                    }
                    if (res) {
                        res->vt = VT_BSTR;
                        res->bstrVal = SysAllocString(reinterpret_cast<const wchar_t*>(docName.utf16()));
                    }
                    return S_OK;
                }
                if (id == 2 && dp && dp->cArgs >= 1) {
                    if (dp->rgvarg[0].vt == VT_BSTR && dp->rgvarg[0].bstrVal) {
                        lastCommand = QString::fromWCharArray(dp->rgvarg[0].bstrVal);
                    }
                    if (res) {
                        res->vt = VT_BOOL;
                        res->boolVal = VARIANT_TRUE;
                    }
                    return S_OK;
                }
                if (id == 3 && res) {
                    SAFEARRAYBOUND b{ 3, 0 };
                    SAFEARRAY* psa = SafeArrayCreate(VT_R8, 1, &b);
                    double vals[3] = { 10.5, 20.25, 0.0 };
                    for (LONG i = 0; i < 3; ++i) {
                        SafeArrayPutElement(psa, &i, &vals[i]);
                    }
                    res->vt = VT_ARRAY | VT_R8;
                    res->parray = psa;
                    return S_OK;
                }
                return DISP_E_MEMBERNOTFOUND;
            }
        };

        class MockAppDispatch final : public IDispatch {
        public:
            std::atomic<ULONG> refs{1};
            bool visible = false;
            bool quitCalled = false;
            MockDocDispatch* doc = new MockDocDispatch();

            ~MockAppDispatch() { doc->Release(); }

            HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
            {
                if (!ppv) return E_POINTER;
                if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IDispatch)) {
                    *ppv = static_cast<IDispatch*>(this);
                    AddRef();
                    return S_OK;
                }
                *ppv = nullptr;
                return E_NOINTERFACE;
            }
            ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
            ULONG STDMETHODCALLTYPE Release() override
            {
                const ULONG r = --refs;
                if (r == 0) delete this;
                return r;
            }
            HRESULT STDMETHODCALLTYPE GetTypeInfoCount(UINT* pctinfo) override
            {
                if (pctinfo) *pctinfo = 0;
                return S_OK;
            }
            HRESULT STDMETHODCALLTYPE GetTypeInfo(UINT, LCID, ITypeInfo**) override { return E_NOTIMPL; }
            HRESULT STDMETHODCALLTYPE GetIDsOfNames(REFIID, LPOLESTR* rgszNames, UINT cNames, LCID, DISPID* rgDispId) override
            {
                if (cNames == 0 || !rgszNames || !rgDispId) return E_INVALIDARG;
                const wchar_t* name = rgszNames[0];
                if (_wcsicmp(name, L"Visible") == 0) { rgDispId[0] = 1; return S_OK; }
                if (_wcsicmp(name, L"ActiveDocument") == 0) { rgDispId[0] = 2; return S_OK; }
                if (_wcsicmp(name, L"Quit") == 0) { rgDispId[0] = 3; return S_OK; }
                return DISP_E_UNKNOWNNAME;
            }
            HRESULT STDMETHODCALLTYPE Invoke(DISPID id, REFIID, LCID, WORD wFlags, DISPPARAMS* dp,
                                             VARIANT* res, EXCEPINFO*, UINT*) override
            {
                if (id == 1) {
                    if ((wFlags & DISPATCH_PROPERTYPUT) && dp && dp->cArgs >= 1) {
                        visible = (dp->rgvarg[0].boolVal != VARIANT_FALSE);
                        return S_OK;
                    }
                    if (res) {
                        res->vt = VT_BOOL;
                        res->boolVal = visible ? VARIANT_TRUE : VARIANT_FALSE;
                    }
                    return S_OK;
                }
                if (id == 2 && res) {
                    doc->AddRef();
                    res->vt = VT_DISPATCH;
                    res->pdispVal = doc;
                    return S_OK;
                }
                if (id == 3) {
                    quitCalled = true;
                    return S_OK;
                }
                return DISP_E_MEMBERNOTFOUND;
            }
        };

        auto* rawApp = new MockAppDispatch();
        ComObject app(rawApp, false); // takes ownership of initial ref=1
        QVERIFY(app.isValid());
        QVERIFY(app.setProperty(QStringLiteral("Visible"), true));
        QCOMPARE(app.getProperty(QStringLiteral("Visible")).toBool(), true);

        ComObject activeDoc = app.getObjectProperty(QStringLiteral("ActiveDocument"));
        QVERIFY(activeDoc.isValid());
        QCOMPARE(activeDoc.getProperty(QStringLiteral("Name")).toString(), QStringLiteral("Drawing1.dwg"));
        QVERIFY(activeDoc.setProperty(QStringLiteral("Name"), QStringLiteral("FloorPlan.dwg")));
        QCOMPARE(activeDoc.getProperty(QStringLiteral("Name")).toString(), QStringLiteral("FloorPlan.dwg"));

        QVERIFY(activeDoc.callMethod(QStringLiteral("SendCommand"), { QStringLiteral("_LINE 0,0 100,100 ") }).toBool());
        QCOMPARE(rawApp->doc->lastCommand, QStringLiteral("_LINE 0,0 100,100 "));

        const QVariantList coords = activeDoc.callMethod(QStringLiteral("GetCoordinates")).toList();
        QCOMPARE(coords.size(), 3);
        QCOMPARE(coords.at(0).toDouble(), 10.5);
        QCOMPARE(coords.at(1).toDouble(), 20.25);

        activeDoc.reset();
        app.callMethod(QStringLiteral("Quit"));
        QVERIFY(rawApp->quitCalled);
        app.reset();
#else
        QSKIP("Windows COM multi-server & mock IDispatch simulation test");
#endif
    }

    void testComInspectorAndAgentToolRouter()
    {
        QVERIFY(!AgentToolRouter::toolSchemas().isEmpty());

        AgentToolRouter router;
        const QString workDir = QCoreApplication::applicationDirPath() + QStringLiteral("/router_sim");
        router.executeTool(QStringLiteral("fs_delete_path"),
                           QJsonObject{ { QStringLiteral("path"), workDir }, { QStringLiteral("recursive"), true } });

        // 1. FileSystem via AgentToolRouter
        const QString filePath = workDir + QStringLiteral("/hello.txt");
        const QJsonObject writeRes = router.executeTool(
            QStringLiteral("fs_write_file"),
            QJsonObject{ { QStringLiteral("path"), filePath }, { QStringLiteral("content"), QStringLiteral("AgentReady") } });
        QVERIFY(writeRes.value(QStringLiteral("ok")).toBool());

        const QJsonObject readRes = router.executeTool(
            QStringLiteral("fs_read_file"),
            QJsonObject{ { QStringLiteral("path"), filePath } });
        QVERIFY(readRes.value(QStringLiteral("ok")).toBool());
        QCOMPARE(readRes.value(QStringLiteral("data")).toObject().value(QStringLiteral("content")).toString(),
                 QStringLiteral("AgentReady"));

        // 2. Excel via AgentToolRouter
        if (OfficeAutomator::isXlsxFileSupported()) {
            const QString xlsxPath = workDir + QStringLiteral("/router.xlsx");
            const QJsonArray rows = {
                QJsonArray{ QStringLiteral("Item"), QStringLiteral("Qty") },
                QJsonArray{ QStringLiteral("Bolt"), 42 }
            };
            QVERIFY(router.executeTool(
                QStringLiteral("xlsx_write_range"),
                QJsonObject{
                    { QStringLiteral("filePath"), xlsxPath },
                    { QStringLiteral("sheetName"), QStringLiteral("Stock") },
                    { QStringLiteral("rows"), rows }
                }).value(QStringLiteral("ok")).toBool());

            const QJsonObject dimRes = router.executeTool(
                QStringLiteral("xlsx_get_dimensions"),
                QJsonObject{ { QStringLiteral("filePath"), xlsxPath }, { QStringLiteral("sheetName"), QStringLiteral("Stock") } });
            QVERIFY(dimRes.value(QStringLiteral("ok")).toBool());
            QCOMPARE(dimRes.value(QStringLiteral("data")).toObject().value(QStringLiteral("rows")).toInt(), 2);
            QCOMPARE(dimRes.value(QStringLiteral("data")).toObject().value(QStringLiteral("cols")).toInt(), 2);
        }

#ifdef _WIN32
        // 3. OLE/COM Object Viewer: Registry ProgID discovery
        const QJsonObject discRes = router.executeTool(
            QStringLiteral("com_discover_progids"),
            QJsonObject{ { QStringLiteral("filter"), QStringLiteral("Scripting") }, { QStringLiteral("maxResults"), 30 } });
        QVERIFY(discRes.value(QStringLiteral("ok")).toBool());
        QVERIFY(discRes.value(QStringLiteral("data")).toObject().value(QStringLiteral("count")).toInt() >= 1);

        // 4. OLE/COM Object Viewer: ITypeInfo tree inspection
        const QJsonObject inspRes = router.executeTool(
            QStringLiteral("com_inspect_progid"),
            QJsonObject{ { QStringLiteral("progId"), QStringLiteral("Scripting.FileSystemObject") }, { QStringLiteral("maxDepth"), 1 } });
        QVERIFY2(inspRes.value(QStringLiteral("ok")).toBool(),
                 qPrintable(inspRes.value(QStringLiteral("error")).toString()));
        const QJsonObject inspData = inspRes.value(QStringLiteral("data")).toObject();
        QVERIFY(!inspData.value(QStringLiteral("methods")).toArray().isEmpty());

        // 5. Generic COM batch execution + indexed dotted path + $var handles
        const QString nativeDir = QDir::toNativeSeparators(workDir);
        const QJsonArray steps = {
            QJsonObject{ { QStringLiteral("op"), QStringLiteral("createInstance") },
                         { QStringLiteral("progId"), QStringLiteral("Scripting.FileSystemObject") } },
            QJsonObject{ { QStringLiteral("op"), QStringLiteral("callObject") },
                         { QStringLiteral("path"), QStringLiteral("GetFolder") },
                         { QStringLiteral("args"), QJsonArray{ nativeDir } },
                         { QStringLiteral("saveAs"), QStringLiteral("$folder") } },
            QJsonObject{ { QStringLiteral("op"), QStringLiteral("get") },
                         { QStringLiteral("path"), QStringLiteral("$folder.Name") },
                         { QStringLiteral("saveAs"), QStringLiteral("folderName") } },
            QJsonObject{ { QStringLiteral("op"), QStringLiteral("get") },
                         { QStringLiteral("path"), QStringLiteral("GetFolder(\"%1\").Name").arg(nativeDir) },
                         { QStringLiteral("saveAs"), QStringLiteral("indexedName") } },
            QJsonObject{ { QStringLiteral("op"), QStringLiteral("close") }, { QStringLiteral("quit"), false } }
        };
        const QJsonObject batchRes = router.executeTool(
            QStringLiteral("com_execute_batch"),
            QJsonObject{ { QStringLiteral("steps"), steps } });
        QVERIFY2(batchRes.value(QStringLiteral("ok")).toBool(),
                 qPrintable(batchRes.value(QStringLiteral("error")).toString()));
        const QJsonObject vars = batchRes.value(QStringLiteral("data")).toObject().value(QStringLiteral("variables")).toObject();
        QCOMPARE(vars.value(QStringLiteral("folderName")).toString(), QStringLiteral("router_sim"));
        QCOMPARE(vars.value(QStringLiteral("indexedName")).toString(), QStringLiteral("router_sim"));
#endif

        router.executeTool(QStringLiteral("fs_delete_path"),
                           QJsonObject{ { QStringLiteral("path"), workDir }, { QStringLiteral("recursive"), true } });
    }
};

QTEST_MAIN(TestDesktopAutomator)
#include "test_desktop_automator.moc"
