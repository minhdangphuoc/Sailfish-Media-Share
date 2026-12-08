#pragma once

// Bandwidth upgrade plug-ins (BANDWIDTH_UPGRADE_NEGOTIATION, offline_wire_formats.proto). The
// connection starts on a slow medium (Bluetooth) and may move to Wi-Fi:
//  - NetworkJoiner: the side that connected (the sender) joins the Wi-Fi network the peer offers;
//  - UpgradeProvider: the side that was connected to (the receiver) opens a network and listens;
//    asynchronous, because creating a Wi-Fi Direct group takes seconds.
// Both are optional. Without them every offer is declined and the connection stays where it is.

#include "messages.h"

#include <QObject>
#include <QString>

class QTcpSocket;

namespace MediaShare {
namespace QuickShare {

class NetworkJoiner : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    // Empty when joining a network is possible, otherwise a short human readable reason.
    virtual QString unavailableReason() const { return QStringLiteral("not implemented"); }
    // True when joining does not disrupt an already connected wlan0/LAN network.
    virtual bool canCoexistWithLan() const { return false; }
    virtual bool busy() const { return false; }
    // Asynchronous. Ends with joined() or failed().
    virtual void join(const QString &ssid, const QString &password, int frequencyMHz) = 0;
    // Leave the network again and go back to the previous one. Safe to call when nothing was joined.
    virtual void leave() = 0;
signals:
    void joined();
    void failed(const QString &reason);
};

class UpgradeProvider : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    // Empty when hosting a network is possible, otherwise a short human readable reason.
    virtual QString unavailableReason() const { return QStringLiteral("not implemented"); }
    // Starts opening the network and a listening socket. false (with *err) when it cannot start at
    // all, for example while another connection uses it; then no signal follows. true: exactly one
    // of ready() or failed() follows, unless stop() is called first.
    virtual bool offer(QString *err) = 0;
    // Stops listening and closes the network. Safe to call at any time, also during offer().
    virtual void stop() = 0;
signals:
    void ready(const MediaShare::QuickShare::UpgradePath &path);   // medium, credentials, port, gateway filled
    void failed(const QString &reason);
    void incomingSocket(QTcpSocket *socket);   // the receiver of the signal owns the socket
};

} // namespace QuickShare
} // namespace MediaShare
