#include "masiauto/capture/screen_capturer.hpp"
#include "masiauto/core/agent_tool_router.hpp"
#include "masiauto/office/office_automator.hpp"
#include "masiauto/platform/com_inspector.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

using namespace masiauto;

class TestVisualVerification : public QObject {
    Q_OBJECT

private slots:
    void testGenerateHumanVerifiableArtifacts()
    {
        const QString outDir = QCoreApplication::applicationDirPath() + QStringLiteral("/verification_artifacts");
        QDir().mkpath(outDir);
        const QString nativeOutDir = QDir::toNativeSeparators(outDir);

        qInfo().noquote() << "\n============================================================";
        qInfo().noquote() << "MasiAuto Human-Verifiable Artifacts Directory:";
        qInfo().noquote() << "  " << nativeOutDir;
        qInfo().noquote() << "============================================================";

        AgentToolRouter router;

        // 1. Real Excel .xlsx artifact via AgentToolRouter (QXlsx)
        if (OfficeAutomator::isXlsxFileSupported()) {
            const QString xlsxPath = outDir + QStringLiteral("/excel_agent_output.xlsx");
            const QJsonArray salesRows = {
                QJsonArray{ QStringLiteral("Code"), QStringLiteral("Item"), QStringLiteral("Price"), QStringLiteral("Qty"), QStringLiteral("Status") },
                QJsonArray{ 101, QStringLiteral("Engineering Laptop"), 45000000, 2, true },
                QJsonArray{ 102, QStringLiteral("4K Monitor"), 18500000, 3, true },
                QJsonArray{ 103, QStringLiteral("Wireless Mouse"), 1200000, 5, false },
                QJsonArray{ QStringLiteral("TOTAL"), QString(), QStringLiteral("=SUM(C2:C4)"), QStringLiteral("=SUM(D2:D4)"), QJsonValue() }
            };
            const QJsonObject wRes = router.executeTool(
                QStringLiteral("xlsx_write_range"),
                QJsonObject{
                    { QStringLiteral("filePath"), xlsxPath },
                    { QStringLiteral("sheetName"), QStringLiteral("SalesReport") },
                    { QStringLiteral("rows"), salesRows }
                });
            QVERIFY2(wRes.value(QStringLiteral("ok")).toBool(), qPrintable(wRes.value(QStringLiteral("error")).toString()));

            const QJsonArray metaRows = {
                QJsonArray{ QStringLiteral("GeneratedBy"), QStringLiteral("MasiAuto AgentToolRouter") },
                QJsonArray{ QStringLiteral("TimestampUTC"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate) }
            };
            QVERIFY(router.executeTool(
                QStringLiteral("xlsx_write_range"),
                QJsonObject{
                    { QStringLiteral("filePath"), xlsxPath },
                    { QStringLiteral("sheetName"), QStringLiteral("Metadata") },
                    { QStringLiteral("rows"), metaRows }
                }).value(QStringLiteral("ok")).toBool());

            QVERIFY(QFileInfo::exists(xlsxPath));
            qInfo().noquote() << "[ARTIFACT] Excel (QXlsx):" << QDir::toNativeSeparators(xlsxPath);
        }

#ifdef _WIN32
        // 2. Live Excel COM artifact on disk (if Microsoft Excel is installed)
        if (OfficeAutomator::isExcelComAvailable()) {
            const QString liveXlsx = outDir + QStringLiteral("/excel_live_com_output.xlsx");
            OfficeAutomator excel;
            if (excel.openExcelWorkbook(liveXlsx, false, false)) {
                QJsonArray rows;
                rows.append(QJsonArray{ QStringLiteral("Product"), QStringLiteral("UnitCost"), QStringLiteral("Tax10Pct") });
                rows.append(QJsonArray{ QStringLiteral("Server Node"), 1200.0, QStringLiteral("=B2*0.1") });
                rows.append(QJsonArray{ QStringLiteral("SSD 2TB"), 250.0, QStringLiteral("=B3*0.1") });
                QVERIFY(excel.excelWriteRangeJson(QString(), QStringLiteral("A1"), rows));
                QVERIFY(excel.excelSaveWorkbook());
                excel.closeExcel(true);
                QVERIFY(QFileInfo::exists(liveXlsx));
                qInfo().noquote() << "[ARTIFACT] Excel (Live COM):" << QDir::toNativeSeparators(liveXlsx);
            }
        }

        // 3. Live Word COM artifact on disk (if Microsoft Word is installed)
        if (OfficeAutomator::isWordComAvailable()) {
            const QString liveDocx = outDir + QStringLiteral("/word_live_com_output.docx");
            OfficeAutomator word;
            if (word.openWordDocument(liveDocx, false)) {
                QVERIFY(word.wordAppendParagraph(QStringLiteral("MasiAuto Verification Report")));
                QVERIFY(word.wordAppendParagraph(QStringLiteral("Status: DRAFT_PLACEHOLDER")));
                QVERIFY(word.wordReplaceText(QStringLiteral("DRAFT_PLACEHOLDER"), QStringLiteral("VERIFIED_OK")));
                QVERIFY(word.wordSaveDocument());
                word.closeWord(true);
                QVERIFY(QFileInfo::exists(liveDocx));
                qInfo().noquote() << "[ARTIFACT] Word (Live COM):" << QDir::toNativeSeparators(liveDocx);
            }
        }

        // 4. Auto-discover a non-Office COM server from Registry, inspect its ITypeInfo tree, and execute commands
        const QJsonArray discovered = ComInspector::discoverProgIds(QStringLiteral("WScript.Shell"), 10);
        QVERIFY2(!discovered.isEmpty(), "Expected WScript.Shell in Windows Registry");
        const QString chosenProgId = discovered.at(0).toObject().value(QStringLiteral("progId")).toString();
        qInfo().noquote() << "[COM DISCOVERY] Auto-selected non-Office ProgID:" << chosenProgId;

        const QJsonObject tree = ComInspector::inspectProgIdTree(chosenProgId, 1, 60);
        QVERIFY2(tree.value(QStringLiteral("ok")).toBool(), qPrintable(tree.value(QStringLiteral("error")).toString()));
        qInfo().noquote() << "[COM TYPEINFO] Interface:" << tree.value(QStringLiteral("interfaceName")).toString()
                          << "| Properties:" << tree.value(QStringLiteral("properties")).toArray().size()
                          << "| Methods:" << tree.value(QStringLiteral("methods")).toArray().size();

        const QJsonArray comSteps = {
            QJsonObject{ { QStringLiteral("op"), QStringLiteral("createInstance") },
                         { QStringLiteral("progId"), chosenProgId } },
            QJsonObject{ { QStringLiteral("op"), QStringLiteral("get") },
                         { QStringLiteral("path"), QStringLiteral("CurrentDirectory") },
                         { QStringLiteral("saveAs"), QStringLiteral("cwd") } },
            QJsonObject{ { QStringLiteral("op"), QStringLiteral("call") },
                         { QStringLiteral("path"), QStringLiteral("ExpandEnvironmentStrings") },
                         { QStringLiteral("args"), QJsonArray{ QStringLiteral("%COMPUTERNAME% / %OS%") } },
                         { QStringLiteral("saveAs"), QStringLiteral("envInfo") } },
            QJsonObject{ { QStringLiteral("op"), QStringLiteral("close") }, { QStringLiteral("quit"), false } }
        };
        const QJsonObject batchRes = router.executeTool(
            QStringLiteral("com_execute_batch"),
            QJsonObject{ { QStringLiteral("steps"), comSteps } });
        QVERIFY2(batchRes.value(QStringLiteral("ok")).toBool(),
                 qPrintable(batchRes.value(QStringLiteral("error")).toString()));

        const QJsonObject vars = batchRes.value(QStringLiteral("data")).toObject().value(QStringLiteral("variables")).toObject();
        qInfo().noquote() << "[COM EXEC] CurrentDirectory:" << vars.value(QStringLiteral("cwd")).toString();
        qInfo().noquote() << "[COM EXEC] Expanded Env:" << vars.value(QStringLiteral("envInfo")).toString();

        // Save full COM discovery + ITypeInfo + execution dump to disk for inspection
        QJsonObject dump;
        dump.insert(QStringLiteral("discoveredProgIds"), discovered);
        dump.insert(QStringLiteral("chosenProgId"), chosenProgId);
        dump.insert(QStringLiteral("typeInfoTree"), tree);
        dump.insert(QStringLiteral("batchExecution"), batchRes);

        const QString jsonDumpPath = outDir + QStringLiteral("/com_discovery_and_execution.json");
        QFile dumpFile(jsonDumpPath);
        QVERIFY(dumpFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
        dumpFile.write(QJsonDocument(dump).toJson(QJsonDocument::Indented));
        dumpFile.close();
        qInfo().noquote() << "[ARTIFACT] COM JSON Dump:" << QDir::toNativeSeparators(jsonDumpPath);
#endif

        // 5. Desktop screenshot artifact
        ScreenCapturer cap;
        const QImage img = cap.captureScreen(-1);
        if (!img.isNull()) {
            const QString shotPath = outDir + QStringLiteral("/desktop_snapshot.png");
            QVERIFY(img.save(shotPath, "PNG"));
            qInfo().noquote() << "[ARTIFACT] Desktop Screenshot:" << QDir::toNativeSeparators(shotPath);
        }
    }
};

QTEST_MAIN(TestVisualVerification)
#include "test_visual_verification.moc"
