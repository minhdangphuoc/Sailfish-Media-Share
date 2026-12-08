#include "wifigroupprovider.h"

#include "btconnectable.h"
#include <QHostAddress>

#include <cstdio>

#ifdef QUICKSHARE_HAVE_DBUS
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#endif

namespace MediaShare {
namespace QuickShare {

static void glog(const QString &text)
{
    printf("quickshare: wifi-direct: %s\n", qPrintable(text));
    fflush(stdout);
}

UpgradePath WifiGroupProvider::pathFor(const QString &ssid, const QString &passphrase, int frequencyMHz,
                                       const QString &address, quint16 port)
{
    UpgradePath p;
    p.medium = MediumWifiDirect;
    p.ssid = ssid;
    p.password = passphrase;
    p.port = port;
    p.frequency = frequencyMHz > 0 ? frequencyMHz : -1;
    p.gateway = address;
    p.supportsClientIntroductionAck = true;
    p.supportsDisablingEncryption = false;
    return p;
}

#ifdef QUICKSHARE_HAVE_DBUS

static const char Service[] = "org.mediashare.Bluetooth";
static const char Path[] = "/org/mediashare/Bluetooth";
static const char Iface[] = "org.mediashare.Bluetooth1";
static const int OfferTimeoutMs = 30000;     // the helper gives up after 25 s

WifiGroupProvider::WifiGroupProvider(QObject *parent) : UpgradeProvider(parent)
{
    // No D-Bus call here: the transport and the tests construct this.
    connect(&m_server, &QTcpServer::newConnection, this, [this] {
        while (m_server.hasPendingConnections())
            emit incomingSocket(m_server.nextPendingConnection());
    });
}

WifiGroupProvider::~WifiGroupProvider() { stop(); }

QString WifiGroupProvider::unavailableReason() const
{
    return btAddonUnavailableReason(3, QStringLiteral("needs the Media Share Bluetooth add-on (version 3)"));
}

bool WifiGroupProvider::offer(QString *err)
{
    if (m_busy) {
        *err = QStringLiteral("the Wi-Fi Direct group is used by another transfer");
        return false;
    }
    m_busy = true;
    const uint gen = ++m_gen;
    QDBusMessage m = QDBusMessage::createMethodCall(QLatin1String(Service), QLatin1String(Path),
                                                    QLatin1String(Iface), QStringLiteral("OfferWifi"));
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, OfferTimeoutMs), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, gen] {
        w->deleteLater();
        if (gen != m_gen)
            return;     // stop() or a newer offer() took over
        const QDBusMessage r = w->reply();
        if (r.type() == QDBusMessage::ErrorMessage) {
            m_busy = false;
            const QString reason = r.errorMessage().isEmpty() ? r.errorName() : r.errorMessage();
            glog(QStringLiteral("offer failed: %1").arg(reason));
            emit failed(reason);
            return;
        }
        const QVariantList a = r.arguments();
        if (a.size() < 5) {
            stop();
            emit failed(QStringLiteral("bad reply from the add-on"));
            return;
        }
        const QString ssid = a.at(1).toString();
        const QString pass = a.at(2).toString();
        const int freq = a.at(3).toInt();
        const QString address = a.at(4).toString();
        if (!m_server.listen(QHostAddress(address), 0) || m_server.serverPort() < 1024) {
            const QString why = m_server.errorString();
            stop();
            emit failed(QStringLiteral("cannot listen on %1: %2").arg(address, why));
            return;
        }
        glog(QStringLiteral("group %1 %2 MHz, listening on %3:%4").arg(ssid).arg(freq).arg(address)
                 .arg(m_server.serverPort()));
        emit ready(pathFor(ssid, pass, freq, address, m_server.serverPort()));
    });
    return true;
}

void WifiGroupProvider::stop()
{
    ++m_gen;
    m_server.close();
    if (!m_busy)
        return;
    m_busy = false;
    glog(QStringLiteral("release the group"));
    QDBusMessage m = QDBusMessage::createMethodCall(QLatin1String(Service), QLatin1String(Path),
                                                    QLatin1String(Iface), QStringLiteral("ReleaseWifiOffer"));
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 30000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w] {
        const QDBusMessage r = w->reply();
        if (r.type() == QDBusMessage::ErrorMessage)
            glog(QStringLiteral("ReleaseWifiOffer: %1: %2 (ignored)").arg(r.errorName(), r.errorMessage()));
        w->deleteLater();
    });
}

#else

WifiGroupProvider::WifiGroupProvider(QObject *parent) : UpgradeProvider(parent) {}
WifiGroupProvider::~WifiGroupProvider() {}
QString WifiGroupProvider::unavailableReason() const { return QStringLiteral("built without D-Bus"); }
bool WifiGroupProvider::offer(QString *err)
{
    *err = QStringLiteral("built without D-Bus");
    return false;
}
void WifiGroupProvider::stop() { m_server.close(); }

#endif

} // namespace QuickShare
} // namespace MediaShare
