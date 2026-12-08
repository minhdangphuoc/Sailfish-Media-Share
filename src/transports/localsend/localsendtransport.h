#pragma once

#include "client.h"
#include "discovery.h"
#include "receiveserver.h"
#include "transport.h"

#include <QHash>
#include <QTimer>

namespace MediaShare {

class LocalSendTransport : public Transport
{
    Q_OBJECT
public:
    explicit LocalSendTransport(const QString &alias, QObject *parent = nullptr);

    QString id() const override { return QStringLiteral("localsend"); }
    Capabilities capabilities() const override;
    Availability probe() override;
    void start() override;
    void stop() override;
    QList<PortRule> ports() const override;
    TransferSession *send(const Peer &peer, const QList<FileItem> &files) override;

    // The transport does not own the server. Set before start().
    void setReceiveServer(LocalSend::ReceiveServer *server);
    // Not owned. Its certificate is our identity (fingerprint, TLS client certificate) also
    // while not receiving; without it a send-only run uses a random fingerprint and no
    // client certificate, which the official apps reject.
    void setIdentitySource(LocalSend::ReceiveServer *server) { m_identity = server; }
    // Device name change: applies at once (certificate fingerprint and port stay), without
    // interrupting transfers. Before start() it only stores the name.
    void setAlias(const QString &alias);
    void setPin(const QString &pin) { m_pin = pin; }   // PIN sent when we send
    // Every timer of client and discovery, and the transport's own announce/sweep/scan timers.
    void setTimeouts(const LocalSend::Timeouts &t);
    void setUploadConcurrency(int n) { m_client.setConcurrency(n); }   // default 3

    // Add-by-IP: register with one address.
    void addAddress(const QHostAddress &addr, quint16 port = LocalSend::DefaultPort);
    // Re-join multicast groups and announce; call after a connectivity change.
    void networkChanged();

private:
    void onDeviceSeen(const LocalSend::DeviceInfo &info, const QHostAddress &from);
    void sweep();

    LocalSend::Timeouts m_timeouts;
    QString m_alias;
    QString m_pin;
    LocalSend::DeviceInfo m_self;
    LocalSend::ReceiveServer *m_server = nullptr;
    LocalSend::ReceiveServer *m_identity = nullptr;
    LocalSend::Client m_client;
    LocalSend::Discovery m_discovery;
    QTimer m_announceTimer;     // periodic re-announce and sweep of silent peers
    QTimer m_scanTimer;         // subnet scan after start, network changes and refresh
    QHash<QString, Peer> m_peers;
    bool m_running = false;
};

} // namespace MediaShare
