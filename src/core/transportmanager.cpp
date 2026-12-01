#include "transportmanager.h"

#include <cstdio>

namespace MediaShare {

static bool tmDevLogEnabled()
{
#ifdef MEDIASHARE_DEV_LOGS
    return true;
#else
    return qEnvironmentVariableIsSet("MEDIASHARE_DEV_LOG");
#endif
}

static void tmLog(const QString &msg)
{
    if (!tmDevLogEnabled())
        return;
    printf("mediashare: %s\n", qPrintable(msg));
    fflush(stdout);
}

static const char *protoStateLabel(TransportManager::ProtocolState st)
{
    switch (st) {
    case TransportManager::Disabled:    return "disabled";
    case TransportManager::Unavailable: return "unavailable";
    case TransportManager::Starting:    return "starting";
    case TransportManager::Running:     return "running";
    case TransportManager::Degraded:    return "degraded";
    case TransportManager::Stopping:    return "stopping";
    }
    return "unknown";
}

TransportManager::TransportManager(QObject *parent) : QObject(parent) {}

void TransportManager::addTransport(Transport *t)
{
    const QString id = t->id();
    t->setParent(this);
    Entry e;
    e.transport = t;
    e.availability = t->probe();
    m_entries.insert(id, e);
    m_order << id;
    m_registry.setPreference(m_order);

    connect(t, &Transport::started, this, [this, id] {
        Entry &e = m_entries[id];
        if (e.state != Starting)
            return;
        setState(id, e.availability.state == Availability::Degraded ? Degraded : Running);
        if (!m_entries[id].enabled)
            evaluate(id);   // switched off while it was starting
    });
    connect(t, &Transport::startFailed, this, [this, id](const QString &reason) {
        Entry &e = m_entries[id];
        if (e.state != Starting)
            return;
        tmLog(QStringLiteral("protocol %1 start failed: %2").arg(id, reason));
        e.startError = reason;
        m_registry.removeTransport(id);
        setState(id, Unavailable);
        if (!m_entries[id].enabled)
            evaluate(id);   // switched off while it was starting
    });
    connect(t, &Transport::stopped, this, [this, id] {
        if (m_entries[id].state != Stopping)
            return;
        m_entries[id].state = Disabled;   // evaluate() below picks the real next state
        evaluate(id);
        if (m_entries[id].state == Disabled)
            emit protocolChanged(id);     // setState() saw no change
    });
    connect(t, &Transport::availabilityChanged, this, [this, id] { evaluate(id); });
    // A stop deferred for a live session is decided again once the session is over.
    connect(t, &Transport::sessionsIdle, this, [this, id] { evaluate(id); });
    connect(t, &Transport::peerFound, this, [this, id](const Peer &p) {
        if (live(m_entries[id]))
            m_registry.addPeer(p);
    });
    connect(t, &Transport::peerLost, this, [this, id](const QString &peerId) {
        m_registry.removePeer(id, peerId);
    });
    connect(t, &Transport::incomingRequest, this, [this, id](TransferSession *s) {
        if (live(m_entries[id]))
            emit incomingRequest(s);
        else
            s->reject();
    });
}

Transport *TransportManager::transport(const QString &id) const
{
    return m_entries.value(id).transport;
}
bool TransportManager::isEnabled(const QString &id) const { return m_entries.value(id).enabled; }
TransportManager::ProtocolState TransportManager::state(const QString &id) const
{
    return m_entries.value(id).state;
}
Availability TransportManager::availability(const QString &id) const
{
    return m_entries.value(id).availability;
}

QString TransportManager::reason(const QString &id) const
{
    const Entry e = m_entries.value(id);
    if (e.state == Unavailable)
        return e.availability.state == Availability::Unavailable ? e.availability.reasonText
                                                                  : e.startError;
    if (e.state == Degraded)
        return e.availability.reasonText;
    return QString();
}

void TransportManager::setProtocolEnabled(const QString &id, bool enabled)
{
    if (!m_entries.contains(id) || m_entries[id].enabled == enabled)
        return;
    tmLog(QStringLiteral("protocol %1 enabled=%2").arg(id, enabled ? QStringLiteral("true") : QStringLiteral("false")));
    m_entries[id].enabled = enabled;
    evaluate(id);
}

void TransportManager::probe()
{
    for (const QString &id : m_order)
        evaluate(id);
}

void TransportManager::probe(const QString &id)
{
    if (m_entries.contains(id))
        evaluate(id);
}

void TransportManager::setState(const QString &id, ProtocolState state)
{
    if (m_entries[id].state == state)
        return;
    const ProtocolState prev = m_entries[id].state;
    m_entries[id].state = state;
    const QString why = reason(id);
    tmLog(why.isEmpty()
              ? QStringLiteral("protocol %1 state: %2 -> %3")
                    .arg(id, QLatin1String(protoStateLabel(prev)), QLatin1String(protoStateLabel(state)))
              : QStringLiteral("protocol %1 state: %2 -> %3 (%4)")
                    .arg(id, QLatin1String(protoStateLabel(prev)), QLatin1String(protoStateLabel(state)), why));
    emit protocolChanged(id);
}

void TransportManager::beginStop(const QString &id)
{
    // Peers vanish from the list now, not when the transport finishes closing.
    m_registry.removeTransport(id);
    setState(id, Stopping);
    m_entries[id].transport->stop();
}

// Brings the protocol to the state the switch and probe() ask for.
void TransportManager::evaluate(const QString &id)
{
    Entry &e = m_entries[id];
    if (e.state == Stopping || e.state == Starting)
        return;   // settled again when started()/stopped()/startFailed() arrives

    e.availability = e.transport->probe();
    const bool canRun = e.availability.state != Availability::Unavailable;

    if (!e.enabled) {
        if (live(e))
            beginStop(id);
        else
            setState(id, Disabled);
    } else if (!canRun) {
        e.startError.clear();
        if (live(e) && e.transport->hasActiveSessions()) {
            // A probe that momentarily fails (association blip, busy add-on) must not tear
            // down a transfer. Keep running, flagged Degraded with the reason; a genuine
            // loss fails the sessions first, and sessionsIdle() re-runs this check.
            if (e.state != Degraded)
                setState(id, Degraded);
            else
                emit protocolChanged(id);
        } else if (live(e)) {
            beginStop(id);
        } else {
            setState(id, Unavailable);
        }
    } else if (live(e)) {
        ProtocolState s = e.availability.state == Availability::Degraded ? Degraded : Running;
        if (s != e.state)
            setState(id, s);
        else
            emit protocolChanged(id);   // reason text may have changed
    } else {
        setState(id, Starting);
        e.transport->start();
    }
}

TransferSession *TransportManager::send(const QString &mergedPeerId, const QList<FileItem> &files,
                                        const QString &transportId)
{
    const MergedPeer p = m_registry.peer(mergedPeerId);
    if (p.id.isEmpty())
        return nullptr;
    for (const QString &proto : p.protocols) {
        if (!transportId.isEmpty() && proto != transportId)
            continue;
        if (live(m_entries[proto]))
            return m_entries[proto].transport->send(p.members[proto], files);
    }
    return nullptr;
}

} // namespace MediaShare
