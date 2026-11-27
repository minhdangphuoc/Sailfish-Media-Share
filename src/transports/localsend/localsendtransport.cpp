#include "localsendtransport.h"

#include <QCryptographicHash>
#include <QHostInfo>
#include <QUuid>

namespace MediaShare {

using namespace LocalSend;

LocalSendTransport::LocalSendTransport(const QString &alias, QObject *parent)
    : Transport(parent), m_alias(alias), m_client(this), m_discovery(&m_client, this)
{
    connect(&m_discovery, &Discovery::deviceSeen, this, &LocalSendTransport::onDeviceSeen);
    connect(&m_discovery, &Discovery::interfacesChanged, this, [this] {
        if (m_running)
            m_scanTimer.start(m_timeouts.scanDelayMs);
    });
    m_announceTimer.setInterval(m_timeouts.reannounceMs);
    connect(&m_announceTimer, &QTimer::timeout, this, [this] { m_discovery.announce(); sweep(); });
    m_scanTimer.setSingleShot(true);
    // Scan even when multicast already found someone: one peer (even our own daemon on the
    // same phone) must not hide the others, and the official Android app's multicast often
    // does not reach us. The scan is cheap (a TCP connect per address).
    connect(&m_scanTimer, &QTimer::timeout, this, [this] { m_discovery.scanSubnets(); });
}

void LocalSendTransport::setTimeouts(const Timeouts &t)
{
    m_timeouts = t;
    m_client.setTimeouts(t);
    m_discovery.setTimeouts(t);
    m_announceTimer.setInterval(t.reannounceMs);
}

void LocalSendTransport::setReceiveServer(ReceiveServer *server)
{
    if (m_server)
        m_server->disconnect(this);
    m_server = server;
    if (!server)
        return;
    connect(server, &ReceiveServer::incomingRequest, this, &Transport::incomingRequest);
    connect(server, &ReceiveServer::deviceRegistered, this, &LocalSendTransport::onDeviceSeen);
}

Capabilities LocalSendTransport::capabilities() const
{
    Capabilities c;
    c.send = true;
    c.receive = m_server != nullptr;
    c.pin = true;
    return c;
}

Availability LocalSendTransport::probe()
{
    if (Discovery::usableInterfaces().isEmpty())
        return Availability::unavailable(QStringLiteral("no-network"),
                                         QStringLiteral("no Wi-Fi connection"));
    return Availability::available();
}

QList<PortRule> LocalSendTransport::ports() const
{
    return { { QStringLiteral("tcp"), DefaultPort }, { QStringLiteral("udp"), DefaultPort } };
}

void LocalSendTransport::start()
{
    m_self = DeviceInfo();
    m_self.alias = m_alias;
    m_self.deviceModel = QStringLiteral("Sailfish OS");
    m_self.deviceType = QStringLiteral("mobile");
    m_self.port = DefaultPort;
    m_self.protocol = QStringLiteral("https");
    m_self.download = false;
    if (m_server) {
        if (!m_server->listen(DefaultPort)) {
            emit startFailed(QStringLiteral("cannot listen on port 53317"));
            return;
        }
        m_self.fingerprint = m_server->fingerprint();
        if (m_self.fingerprint.isEmpty()) {
            m_server->close();
            emit startFailed(QStringLiteral("cannot create the TLS certificate: ") + m_server->lastError());
            return;
        }
        m_server->setDeviceInfo(m_self);
        m_client.setIdentity(m_server->certificate(), m_server->privateKey());
    } else if (m_identity && !m_identity->fingerprint().isEmpty()) {
        // Send-only, with the persistent identity: the official apps want a client certificate.
        m_self.fingerprint = m_identity->fingerprint();
        m_client.setIdentity(m_identity->certificate(), m_identity->privateKey());
    } else {
        // Send-only: a random identity, valid for this run.
        m_client.setIdentity(QSslCertificate(), QSslKey());
        m_self.fingerprint = QString::fromLatin1(
            QCryptographicHash::hash(QUuid::createUuid().toByteArray(), QCryptographicHash::Sha256).toHex());
    }
    if (!m_discovery.start(m_self)) {
        if (m_server)
            m_server->close();
        emit startFailed(QStringLiteral("cannot open UDP port 53317 (in use?)"));
        return;
    }
    m_running = true;
    m_announceTimer.start();
    m_scanTimer.start(m_timeouts.scanDelayMs);
    emit started();
}

void LocalSendTransport::setAlias(const QString &alias)
{
    m_alias = alias;
    if (!m_running)
        return;
    m_self.alias = alias;
    if (m_server)
        m_server->setDeviceInfo(m_self);
    m_discovery.setSelf(m_self);
}

void LocalSendTransport::stop()
{
    m_running = false;
    m_announceTimer.stop();
    m_scanTimer.stop();
    m_discovery.stop();
    if (m_server)
        m_server->close();
    // Cancel our own sessions.
    const auto sessions = findChildren<TransferSession *>(QString(), Qt::FindDirectChildrenOnly);
    for (TransferSession *s : sessions)
        s->cancel();
    m_peers.clear();
    emit stopped();
}

void LocalSendTransport::networkChanged()
{
    if (!m_running)
        return;
    m_discovery.refresh();
    m_scanTimer.start(m_timeouts.scanDelayMs);
}

void LocalSendTransport::addAddress(const QHostAddress &addr, quint16 port)
{
    if (m_running)
        m_discovery.probeAddress(addr, port);
}

void LocalSendTransport::onDeviceSeen(const DeviceInfo &info, const QHostAddress &from)
{
    if (!m_running || info.fingerprint == m_self.fingerprint)
        return;
    Peer p;
    p.id = QStringLiteral("localsend:") + info.fingerprint;
    p.transportId = id();
    p.name = info.alias;
    p.deviceType = info.deviceType;
    p.addresses << from.toString();
    p.port = info.port;
    p.secure = info.protocol != QLatin1String("http");
    p.fingerprint = p.secure ? info.fingerprint : QString();   // plain-HTTP fingerprints are random
    p.lastSeen = QDateTime::currentDateTime();
    m_peers.insert(p.id, p);
    emit peerFound(p);   // the registry treats a repeat as an update
}

void LocalSendTransport::sweep()
{
    const QDateTime limit = QDateTime::currentDateTime().addMSecs(-m_timeouts.peerExpiryMs);
    for (auto it = m_peers.begin(); it != m_peers.end();) {
        if (it->lastSeen < limit) {
            const QString peerId = it.key();
            it = m_peers.erase(it);
            emit peerLost(peerId);
        } else {
            ++it;
        }
    }
}

TransferSession *LocalSendTransport::send(const Peer &peer, const QList<FileItem> &files)
{
    auto *session = new TransferSession(TransferSession::Send, peer, files, this);
    m_client.send(peer, m_self, session, m_pin);
    return session;
}

} // namespace MediaShare
