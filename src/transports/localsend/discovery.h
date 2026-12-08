#pragma once

#include "client.h"
#include "messages.h"
#include "timeouts.h"

#include <QHostAddress>
#include <QNetworkInterface>
#include <QObject>
#include <QTimer>
#include <QUdpSocket>

namespace MediaShare {
namespace LocalSend {

// Multicast announce/listen on 224.0.0.167:53317, joined per interface, plus the HTTP
// /register subnet scan used when multicast finds nothing.
class Discovery : public QObject
{
    Q_OBJECT
public:
    explicit Discovery(Client *client, QObject *parent = nullptr);

    void setTimeouts(const Timeouts &t);
    // `self` is announced with announce=true. While running, the set of usable interfaces and
    // their addresses is polled; on a change the groups are re-joined and we announce again.
    bool start(const DeviceInfo &self);
    void stop();
    // Leave and re-join the group on the current interfaces, then announce again.
    // Call on every connectivity change.
    void refresh();
    void announce();
    // Replace the announced identity (new alias) and announce it. Only while running.
    void setSelf(const DeviceInfo &self);
    // POST /register to one address (manual add-by-IP and scan reply).
    void probeAddress(const QHostAddress &addr, quint16 port = DefaultPort);
    // Scan the local /24 networks.
    void scanSubnets();

    // Interfaces we use: up, running, multicast-capable, non-loopback, with an IPv4 address.
    static QList<QNetworkInterface> usableInterfaces();

signals:
    // A device answered or announced itself. `fromAddress` is where to reach it.
    void deviceSeen(const MediaShare::LocalSend::DeviceInfo &info, const QHostAddress &fromAddress);
    // The interfaces or their addresses changed (already re-joined and re-announced).
    void interfacesChanged();

private slots:
    void onReadyRead();

private:
    static QString interfaceSignature();
    void checkInterfaces();
    void joinGroups();
    void leaveGroups();
    void pumpScan();
    void handleAnnounce(const DeviceInfo &info, const QHostAddress &from);

    Client *m_client;
    QUdpSocket m_socket;
    QList<QNetworkInterface> m_joined;
    DeviceInfo m_self;
    bool m_running = false;
    QList<QHostAddress> m_scanQueue;
    int m_scanInFlight = 0;
    QList<QTimer *> m_burst;
    Timeouts m_timeouts;
    QTimer m_watch;
    QString m_signature;
};

} // namespace LocalSend
} // namespace MediaShare
