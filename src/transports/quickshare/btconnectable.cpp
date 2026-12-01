#include "btconnectable.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>

#include <cstdio>

#ifdef QUICKSHARE_HAVE_DBUS
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#endif

namespace MediaShare {
namespace QuickShare {

static const char Service[] = "org.mediashare.Bluetooth";
static const char Path[] = "/org/mediashare/Bluetooth";
static const char Iface[] = "org.mediashare.Bluetooth1";

QString btConnectableReasonFromProbe(const QByteArray &json, int minApiVersion)
{
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isObject())
        return QStringLiteral("the Bluetooth helper gave an unreadable answer");
    const QJsonObject o = doc.object();
    const int version = o.value(QStringLiteral("apiVersion")).toInt();
    if (version < minApiVersion)
        return QStringLiteral("the Bluetooth helper has an incompatible version");
    if (!o.value(QStringLiteral("available")).toBool()) {
        const QString text = o.value(QStringLiteral("reasonText")).toString();
        return text.isEmpty() ? QStringLiteral("the Bluetooth helper sees no adapter") : text;
    }
    return QString();
}

bool btP2pJoinFromProbe(const QByteArray &json)
{
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isObject())
        return false;
    const QJsonObject o = doc.object();
    return o.value(QStringLiteral("apiVersion")).toInt() >= 5
           && o.value(QStringLiteral("p2pJoin")).toBool();
}

BtConnectable::BtConnectable(QObject *parent) : QObject(parent) {}

BtConnectable::~BtConnectable()
{
    release();
}

#ifdef QUICKSHARE_HAVE_DBUS

namespace {

struct ProbeCache {
    qint64 cachedAt = 0;
    bool noBus = false;
    bool callFailed = false;
    bool serviceMissing = false;
    QString errorMessage;
    QByteArray json;
};

ProbeCache g_probeCache;

const ProbeCache &queryProbe()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (g_probeCache.cachedAt && now - g_probeCache.cachedAt < 5000)
        return g_probeCache;

    ProbeCache c;
    c.cachedAt = now;
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        c.noBus = true;
    } else {
        QDBusMessage m = QDBusMessage::createMethodCall(QLatin1String(Service), QLatin1String(Path),
                                                        QLatin1String(Iface), QStringLiteral("Probe"));
        const QDBusMessage r = bus.call(m, QDBus::Block, 3000);
        if (r.type() == QDBusMessage::ErrorMessage) {
            c.callFailed = true;
            const QDBusError err(r);
            c.serviceMissing = err.type() == QDBusError::ServiceUnknown
                               || err.type() == QDBusError::NoReply;
            c.errorMessage = err.message();
        } else if (!r.arguments().isEmpty()) {
            c.json = r.arguments().at(0).toString().toUtf8();
        }
    }
    g_probeCache = c;
    return g_probeCache;
}

} // namespace

QString btAddonUnavailableReason(int minApiVersion, const QString &missingMessage)
{
    const ProbeCache &c = queryProbe();
    if (c.noBus)
        return QStringLiteral("no system D-Bus");
    if (c.callFailed)
        return missingMessage;
    const QJsonDocument doc = QJsonDocument::fromJson(c.json);
    if (!doc.isObject() || doc.object().value(QStringLiteral("apiVersion")).toInt() < minApiVersion)
        return missingMessage;
    return QString();
}

bool btAddonSupportsP2pJoin()
{
    const ProbeCache &c = queryProbe();
    return !c.noBus && !c.callFailed && btP2pJoinFromProbe(c.json);
}

QString BtConnectable::unavailableReason()
{
    const ProbeCache &c = queryProbe();
    if (c.noBus)
        return QStringLiteral("no system D-Bus");
    if (c.callFailed) {
        return c.serviceMissing
                   ? QStringLiteral("needs the Media Share Bluetooth add-on to receive over Bluetooth")
                   : QStringLiteral("Bluetooth helper: ") + c.errorMessage;
    }
    return btConnectableReasonFromProbe(c.json, 1);
}

void BtConnectable::acquire()
{
    if (m_held)
        return;
    QDBusMessage m = QDBusMessage::createMethodCall(QLatin1String(Service), QLatin1String(Path),
                                                    QLatin1String(Iface), QStringLiteral("AcquireConnectable"));
    QDBusPendingCall call = QDBusConnection::systemBus().asyncCall(m, 5000);
    m_held = true;
    auto *w = new QDBusPendingCallWatcher(call, this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *watcher) {
        QDBusPendingReply<> r = *watcher;
        if (r.isError()) {
            m_held = false;
            g_probeCache.cachedAt = 0;
            printf("quickshare: Bluetooth helper refused: %s\n", qPrintable(r.error().message()));
            fflush(stdout);
        }
        watcher->deleteLater();
    });
}

void BtConnectable::release()
{
    if (!m_held)
        return;
    m_held = false;
    QDBusMessage m = QDBusMessage::createMethodCall(QLatin1String(Service), QLatin1String(Path),
                                                    QLatin1String(Iface), QStringLiteral("ReleaseConnectable"));
    QDBusConnection::systemBus().asyncCall(m, 3000);
}

#else

QString btAddonUnavailableReason(int, const QString &) { return QStringLiteral("built without D-Bus"); }
bool btAddonSupportsP2pJoin() { return false; }
QString BtConnectable::unavailableReason() { return QStringLiteral("built without D-Bus support"); }
void BtConnectable::acquire() {}
void BtConnectable::release() {}

#endif

} // namespace QuickShare
} // namespace MediaShare
