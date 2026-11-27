#pragma once

#include "types.h"

#include <QObject>
#include <QVector>

namespace MediaShare {

// One transfer of a list of files to or from one peer.
// Pending -> AwaitingAccept -> Transferring -> Done | Failed | Cancelled | Rejected
class TransferSession : public QObject
{
    Q_OBJECT
public:
    enum Direction { Send, Receive };
    enum State { Pending, AwaitingAccept, Transferring, Done, Failed, Cancelled, Rejected };
    Q_ENUM(State)

    TransferSession(Direction direction, const Peer &peer, const QList<FileItem> &files,
                    QObject *parent = nullptr);

    Direction direction() const { return m_direction; }
    const Peer &peer() const { return m_peer; }
    const QList<FileItem> &files() const { return m_files; }
    State state() const { return m_state; }
    bool isFinished() const { return m_state >= Done; }
    QString error() const { return m_error; }
    // Stable reason for a failure when the transport knows it (see docs/dbus-api.md,
    // errorCode); empty otherwise, the daemon then derives one from the state and text.
    QString errorCode() const { return m_errorCode; }
    // Transferring only: every byte is written and the receiver has not confirmed yet.
    // Not a state of its own: the session is not done until the transport says so.
    bool isFinishing() const { return m_state == Transferring && m_finishing; }
    // False while totalBytes() is an estimate (or compressed bytes). Unknown is total 0.
    bool totalExact() const { return m_totalExact; }

    qint64 totalBytes() const { return m_total; }
    qint64 transferredBytes() const { return m_done; }
    qint64 fileTransferred(int index) const { return m_fileDone.value(index); }

    // Called by transports. Returns false (and changes nothing) for an illegal transition.
    bool setState(State state, const QString &error = QString(),
                  const QString &errorCode = QString());
    void addProgress(int fileIndex, qint64 bytesDoneInFile);   // absolute bytes for that file
    // For a session whose sizes were not known up front: makes totalBytes() equal
    // `total` by resizing the first file (the others keep theirs). Does nothing
    // once finished.
    void setTotalBytes(qint64 total);
    void setFinishing(bool finishing);
    void setTotalExact(bool exact);
    // Receive: where the file ended up (the name may have got a suffix).
    void setFilePath(int fileIndex, const QString &path);

    // Called by the core or UI.
    void accept();   // incoming, in AwaitingAccept: emits accepted()
    void reject();   // incoming, in AwaitingAccept: -> Rejected
    void cancel();   // any unfinished state: emits cancelRequested() then -> Cancelled

signals:
    void stateChanged(MediaShare::TransferSession::State state);
    void progress(qint64 transferred, qint64 total);
    void detailChanged();   // finishing, totalExact or a file path changed
    void accepted();
    void cancelRequested();

private:
    Direction m_direction;
    Peer m_peer;
    QList<FileItem> m_files;
    State m_state = Pending;
    QString m_error;
    QString m_errorCode;
    bool m_finishing = false;
    bool m_totalExact = true;
    qint64 m_total = 0;
    qint64 m_done = 0;
    QVector<qint64> m_fileDone;
};

} // namespace MediaShare
