#include "faketransport.h"

namespace MediaShare {

FakeTransport::FakeTransport(const QString &id, QObject *parent) : Transport(parent), m_id(id) {}

void FakeTransport::start()
{
    ++m_startCount;
    if (!m_defer)
        finishStart();
}

void FakeTransport::finishStart()
{
    if (!m_startFailure.isEmpty()) {
        emit startFailed(m_startFailure);
        return;
    }
    m_started = true;
    emit started();
}

void FakeTransport::stop()
{
    ++m_stopCount;
    if (!m_defer)
        finishStop();
}

void FakeTransport::finishStop()
{
    m_started = false;
    emit stopped();
}

void FakeTransport::setAvailability(const Availability &a)
{
    m_availability = a;
    emit availabilityChanged(a);
}

void FakeTransport::announcePeer(const Peer &peer)
{
    Peer p = peer;
    p.transportId = m_id;
    if (m_started)
        emit peerFound(p);
}

void FakeTransport::losePeer(const QString &peerId) { emit peerLost(peerId); }

TransferSession *FakeTransport::send(const Peer &peer, const QList<FileItem> &files)
{
    m_lastSession = new TransferSession(TransferSession::Send, peer, files, this);
    track(m_lastSession);
    return m_lastSession;
}

bool FakeTransport::hasActiveSessions() const
{
    for (TransferSession *s : m_sessions)
        if (!s->isFinished())
            return true;
    return false;
}

void FakeTransport::track(TransferSession *s)
{
    m_sessions << s;
    connect(s, &QObject::destroyed, this, [this, s] { m_sessions.removeAll(s); });
    connect(s, &TransferSession::stateChanged, this, [this](TransferSession::State) {
        if (!hasActiveSessions())
            emit sessionsIdle();
    });
}

TransferSession *FakeTransport::simulateIncoming(const Peer &from, const QList<FileItem> &files)
{
    m_lastSession = new TransferSession(TransferSession::Receive, from, files, this);
    track(m_lastSession);
    m_lastSession->setState(TransferSession::AwaitingAccept);
    emit incomingRequest(m_lastSession);
    return m_lastSession;
}

} // namespace MediaShare
