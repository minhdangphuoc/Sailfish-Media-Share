#include <sailfishapp.h>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QQmlContext>
#include <QQuickView>
#include <QScopedPointer>
#include <QTranslator>
#include <QtQml>

#include "mediashareclient.h"
#include "uiservice.h"

// Launcher name, looked up by the home screen through X-MeeGo-Logical-Id in the desktop file.
//% "Media Share"
static const char *const launcherName = QT_TRID_NOOP("media_share-ap-name");

int main(int argc, char *argv[])
{
    QScopedPointer<QGuiApplication> app(SailfishApp::application(argc, argv));
    app->setApplicationName(QStringLiteral("media-share"));
    app->setOrganizationName(QStringLiteral("org.mediashare"));

    QTranslator translator;
    if (translator.load(QLocale(), QStringLiteral("media-share"), QStringLiteral("-"),
                        SailfishApp::pathTo(QStringLiteral("translations")).toLocalFile(),
                        QStringLiteral(".qm"))
            || translator.load(QStringLiteral("media-share"),
                               SailfishApp::pathTo(QStringLiteral("translations")).toLocalFile())) {
        app->installTranslator(&translator);
    }

    // File URLs given on the command line behave like the share plugin hand-off.
    QStringList cmdFiles;
    const QStringList args = app->arguments();
    for (int i = 1; i < args.count(); ++i) {
        if (!args.at(i).startsWith(QLatin1Char('-')))
            cmdFiles << args.at(i);
    }

    UiService uiService;
    if (!uiService.registerOnBus()) {
        QDBusMessage msg = QDBusMessage::createMethodCall(
                QStringLiteral("org.mediashare.ui"),
                QStringLiteral("/org/mediashare/ui"),
                QStringLiteral("org.mediashare.ui"),
                QStringLiteral("openFiles"));
        msg << QVariant::fromValue(cmdFiles);
        QDBusConnection::sessionBus().call(msg, QDBus::Block, 3000);
        return 0;
    }

    MediaShareClient client;
    QScopedPointer<QQuickView> view(SailfishApp::createView());

    view->rootContext()->setContextProperty(QStringLiteral("client"), &client);
    view->rootContext()->setContextProperty(QStringLiteral("uiService"), &uiService);
    view->rootContext()->setContextProperty(QStringLiteral("initialFiles"), cmdFiles);
    view->setSource(SailfishApp::pathTo(QStringLiteral("qml/media-share.qml")));
    view->show();

    // The daemon publishes the "Sent" result quietly while this window is in front
    QObject::connect(app.data(), &QGuiApplication::applicationStateChanged, &client,
                     [&client](Qt::ApplicationState state) {
        client.setUiActive(state == Qt::ApplicationActive);
    });
    client.setUiActive(app->applicationState() == Qt::ApplicationActive);

    client.start();
    return app->exec();
}
