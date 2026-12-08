#pragma once

#include "mdns.h"
#include "medium.h"

#include <QHash>
#include <QTcpServer>

namespace MediaShare {
namespace QuickShare {

// Wi-Fi LAN: mDNS service _FC9F5ED42C8A._tcp plus one fixed TCP listen port.
class LanMedium : public Medium
{
    Q_OBJECT
public:
    explicit LanMedium(QObject *parent = nullptr);

    QString id() const override { return QStringLiteral("lan"); }
    QString unavailableReason() const override;
    bool canAdvertise() const override { return true; }
    bool canDiscover() const override { return true; }
    bool startAdvertising(const Advertisement &ad, QString *error) override;
    void stopAdvertising() override;
    bool startDiscovery(QString *error) override;
    void stopDiscovery() override;
    QIODevice *openLink(const Endpoint &endpoint, QObject *parent) override;
    void refresh() override;
    void queryOnce();

    void setEndpointFilterSelf(const QString &endpointId) { m_selfId = endpointId; }
    quint16 listenPort() const { return m_server.serverPort(); }

    static QString serviceType() { return QStringLiteral("_FC9F5ED42C8A._tcp"); }
    // Instance name: base64url of 0x23, 4 endpoint id bytes, 0xFC 0x9F 0x5E, 0x00 0x00.
    static QString instanceName(const QString &endpointId);
    // Reverse: returns the 4 character endpoint id, or empty if the name is not valid.
    static QString endpointIdFromInstance(const QString &instance);

private:
    void onFound(const Mdns::Found &f);
    void onLost(const QString &instance);
    void ensureMdns(QString *error);

    Mdns m_mdns;
    QTcpServer m_server;
    quint16 m_port = 0;
    bool m_mdnsStarted = false;
    bool m_advertising = false;
    bool m_discovering = false;
    QString m_selfId;
    QHash<QString, QString> m_instanceToEndpoint;
public:
    void setPort(quint16 port) { m_port = port; }
};

} // namespace QuickShare
} // namespace MediaShare
