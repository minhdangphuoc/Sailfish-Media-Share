#include "discovery.h"

#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <QTcpSocket>

namespace MediaShare {
namespace LocalSend {

Discovery::Discovery(Client *client, QObject *parent)
    : QObject(parent), m_client(client), m_socket(this)
{
    connect(&m_socket, &QUdpSocket::readyRead, this, &Discovery::onReadyRead);
    connect(&m_watch, &QTimer::timeout, this, &Discovery::checkInterfaces);
}

void Discovery::setTimeouts(const Timeouts &t)
{
    m_timeouts = t;
    if (m_running) {
        if (t.interfaceWatchMs > 0)
            m_watch.start(t.interfaceWatchMs);
        else
            m_watch.stop();
    }
}

QString Discovery::interfaceSignature()
{
    QStringList parts;
    const auto ifs = usableInterfaces();
    for (const QNetworkInterface &i : ifs) {
        QStringList addrs;
        for (const QNetworkAddressEntry &e : i.addressEntries())
            if (e.ip().protocol() == QAbstractSocket::IPv4Protocol)
                addrs << e.ip().toString() + QLatin1Char('/') + e.netmask().toString();
        addrs.sort();
        parts << i.name() + QLatin1Char('=') + addrs.join(QLatin1Char(','));
    }
    parts.sort();
    return parts.join(QLatin1Char(';'));
}

void Discovery::checkInterfaces()
{
    if (!m_running)
        return;
    const QString sig = interfaceSignature();
    if (sig == m_signature)
        return;
    m_signature = sig;
    refresh();
    emit interfacesChanged();
}

QList<QNetworkInterface> Discovery::usableInterfaces()
{
    QList<QNetworkInterface> out;
    const auto all = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &i : all) {
        const auto f = i.flags();
        if (!(f & QNetworkInterface::IsUp) || !(f & QNetworkInterface::IsRunning)
            || (f & QNetworkInterface::IsLoopBack) || !(f & QNetworkInterface::CanMulticast))
            continue;
        bool hasV4 = false;
        for (const QNetworkAddressEntry &e : i.addressEntries())
            if (e.ip().protocol() == QAbstractSocket::IPv4Protocol)
                hasV4 = true;
        if (hasV4)
            out << i;
    }
    return out;
}

bool Discovery::start(const DeviceInfo &self)
{
    stop();
    m_self = self;
    m_self.announce = true;
    if (!m_socket.bind(QHostAddress::AnyIPv4, DefaultPort,
                       QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint))
        return false;
    m_running = true;
    m_signature = interfaceSignature();
    joinGroups();
    announce();
    if (m_timeouts.interfaceWatchMs > 0)
        m_watch.start(m_timeouts.interfaceWatchMs);
    return true;
}

void Discovery::stop()
{
    m_running = false;
    m_watch.stop();
    for (QTimer *t : m_burst)
        t->deleteLater();
    m_burst.clear();
    m_scanQueue.clear();
    if (m_socket.state() != QAbstractSocket::UnconnectedState) {
        leaveGroups();
        m_socket.close();
    }
}

void Discovery::joinGroups()
{
    const QHostAddress group{QString::fromLatin1(MulticastGroup)};
    m_joined = usableInterfaces();
    for (const QNetworkInterface &i : m_joined)
        m_socket.joinMulticastGroup(group, i);   // failure on one interface must not stop the others
}

void Discovery::leaveGroups()
{
    const QHostAddress group{QString::fromLatin1(MulticastGroup)};
    for (const QNetworkInterface &i : m_joined)
        m_socket.leaveMulticastGroup(group, i);
    m_joined.clear();
}

void Discovery::refresh()
{
    if (!m_running)
        return;
    leaveGroups();
    joinGroups();
    announce();
}

void Discovery::setSelf(const DeviceInfo &self)
{
    m_self = self;
    m_self.announce = true;
    announce();
}

// Three announcements, spread out, because the first one often races the receivers' sockets.
void Discovery::announce()
{
    if (!m_running)
        return;
    const QByteArray datagram = m_self.toBytes();
    const QHostAddress group{QString::fromLatin1(MulticastGroup)};
    for (int delay : m_timeouts.announceBurstMs) {
        QTimer *t = new QTimer(this);
        t->setSingleShot(true);
        m_burst << t;
        connect(t, &QTimer::timeout, this, [this, t, datagram, group] {
            for (const QNetworkInterface &i : m_joined) {
                m_socket.setMulticastInterface(i);
                m_socket.writeDatagram(datagram, group, DefaultPort);
            }
            m_burst.removeOne(t);
            t->deleteLater();
        });
        t->start(delay);
    }
}

void Discovery::onReadyRead()
{
    while (m_socket.hasPendingDatagrams()) {
        QByteArray data;
        data.resize(int(m_socket.pendingDatagramSize()));
        QHostAddress from;
        m_socket.readDatagram(data.data(), data.size(), &from);
        if (data.size() > 8192)
            continue;
        DeviceInfo info;
        if (!DeviceInfo::fromBytes(data, &info) || info.fingerprint == m_self.fingerprint)
            continue;
        if (from.protocol() != QAbstractSocket::IPv4Protocol) {
            bool ok = false;
            from = QHostAddress(from.toIPv4Address(&ok));
            if (!ok)
                continue;
        }
        if (from.isNull() || from.isMulticast() || from == QHostAddress::AnyIPv4
            || from == QHostAddress::Broadcast)
            continue;
        handleAnnounce(info, from);
    }
}

void Discovery::handleAnnounce(const DeviceInfo &info, const QHostAddress &from)
{
    emit deviceSeen(info, from);
    if (!info.announce)
        return;
    // Answer an announcement over HTTP /register; if that fails (we may have no server),
    // answer by unicast UDP with announce=false so the other side still learns about us.
    DeviceInfo reply = m_self;
    reply.announce = false;
    const quint16 port = info.port;
    if (port == 0)
        return;
    const int scheme = info.protocol == QLatin1String("http") ? 1 : 0;
    m_client->registerWith(from, port, reply, [this, from, reply](bool ok, const DeviceInfo &) {
        if (!ok && m_running)
            m_socket.writeDatagram(reply.toBytes(), from, DefaultPort);
    }, scheme, m_timeouts.registerMs);
}

void Discovery::probeAddress(const QHostAddress &addr, quint16 port)
{
    DeviceInfo self = m_self;
    self.announce = false;
    m_client->registerWith(addr, port, self, [this, addr](bool ok, const DeviceInfo &info) {
        if (ok && info.fingerprint != m_self.fingerprint)
            emit deviceSeen(info, addr);
    }, -1, m_timeouts.probeMs);
}

void Discovery::scanSubnets()
{
    if (!m_running)
        return;
    m_scanQueue.clear();
    for (const QNetworkInterface &i : m_joined) {
        for (const QNetworkAddressEntry &e : i.addressEntries()) {
            if (e.ip().protocol() != QAbstractSocket::IPv4Protocol)
                continue;
            // Never scan more than a /24 around our own address.
            const quint32 own = e.ip().toIPv4Address();
            const quint32 base = own & 0xFFFFFF00u;
            for (quint32 h = 1; h < 255; ++h)
                if ((base | h) != own)
                    m_scanQueue << QHostAddress(base | h);
        }
    }
    pumpScan();
}

void Discovery::pumpScan()
{
    while (m_running && m_scanInFlight < m_timeouts.scanParallel && !m_scanQueue.isEmpty()) {
        const QHostAddress addr = m_scanQueue.takeFirst();
        ++m_scanInFlight;
        // A plain TCP connect first, and the HTTPS register only for hosts that accept it.
        // A QNetworkAccessManager request per address keeps a connection object with its
        // socket in QNAM's per-host cache for 120 s, so scanning two /24 networks (https and
        // the http fallback) held over 1000 fds: the daemon hit its fd limit within a minute
        // and the receive server could no longer accept. This socket is released at once.
        auto *s = new QTcpSocket(this);
        auto *timer = new QTimer(s);
        timer->setSingleShot(true);
        auto finish = [this, s, timer, addr](bool reachable) {
            timer->stop();
            s->disconnect(this);
            s->abort();
            s->deleteLater();
            if (!reachable || !m_running) {
                --m_scanInFlight;
                // Deferred: a connect can fail synchronously, and recursing here for each of
                // hundreds of unroutable addresses would nest pumpScan() that deep.
                QTimer::singleShot(0, this, [this] { pumpScan(); });
                return;
            }
            DeviceInfo self = m_self;
            self.announce = false;
            m_client->registerWith(addr, DefaultPort, self, [this, addr](bool ok, const DeviceInfo &info) {
                --m_scanInFlight;
                if (ok && info.fingerprint != m_self.fingerprint)
                    emit deviceSeen(info, addr);
                pumpScan();
            }, -1, m_timeouts.registerMs);   // the host is there: give TLS the normal time
        };
        connect(s, &QTcpSocket::connected, this, [finish] { finish(true); });
        connect(s, static_cast<void (QAbstractSocket::*)(QAbstractSocket::SocketError)>(&QAbstractSocket::error),
                this, [finish] { finish(false); });
        connect(timer, &QTimer::timeout, this, [finish] { finish(false); });
        timer->start(m_timeouts.scanConnectMs);
        s->connectToHost(addr, DefaultPort);
    }
}

} // namespace LocalSend
} // namespace MediaShare
