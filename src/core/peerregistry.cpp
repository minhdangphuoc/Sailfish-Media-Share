#include "peerregistry.h"

#include <algorithm>

namespace MediaShare {

PeerRegistry::PeerRegistry(QObject *parent) : QObject(parent) {}

int PeerRegistry::findMember(const QString &transportId, const QString &peerId) const
{
    for (int i = 0; i < m_entries.size(); ++i) {
        auto it = m_entries[i].members.constFind(transportId);
        if (it != m_entries[i].members.constEnd() && it->id == peerId)
            return i;
    }
    return -1;
}

// Merge by fingerprint; otherwise by name plus a shared address. An entry never takes
// a second peer from the same transport, so two devices of one protocol stay separate.
int PeerRegistry::findMatch(const Peer &p) const
{
    for (int i = 0; i < m_entries.size(); ++i) {
        const Entry &e = m_entries[i];
        if (e.members.contains(p.transportId))
            continue;
        for (const Peer &m : e.members) {
            if (!p.fingerprint.isEmpty() && p.fingerprint == m.fingerprint)
                return i;
            if (p.fingerprint.isEmpty() || m.fingerprint.isEmpty()) {
                if (p.name != m.name)
                    continue;
                for (const QString &a : p.addresses)
                    if (m.addresses.contains(a))
                        return i;
            }
        }
    }
    return -1;
}

void PeerRegistry::addPeer(const Peer &peer)
{
    int i = findMember(peer.transportId, peer.id);
    if (i >= 0) {
        m_entries[i].members[peer.transportId] = peer;
        emit peerChanged(m_entries[i].id);
        return;
    }
    i = findMatch(peer);
    if (i >= 0) {
        m_entries[i].members[peer.transportId] = peer;
        emit peerChanged(m_entries[i].id);
        return;
    }
    Entry e;
    e.id = QStringLiteral("m%1").arg(m_nextId++);
    e.members[peer.transportId] = peer;
    m_entries.append(e);
    emit peerAdded(e.id);
}

void PeerRegistry::dropMember(int index, const QString &transportId)
{
    Entry &e = m_entries[index];
    e.members.remove(transportId);
    const QString id = e.id;
    if (e.members.isEmpty()) {
        m_entries.removeAt(index);
        emit peerRemoved(id);
    } else {
        emit peerChanged(id);
    }
}

void PeerRegistry::removePeer(const QString &transportId, const QString &peerId)
{
    int i = findMember(transportId, peerId);
    if (i >= 0)
        dropMember(i, transportId);
}

void PeerRegistry::removeTransport(const QString &transportId)
{
    for (int i = m_entries.size() - 1; i >= 0; --i)
        if (m_entries[i].members.contains(transportId))
            dropMember(i, transportId);
}

MergedPeer PeerRegistry::merged(const Entry &e) const
{
    MergedPeer m;
    m.id = e.id;
    m.members = e.members;
    m.protocols = e.members.keys();
    std::sort(m.protocols.begin(), m.protocols.end(), [this](const QString &a, const QString &b) {
        int ia = m_preference.indexOf(a), ib = m_preference.indexOf(b);
        if (ia < 0) ia = m_preference.size();
        if (ib < 0) ib = m_preference.size();
        return ia != ib ? ia < ib : a < b;
    });
    m.preferred = m.protocols.first();
    const Peer &lead = e.members[m.preferred];
    m.name = lead.name;
    m.deviceType = lead.deviceType;
    for (const Peer &p : e.members) {
        for (const QString &a : p.addresses)
            if (!m.addresses.contains(a))
                m.addresses << a;
        if (m.fingerprint.isEmpty())
            m.fingerprint = p.fingerprint;
    }
    return m;
}

QList<MergedPeer> PeerRegistry::peers() const
{
    QList<MergedPeer> out;
    for (const Entry &e : m_entries)
        out << merged(e);
    return out;
}

MergedPeer PeerRegistry::peer(const QString &mergedId) const
{
    for (const Entry &e : m_entries)
        if (e.id == mergedId)
            return merged(e);
    return MergedPeer();
}

} // namespace MediaShare
