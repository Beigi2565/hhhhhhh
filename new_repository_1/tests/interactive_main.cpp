#include "masiauto/qml/masiauto_qml_bridge.hpp"

#ifdef _WIN32
#include "masiauto/platform/win_tray_icon.hpp"
#include <QGuiApplication>
#else
#include <QApplication>
#include <QIcon>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QSystemTrayIcon>
#endif

#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QWindow>

#ifndef _WIN32
namespace {
QIcon createStatusIcon(const QColor& color)
{
    QPixmap pix(32, 32);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(color);
    p.setPen(Qt::NoPen);
    p.drawEllipse(2, 2, 28, 28);
    return QIcon(pix);
}
} // namespace
#endif

int main(int argc, char* argv[])
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
#endif

#ifdef _WIN32
    QGuiApplication app(argc, argv);
#else
    QApplication app(argc, argv);
#endif
    app.setApplicationName(QStringLiteral("MasiAutoInteractiveTest"));
    app.setOrganizationName(QStringLiteral("MasiAuto"));
    app.setQuitOnLastWindowClosed(false);

    masiauto::MasiAutoQmlBridge bridge;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("masiAuto"), &bridge);

    const QUrl url(QStringLiteral("qrc:/interactive.qml"));
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreated,
        &app,
        [url](QObject* obj, const QUrl& objUrl) {
            if (!obj && url == objUrl) {
                QCoreApplication::exit(-1);
            }
        },
        Qt::QueuedConnection);

    engine.load(url);
    if (engine.rootObjects().isEmpty()) {
        return -1;
    }

    auto* mainWindow = qobject_cast<QWindow*>(engine.rootObjects().first());

#ifdef _WIN32
    // Native Win32 C++ System Tray from MasiAuto package (no Qt::Widgets dependency)
    masiauto::WinTrayIcon trayIcon;
    trayIcon.setOnShowRequested([mainWindow]() {
        if (mainWindow) {
            mainWindow->show();
            mainWindow->raise();
            mainWindow->requestActivate();
        }
    });
    trayIcon.setOnQuitRequested([]() {
        QCoreApplication::quit();
    });
    trayIcon.show(L"MasiAuto Desktop Automator - Idle");

    QObject::connect(&bridge, &masiauto::MasiAutoQmlBridge::activeChanged, &app, [&trayIcon, &bridge]() {
        trayIcon.setActive(bridge.isActive());
        const QString tip = QStringLiteral("MasiAuto - %1").arg(bridge.statusText());
        trayIcon.setTooltip(tip.toStdWString());
    });
#else
    QSystemTrayIcon trayIcon(createStatusIcon(QColor(QStringLiteral("#a6e3a1"))), &app);
    trayIcon.setToolTip(QStringLiteral("MasiAuto Desktop Automator - Idle"));

    QMenu trayMenu;
    QAction* showAction = trayMenu.addAction(QStringLiteral("Open MasiAuto Window"));
    QAction* quitAction = trayMenu.addAction(QStringLiteral("Quit MasiAuto"));

    QObject::connect(showAction, &QAction::triggered, &app, [mainWindow]() {
        if (mainWindow) {
            mainWindow->show();
            mainWindow->raise();
            mainWindow->requestActivate();
        }
    });
    QObject::connect(quitAction, &QAction::triggered, &app, &QCoreApplication::quit);
    trayIcon.setContextMenu(&trayMenu);

    QObject::connect(&trayIcon, &QSystemTrayIcon::activated, &app, [mainWindow](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::DoubleClick || reason == QSystemTrayIcon::Trigger) {
            if (mainWindow) {
                mainWindow->show();
                mainWindow->raise();
                mainWindow->requestActivate();
            }
        }
    });

    QObject::connect(&bridge, &masiauto::MasiAutoQmlBridge::activeChanged, &app, [&trayIcon, &bridge]() {
        const bool active = bridge.isActive();
        trayIcon.setIcon(createStatusIcon(QColor(active ? QStringLiteral("#f38ba8") : QStringLiteral("#a6e3a1"))));
        trayIcon.setToolTip(QStringLiteral("MasiAuto - %1").arg(bridge.statusText()));
    });

    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        trayIcon.show();
    }
#endif

    return app.exec();
}
