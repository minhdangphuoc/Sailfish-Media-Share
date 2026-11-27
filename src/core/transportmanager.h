#pragma once

#include "peerregistry.h"
#include "transport.h"

#include <QMap>
#include <QObject>

namespace MediaShare {

// Per-protocol state machine:
//   Disabled -> Starting -> Running | Degraded -> Stopping -> Disabled | Unavailable
// The user's switch is remembered; a protocol whose transport reports Unavailable stays
// enabled and starts by itself once probe() says it can.
class TransportManager : public QObject
{
    Q_OBJECT
public:
    enum ProtocolState { Disabled, Unavailable, Starting, Running, Degraded, Stopping };
    Q_ENUM(ProtocolState)

    explicit TransportManager(QObject *parent = nullptr);

    // Takes ownership. The protocol starts Disabled; call setProtocolEnabled() to turn it on.
    void addTransport(Transport *transport);

    QStringList protocolIds() const { return m_order; }
    Transport *transport(const QString &id) const;
    bool isEnabled(const QString &id) const;
    ProtocolState state(const QString &id) const;
    Availability availability(const QString &id) const;   // last probe() result
    QString reason(const QString &id) const;              // text for the Settings row

    PeerRegistry *registry() { return &m_registry; }

    // Sends to a merged peer over its preferred running transport, or over `transportId`
    // if given. Returns nullptr when no running transport reaches that peer.
    TransferSession *send(const QString &mergedPeerId, const QList<FileItem> &files,
                          const QString &transportId = QString());

public slots:
    void setProtocolEnabled(const QString &id, bool enabled);
    // Re-run probe() after a connectivity or Bluetooth change.
    void probe();
    void probe(const QString &id);

signals:
    void protocolChanged(const QString &id);
    void incomingRequest(MediaShare::TransferSession *session);

private:
    struct Entry {
        Transport *transport = nullptr;
        bool enabled = false;
        ProtocolState state = Disabled;
        Availability availability;
        QString startError;
    };
    void evaluate(const QString &id);
    void setState(const QString &id, ProtocolState state);
    void beginStop(const QString &id);
    bool live(const Entry &e) const { return e.state == Running || e.state == Degraded; }

    QMap<QString, Entry> m_entries;
    QStringList m_order;
    PeerRegistry m_registry;
};

} // namespace MediaShare
