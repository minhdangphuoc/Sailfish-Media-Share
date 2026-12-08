#include "airdropdbusbackend.h"

#include <QDBusConnection>
#include <QDBusError>
#include <QDBusInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>

namespace MediaShare {

namespace {

const char *kService = "org.mediashare.AirDrop";
const char *kPath = "/org/mediashare/AirDrop";
const char *kIface = "org.mediashare.AirDrop1";
const int kApiVersion = 1;
const qint64 kProbeTtlMs = 2000;
const int kProbeTimeoutMs = 3000;
// Start blocks until the radio and monitor are up; Send can wait on BLE registration.
const int kStartTimeoutMs = 60000;
const int kSendTimeoutMs = 60000;
const int kStopTimeoutMs = 20000;
const int kQuickTimeoutMs = 10000;

AirDropBackend::Peer peerFromJson(const QJsonObject &o)
{
    AirDropBackend::Peer p;
    p.id = o.value(QStringLiteral("id")).toString();
    p.name = o.value(QStringLiteral("name")).toString();
    p.model = o.value(QStringLiteral("model")).toString();
    p.address = o.value(QStringLiteral("addr")).toString();
    p.mac = o.value(QStringLiteral("mac")).toString();
    return p;
}

} // namespace

AirDropDBusBackend::AirDropDBusBackend(QObject *parent) : AirDropBackend(parent)
{
    m_iface = new QDBusInterface(QLatin1String(kService), QLatin1String(kPath),
                                 QLatin1String(kIface), QDBusConnection::systemBus(), this);

    QDBusConnection bus = QDBusConnection::systemBus();
    // A crashed add-on sends no StateChanged; its name vanishing is the signal.
    m_watcher = new QDBusServiceWatcher(QLatin1String(kService), bus,
                                        QDBusServiceWatcher::WatchForUnregistration, this);
    connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this,
            &AirDropDBusBackend::onAddonGone);
    bus.connect(kService, kPath, kIface, QStringLiteral("StateChanged"), this,
                SLOT(onDbusState(QString, QString, QString)));
    bus.connect(kService, kPath, kIface, QStringLiteral("PeerFound"), this,
                SLOT(onDbusPeerFound(QString)));
    bus.connect(kService, kPath, kIface, QStringLiteral("PeerLost"), this,
                SLOT(onDbusPeerLost(QString)));
    bus.connect(kService, kPath, kIface, QStringLiteral("IncomingOffer"), this,
                SLOT(onDbusIncomingOffer(QString, QString, QString)));
    bus.connect(kService, kPath, kIface, QStringLiteral("Progress"), this,
                SLOT(onDbusProgress(QString, qlonglong, qlonglong)));
    bus.connect(kService, kPath, kIface, QStringLiteral("SessionEnded"), this,
                SLOT(onDbusSessionEnded(QString, QString, QString, QString)));
}

void AirDropDBusBackend::refreshProbe()
{
    Probe p;
    m_iface->setTimeout(kProbeTimeoutMs);
    QDBusReply<QString> reply = m_iface->call(QStringLiteral("Probe"));
    if (!reply.isValid()) {
        // The add-on is there but slow (busy mid-transfer): keep the last good answer
        // rather than reporting a loss that did not happen. A vanished service
        // (ServiceUnknown) is still "no add-on"; the bus watcher covers crashes.
        const QDBusError::ErrorType et = reply.error().type();
        if ((et == QDBusError::NoReply || et == QDBusError::Timeout || et == QDBusError::TimedOut)
            && m_probeAge.isValid() && m_probe.available) {
            m_probeAge.restart();
            return;
        }
        // Service absent or not answering: honestly "no add-on", not "impossible".
        p.available = false;
        p.reasonCode = QStringLiteral("missing-addon");
        p.reasonText = QStringLiteral("the AirDrop add-on is not installed or not running");
        m_probe = p;
        m_probeAge.restart();
        return;
    }
    const QJsonObject o = QJsonDocument::fromJson(reply.value().toUtf8()).object();
    const int ver = o.value(QStringLiteral("apiVersion")).toInt();
    if (ver != kApiVersion) {
        p.available = false;
        p.reasonCode = QStringLiteral("addon-version");
        p.reasonText = QStringLiteral("the AirDrop add-on speaks a different API version (%1, expected %2)")
                           .arg(ver).arg(kApiVersion);
        m_probe = p;
        m_probeAge.restart();
        return;
    }
    p.available = o.value(QStringLiteral("available")).toBool();
    p.reasonCode = o.value(QStringLiteral("reasonCode")).toString();
    p.reasonText = o.value(QStringLiteral("reasonText")).toString();
    p.hintCode = o.value(QStringLiteral("hintCode")).toString();
    p.hintText = o.value(QStringLiteral("hintText")).toString();
    const QJsonObject caps = o.value(QStringLiteral("capabilities")).toObject();
    p.canSend = caps.value(QStringLiteral("send")).toBool();
    p.canReceive = caps.value(QStringLiteral("receive")).toBool();
    m_probe = p;
    m_probeAge.restart();
}

AirDropBackend::Probe AirDropDBusBackend::probe()
{
    if (!m_probeAge.isValid() || m_probeAge.elapsed() >= kProbeTtlMs)
        refreshProbe();
    return m_probe;
}

QDBusPendingCallWatcher *AirDropDBusBackend::callAsync(const QString &method,
                                                       const QList<QVariant> &args, int timeoutMs)
{
    // asyncCall uses the interface timeout current at call time.
    m_iface->setTimeout(timeoutMs);
    auto *w = new QDBusPendingCallWatcher(m_iface->asyncCallWithArgumentList(method, args), this);
    connect(w, &QDBusPendingCallWatcher::finished, w, &QObject::deleteLater);
    return w;
}

void AirDropDBusBackend::start(const StartOptions &opts)
{
    QVariantMap m;
    m[QStringLiteral("name")] = opts.name;
    m[QStringLiteral("receive")] = opts.receive;
    m[QStringLiteral("saveDir")] = opts.saveDir;
    QDBusPendingCallWatcher *w =
        callAsync(QStringLiteral("Start"), { QVariant::fromValue(m) }, kStartTimeoutMs);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *cw) {
        const QDBusPendingReply<> reply = *cw;
        if (reply.isError())
            emit stateChanged(QStringLiteral("error"), QStringLiteral("helper-failure"),
                              reply.error().message());
    });
}

void AirDropDBusBackend::stop()
{
    QDBusPendingCallWatcher *w = callAsync(QStringLiteral("Stop"), {}, kStopTimeoutMs);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *cw) {
        const QDBusPendingReply<> reply = *cw;
        // The transport waits for the add-on's idle state; if Stop itself fails, settle it.
        if (reply.isError())
            emit stateChanged(QStringLiteral("error"), QStringLiteral("helper-failure"),
                              reply.error().message());
    });
}

void AirDropDBusBackend::setReceive(bool enable, const QString &saveDir)
{
    callAsync(QStringLiteral("SetReceive"), { enable, saveDir }, kQuickTimeoutMs);
}

void AirDropDBusBackend::setDiscovery(bool enable)
{
    callAsync(QStringLiteral("SetDiscovery"), { enable }, kQuickTimeoutMs);
}

QString AirDropDBusBackend::send(const QString &name, const QStringList &files)
{
    const QString token = QStringLiteral("send-%1").arg(m_nextToken++);
    QDBusPendingCallWatcher *w = callAsync(QStringLiteral("Send"),
                                           { name, files, QStringList() }, kSendTimeoutMs);
    // The reply may come late; the transport still tracks the session it names.
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, token](QDBusPendingCallWatcher *cw) {
        const QDBusPendingReply<QString> reply = *cw;
        if (reply.isError() || reply.value().isEmpty())
            emit sendFailed(token, reply.isError() ? reply.error().message()
                                                    : QStringLiteral("the add-on returned no session"));
        else
            emit sendStarted(token, reply.value());
    });
    return token;
}

void AirDropDBusBackend::accept(const QString &sessionId, const QString &saveDir)
{
    callAsync(QStringLiteral("Accept"), { sessionId, saveDir }, kQuickTimeoutMs);
}

void AirDropDBusBackend::reject(const QString &sessionId)
{
    callAsync(QStringLiteral("Reject"), { sessionId }, kQuickTimeoutMs);
}

void AirDropDBusBackend::cancel(const QString &sessionId)
{
    callAsync(QStringLiteral("Cancel"), { sessionId }, kQuickTimeoutMs);
}

void AirDropDBusBackend::onDbusState(const QString &state, const QString &code, const QString &text)
{
    // A fresh state is also fresh prerequisite information: drop the cached probe.
    m_probeAge.invalidate();
    emit stateChanged(state, code, text);
}

void AirDropDBusBackend::onDbusPeerFound(const QString &peerJson)
{
    const QJsonObject o = QJsonDocument::fromJson(peerJson.toUtf8()).object();
    emit peerFound(peerFromJson(o));
}

void AirDropDBusBackend::onDbusPeerLost(const QString &peerId)
{
    emit peerLost(peerId);
}

void AirDropDBusBackend::onDbusIncomingOffer(const QString &sessionId, const QString &fromJson,
                                             const QString &filesJson)
{
    const QJsonObject from = QJsonDocument::fromJson(fromJson.toUtf8()).object();
    const QJsonArray arr = QJsonDocument::fromJson(filesJson.toUtf8()).array();
    QList<OfferedFile> files;
    for (const QJsonValue &v : arr) {
        const QJsonObject fo = v.toObject();
        OfferedFile f;
        f.name = fo.value(QStringLiteral("name")).toString();
        f.size = qint64(fo.value(QStringLiteral("size")).toDouble());
        f.type = fo.value(QStringLiteral("type")).toString();
        files << f;
    }
    emit incomingOffer(sessionId, from.value(QStringLiteral("name")).toString(),
                       from.value(QStringLiteral("model")).toString(), files);
}

void AirDropDBusBackend::onDbusProgress(const QString &sessionId, qlonglong done, qlonglong total)
{
    emit progress(sessionId, done, total);
}

void AirDropDBusBackend::onDbusSessionEnded(const QString &sessionId, const QString &result,
                                            const QString &code, const QString &error)
{
    emit sessionEnded(sessionId, result, code, error);
}

void AirDropDBusBackend::onAddonGone()
{
    m_probeAge.invalidate();
    emit stateChanged(QStringLiteral("error"), QStringLiteral("helper-failure"),
                      QStringLiteral("the AirDrop add-on stopped"));
}

} // namespace MediaShare
