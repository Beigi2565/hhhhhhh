#include "masiauto/platform/com_automator.hpp"
#include "masiauto/platform/com_inspector.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

using namespace masiauto;

class TestComAndInspector : public QObject {
    Q_OBJECT

private slots:
    void testRegistryProgIdDiscovery()
    {
#ifdef _WIN32
        const QJsonArray allLimited = ComInspector::discoverProgIds(QString(), 15);
        QCOMPARE(allLimited.size(), 15);

        const QJsonArray scripting = ComInspector::discoverProgIds(QStringLiteral("Scripting"), 25);
        QVERIFY(!scripting.isEmpty());
        bool foundDict = false;
        for (const QJsonValue& v : scripting) {
            const QJsonObject obj = v.toObject();
            QVERIFY(!obj.value(QStringLiteral("progId")).toString().isEmpty());
            QVERIFY(!obj.value(QStringLiteral("clsid")).toString().isEmpty());
            if (obj.value(QStringLiteral("progId")).toString().startsWith(QLatin1String("Scripting.Dictionary"))) {
                foundDict = true;
            }
        }
        QVERIFY(foundDict);

        const QJsonArray none = ComInspector::discoverProgIds(QStringLiteral("MasiAuto_NoSuchCom_XYZ_999"), 10);
        QCOMPARE(none.size(), 0);
#else
        QSKIP("Windows COM Registry discovery test");
#endif
    }

    void testTypeInfoTreeAndSubPathInspection()
    {
#ifdef _WIN32
        const QJsonObject tree = ComInspector::inspectProgIdTree(
            QStringLiteral("Scripting.FileSystemObject"), 2, 80);
        QVERIFY2(tree.value(QStringLiteral("ok")).toBool(),
                 qPrintable(tree.value(QStringLiteral("error")).toString()));
        QVERIFY(!tree.value(QStringLiteral("interfaceName")).toString().isEmpty());
        QVERIFY(!tree.value(QStringLiteral("methods")).toArray().isEmpty());

        // Inspect live attached COM object at root and invalid sub-path
        ComAutomator com;
        QVERIFY(com.createInstance(QStringLiteral("Scripting.FileSystemObject"), false));
        const QJsonObject rootInfo = ComInspector::inspectPath(com, QString(), 50);
        QVERIFY(rootInfo.value(QStringLiteral("ok")).toBool());

        const QString tempNative = QDir::toNativeSeparators(QCoreApplication::applicationDirPath());
        const QJsonObject folderInfo = ComInspector::inspectPath(
            com, QStringLiteral("GetFolder(\"%1\")").arg(tempNative), 50);
        QVERIFY2(folderInfo.value(QStringLiteral("ok")).toBool(),
                 qPrintable(folderInfo.value(QStringLiteral("error")).toString()));
        QVERIFY(!folderInfo.value(QStringLiteral("properties")).toArray().isEmpty());

        const QJsonObject badPath = ComInspector::inspectPath(com, QStringLiteral("NonExistentMember"), 10);
        QVERIFY(!badPath.value(QStringLiteral("ok")).toBool());
        QVERIFY(!badPath.value(QStringLiteral("error")).toString().isEmpty());

        com.close(false);
#else
        QSKIP("Windows COM ITypeInfo tree test");
#endif
    }

    void testComBatchErrorHandlingAndVariables()
    {
#ifdef _WIN32
        ComAutomator com;
        const QJsonArray failingSteps = {
            QJsonObject{ { QStringLiteral("op"), QStringLiteral("createInstance") },
                         { QStringLiteral("progId"), QStringLiteral("Scripting.Dictionary") } },
            QJsonObject{ { QStringLiteral("op"), QStringLiteral("call") },
                         { QStringLiteral("path"), QStringLiteral("Add") },
                         { QStringLiteral("args"), QJsonArray{ QStringLiteral("a"), 123 } } },
            QJsonObject{ { QStringLiteral("op"), QStringLiteral("get") },
                         { QStringLiteral("path"), QStringLiteral("$missingVar.Count") } }
        };
        const QJsonObject res = com.executeBatch(failingSteps);
        QVERIFY(!res.value(QStringLiteral("ok")).toBool());
        QCOMPARE(res.value(QStringLiteral("failedStep")).toInt(), 2);
        QVERIFY(!res.value(QStringLiteral("error")).toString().isEmpty());
        com.close(false);

        // Verify launchAndAttach cleans up cleanly when process exits without registering ProgID
        QVERIFY(!com.launchAndAttach(QStringLiteral("cmd.exe"),
                                     { QStringLiteral("/c"), QStringLiteral("exit"), QStringLiteral("0") },
                                     QStringLiteral("MasiAuto.FakeProgId.999"),
                                     800,
                                     true));
        QVERIFY(!com.isAttached());
        QVERIFY(!com.lastError().isEmpty());
#else
        QSKIP("Windows COM batch error-handling test");
#endif
    }
};

QTEST_MAIN(TestComAndInspector)
#include "test_com_and_inspector.moc"
