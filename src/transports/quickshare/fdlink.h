#pragma once

// A connected stream file descriptor (Bluetooth RFCOMM from BlueZ, or a socketpair in tests)
// presented as a QAbstractSocket, so Connection treats it exactly like a TCP socket: it watches
// state(), connected(), disconnected() and error(). There is no socket engine behind it; reading,
// writing and the state machine are done here (the same approach QSslSocket takes).

#include <QAbstractSocket>
#include <QByteArray>

class QSocketNotifier;

namespace MediaShare {
namespace QuickShare {

class FdLink : public QAbstractSocket
{
    Q_OBJECT
public:
    // Starts in ConnectingState, waiting for attachFd() or failConnect().
    explicit FdLink(QObject *parent = nullptr);
    ~FdLink() override;

    // Takes ownership of fd (closes it when the link closes). Makes it non-blocking, becomes
    // connected and emits connected(). Returns false (and fails the link) if fd is invalid.
    bool attachFd(int fd);
    // A link that never got a descriptor: reports the error and becomes unconnected.
    void failConnect(const QString &message);

    qint64 bytesAvailable() const override;
    qint64 bytesToWrite() const override;
    // Flushes pending output, then closes. The disconnected() signal follows.
    void disconnectFromHost() override;
    // Drops pending output and closes at once.
    void close() override;

protected:
    qint64 readData(char *data, qint64 maxlen) override;
    qint64 writeData(const char *data, qint64 len) override;

private slots:
    void emitWritten();

private:
    void onReadable();
    void onWritable();
    void flush();
    void finish(bool withError, const QString &message);
    void releaseFd();

    int m_fd = -1;
    QSocketNotifier *m_readNotifier = nullptr;
    QSocketNotifier *m_writeNotifier = nullptr;
    QByteArray m_in;
    QByteArray m_out;
    bool m_closeAfterFlush = false;
    qint64 m_writtenPending = 0;     // bytes written but bytesWritten() not yet emitted
    bool m_writtenQueued = false;
};

} // namespace QuickShare
} // namespace MediaShare
