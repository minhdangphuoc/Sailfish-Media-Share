#include "transfersession.h"

namespace MediaShare {

TransferSession::TransferSession(Direction direction, const Peer &peer,
                                 const QList<FileItem> &files, QObject *parent)
    : QObject(parent), m_direction(direction), m_peer(peer), m_files(files),
      m_fileDone(files.size(), 0)
{
    for (const FileItem &f : files)
        m_total += f.size;
}

static bool allowed(TransferSession::State from, TransferSession::State to)
{
    using S = TransferSession::State;
    switch (from) {
    case S::Pending:        return to == S::AwaitingAccept || to == S::Failed || to == S::Cancelled;
    case S::AwaitingAccept: return to == S::Transferring || to == S::Rejected
                                   || to == S::Failed || to == S::Cancelled;
    case S::Transferring:   return to == S::Done || to == S::Failed || to == S::Cancelled;
    default:                return false;
    }
}

bool TransferSession::setState(State state, const QString &error, const QString &errorCode)
{
    if (!allowed(m_state, state))
        return false;
    m_state = state;
    if (state == Failed) {
        m_error = error;
        m_errorCode = errorCode;
    }
    emit stateChanged(state);
    return true;
}

void TransferSession::addProgress(int fileIndex, qint64 bytesDoneInFile)
{
    if (fileIndex < 0 || fileIndex >= m_fileDone.size() || m_state != Transferring)
        return;
    m_done += bytesDoneInFile - m_fileDone[fileIndex];
    m_fileDone[fileIndex] = bytesDoneInFile;
    emit progress(m_done, m_total);
}

void TransferSession::setTotalBytes(qint64 total)
{
    if (m_files.isEmpty() || total < 0 || total == m_total || isFinished())
        return;
    const qint64 others = m_total - m_files[0].size;
    const qint64 size = qMax<qint64>(0, total - others);
    m_total = others + size;
    m_files[0].size = size;
    if (m_state == Transferring)
        emit progress(m_done, m_total);
}

void TransferSession::setFinishing(bool finishing)
{
    if (m_state != Transferring || m_finishing == finishing)
        return;
    m_finishing = finishing;
    emit detailChanged();
}

void TransferSession::setTotalExact(bool exact)
{
    if (m_totalExact == exact || isFinished())
        return;
    m_totalExact = exact;
    emit detailChanged();
}

void TransferSession::setFilePath(int fileIndex, const QString &path)
{
    if (fileIndex < 0 || fileIndex >= m_files.size() || m_files[fileIndex].path == path)
        return;
    m_files[fileIndex].path = path;
    emit detailChanged();
}

void TransferSession::accept()
{
    if (m_direction == Receive && m_state == AwaitingAccept)
        emit accepted();
}

void TransferSession::reject()
{
    if (m_direction == Receive)
        setState(Rejected);
}

void TransferSession::cancel()
{
    if (isFinished())
        return;
    emit cancelRequested();
    setState(Cancelled);
}

} // namespace MediaShare
