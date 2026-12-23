#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QtQml>

#include "controllers/ChatController.h"
#include "models/ChatMessageModel.h"

static ChatController *s_chatController = nullptr;

static QObject *chatControllerProvider(QQmlEngine *engine, QJSEngine *scriptEngine)
{
    Q_UNUSED(engine)
    Q_UNUSED(scriptEngine)
    QQmlEngine::setObjectOwnership(s_chatController, QQmlEngine::CppOwnership);
    return s_chatController;
}

int main(int argc, char *argv[])
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Masi"));
    app.setOrganizationName(QStringLiteral("MasiChat"));
    app.setWindowIcon(QIcon(QStringLiteral(":/assets/icons/masi-orb.svg")));

    // Use Default style in Qt 5.15 so custom glassmorphic controls render identically
    // across Windows, macOS, Linux, Android, and iOS.
    QQuickStyle::setStyle(QStringLiteral("Default"));

    qmlRegisterSingletonType(QUrl(QStringLiteral("qrc:/qml/theme/Theme.qml")), "MasiChat", 1, 0, "Theme");
    qmlRegisterUncreatableType<ChatMessageModel>("MasiChat", 1, 0, "ChatMessageModel",
                                                 QStringLiteral("Managed by ChatController"));

    ChatController chatController;
    s_chatController = &chatController;
    qmlRegisterSingletonType<ChatController>("MasiChat", 1, 0, "ChatController", chatControllerProvider);

    QQmlApplicationEngine engine;
    const QUrl url(QStringLiteral("qrc:/qml/Main.qml"));
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreated,
        &app,
        [url](QObject *obj, const QUrl &objUrl) {
            if (!obj && url == objUrl)
                QCoreApplication::exit(-1);
        },
        Qt::QueuedConnection
    );

    engine.load(url);

    return app.exec();
}
