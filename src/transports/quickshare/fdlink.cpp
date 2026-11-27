#include "fdlink.h"

#include <QSocketNotifier>
#include <QPointer>

#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

namespace MediaShare {
namespace QuickShare {

static const qint64 ReadChunk = 64 * 1024;

FdLink::FdLink(QObject *parent) : QAbstractSocket(QAbstractSocket::TcpSocket, parent)
{
    setOpenMode(QIODevice::ReadWrite | QIODevice::Unbuffered);
    setSocketState(QAbstractSocket::ConnectingState);
}

FdLink::~FdLink()
{
    releaseFd();
}

bool FdLink::attachFd(int fd)
{
    if (fd < 0 || m_fd >= 0) {
        if (fd >= 0)
            ::close(fd);
        finish(true, QStringLiteral("invalid Bluetooth connection"));
        return false;
    }
    const int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        ::close(fd);
        finish(true, QStringLiteral("cannot use the Bluetooth connection"));
        return false;
    }
    m_fd = fd;
    m_readNotifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    m_writeNotifier = new QSocketNotifier(m_fd, QSocketNotifier::Write, this);
    m_writeNotifier->setEnabled(false);
    connect(m_readNotifier, &QSocketNotifier::activated, this, [this] { onReadable(); });
    connect(m_writeNotifier, &QSocketNotifier::activated, this, [this] { onWritable(); });
    setSocketState(QAbstractSocket::ConnectedState);
    emit connected();
    return true;
}

void FdLink::failConnect(const QString &message)
{
    finish(true, message);
}

qint64 FdLink::bytesAvailable() const
{
    return m_in.size() + QIODevice::bytesAvailable();
}

qint64 FdLink::bytesToWrite() const
{
    return m_out.size();
}

qint64 FdLink::readData(char *data, qint64 maxlen)
{
    const qint64 n = qMin<qint64>(maxlen, m_in.size());
    if (n <= 0)
        return 0;
    memcpy(data, m_in.constData(), size_t(n));
    m_in.remove(0, int(n));
    return n;
}

qint64 FdLink::writeData(const char *data, qint64 len)
{
    if (m_fd < 0 || state() != QAbstractSocket::ConnectedState)
        return -1;
    m_out.append(data, int(len));
    flush();
    return len;
}

void FdLink::flush()
{
    qint64 written = 0;
    while (m_fd >= 0 && !m_out.isEmpty()) {
        const ssize_t n = ::write(m_fd, m_out.constData(), size_t(m_out.size()));
        if (n > 0) {
            m_out.remove(0, int(n));
            written += n;
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            break;
        finish(true, QStringLiteral("Bluetooth write failed"));
        return;
    }
    if (m_writeNotifier)
        m_writeNotifier->setEnabled(!m_out.isEmpty());
    if (written > 0) {
        // Like QTcpSocket, never from inside write(): callers write in a loop driven by this signal.
        m_writtenPending += written;
        if (!m_writtenQueued) {
            m_writtenQueued = true;
            QMetaObject::invokeMethod(this, "emitWritten", Qt::QueuedConnection);
        }
    }
    if (m_closeAfterFlush && m_out.isEmpty())
        finish(false, QString());
}

void FdLink::emitWritten()
{
    m_writtenQueued = false;
    const qint64 n = m_writtenPending;
    m_writtenPending = 0;
    if (n > 0)
        emit bytesWritten(n);
}

void FdLink::onWritable()
{
    flush();
}

void FdLink::onReadable()
{
    bool got = false;
    bool eof = false;
    char buf[16 * 1024];
    qint64 total = 0;
    while (m_fd >= 0 && total < ReadChunk) {
        const ssize_t n = ::read(m_fd, buf, sizeof(buf));
        if (n > 0) {
            m_in.append(buf, int(n));
            total += n;
            got = true;
            continue;
        }
        if (n == 0) {
            eof = true;
            break;
        }
        if (errno == EINTR)
            continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            break;
        QPointer<FdLink> guard(this);
        if (got)
            emit readyRead();
        if (!guard)
            return;
        finish(true, QStringLiteral("Bluetooth read failed"));
        return;
    }
    QPointer<FdLink> guard(this);
    if (got) {
        emit readyRead();
        if (!guard)
            return;
    }
    if (eof)
        finish(false, QString());
}

void FdLink::disconnectFromHost()
{
    if (state() == QAbstractSocket::UnconnectedState)
        return;
    if (m_fd >= 0 && !m_out.isEmpty()) {
        m_closeAfterFlush = true;
        setSocketState(QAbstractSocket::ClosingState);
        m_writeNotifier->setEnabled(true);
        return;
    }
    finish(false, QString());
}

void FdLink::close()
{
    m_out.clear();
    finish(false, QString());
    QIODevice::close();
}

void FdLink::finish(bool withError, const QString &message)
{
    const bool wasOpen = state() != QAbstractSocket::UnconnectedState;
    releaseFd();
    m_out.clear();
    m_closeAfterFlush = false;
    if (withError && wasOpen) {
        setSocketError(QAbstractSocket::NetworkError);
        setErrorString(message);
        QPointer<FdLink> guard(this);
        emit error(QAbstractSocket::NetworkError);
        if (!guard)
            return;
    }
    if (wasOpen) {
        setSocketState(QAbstractSocket::UnconnectedState);
        emit disconnected();
    }
}

void FdLink::releaseFd()
{
    if (m_readNotifier) {
        m_readNotifier->setEnabled(false);
        m_readNotifier->deleteLater();
        m_readNotifier = nullptr;
    }
    if (m_writeNotifier) {
        m_writeNotifier->setEnabled(false);
        m_writeNotifier->deleteLater();
        m_writeNotifier = nullptr;
    }
    if (m_fd >= 0) {
        ::close(m_fd);
        m_fd = -1;
    }
}

} // namespace QuickShare
} // namespace MediaShare
