#include "masiauto/browser/browser_automator.hpp"
#include "masiauto/core/agent_tool_router.hpp"
#include "masiauto/office/office_automator.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

using namespace masiauto;

class TestAgentRouterAndOffice : public QObject {
    Q_OBJECT

private slots:
    void testToolSchemasAndNegativeInputs()
    {
        const QJsonArray schemas = AgentToolRouter::toolSchemas();
        QVERIFY(schemas.size() >= 10);
        for (const QJsonValue& v : schemas) {
            const QJsonObject s = v.toObject();
            QVERIFY(!s.value(QStringLiteral("name")).toString().isEmpty());
            QVERIFY(!s.value(QStringLiteral("description")).toString().isEmpty());
            QVERIFY(s.value(QStringLiteral("parameters")).isObject());
        }

        AgentToolRouter router;

        // Unknown tool
        const QJsonObject unknown = router.executeTool(QStringLiteral("nonexistent_tool"), QJsonObject());
        QVERIFY(!unknown.value(QStringLiteral("ok")).toBool());
        QVERIFY(!unknown.value(QStringLiteral("error")).toString().isEmpty());

        // Missing file read
        const QJsonObject missingRead = router.executeTool(
            QStringLiteral("fs_read_file"),
            QJsonObject{ { QStringLiteral("path"), QCoreApplication::applicationDirPath() + QStringLiteral("/no_such_file_999.txt") } });
        QVERIFY(!missingRead.value(QStringLiteral("ok")).toBool());

        // Copy overwrite=false protection
        const QString dir = QCoreApplication::applicationDirPath() + QStringLiteral("/router_edge_tmp");
        router.executeTool(QStringLiteral("fs_delete_path"), QJsonObject{ { QStringLiteral("path"), dir }, { QStringLiteral("recursive"), true } });
        const QString f1 = dir + QStringLiteral("/a.txt");
        const QString f2 = dir + QStringLiteral("/b.txt");
        QVERIFY(router.executeTool(QStringLiteral("fs_write_file"), QJsonObject{ { QStringLiteral("path"), f1 }, { QStringLiteral("content"), QStringLiteral("A") } }).value(QStringLiteral("ok")).toBool());
        QVERIFY(router.executeTool(QStringLiteral("fs_write_file"), QJsonObject{ { QStringLiteral("path"), f2 }, { QStringLiteral("content"), QStringLiteral("B") } }).value(QStringLiteral("ok")).toBool());
        QVERIFY(!router.executeTool(QStringLiteral("fs_copy_file"),
                                    QJsonObject{ { QStringLiteral("srcPath"), f1 }, { QStringLiteral("dstPath"), f2 }, { QStringLiteral("overwrite"), false } })
                     .value(QStringLiteral("ok")).toBool());

        // OS probe tools
        QVERIFY(router.executeTool(QStringLiteral("os_capabilities"), QJsonObject()).value(QStringLiteral("ok")).toBool());
        QVERIFY(router.executeTool(QStringLiteral("os_list_windows"), QJsonObject()).value(QStringLiteral("ok")).toBool());

        router.executeTool(QStringLiteral("fs_delete_path"), QJsonObject{ { QStringLiteral("path"), dir }, { QStringLiteral("recursive"), true } });
    }

    void testLiveExcelAndWordComRoundtrip()
    {
#ifdef _WIN32
        const QString outDir = QCoreApplication::applicationDirPath() + QStringLiteral("/live_office_tmp");
        QDir(outDir).removeRecursively();
        QDir().mkpath(outDir);

        if (OfficeAutomator::isExcelComAvailable()) {
            OfficeAutomator excel;
            const QString xlsPath = outDir + QStringLiteral("/live_excel.xlsx");
            QVERIFY2(excel.openExcelWorkbook(xlsPath, false, false), qPrintable(excel.lastError()));
            QVERIFY(excel.isExcelOpen());

            const QStringList sheets = excel.excelListSheets();
            QVERIFY(!sheets.isEmpty());

            QVERIFY(excel.excelWriteCell(QString(), QStringLiteral("A1"), QStringLiteral("AgentKey")));
            QVERIFY(excel.excelWriteCell(QString(), QStringLiteral("B1"), 987.5));
            QCOMPARE(excel.excelReadCell(QString(), QStringLiteral("A1")).toString(), QStringLiteral("AgentKey"));
            QCOMPARE(excel.excelReadCell(QString(), QStringLiteral("B1")).toDouble(), 987.5);

            // Missing sheet must fail and populate lastError()
            QVERIFY(!excel.excelWriteCell(QStringLiteral("NoSuchSheet_999"), QStringLiteral("A1"), 1));
            QVERIFY(!excel.lastError().isEmpty());

            QVERIFY(excel.excelSaveWorkbook());
            excel.closeExcel(false);
            QVERIFY(!excel.isExcelOpen());
        } else {
            qInfo() << "Skipping live Excel COM roundtrip (Excel not installed)";
        }

        if (OfficeAutomator::isWordComAvailable()) {
            OfficeAutomator word;
            const QString docPath = outDir + QStringLiteral("/live_word.docx");
            QVERIFY2(word.openWordDocument(docPath, false), qPrintable(word.lastError()));
            QVERIFY(word.wordAppendParagraph(QStringLiteral("Hello MasiAuto Agent")));
            QVERIFY(word.wordReplaceText(QStringLiteral("MasiAuto"), QStringLiteral("Production")));
            const QString content = word.wordReadAllText();
            QVERIFY(content.contains(QStringLiteral("Hello Production Agent")));
            QVERIFY(word.wordSaveDocument());
            word.closeWord(false);
        } else {
            qInfo() << "Skipping live Word COM roundtrip (Word not installed)";
        }

        QDir(outDir).removeRecursively();
#else
        QSKIP("Windows live Office COM roundtrip test");
#endif
    }

    void testBrowserDiscovery()
    {
        const QString exe = BrowserAutomator::findBrowserExecutable();
        qInfo() << "Detected Chromium/Edge executable:" << exe;
        const auto profiles = BrowserAutomator::listProfiles();
        Q_UNUSED(profiles);
    }
};

QTEST_MAIN(TestAgentRouterAndOffice)
#include "test_agent_router_and_office.moc"
