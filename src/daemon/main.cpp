// media-shared: the Media Share daemon. D-Bus activated, exits when idle.
#include "adaptor.h"
#include "airdropdbusbackend.h"
#include "airdroptransport.h"
#include "localsendtransport.h"
#include "notifier.h"
#include "receiveserverfactory.h"
#include "service.h"

#ifdef MEDIASHARE_WITH_QUICKSHARE
#include "quicksharetransport.h"
#endif

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QElapsedTimer>
#include <QLocale>
#include <QNetworkConfigurationManager>
#include <QSocketNotifier>
#include <QTimer>
#include <QTranslator>

#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace MediaShare;

static int sigFd[2] = { -1, -1 };

static void onSignal(int)
{
    const char c = 1;
    if (sigFd[0] >= 0 && write(sigFd[0], &c, 1) < 0) { }
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("org.mediashare"));
    app.setApplicationName(QStringLiteral("media-share"));

    // Notification texts come from the app's id-based catalogue. Without it (or without a
    // file for the locale) trId() falls back to the English text in the code.
    QTranslator translator;
    const QString translations = QStringLiteral("/usr/share/media-share/translations");
    if (translator.load(QLocale(), QStringLiteral("media-share"), QStringLiteral("-"), translations,
                        QStringLiteral(".qm"))
            || translator.load(QStringLiteral("media-share"), translations))
        app.installTranslator(&translator);

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        printf("media-shared: no session bus\n");
        return 1;
    }
    if (!bus.registerService(QStringLiteral("org.mediashare.MediaShare"))) {
        printf("media-shared: service name taken, another instance is running\n");
        return 1;
    }

    Settings settings(Settings::defaultDataDir());
    History history(settings.dataDir());
    Notifier notifier;
    TransportManager manager;

    auto *ls = new LocalSendTransport(settings.deviceName());
    QObject::connect(&settings, &Settings::changed, ls, [ls, &settings](const QString &key) {
        if (key == QLatin1String("deviceName"))
            ls->setAlias(settings.deviceName());
    });
    manager.addTransport(ls);
#ifdef MEDIASHARE_WITH_QUICKSHARE
    {
        auto *qs = new QuickShareTransport(settings.deviceName());
        qs->setSaveDir(settings.saveDir());
        QObject::connect(&settings, &Settings::changed, qs, [qs, &settings](const QString &key) {
            if (key == QLatin1String("saveDir"))
                qs->setSaveDir(settings.saveDir());
            else if (key == QLatin1String("deviceName"))
                qs->setDeviceName(settings.deviceName());
        });
        manager.addTransport(qs);
    }
#endif
    {
        // Optional AirDrop transport. The real session work happens in the privileged
        // add-on over the system bus; this is only its unprivileged client. It stays
        // off by default and reports "unavailable (missing-addon)" when the add-on is
        // not installed, so it is harmless on a plain device.
        auto *ad = new AirDropTransport(new AirDropDBusBackend);
        ad->setAlias(settings.deviceName());
        ad->setSaveDir(settings.saveDir());
        QObject::connect(&settings, &Settings::changed, ad, [ad, &settings](const QString &key) {
            if (key == QLatin1String("deviceName"))
                ad->setAlias(settings.deviceName());
            else if (key == QLatin1String("saveDir"))
                ad->setSaveDir(settings.saveDir());
        });
        manager.addTransport(ad);
    }

    Service service(&settings, &history, &notifier, &manager);
    // Only the freedesktop fallback reports actions this way; with Nemo notifications
    // the home screen calls Accept/Reject over D-Bus.
    QObject::connect(&notifier, &Notifier::accepted, &service,
                     [&service](const QString &id) { service.accept(id); });
    QObject::connect(&notifier, &Notifier::declined, &service,
                     [&service](const QString &id) { service.reject(id); });
    service.setLocalSendServer(createLocalSendReceiveServer(&settings, &service));
    new Adaptor(&service);
    if (!bus.registerObject(QStringLiteral("/org/mediashare/MediaShare"), &service)) {
        printf("media-shared: cannot register object\n");
        return 1;
    }

    // Connectivity changes: re-probe (Unavailable <-> Running happens by itself) and
    // let discovery re-join its multicast groups.
    QNetworkConfigurationManager net;
    QTimer netDebounce;
    netDebounce.setSingleShot(true);
    netDebounce.setInterval(1000);
    QObject::connect(&netDebounce, &QTimer::timeout, &service, &Service::refreshPeers);
    auto kick = [&netDebounce] { netDebounce.start(); };
    QObject::connect(&net, &QNetworkConfigurationManager::configurationChanged, &netDebounce, kick);
    QObject::connect(&net, &QNetworkConfigurationManager::onlineStateChanged, &netDebounce, kick);

    // Clean exit on SIGTERM/SIGINT.
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, sigFd) != 0) {
        perror("media-shared: signal socketpair");
        return 1;
    }
    QSocketNotifier sn(sigFd[1], QSocketNotifier::Read);
    QObject::connect(&sn, &QSocketNotifier::activated, &app, [&] {
        char buf[64];
        while (read(sigFd[1], buf, sizeof(buf)) > 0) { }
        sn.setEnabled(false);
        app.quit();
    });
    signal(SIGTERM, onSignal);
    signal(SIGINT, onSignal);

    QObject::connect(&service, &Service::quitRequested, &app, [&] {
        printf("media-shared: idle, exiting\n");
        fflush(stdout);
        app.quit();
    });

    service.init();
    printf("media-shared: started, data dir %s, receive mode %s\n", qPrintable(settings.dataDir()),
           qPrintable(settings.receiveMode()));
    fflush(stdout);

    const int rc = app.exec();
    // Nothing may offer Accept or Cancel for a daemon that is gone; results stay.
    service.shutdown();
    for (const QString &id : manager.protocolIds())
        manager.setProtocolEnabled(id, false);   // close sockets before the transports are destroyed
    // Stop is asynchronous towards add-ons (AirDrop radio/monitor): give it a bounded
    // moment to be delivered and answered so nothing is left running after exit.
    QElapsedTimer stopWait;
    stopWait.start();
    for (bool pending = true; pending && stopWait.elapsed() < 8000;) {
        pending = false;
        for (const QString &id : manager.protocolIds())
            if (manager.state(id) == TransportManager::Stopping
                || manager.state(id) == TransportManager::Starting)   // stops once started
                pending = true;
        if (pending)
            app.processEvents(QEventLoop::WaitForMoreEvents, 100);
    }
    signal(SIGTERM, SIG_DFL);
    signal(SIGINT, SIG_DFL);
    close(sigFd[0]);
    close(sigFd[1]);
    return rc;
}
