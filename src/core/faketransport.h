#pragma once

#include "transport.h"

namespace MediaShare {

// In-process transport for tests. Peers and incoming requests are injected by the test;
// start() and stop() succeed at once unless told otherwise.
class FakeTransport : public Transport
{
    Q_OBJECT
public:
    explicit FakeTransport(const QString &id, QObject *parent = nullptr);

    QString id() const override { return m_id; }
    Capabilities capabilities() const override { Capabilities c; c.send = c.receive = true; return c; }
    Availability probe() override { return m_availability; }
    void start() override;
    void stop() override;
    QList<PortRule> ports() const override { return m_ports; }
    TransferSession *send(const Peer &peer, const QList<FileItem> &files) override;
    bool hasActiveSessions() const override;

    // Test controls.
    void setAvailability(const Availability &a);          // emits availabilityChanged
    void setStartFails(const QString &reason) { m_startFailure = reason; }
    void setDeferStartStop(bool defer) { m_defer = defer; }   // test calls finishStart()/finishStop()
    void finishStart();
    void finishStop();
    void announcePeer(const Peer &peer);                   // emits peerFound when started
    void losePeer(const QString &peerId);
    TransferSession *simulateIncoming(const Peer &from, const QList<FileItem> &files);

    bool isStarted() const { return m_started; }
    int startCount() const { return m_startCount; }
    int stopCount() const { return m_stopCount; }
    TransferSession *lastSession() const { return m_lastSession; }

private:
    void track(TransferSession *s);

    QString m_id;
    Availability m_availability = Availability::available();
    QList<PortRule> m_ports;
    QString m_startFailure;
    bool m_defer = false;
    bool m_started = false;
    int m_startCount = 0;
    int m_stopCount = 0;
    TransferSession *m_lastSession = nullptr;
    QList<TransferSession *> m_sessions;
};

} // namespace MediaShare
