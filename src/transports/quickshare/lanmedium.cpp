#include "lanmedium.h"
#include "messages.h"

#include <QHostInfo>
#include <QTcpSocket>

namespace MediaShare {
namespace QuickShare {

QString LanMedium::instanceName(const QString &endpointId)
{
    QByteArray raw;
    raw.append(char(0x23));
    raw.append(endpointId.toLatin1().leftJustified(4, 'x', true));
    raw.append(char(0xFC)); raw.append(char(0x9F)); raw.append(char(0x5E));
    raw.append('\0'); raw.append('\0');
    return QString::fromLatin1(raw.toBase64(QByteArray::Base64UrlEncoding | QByteArray::KeepTrailingEquals));
}

QString LanMedium::endpointIdFromInstance(const QString &instance)
{
    const QByteArray raw = QByteArray::fromBase64(instance.toLatin1(), QByteArray::Base64UrlEncoding);
    if (raw.size() != 10 || quint8(raw.at(0)) != 0x23 || quint8(raw.at(5)) != 0xFC
        || quint8(raw.at(6)) != 0x9F || quint8(raw.at(7)) != 0x5E)
        return QString();
    return QString::fromLatin1(raw.mid(1, 4));
}

LanMedium::LanMedium(QObject *parent) : Medium(parent), m_mdns(this), m_server(this)
{
    connect(&m_mdns, &Mdns::serviceFound, this, &LanMedium::onFound);
    connect(&m_mdns, &Mdns::serviceLost, this, &LanMedium::onLost);
    connect(&m_server, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket *s = m_server.nextPendingConnection()) {
            s->setSocketOption(QAbstractSocket::LowDelayOption, 1);
            emit incomingLink(s, s->peerAddress().toString());
        }
    });
}

QString LanMedium::unavailableReason() const
{
    return Mdns::usableInterfaces().isEmpty() ? QStringLiteral("no Wi-Fi connection") : QString();
}

void LanMedium::ensureMdns(QString *error)
{
    if (m_mdnsStarted)
        return;
    if (!m_mdns.start()) {
        if (error)
            *error = QStringLiteral("cannot open UDP port 5353 for mDNS");
        return;
    }
    m_mdnsStarted = true;
}

bool LanMedium::startAdvertising(const Advertisement &ad, QString *error)
{
    if (!m_server.isListening() && !m_server.listen(QHostAddress::AnyIPv4, m_port)) {
        if (error)
            *error = QStringLiteral("cannot listen on TCP port %1").arg(m_port);
        return false;
    }
    ensureMdns(error);
    if (!m_mdnsStarted)
        return false;
    Mdns::Service s;
    s.instance = instanceName(ad.endpointId);
    s.type = serviceType();
    s.host = QStringLiteral("qs-") + ad.endpointId.toLower();
    s.port = m_server.serverPort();
    s.txt << (QByteArray("n=") + encodeEndpointInfo(ad.deviceName, ad.deviceType)
                                     .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
    m_selfId = ad.endpointId;
    m_mdns.advertise(s);
    m_advertising = true;
    return true;
}

void LanMedium::stopAdvertising()
{
    m_mdns.stopAdvertising();
    m_advertising = false;
    m_server.close();
    if (!m_discovering && m_mdnsStarted) {
        m_mdns.stop();
        m_mdnsStarted = false;
    }
}

bool LanMedium::startDiscovery(QString *error)
{
    ensureMdns(error);
    if (!m_mdnsStarted)
        return false;
    m_discovering = true;
    m_mdns.browse(serviceType());
    return true;
}

void LanMedium::stopDiscovery()
{
    m_discovering = false;
    if (!m_advertising && m_mdnsStarted) {
        m_mdns.stop();
        m_mdnsStarted = false;
    } else {
        // keep the socket for the responder; forget peers
        const auto instances = m_instanceToEndpoint.keys();
        for (const QString &i : instances)
            onLost(i);
    }
}

QIODevice *LanMedium::openLink(const Endpoint &endpoint, QObject *parent)
{
    if (endpoint.addresses.isEmpty() || endpoint.port == 0)
        return nullptr;
    auto *s = new QTcpSocket(parent);
    s->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    s->connectToHost(QHostAddress(endpoint.addresses.first()), endpoint.port);
    return s;
}

void LanMedium::refresh()
{
    if (m_mdnsStarted)
        m_mdns.refresh();
}

void LanMedium::queryOnce()
{
    if (m_mdnsStarted && m_discovering)
        m_mdns.queryOnce();
}

void LanMedium::onFound(const Mdns::Found &f)
{
    const QString epId = endpointIdFromInstance(f.instance);
    if (epId.isEmpty() || epId == m_selfId)
        return;
    const QByteArray info = QByteArray::fromBase64(f.txt.value(QStringLiteral("n")), QByteArray::Base64UrlEncoding);
    QString name;
    int type = 0;
    bool hasName = false;
    if (!decodeEndpointInfo(info, &name, &type, &hasName) || !hasName || name.isEmpty())
        return;                                  // hidden devices need Google certificates
    Endpoint e;
    e.id = epId;
    e.name = name;
    e.deviceType = type;
    e.medium = id();
    e.port = f.port;
    for (const QHostAddress &a : f.addresses)
        e.addresses << a.toString();
    m_instanceToEndpoint.insert(f.instance, epId);
    emit endpointFound(e);
}

void LanMedium::onLost(const QString &instance)
{
    const QString epId = m_instanceToEndpoint.take(instance);
    if (!epId.isEmpty())
        emit endpointLost(epId);
}

} // namespace QuickShare
} // namespace MediaShare
