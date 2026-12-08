#pragma once

#include "types.h"

#include <QMap>
#include <QObject>

namespace MediaShare {

// One row of the merged device list: the same device seen through one or more transports.
struct MergedPeer {
    QString id;                       // stable while the entry lives
    QString name;
    QString deviceType;
    QStringList addresses;
    QString fingerprint;
    QStringList protocols;            // transport ids, sorted by preference
    QString preferred;                // first of protocols
    QMap<QString, Peer> members;      // transport id -> that transport's Peer
};

class PeerRegistry : public QObject
{
    Q_OBJECT
public:
    explicit PeerRegistry(QObject *parent = nullptr);

    // Lower index = preferred. Unknown transports come last, alphabetically.
    void setPreference(const QStringList &transportIds) { m_preference = transportIds; }

    void addPeer(const Peer &peer);                      // add or update
    void removePeer(const QString &transportId, const QString &peerId);
    void removeTransport(const QString &transportId);    // drops all its peers at once

    QList<MergedPeer> peers() const;
    MergedPeer peer(const QString &mergedId) const;      // empty id if unknown

signals:
    void peerAdded(const QString &mergedId);
    void peerChanged(const QString &mergedId);
    void peerRemoved(const QString &mergedId);

private:
    struct Entry {
        QString id;
        QMap<QString, Peer> members;
    };
    int findMember(const QString &transportId, const QString &peerId) const;
    int findMatch(const Peer &peer) const;
    MergedPeer merged(const Entry &e) const;
    void dropMember(int index, const QString &transportId);

    QList<Entry> m_entries;
    QStringList m_preference;
    int m_nextId = 1;
};

} // namespace MediaShare
