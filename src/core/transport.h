#pragma once

#include "transfersession.h"
#include "types.h"

#include <QObject>

namespace MediaShare {

class Transport : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    virtual QString id() const = 0;                 // "localsend", "quickshare", "airdrop"
    virtual Capabilities capabilities() const = 0;
    virtual Availability probe() = 0;               // cheap, re-run on network change
    virtual void start() = 0;                       // open listener, start discovery; then emit started()
    virtual void stop() = 0;                        // close sockets, cancel own sessions; then emit stopped()
    virtual QList<PortRule> ports() const = 0;      // what the firewall must allow while started
    // Returns a session owned by the caller's parent chain (the transport parents it to itself).
    virtual TransferSession *send(const Peer &peer, const QList<FileItem> &files) = 0;
    // True while a send or receive is live. The manager does not stop a transport for a
    // transient Unavailable probe while this holds; it waits for sessionsIdle().
    virtual bool hasActiveSessions() const { return false; }

signals:
    void started();
    void startFailed(const QString &reason);
    void stopped();
    void availabilityChanged(const MediaShare::Availability &availability);
    void peerFound(const MediaShare::Peer &peer);
    void peerLost(const QString &peerId);
    void incomingRequest(MediaShare::TransferSession *session);
    // The last live session finished (only transports that override hasActiveSessions()).
    void sessionsIdle();
};

} // namespace MediaShare
