#include "adaptor.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusServiceWatcher>

namespace MediaShare {

static const char *ErrInvalid = "org.mediashare.Error.InvalidArgument";
static const char *ErrNotFound = "org.mediashare.Error.NotFound";

Adaptor::Adaptor(Service *s) : QDBusAbstractAdaptor(s), m_s(s)
{
    qDBusRegisterMetaType<QList<QVariantMap>>();
    setAutoRelaySignals(false);
    connect(s, &Service::peerAdded, this, &Adaptor::PeerAdded);
    connect(s, &Service::peerChanged, this, &Adaptor::PeerChanged);
    connect(s, &Service::peerRemoved, this, &Adaptor::PeerRemoved);
    connect(s, &Service::incomingRequest, this, &Adaptor::IncomingRequest);
    connect(s, &Service::transferChanged, this, &Adaptor::TransferChanged);
    connect(s, &Service::protocolChanged, this, &Adaptor::ProtocolChanged);
    connect(s, &Service::settingChanged, this,
            [this](const QString &k, const QVariant &v) { emit SettingChanged(k, QDBusVariant(v)); });

    m_watcher = new QDBusServiceWatcher(this);
    m_watcher->setConnection(QDBusConnection::sessionBus());
    m_watcher->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &name) {
        m_watcher->removeWatchedService(name);
        m_s->clientGone(name);
    });
}

void Adaptor::fail(const char *name, const QString &msg)
{
    if (m_s->calledFromDBus())
        m_s->sendErrorReply(QString::fromLatin1(name), msg);
}

QString Adaptor::watchCaller()
{
    if (!m_s->calledFromDBus())
        return QString();
    const QString name = m_s->message().service();
    if (!name.isEmpty() && !m_watcher->watchedServices().contains(name))
        m_watcher->addWatchedService(name);
    return name;
}

// A bus peer that calls one of the UI methods counts as a connected UI client until it
// leaves the bus. Accept/Reject from the notification do not count.
void Adaptor::touchClient()
{
    const QString name = watchCaller();
    if (name.isEmpty() || m_s->isClient(name))
        return;
    m_s->clientSeen(name);
    // The caller may have left before the watch was in place.
    QDBusConnectionInterface *iface = QDBusConnection::sessionBus().interface();
    if (!iface || !iface->isServiceRegistered(name)) {
        m_watcher->removeWatchedService(name);
        m_s->clientGone(name);
    }
}

QList<QVariantMap> Adaptor::GetPeers() { touchClient(); m_s->wakeQuickShare(); return m_s->peers(); }

QString Adaptor::Send(const QString &peerId, const QStringList &files, const QString &transportId)
{
    QString en, em;
    const QString id = m_s->send(peerId, files, transportId, &en, &em);
    if (id.isEmpty())
        fail(en.toLatin1().constData(), em);
    return id;
}

QString Adaptor::SendText(const QString &peerId, const QString &text)
{
    QString en, em;
    const QString id = m_s->sendText(peerId, text, &en, &em);
    if (id.isEmpty())
        fail(en.toLatin1().constData(), em);
    return id;
}

void Adaptor::Accept(const QString &transferId)
{
    if (!m_s->accept(transferId))
        fail(ErrNotFound, QStringLiteral("no incoming transfer waiting for an answer: ") + transferId);
}

void Adaptor::Reject(const QString &transferId)
{
    if (!m_s->reject(transferId))
        fail(ErrNotFound, QStringLiteral("no incoming transfer waiting for an answer: ") + transferId);
}

void Adaptor::Cancel(const QString &transferId)
{
    if (!m_s->cancel(transferId))
        fail(ErrNotFound, QStringLiteral("no unfinished transfer: ") + transferId);
}

QString Adaptor::Retry(const QString &transferId)
{
    QString en, em;
    const QString id = m_s->retry(transferId, &en, &em);
    if (id.isEmpty())
        fail(en.toLatin1().constData(), em);
    return id;
}

// Does not make the caller a "connected UI client"; the flag ends when it leaves the bus.
void Adaptor::SetUiActive(bool active)
{
    const QString name = watchCaller();
    if (!name.isEmpty())
        m_s->setUiActive(name, active);
}

QList<QVariantMap> Adaptor::GetTransfers() { touchClient(); return m_s->transfers(); }
QList<QVariantMap> Adaptor::GetHistory(int limit) { return m_s->history()->list(limit); }
void Adaptor::ClearHistory() { m_s->history()->clear(); }
void Adaptor::RemoveHistory(const QString &id) { m_s->history()->remove(id); }
QList<QVariantMap> Adaptor::GetProtocols() { touchClient(); return m_s->protocols(); }

void Adaptor::SetProtocolEnabled(const QString &id, bool enabled)
{
    if (!m_s->setProtocolEnabled(id, enabled))
        fail(ErrNotFound, QStringLiteral("unknown protocol: ") + id);
}

void Adaptor::RefreshPeers() { touchClient(); m_s->refreshPeers(); }

void Adaptor::AddPeerByAddress(const QString &address)
{
    const QString err = m_s->addPeerByAddress(address);
    if (!err.isEmpty())
        fail(ErrInvalid, err);
}

QVariantMap Adaptor::RunSelfTest(const QString &protocolId) { return m_s->runSelfTest(protocolId); }
QVariantMap Adaptor::GetSettings() { return m_s->settingsMap(); }

void Adaptor::SetSetting(const QString &key, const QDBusVariant &value)
{
    if (!m_s->setSetting(key, value.variant()))
        fail(ErrInvalid, QStringLiteral("unknown key or invalid value for ") + key);
}

} // namespace MediaShare
