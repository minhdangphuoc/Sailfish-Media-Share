#include "connection.h"

#include <QAbstractSocket>
#include <QHostAddress>
#include <QDir>
#include <QFileInfo>
#include <QStorageInfo>

#include <sys/ioctl.h>
#include <linux/sockios.h>

#include <cstdio>
#include <limits>

namespace MediaShare {
namespace QuickShare {

const char TextMimePlain[] = "text/x-quickshare-text";
const char TextMimeUrl[] = "text/x-quickshare-url";

static const int MaxFrame = 5 * 1024 * 1024;       // same sane limit as NearDrop
static const int MaxBuffered = 2 * MaxFrame;
static const int MaxBytesPayloads = 8;
static const int MaxItems = 1000;
static const int IdleMs = 45000;
static const int KeepAliveMs = 10000;
static const int ConnectMs = 10000;
static const int CloseMs = 5000;
static const int DrainMs = 60000;    // sender: wait this long for the receiver to close first (Nearby: 60 s)
static const qint64 SendBacklog = 512 * 1024;
static const qint64 BtSendBacklog = 8 * 1024;   // user-space queue on Bluetooth: LAST_WRITE never waits behind more
static const qint64 BtChunkSize = 4 * 1024;     // payload chunk body on Bluetooth (Nearby: 1980 bytes)
static const int UpJoinMs = 42000;       // join the offered Wi-Fi network: longer than the joiner's 40 s, which is longer than the helper's 37 s
static const int UpConnectMs = 10000;    // TCP connect on it
static const int UpIntroMs = 10000;      // introduction and acknowledgement
static const int UpSwitchMs = 30000;     // LAST_WRITE / SAFE_TO_CLOSE exchange: longest stretch without old-link progress
static const int RetireMs = 10000;       // old link after the switch: wait for the peer's DISCONNECTION, flush our bytes
static const int UpPrepareMs = 35000;    // initiator: the provider must answer offer() within this time
static const int UpAcceptMs = 60000;     // initiator: the responder must connect within this time
static const qint64 UpgradeMinBytes = 1000000;   // as Nearby: smaller transfers are not upgraded
static const int HoldPayloadMs = 3000;   // sender on Bluetooth: wait this long for an upgrade offer before sending
static const int ProgressMs = 2000;      // progress line interval while payload goes out on a socket

static QString mbText(qint64 bytes)
{
    return QString::number(bytes / 1e6, 'f', 2);
}

QString Connection::stamp() const
{
    return QStringLiteral("[+%1 s]").arg(m_clock.elapsed() / 1000.0, 0, 'f', 3);
}

void Connection::logf(const char *what, const QString &detail)
{
    printf("quickshare: %s %s %s\n", qPrintable(stamp()), what, qPrintable(detail));
    fflush(stdout);
}

static qint64 frameLength(const QByteArray &b)
{
    return (quint32(quint8(b.at(0))) << 24) | (quint32(quint8(b.at(1))) << 16)
           | (quint32(quint8(b.at(2))) << 8) | quint8(b.at(3));
}

void Connection::uplog(const QString &text)
{
    printf("quickshare: %s upgrade [+%lld ms] %s\n", qPrintable(stamp()), m_upClock.isValid() ? qint64(m_upClock.elapsed()) : qint64(0),
           qPrintable(text));
    fflush(stdout);
}

bool Connection::onBluetooth() const
{
    return m_link == m_oldLink && m_cfg.medium == QLatin1String("bluetooth");
}

// Bytes still in the kernel send queue of a TCP link; -1 when unknown (Bluetooth, or the ioctl fails).
qint64 Connection::kernelQueue(QIODevice *dev)
{
    auto *s = qobject_cast<QTcpSocket *>(dev);
    if (!s || s->socketDescriptor() < 0)
        return -1;
    int n = 0;
    return ioctl(int(s->socketDescriptor()), SIOCOUTQ, &n) == 0 ? qint64(n) : qint64(-1);
}

Connection::Connection(Role role, QIODevice *link, const ConnectionConfig &config, QObject *parent)
    : QObject(parent), m_role(role), m_link(link), m_cfg(config),
      m_phase(role == Receiver ? RcvConnRequest : SndServerInit),
      m_ukey(role == Receiver ? Ukey2::Server : Ukey2::Client)
{
    m_clock.start();
    m_link->setParent(this);
    m_oldLink = link;
    attachLink(m_link);
    m_idle.setSingleShot(true);
    connect(&m_idle, &QTimer::timeout, this, [this] { fail(QStringLiteral("timed out")); });
    m_keepAlive.setInterval(KeepAliveMs);
    connect(&m_keepAlive, &QTimer::timeout, this, [this] {
        if (m_phase == Secure)
            sendSecure(encodeKeepAlive(false));
    });
    m_connectTimeout.setSingleShot(true);
    connect(&m_connectTimeout, &QTimer::timeout, this, [this] { fail(QStringLiteral("connect timed out")); });
    m_closeTimeout.setSingleShot(true);
    connect(&m_closeTimeout, &QTimer::timeout, this, [this] { onLinkClosed(); });
    m_holdTimer.setSingleShot(true);
    connect(&m_holdTimer, &QTimer::timeout, this, [this] {
        if (!m_holdPayload)
            return;
        m_holdPayload = false;
        logf("upgrade: no offer within 3 s, sending over", m_cfg.medium);
        pumpSend();
    });
    m_progressTimer.setInterval(ProgressMs);
    connect(&m_progressTimer, &QTimer::timeout, this, [this] {
        const qint64 kq = kernelQueue(m_link);
        if (m_allQueued && m_drainedMs < 0 && m_link->bytesToWrite() == 0 && kq == 0) {
            m_drainedMs = m_clock.elapsed();
            logf("kernel queue drained", QStringLiteral("+%1 s after the last chunk was queued")
                                              .arg((m_drainedMs - m_queuedMs) / 1000.0, 0, 'f', 1));
            m_progressTimer.stop();
            return;
        }
        QString line = QStringLiteral("%1 MB sent, %2 MB written to the socket, link %3")
                           .arg(mbText(m_payQueued), mbText(m_written[linkIndex(m_link)]), linkName(m_link));
        if (kq >= 0)
            line += QStringLiteral(", kernel queue %1 KB").arg(kq / 1024);
        logf("progress:", line);
    });
    m_upTimer.setSingleShot(true);
    connect(&m_upTimer, &QTimer::timeout, this, [this] { onUpTimeout(); });
    m_retireTimer.setSingleShot(true);
    connect(&m_retireTimer, &QTimer::timeout, this, [this] {
        closeRetiring(QStringLiteral("no DISCONNECTION from the peer within 10 s"));
    });
    m_drainTimeout.setSingleShot(true);
    connect(&m_drainTimeout, &QTimer::timeout, this, [this] {
        if (m_phase != Secure)
            return;
        logf("receiver did not close the connection within 60 s; closing it", m_peerName);
        sendSecure(encodeDisconnection());
        closeLink();
    });
    m_ourEndpointInfo = encodeEndpointInfo(m_cfg.deviceName, m_cfg.deviceType);
    resetIdle();
    if (role == Receiver && m_link->bytesAvailable() > 0)
        QMetaObject::invokeMethod(this, "onReadyRead", Qt::QueuedConnection);
}

Connection::~Connection()
{
    for (auto it = m_rxFiles.begin(); it != m_rxFiles.end(); ++it) {
        if (!it->done && it->sink)
            it->sink->abort();
    }
}

qint64 Connection::randomPayloadId()
{
    const QByteArray b = randomBytes(8);
    if (b.size() != 8)
        return 0;
    qint64 v = 0;
    memcpy(&v, b.constData(), 8);
    v &= Q_INT64_C(0x7fffffffffffffff);
    return v ? v : 1;
}

void Connection::resetIdle()
{
    if (m_allQueued)
        return;         // a draining sender waits for DrainMs, not for the idle timer
    m_idle.start(IdleMs);
}

// ---- sender entry ----

void Connection::startSend(TransferSession *session)
{
    m_session = session;
    connect(session, &TransferSession::cancelRequested, this, &Connection::onSessionCancelRequested);
    connect(session, &TransferSession::stateChanged, this, &Connection::onSessionState);

    // Build the item list now so a missing file fails before any network traffic.
    const QList<FileItem> &files = session->files();
    for (int i = 0; i < files.size(); ++i) {
        const FileItem &f = files.at(i);
        TxItem t;
        t.index = i;
        t.payloadId = randomPayloadId();
        if (!t.payloadId) {
            fail(QStringLiteral("secure random bytes are unavailable"));
            return;
        }
        if (f.mimeType == QLatin1String(TextMimePlain) || f.mimeType == QLatin1String(TextMimeUrl)) {
            t.isText = true;
            t.path = f.path;
            t.size = f.path.toUtf8().size();
        } else {
            const QFileInfo fi(f.path);
            if (!fi.isFile() || !fi.isReadable()) {
                fail(QStringLiteral("cannot read ") + f.name);
                return;
            }
            t.path = f.path;
            t.size = fi.size();
        }
        m_tx << t;
    }
    if (m_tx.isEmpty() || m_tx.size() > MaxItems) {
        fail(QStringLiteral("nothing to send or too many items"));
        return;
    }
    auto *s = qobject_cast<QAbstractSocket *>(m_link);
    logf("sending", QStringLiteral("%1 item(s) to %2 (%3)").arg(m_tx.size())
                        .arg(session->peer().name, m_cfg.remoteAddress));
    if (s && s->state() != QAbstractSocket::ConnectedState) {
        m_connectTimeout.start(ConnectMs);
    } else {
        onLinkConnected();
    }
}

void Connection::onLinkConnected()
{
    m_connectTimeout.stop();
    if (m_role != Sender || m_phase != SndServerInit)
        return;
    sendFrame(encodeConnectionRequest(m_cfg.endpointId, m_cfg.deviceName, m_ourEndpointInfo, m_cfg.requestMediums));
    const QByteArray init = m_ukey.clientInit();
    if (init.isEmpty()) {
        fail(QStringLiteral("cannot start key exchange"));
        return;
    }
    sendFrame(init);
    resetIdle();
}

// ---- link I/O ----

void Connection::onReadyRead() { readDevice(m_link); }

void Connection::attachLink(QIODevice *dev)
{
    connect(dev, &QIODevice::readyRead, this, [this, dev] { readDevice(dev); });
    connect(dev, &QIODevice::bytesWritten, this, [this, dev](qint64 n) {
        const int li = linkIndex(dev);
        m_written[li] += n;
        if (m_payStart[li] >= 0)
            m_payEnd[li] = m_clock.elapsed();
        if (dev == m_prior && m_upState == UpSwitching) {
            m_upTimer.start(UpSwitchMs);        // progress on the old link
            resetIdle();
            if (!m_drainedLogged && m_prior->bytesToWrite() == 0) {
                m_drainedLogged = true;
                uplog(QStringLiteral("old link: backlog drained"));
            }
        }
        onBytesWritten();
    });
    auto *s = qobject_cast<QAbstractSocket *>(dev);
    if (!s)
        return;
    connect(s, &QAbstractSocket::connected, this, [this, dev] {
        if (dev == m_link)
            onLinkConnected();
        else if (dev == m_up)
            onUpConnected();
    });
    connect(s, &QAbstractSocket::disconnected, this, [this, dev] {
        if (dev == m_link)
            onLinkClosed();
        else if (dev == m_up)
            abortUpgrade(QStringLiteral("new connection closed"));
        else if (dev == m_prior)
            onPriorClosed();
    });
    connect(s, static_cast<void (QAbstractSocket::*)(QAbstractSocket::SocketError)>(&QAbstractSocket::error),
            this, [this, dev, s](QAbstractSocket::SocketError) {
                if (dev == m_link) {
                    if (m_phase < Closing)
                        fail(QStringLiteral("network error: ") + s->errorString());
                } else if (dev == m_up) {
                    abortUpgrade(s->errorString());
                } else if (dev == m_prior) {
                    onPriorClosed();
                }
            });
}

// Bytes from the old link are frames of the connection until the switch is done; bytes from the
// new socket wait in m_upIn until then.
void Connection::readDevice(QIODevice *dev)
{
    if (m_phase >= Closing)
        return;
    const QByteArray data = dev->readAll();
    if (!data.isEmpty())
        resetIdle();
    (dev == m_oldLink ? m_oldRx : m_newRx) += data.size();
    if (dev == m_up) {
        if (data.size() > MaxBuffered - m_upIn.size()) {
            abortUpgrade(QStringLiteral("too much buffered data on the new connection"));
            return;
        }
        m_upIn.append(data);
        processUpFrames();
    } else if (dev == m_link && m_prior) {
        if (data.size() > MaxBuffered - m_upIn.size()) {
            fail(QStringLiteral("too much buffered data during upgrade"));
            return;
        }
        m_upIn.append(data);
    } else {
        if (data.size() > MaxBuffered - m_in.size()) {
            fail(QStringLiteral("too much buffered data"));
            return;
        }
        if (dev == m_prior && m_upState == UpSwitching)
            m_upTimer.start(UpSwitchMs);        // progress on the old link
        m_in.append(data);
        processFrames();
    }
}

void Connection::processFrames()
{
    while (m_phase < Closing && m_in.size() >= 4) {
        const quint32 len = (quint32(quint8(m_in.at(0))) << 24) | (quint32(quint8(m_in.at(1))) << 16)
                            | (quint32(quint8(m_in.at(2))) << 8) | quint8(m_in.at(3));
        if (len > quint32(MaxFrame)) {
            fail(QStringLiteral("frame too large"));
            return;
        }
        if (m_in.size() < int(4 + len))
            return;
        const QByteArray frame = m_in.mid(4, int(len));
        m_in.remove(0, int(4 + len));
        resetIdle();
        handleFrame(frame);
    }
}

void Connection::sendFrame(const QByteArray &data) { writeFrame(m_link, data); }

void Connection::writeFrame(QIODevice *dev, const QByteArray &data)
{
    if (m_phase == Closed || !dev)
        return;
    QByteArray out;
    const quint32 n = quint32(data.size());
    out.append(char(n >> 24)); out.append(char(n >> 16)); out.append(char(n >> 8)); out.append(char(n));
    out.append(data);
    (dev == m_oldLink ? m_oldTx : m_newTx) += out.size();
    dev->write(out);
}

void Connection::sendSecure(const QByteArray &offlineFrame)
{
    if (m_holdWrites) {
        m_held << offlineFrame;      // encrypted later, so the sequence numbers follow the wire order
        return;
    }
    if (m_newPlain && m_link != m_oldLink) {   // the upgraded link, encryption negotiated off
        writeFrame(m_link, offlineFrame);
        return;
    }
    writeSecure(m_link, offlineFrame);
}

void Connection::writeSecure(QIODevice *dev, const QByteArray &offlineFrame)
{
    const QByteArray enc = m_channel.encrypt(offlineFrame);
    if (enc.isEmpty()) {
        fail(QStringLiteral("encryption failed"));
        return;
    }
    writeFrame(dev, enc);
}

void Connection::sendBytesPayload(qint64 id, const QByteArray &data)
{
    PayloadHeader h;
    h.id = id;
    h.type = PayloadBytes;
    h.totalSize = data.size();
    PayloadChunk c;
    c.offset = 0;
    c.flags = 0;
    c.body = data;
    sendSecure(encodePayloadTransfer(h, c));
    PayloadChunk last;
    last.offset = data.size();
    last.flags = ChunkLast;
    sendSecure(encodePayloadTransfer(h, last));     // Android sends the last-chunk marker as its own frame
}

void Connection::sendSharing(const QByteArray &sharingFrame)
{
    const qint64 id = randomPayloadId();
    if (!id) {
        fail(QStringLiteral("secure random bytes are unavailable"));
        return;
    }
    sendBytesPayload(id, sharingFrame);
}

int Connection::linkIndex(QIODevice *dev) const
{
    return dev == m_oldLink ? 0 : 1;
}

QString Connection::linkName(QIODevice *dev) const
{
    return dev == m_oldLink ? m_cfg.medium : QStringLiteral("wifi");
}

// End of the transfer: where the time went, and the throughput of each link while it carried payload.
void Connection::logTimes()
{
    if (m_role != Sender || m_acceptMs < 0)
        return;
    const qint64 now = m_clock.elapsed();
    QStringList links;
    for (int i = 1; i >= 0; --i) {
        if (m_payStart[i] < 0)
            continue;
        const double secs = qMax<qint64>(m_payEnd[i] - m_payStart[i], 1) / 1000.0;
        QString one = QStringLiteral("%1 %2 MB in %3 s = %4 MB/s").arg(i ? QStringLiteral("wifi") : m_cfg.medium,
                    mbText(m_written[i]), QString::number(secs, 'f', 1), QString::number(m_written[i] / 1e6 / secs, 'f', 2));
        if (m_drainedMs > m_payStart[i])
            one += QStringLiteral(", delivered to the peer's TCP at %1 MB/s")
                       .arg(m_written[i] / 1e6 / ((m_drainedMs - m_payStart[i]) / 1000.0), 0, 'f', 2);
        links << one;
    }
    logf("throughput:", QStringLiteral("total %1 s, accept to end %2 s; %3")
                            .arg(now / 1000.0, 0, 'f', 1).arg((now - m_acceptMs) / 1000.0, 0, 'f', 1)
                            .arg(links.isEmpty() ? QStringLiteral("no payload sent") : links.join(QStringLiteral("; "))));
}

void Connection::onBytesWritten()
{
    if (m_role == Sender && m_accepted && m_phase == Secure)
        pumpSend();
}

// ---- frame dispatch ----

void Connection::handleFrame(const QByteArray &frame)
{
    switch (m_phase) {
    case RcvConnRequest: case RcvClientInit: case RcvClientFinish: case RcvConnResponse:
        handleReceiverHandshake(frame);
        break;
    case SndServerInit: case SndConnResponse:
        handleSenderHandshake(frame);
        break;
    case Secure:
        handleSecure(frame);
        break;
    default:
        break;
    }
}

void Connection::handleReceiverHandshake(const QByteArray &frame)
{
    switch (m_phase) {
    case RcvConnRequest: {
        OfflineFrame f;
        if (!decodeOfflineFrame(frame, &f) || f.type != OfflineConnectionRequest) {
            fail(QStringLiteral("expected ConnectionRequest"));
            return;
        }
        bool hasName = false;
        if (!decodeEndpointInfo(f.endpointInfo, &m_peerName, &m_peerType, &hasName) || !hasName
            || m_peerName.isEmpty())
            m_peerName = QStringLiteral("Quick Share device");
        m_peerEndpointId = f.endpointId;
        m_peerMediums = f.mediums;
        logf("connection request from", QStringLiteral("%1 (endpoint %2, %3), upgrade mediums: %4")
                 .arg(m_peerName, m_peerEndpointId, m_cfg.remoteAddress, mediumListText(f.mediums)));
        m_phase = RcvClientInit;
        break;
    }
    case RcvClientInit: {
        const QByteArray reply = m_ukey.serverHandleClientInit(frame);
        if (reply.isEmpty()) {
            fail(m_ukey.error(), m_ukey.alertType());
            return;
        }
        sendFrame(reply);
        m_phase = RcvClientFinish;
        break;
    }
    case RcvClientFinish:
        if (!m_ukey.serverHandleClientFinish(frame)) {
            fail(m_ukey.error(), m_ukey.alertType());
            return;
        }
        m_channel = m_ukey.channel();
        m_code = m_ukey.pairingCode();
        logf("UKEY2 handshake done, pairing code", m_code);
        m_phase = RcvConnResponse;
        break;
    case RcvConnResponse: {
        bool plain = true;
        const int resp = takeConnectionResponse(frame, &plain);
        if (resp != ResponseAccept) {
            fail(QStringLiteral("peer did not accept the connection"));
            return;
        }
        becomeSecure(plain);
        break;
    }
    default:
        break;
    }
}

void Connection::handleSenderHandshake(const QByteArray &frame)
{
    if (m_phase == SndServerInit) {
        const QByteArray finish = m_ukey.clientHandleServerInit(frame);
        if (finish.isEmpty()) {
            fail(m_ukey.error(), m_ukey.alertType());
            return;
        }
        sendFrame(finish);
        sendFrame(encodeConnectionResponse(true));
        m_channel = m_ukey.channel();
        m_code = m_ukey.pairingCode();
        logf("UKEY2 handshake done (sending), pairing code", m_code);
        if (m_session) {
            m_session->setProperty("pairingCode", m_code);
            emit pairingCode(m_session, m_code);
        }
        m_phase = SndConnResponse;
    } else {
        bool plain = true;
        const int resp = takeConnectionResponse(frame, &plain);
        if (resp != ResponseAccept) {
            fail(QStringLiteral("peer rejected the connection"));
            return;
        }
        becomeSecure(plain);
    }
}

// Returns the response code, or -1 when the frame is not a ConnectionResponse. NearDrop sends
// and expects this one frame in the clear. If it does not parse as an OfflineFrame, try to
// decrypt it (UNVERIFIED whether any Android build does that).
int Connection::takeConnectionResponse(const QByteArray &frame, bool *wasPlain)
{
    OfflineFrame f;
    if (decodeOfflineFrame(frame, &f) && f.type == OfflineConnectionResponse) {
        *wasPlain = true;
        return f.response;
    }
    QByteArray plain;
    if (m_channel.decrypt(frame, &plain) && decodeOfflineFrame(plain, &f) && f.type == OfflineConnectionResponse) {
        *wasPlain = false;
        return f.response;
    }
    return -1;
}

void Connection::becomeSecure(bool replyPlain)
{
    const QByteArray signedData = randomBytes(72);
    const QByteArray secretId = randomBytes(6);
    if (signedData.size() != 72 || secretId.size() != 6) {
        fail(QStringLiteral("secure random bytes are unavailable"));
        return;
    }
    if (m_role == Receiver) {
        if (replyPlain)
            sendFrame(encodeConnectionResponse(true));
        else
            sendSecure(encodeConnectionResponse(true));
    }
    m_phase = Secure;
    logf("secure channel up with", m_peerName.isEmpty() ? m_cfg.remoteAddress : m_peerName);
    m_keepAlive.start();
    m_sentPairedKey = true;
    // Random bytes, as NearDrop does: the real values need Google certificates.
    sendSharing(encodePairedKeyEncryption(signedData, secretId));
}

void Connection::handleSecure(const QByteArray &frame)
{
    const bool plainLink = m_newPlain && m_upState == UpDone;
    QByteArray plain;
    if (!m_channel.decrypt(frame, &plain)) {
        // Nearby accepts an unencrypted KEEP_ALIVE or DISCONNECTION on an encrypted channel, and so do we.
        // A failed decrypt changes no state, so the sequence numbers stay in step.
        OfflineFrame clear;
        if (decodeOfflineFrame(frame, &clear)) {
            if (plainLink) {
                handleOffline(clear, frame);        // every type: the new link was negotiated plain
                return;
            }
            if (clear.type == OfflineKeepAlive) {
                if (++m_clearKeepAlives == 1 || m_clearKeepAlives % 10 == 0)
                    logf("unencrypted keep-alive", QStringLiteral("#%1 on the secure channel, ignored").arg(m_clearKeepAlives));
                return;
            }
            if (clear.type == OfflineDisconnection) {
                if (m_upState == UpSwitching) {
                    finishSwitch(QStringLiteral("peer sent DISCONNECTION on the old link"), false);
                    return;
                }
                logf("unencrypted disconnection on the secure channel", QString());
                handleOffline(clear, frame);
                return;
            }
        }
        fail(plainLink ? QStringLiteral("bad frame on the new link") : QStringLiteral("bad secure message"));
        return;
    }
    if (plainLink) {
        logf("peer sent an encrypted frame on the plain new link; encrypting from now on", QString());
        m_newPlain = false;
    }
    OfflineFrame f;
    if (!decodeOfflineFrame(plain, &f)) {
        fail(QStringLiteral("bad offline frame"));
        return;
    }
    handleOffline(f, plain);
}

void Connection::handleOffline(const OfflineFrame &f, const QByteArray &plain)
{
    Q_UNUSED(plain);
    if (m_allQueued && f.type != OfflineKeepAlive)
        logf("after the last chunk the receiver sent offline frame type", QString::number(f.type));
    switch (f.type) {
    case OfflinePayloadTransfer:
        handlePayloadTransfer(f);
        break;
    case OfflineKeepAlive:
        if (!f.ack)
            sendSecure(encodeKeepAlive(true));
        break;
    case OfflineDisconnection:
        logf("peer sent disconnection", m_session ? (m_allQueued ? QStringLiteral("(receiver finished, %1 s after the last chunk was queued)")
                                                                      .arg((m_clock.elapsed() - m_queuedMs) / 1000.0, 0, 'f', 1)
                                                                : QString())
                                                  : QStringLiteral("(no session)"));
        if (m_session && !m_session->isFinished() && !m_allQueued)
            fail(QStringLiteral("peer disconnected"));
        else
            closeLink();
        break;
    case OfflineBandwidthUpgrade:
        handleUpgrade(f);
        break;
    default:
        break;
    }
}

void Connection::handlePayloadTransfer(const OfflineFrame &f)
{
    if (!f.hasHeader || !f.hasChunk)
        return;                                         // control messages: nothing to do
    if (f.header.type == PayloadFile) {
        handleFileChunk(f);
        return;
    }
    if (f.header.type != PayloadBytes)
        return;
    const qint64 id = f.header.id;
    if (!m_bytesBuf.contains(id) && m_bytesBuf.size() >= MaxBytesPayloads) {
        fail(QStringLiteral("too many bytes payloads"));
        return;
    }
    QByteArray &buf = m_bytesBuf[id];
    if (f.chunk.offset != buf.size() || f.header.totalSize > MaxFrame
        || buf.size() + f.chunk.body.size() > MaxFrame) {
        fail(QStringLiteral("bad bytes payload"));
        return;
    }
    buf.append(f.chunk.body);
    if (f.chunk.flags & ChunkLast) {
        const QByteArray data = m_bytesBuf.take(id);
        handleBytesPayload(id, data);
    }
}

void Connection::handleBytesPayload(qint64 id, const QByteArray &data)
{
    if (m_role == Receiver && m_rxTexts.contains(id)) {
        RxText &t = m_rxTexts[id];
        if (t.done || data.size() != t.size) {
            fail(QStringLiteral("text size mismatch"));
            return;
        }
        t.done = true;
        const QString text = QString::fromUtf8(data);
        QVariantMap m;
        m.insert(QStringLiteral("kind"), t.kind);
        m.insert(QStringLiteral("title"), t.title);
        m.insert(QStringLiteral("text"), text);
        m_receivedTexts << m;
        if (m_session) {
            m_session->setProperty("receivedTexts", m_receivedTexts);
            m_session->addProgress(t.index, t.size);
        }
        emit textReceived(m_session, t.kind, t.title, text);
        maybeComplete();
        return;
    }
    SharingFrame sf;
    if (!decodeSharingFrame(data, &sf)) {
        fail(QStringLiteral("bad sharing frame"));
        return;
    }
    handleSharing(sf);
}

void Connection::handleSharing(const SharingFrame &f)
{
    if (m_allQueued)
        logf("after the last chunk the receiver sent sharing frame type", QString::number(f.type));
    switch (f.type) {
    case SharingPairedKeyEncryption:
        if (!m_sentPairedResult) {
            sendSharing(encodePairedKeyResult(PairedUnable));
            m_sentPairedResult = true;
        }
        sendIntroductionIfReady();
        break;
    case SharingPairedKeyResult:
        m_gotPairedResult = true;
        sendIntroductionIfReady();
        break;
    case SharingIntroduction:
        if (m_role == Receiver)
            handleIntroduction(f);
        break;
    case SharingResponse:
        if (m_role == Sender)
            handleResponse(f);
        break;
    case SharingCancel:
        logf("peer cancelled the transfer", m_peerName);
        m_finishing = true;
        if (m_session && !m_session->isFinished())
            m_session->setState(TransferSession::Cancelled);
        closeLink();
        break;
    default:
        break;
    }
}

// ---- receiver: introduction, accept, files ----

void Connection::handleIntroduction(const SharingFrame &f)
{
    if (m_session) {
        fail(QStringLiteral("second introduction"));
        return;
    }
    if (f.files.size() + f.texts.size() == 0 || f.files.size() + f.texts.size() > MaxItems) {
        sendSharing(encodeSharingResponse(StatusUnsupportedAttachment));
        fail(QStringLiteral("unsupported introduction"));
        return;
    }
    if (f.otherCount > 0) {
        sendSharing(encodeSharingResponse(StatusUnsupportedAttachment));
        fail(QStringLiteral("unsupported attachment type"));
        return;
    }
    QList<FileItem> items;
    qint64 fileBytes = 0;
    for (const SharedFile &sf : f.files) {
        if (sf.size < 0 || sf.size > std::numeric_limits<qint64>::max() - fileBytes
            || m_rxFiles.contains(sf.payloadId) || m_rxTexts.contains(sf.payloadId)) {
            fail(QStringLiteral("bad file metadata"));
            return;
        }
        FileItem it;
        it.id = QString::number(sf.payloadId);
        it.name = sanitizeFileName(sf.name);
        it.size = sf.size;
        it.mimeType = sf.mimeType;
        RxFile rf;
        rf.index = items.size();
        rf.size = sf.size;
        m_rxFiles.insert(sf.payloadId, rf);
        fileBytes += sf.size;
        items << it;
    }
    for (const SharedText &st : f.texts) {
        if (st.size < 0 || st.size > m_cfg.maxTextBytes || m_rxFiles.contains(st.payloadId)
            || m_rxTexts.contains(st.payloadId) || (st.kind != TextPlain && st.kind != TextUrl)) {
            sendSharing(encodeSharingResponse(StatusUnsupportedAttachment));
            fail(QStringLiteral("unsupported text attachment"));
            return;
        }
        FileItem it;
        it.id = QString::number(st.payloadId);
        it.name = sanitizeFileName(st.title.isEmpty() ? QStringLiteral("text") : st.title);
        it.size = st.size;
        it.mimeType = QString::fromLatin1(st.kind == TextUrl ? TextMimeUrl : TextMimePlain);
        RxText rt;
        rt.index = items.size();
        rt.kind = st.kind;
        rt.title = st.title;
        rt.size = st.size;
        m_rxTexts.insert(st.payloadId, rt);
        items << it;
    }
    QDir().mkpath(saveDir());
    const QStorageInfo storage(saveDir());
    if (storage.isValid() && storage.bytesAvailable() >= 0 && storage.bytesAvailable() < fileBytes) {
        sendSharing(encodeSharingResponse(StatusNotEnoughSpace));
        fail(QStringLiteral("not enough space"));
        return;
    }

    Peer peer;
    peer.id = QStringLiteral("quickshare:") + m_peerEndpointId;
    peer.transportId = QStringLiteral("quickshare");
    peer.name = m_peerName;
    peer.deviceType = m_peerType == DeviceLaptop ? QStringLiteral("desktop") : QStringLiteral("mobile");
    if (!m_cfg.remoteAddress.isEmpty())
        peer.addresses << m_cfg.remoteAddress;
    peer.lastSeen = QDateTime::currentDateTime();

    m_savedPaths = QStringList();
    for (int i = 0; i < items.size(); ++i)
        m_savedPaths << QString();
    m_session = new TransferSession(TransferSession::Receive, peer, items, m_cfg.sessionParent);
    m_session->setProperty("pairingCode", m_code);
    m_session->setProperty("savedPaths", m_savedPaths);
    connect(m_session.data(), &TransferSession::accepted, this, &Connection::onAccepted);
    connect(m_session.data(), &TransferSession::cancelRequested, this, &Connection::onSessionCancelRequested);
    connect(m_session.data(), &TransferSession::stateChanged, this, &Connection::onSessionState);
    qint64 total = 0;
    for (const FileItem &it : items) {
        if (it.size > std::numeric_limits<qint64>::max() - total) {
            delete m_session;
            fail(QStringLiteral("bad file metadata"));
            return;
        }
        total += it.size;
    }
    m_totalBytes = total;
    logf("introduction:", QStringLiteral("%1 item(s), %2 bytes from %3; waiting for the user")
             .arg(items.size()).arg(total).arg(m_peerName));
    m_session->setState(TransferSession::AwaitingAccept);
    emit pairingCode(m_session, m_code);
    emit incomingSession(m_session);
}

void Connection::onAccepted()
{
    if (m_accepted || !m_session || m_session->state() != TransferSession::AwaitingAccept
        || m_phase != Secure)
        return;
    m_accepted = true;
    emit accepted();
    const QList<qint64> ids = m_rxFiles.keys();
    for (qint64 id : ids) {
        RxFile &rf = m_rxFiles[id];
        rf.sink = std::make_shared<FileSink>(saveDir(), m_session->files().at(rf.index).name);
        QString err;
        if (!rf.sink->open(&err)) {
            fail(QStringLiteral("cannot create file: ") + err);
            return;
        }
    }
    logf("accepted, receiving into", saveDir());
    sendSharing(encodeSharingResponse(StatusAccept));
    offerUpgrade();
    m_session->setState(TransferSession::Transferring);
    maybeComplete();       // covers an introduction made only of empty text items
}

void Connection::handleFileChunk(const OfflineFrame &f)
{
    if (m_role != Receiver || !m_accepted || !m_rxFiles.contains(f.header.id)) {
        fail(QStringLiteral("unexpected file payload"));
        return;
    }
    RxFile &rf = m_rxFiles[f.header.id];
    if (rf.done || !rf.sink || f.chunk.offset != rf.sink->bytesWritten()
        || rf.sink->bytesWritten() + f.chunk.body.size() > rf.size) {
        fail(QStringLiteral("bad file chunk"));
        return;
    }
    if (!f.chunk.body.isEmpty() && !rf.sink->write(f.chunk.body)) {
        fail(QStringLiteral("write error"));
        return;
    }
    if (m_session)
        m_session->addProgress(rf.index, rf.sink->bytesWritten());
    if (f.chunk.flags & ChunkLast) {
        if (rf.sink->bytesWritten() != rf.size) {
            fail(QStringLiteral("file ended early"));
            return;
        }
        QString err;
        if (!rf.sink->finish(QString(), &err)) {
            fail(QStringLiteral("cannot finish file: ") + err);
            return;
        }
        rf.done = true;
        m_savedPaths[rf.index] = rf.sink->finalPath();
        if (m_session) {
            m_session->setProperty("savedPaths", m_savedPaths);
            m_session->setFilePath(rf.index, rf.sink->finalPath());
        }
        logf("file received:", QStringLiteral("%1 (%2 bytes)").arg(rf.sink->finalPath()).arg(rf.size));
        emit fileReceived(m_session, rf.index, rf.sink->finalPath());
        maybeComplete();
    }
}

void Connection::maybeComplete()
{
    if (m_role != Receiver || !m_accepted || !m_session || m_finishing)
        return;
    for (auto it = m_rxFiles.constBegin(); it != m_rxFiles.constEnd(); ++it)
        if (!it->done) return;
    for (auto it = m_rxTexts.constBegin(); it != m_rxTexts.constEnd(); ++it)
        if (!it->done) return;
    m_finishing = true;
    logf("transfer done from", m_peerName);
    m_session->setState(TransferSession::Done);
    sendSecure(encodeDisconnection());
    closeLink();
}

// ---- sender: introduction, response, streaming ----

void Connection::sendIntroductionIfReady()
{
    if (m_role != Sender || m_introSent || !m_sentPairedResult || !m_gotPairedResult || !m_session)
        return;
    m_introSent = true;
    QList<SharedFile> files;
    QList<SharedText> texts;
    for (const TxItem &t : m_tx) {
        const FileItem &fi = m_session->files().at(t.index);
        if (t.isText) {
            SharedText st;
            st.title = fi.name;
            st.kind = fi.mimeType == QLatin1String(TextMimeUrl) ? TextUrl : TextPlain;
            st.payloadId = t.payloadId;
            st.size = t.size;
            texts << st;
        } else {
            SharedFile sf;
            sf.name = fi.name;
            sf.payloadId = t.payloadId;
            sf.size = t.size;
            sf.mimeType = fi.mimeType.isEmpty() ? QStringLiteral("application/octet-stream") : fi.mimeType;
            if (sf.mimeType.startsWith(QLatin1String("image/"))) sf.kind = FileImage;
            else if (sf.mimeType.startsWith(QLatin1String("video/"))) sf.kind = FileVideo;
            else if (sf.mimeType.startsWith(QLatin1String("audio/"))) sf.kind = FileAudio;
            else if (fi.name.endsWith(QLatin1String(".apk"), Qt::CaseInsensitive)) sf.kind = FileAndroidApp;
            files << sf;
        }
    }
    sendSharing(encodeIntroduction(files, texts));
    m_session->setState(TransferSession::AwaitingAccept);
}

void Connection::handleResponse(const SharingFrame &f)
{
    if (!m_session || m_session->state() != TransferSession::AwaitingAccept || m_accepted)
        return;
    logf("receiver answered, status", QString::number(f.status));
    switch (f.status) {
    case StatusAccept:
        m_accepted = true;
        emit accepted();
        m_acceptMs = m_clock.elapsed();
        m_session->setState(TransferSession::Transferring);
        // Android offers the Wi-Fi upgrade right after accepting: keep the slow Bluetooth link free
        // for it instead of filling its buffer with payload.
        if (m_cfg.medium == QLatin1String("bluetooth") && m_cfg.joiner && m_upState == UpNone
            && m_cfg.joiner->unavailableReason().isEmpty()) {
            m_holdPayload = true;
            m_holdTimer.start(HoldPayloadMs);
            logf("holding payload for an upgrade offer, up to 3 s", QString());
        }
        pumpSend();
        break;
    case StatusReject:
        m_finishing = true;
        m_session->setState(TransferSession::Rejected);
        sendSecure(encodeDisconnection());
        closeLink();
        break;
    case StatusNotEnoughSpace:
        fail(QStringLiteral("the receiver has not enough space"));
        break;
    case StatusUnsupportedAttachment:
        fail(QStringLiteral("the receiver does not support this attachment type"));
        break;
    case StatusTimedOut:
        fail(QStringLiteral("the receiver did not answer in time"));
        break;
    default:
        fail(QStringLiteral("the receiver declined"));
        break;
    }
}

void Connection::pumpSend()
{
    if (m_role != Sender || !m_session || !m_accepted || m_phase != Secure || m_allQueued || m_upgrading || m_holdPayload)
        return;
    const bool bt = onBluetooth();
    const qint64 backlog = bt ? BtSendBacklog : SendBacklog;
    const qint64 chunk = bt ? BtChunkSize : ChunkSize;
    while (m_phase == Secure && !m_upgrading && m_link->bytesToWrite() < backlog) {
        if (m_txPos >= m_tx.size()) {
            finishSend();
            return;
        }
        const TxItem &item = m_tx.at(m_txPos);
        if (item.isText) {
            sendBytesPayload(item.payloadId, item.path.toUtf8());
            m_session->addProgress(item.index, item.size);
            ++m_txPos;
            continue;
        }
        if (!m_txFile) {
            m_txFile.reset(new FileSource(item.path));
            if (!m_txFile->open()) {
                fail(QStringLiteral("cannot read ") + item.path);
                return;
            }
            m_txOffset = 0;
        }
        PayloadHeader h;
        h.id = item.payloadId;
        h.type = PayloadFile;
        h.totalSize = item.size;
        h.fileName = m_session->files().at(item.index).name;
        PayloadChunk c;
        c.offset = m_txOffset;
        if (m_txOffset >= item.size) {
            c.flags = ChunkLast;
            sendSecure(encodePayloadTransfer(h, c));
            m_txFile.reset();
            ++m_txPos;
            continue;
        }
        const QByteArray body = m_txFile->read(qMin<qint64>(chunk, item.size - m_txOffset));
        if (body.isEmpty()) {
            fail(QStringLiteral("read error on ") + item.path);
            return;
        }
        c.flags = 0;
        c.body = body;
        const int li = linkIndex(m_link);
        if (m_payStart[li] < 0)
            m_payStart[li] = m_payEnd[li] = m_clock.elapsed();
        if (!m_progressTimer.isActive() && qobject_cast<QAbstractSocket *>(m_link))
            m_progressTimer.start();
        m_payQueued += body.size();
        sendSecure(encodePayloadTransfer(h, c));
        m_txOffset += body.size();
        m_session->addProgress(item.index, m_txOffset);
    }
}

// Everything is queued. Do not disconnect at once: a Disconnection from us can reach the
// receiver while it is still finishing the last file, and it then reports the transfer as
// failed. The receiver closes when it has everything (its Disconnection or a plain close is
// handled as Done); if it stays silent, we close after DrainMs.
void Connection::finishSend()
{
    m_allQueued = true;
    m_queuedMs = m_clock.elapsed();
    if (qobject_cast<QTcpSocket *>(m_link)) {
        m_progressTimer.setInterval(1000);      // keeps logging the kernel queue until it drains
        if (!m_progressTimer.isActive())
            m_progressTimer.start();
    } else {
        m_progressTimer.stop();
    }
    m_idle.stop();
    logf("all data queued, waiting up to 60 s for the receiver to finish", m_peerName);
    m_drainTimeout.start(DrainMs);
}

// ---- session reactions ----

void Connection::onSessionState(TransferSession::State s)
{
    if (m_finishing || m_phase >= Closing)
        return;
    // Rejected by the user, or Failed from outside (the daemon expires an incoming request
    // nobody answered): tell the sender instead of leaving it waiting.
    if ((s == TransferSession::Rejected || s == TransferSession::Failed) && m_role == Receiver) {
        logf(s == TransferSession::Rejected ? "declined:" : "ended by us:",
             m_session ? m_session->error() : QString());
        m_finishing = true;
        if (m_phase == Secure) {
            sendSharing(m_accepted ? encodeSharingCancel() : encodeSharingResponse(StatusReject));
            sendSecure(encodeDisconnection());
        }
        closeLink();
    }
}

void Connection::onSessionCancelRequested()
{
    if (m_finishing || m_phase >= Closing)
        return;
    m_finishing = true;
    if (m_phase == Secure) {
        sendSharing(encodeSharingCancel());
        sendSecure(encodeDisconnection());
    }
    closeLink();
}

void Connection::abort(const QString &reason) { fail(reason); }

void Connection::fail(const QString &reason, int ukeyAlert)
{
    if (m_phase == Closed || m_phase == Closing)
        return;
    logf("connection failed:", reason);
    if (ukeyAlert && m_phase < Secure)
        sendFrame(Ukey2::alertFrame(ukeyAlert));
    m_finishing = true;
    if (m_session && !m_session->isFinished())
        m_session->setState(TransferSession::Failed, reason);
    for (auto it = m_rxFiles.begin(); it != m_rxFiles.end(); ++it) {
        if (!it->done && it->sink)
            it->sink->abort();
    }
    closeLink();
}

void Connection::closeLink()
{
    if (m_phase == Closed || m_phase == Closing)
        return;
    releaseHeld();
    m_phase = Closing;
    m_upTimer.stop();
    m_keepAlive.stop();
    m_idle.stop();
    m_holdTimer.stop();
    m_progressTimer.stop();
    m_connectTimeout.stop();
    if (auto *s = qobject_cast<QAbstractSocket *>(m_link)) {
        if (s->state() == QAbstractSocket::UnconnectedState) {
            onLinkClosed();
            return;
        }
        m_closeTimeout.start(CloseMs);
        s->disconnectFromHost();
    } else {
        m_link->close();
        onLinkClosed();
    }
}

void Connection::onLinkClosed()
{
    if (m_phase == Closed)
        return;
    logTimes();
    printf("quickshare: %s link bytes: %s tx %lld rx %lld, wifi tx %lld rx %lld\n", qPrintable(stamp()),
           qPrintable(m_cfg.medium), qint64(m_oldTx), qint64(m_oldRx), qint64(m_newTx), qint64(m_newRx));
    fflush(stdout);
    const bool wasClosing = m_phase == Closing;
    m_phase = Closed;
    m_keepAlive.stop();
    m_idle.stop();
    m_closeTimeout.stop();
    m_connectTimeout.stop();
    m_drainTimeout.stop();
    if (m_session && !m_session->isFinished()) {
        m_finishing = true;
        const bool flushed = m_link->bytesToWrite() == 0;
        if (m_allQueued && (wasClosing || flushed))
            m_session->setState(TransferSession::Done);
        else
            m_session->setState(TransferSession::Failed, QStringLiteral("connection closed"));
    }
    for (auto it = m_rxFiles.begin(); it != m_rxFiles.end(); ++it) {
        if (!it->done && it->sink)
            it->sink->abort();
    }
    endUpgrade();
    if (auto *s = qobject_cast<QAbstractSocket *>(m_link))
        s->abort();
    emit closed();
}


// ---- bandwidth upgrade (Nearby BwuManager) ----
//
// The side that accepted the connection (receiver) is the initiator: it opens a network and offers
// it. The side that connected (sender) is the responder: it joins the network, connects to the
// offered socket and introduces itself in the clear. Then both sides switch writing to the new
// socket (LAST_WRITE_TO_PRIOR_CHANNEL on the old one first), keep reading the old one until the
// peer's LAST_WRITE, and exchange SAFE_TO_CLOSE_PRIOR_CHANNEL frames. After that each side writes
// an unencrypted DISCONNECTION on the old link, waits for the peer's one (or its close) and only
// then closes it, so nothing queued on the old link is lost (Bluetooth drops queued data when a
// socket is closed). The SecureChannel and its sequence numbers carry over to the new socket.
// Any failure before the write switch leaves the connection on the old link.

void Connection::fallback(const QString &reason)
{
    if (m_cfg.medium == QLatin1String("bluetooth"))
        logf("upgrade: FALLBACK to Bluetooth:", reason);
    else
        logf("upgrade: staying on", m_cfg.medium + QStringLiteral(": ") + reason);
}

void Connection::handleUpgrade(const OfflineFrame &f)
{
    switch (f.upgradeEvent) {
    case UpgradePathAvailable:
        if (m_role != Sender || (m_upState != UpNone && m_upState != UpJoining)) {
            fallback(QStringLiteral("ignoring an upgrade offer"));
            return;
        }
        if (!f.hasPath) {
            fallback(QStringLiteral("upgrade offer without a path"));
            return;
        }
        if (m_upState == UpJoining) {
            uplog(QStringLiteral("newer offer %1 replaces the join of %2 (no UPGRADE_FAILURE sent)").arg(f.path.ssid, m_upPath.ssid));
            leaveJoiner();          // LeaveWifi cancels the helper's join; ConnmanJoiner drops the stale reply
            m_upTimer.stop();
            m_upState = UpNone;
        }
        m_upPath = f.path;
        if (!m_upClock.isValid())
            m_upClock.start();
        uplog(QStringLiteral("upgrade offered: %1 ssid %2 gateway %3:%4 %5 MHz, ack %6")
                  .arg(mediumListText(QList<int>() << f.path.medium), f.path.ssid, f.path.gateway)
                  .arg(f.path.port).arg(f.path.frequency).arg(f.path.supportsClientIntroductionAck));
        if (m_allQueued) {
            sendSecure(encodeUpgradeFailure(f.path.medium));
            return;
        }
        m_upgrading = true;
        m_holdPayload = false;
        m_holdTimer.stop();
        if (f.path.medium == MediumWifiLan) {
            connectUp(f.path);
        } else if (f.path.medium == MediumWifiDirect || f.path.medium == MediumWifiHotspot) {
            if (!m_cfg.joiner || !m_cfg.joiner->unavailableReason().isEmpty()) {
                abortUpgrade(m_cfg.joiner ? m_cfg.joiner->unavailableReason() : QStringLiteral("no Wi-Fi joiner"));
                return;
            }
            startJoin(f.path);
        } else {
            abortUpgrade(QStringLiteral("unsupported medium ") + QString::number(f.path.medium));
        }
        break;
    case UpgradeLastWrite:
        uplog(QStringLiteral("peer LAST_WRITE received"));
        m_peerLastWrite = true;
        if (m_upState == UpSwitching)
            sendSafeToClose();
        break;
    case UpgradeSafeToClose:
        uplog(QStringLiteral("peer SAFE_TO_CLOSE received"));
        m_peerSafe = true;
        checkSwitchDone();
        break;
    case UpgradeFailureEvent:
        uplog(QStringLiteral("peer reports upgrade failure for medium %1").arg(f.path.medium));
        if (m_role == Receiver && m_upState != UpSwitching && m_upState != UpDone) {
            dropUpSocket();
            if (f.path.medium == MediumWifiDirect && m_peerMediums.contains(MediumWifiHotspot)
                && !m_triedHotspot && m_upOffered && !m_offer.ssid.isEmpty()) {
                m_triedHotspot = true;
                sendOffer(MediumWifiHotspot);       // the same network as WIFI_HOTSPOT: the next best medium
            } else {
                abortUpgrade(QStringLiteral("the sender could not use the offered network"));
            }
        }
        break;
    default:
        break;
    }
}

void Connection::offerUpgrade()
{
    if (m_role != Receiver || m_phase != Secure || m_upState != UpNone || m_upOffered)
        return;
    UpgradeProvider *provider = m_cfg.upgradeProvider;
    if (!provider) {
        if (m_cfg.medium == QLatin1String("bluetooth"))
            fallback(QStringLiteral("no Wi-Fi upgrade provider"));
        return;
    }
    if (m_totalBytes < UpgradeMinBytes) {
        fallback(QStringLiteral("transfer smaller than 1000000 bytes, Nearby does not upgrade it either"));
        return;
    }
    if (!m_peerMediums.contains(MediumWifiDirect)) {
        fallback(QStringLiteral("the sender does not offer Wi-Fi Direct (mediums: %1)")
                     .arg(mediumListText(m_peerMediums)));
        return;
    }
    const QString reason = provider->unavailableReason();
    if (!reason.isEmpty()) {
        fallback(reason);
        return;
    }
    m_upOffered = true;
    m_upState = UpOffering;
    m_upClock.start();
    m_readyConn = connect(provider, &UpgradeProvider::ready, this, &Connection::onOfferReady);
    m_offerFailedConn = connect(provider, &UpgradeProvider::failed, this, &Connection::onOfferFailed);
    m_upTimer.start(UpPrepareMs);
    uplog(QStringLiteral("preparing a Wi-Fi Direct group"));
    QString err;
    if (!provider->offer(&err)) {
        m_upTimer.stop();
        disconnect(m_readyConn);
        disconnect(m_offerFailedConn);
        m_upOffered = false;
        m_upState = UpNone;
        fallback(err);
    }
}

void Connection::onOfferReady(const UpgradePath &path)
{
    if (m_upState != UpOffering || m_phase != Secure)
        return;
    m_offer = path;
    m_incomingConn = connect(m_cfg.upgradeProvider, &UpgradeProvider::incomingSocket, this,
                             &Connection::onIncomingSocket);
    sendOffer(MediumWifiDirect);
}

void Connection::sendOffer(int medium)
{
    UpgradePath p = m_offer;
    p.medium = medium;
    p.supportsClientIntroductionAck = true;
    const bool p2pEncrypted = medium == MediumWifiDirect || medium == MediumWifiHotspot;
    p.supportsDisablingEncryption = p2pEncrypted && m_cfg.allowPlainUpgrade;
    uplog(QStringLiteral("offering upgrade: %1 ssid %2 gateway %3:%4 %5 MHz")
              .arg(mediumListText(QList<int>() << medium), p.ssid, p.gateway).arg(p.port).arg(p.frequency));
    sendSecure(encodeUpgradePathAvailable(p));
    m_upState = UpOffered;
    m_upTimer.start(UpAcceptMs);
}

void Connection::onOfferFailed(const QString &reason)
{
    if (m_upState == UpOffering)
        abortUpgrade(QStringLiteral("cannot open a Wi-Fi Direct group: ") + reason);
}

void Connection::stopProvider()
{
    disconnect(m_readyConn);
    disconnect(m_offerFailedConn);
    disconnect(m_incomingConn);
    if (m_upOffered && m_cfg.upgradeProvider)
        m_cfg.upgradeProvider->stop();
    m_upOffered = false;
}

void Connection::onIncomingSocket(QTcpSocket *sock)
{
    if (m_phase != Secure || m_upState != UpOffered || m_up) {
        delete sock;
        return;
    }
    sock->setParent(this);
    sock->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    m_up = sock;
    m_upIn.clear();
    attachLink(sock);
    m_upgrading = true;
    m_upState = UpIntro;
    m_upTimer.start(UpIntroMs);
    uplog(QStringLiteral("upgrade socket from %1").arg(sock->peerAddress().toString()));
    if (sock->bytesAvailable() > 0)
        QTimer::singleShot(0, this, [this, sock] { if (sock == m_up) readDevice(sock); });
}

void Connection::startJoin(const UpgradePath &path)
{
    if (m_cfg.joiner->busy()) {
        m_upState = UpJoining;
        abortUpgrade(QStringLiteral("Wi-Fi joiner is used by another transfer"));
        return;
    }
    m_joinStarted = true;
    m_upState = UpJoining;
    m_joinedConn = connect(m_cfg.joiner, &NetworkJoiner::joined, this, [this] {
        if (m_upState != UpJoining)
            return;
        uplog(QStringLiteral("joined the Wi-Fi network %1").arg(m_upPath.ssid));
        connectUp(m_upPath);
    });
    m_joinFailedConn = connect(m_cfg.joiner, &NetworkJoiner::failed, this, [this](const QString &why) {
        if (m_upState == UpJoining)
            abortUpgrade(QStringLiteral("cannot join Wi-Fi: ") + why);
    });
    m_upTimer.start(UpJoinMs);
    m_cfg.joiner->join(path.ssid, path.password, path.frequency);
}

void Connection::connectUp(const UpgradePath &path)
{
    const QHostAddress addr(path.gateway);
    const bool allowLoopback = m_cfg.remoteAddress.isEmpty() || QHostAddress(m_cfg.remoteAddress).isLoopback();
    bool okAddr = !addr.isNull() && path.port > 0 && path.port <= 65535
                  && !addr.isMulticast() && addr != QHostAddress(QHostAddress::Broadcast)
                  && (allowLoopback || !addr.isLoopback())
                  && addr != QHostAddress(QHostAddress::AnyIPv4)
                  && addr != QHostAddress(QHostAddress::AnyIPv6);
    if (okAddr && addr.protocol() == QAbstractSocket::IPv4Protocol) {
        const quint32 v4 = addr.toIPv4Address();
        if (v4 == 0 || v4 == 0xffffffffU || (v4 & 0xffff0000U) == 0xa9fe0000U)
            okAddr = false;
    }
    if (!okAddr) {
        abortUpgrade(QStringLiteral("invalid upgrade address %1:%2").arg(path.gateway).arg(path.port));
        return;
    }
    m_upState = UpConnecting;
    m_up = new QTcpSocket(this);
    m_up->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    attachLink(m_up);
    m_upIn.clear();
    m_upTimer.start(UpConnectMs);
    uplog(QStringLiteral("connecting the upgrade socket to %1:%2").arg(path.gateway).arg(path.port));
    m_up->connectToHost(addr, quint16(path.port));
}

void Connection::onUpConnected()
{
    if (m_upState != UpConnecting)
        return;
    const bool p2pEncrypted = m_upPath.medium == MediumWifiDirect || m_upPath.medium == MediumWifiHotspot;
    m_newPlain = p2pEncrypted && m_cfg.allowPlainUpgrade && m_upPath.supportsDisablingEncryption;
    writeFrame(m_up, encodeClientIntroduction(m_cfg.endpointId, m_newPlain));
    if (!m_up || m_phase >= Closing)
        return;
    uplog(QStringLiteral("introduction sent (encryption off on the new link: %1)").arg(m_newPlain ? "yes" : "no"));
    if (m_upPath.supportsClientIntroductionAck) {
        m_upState = UpIntro;
        m_upTimer.start(UpIntroMs);
    } else {
        switchWrite();
    }
}

void Connection::processUpFrames()
{
    while (m_up && m_phase < Closing && m_upIn.size() >= 4) {
        const quint32 len = quint32(frameLength(m_upIn));
        if (len > quint32(MaxFrame)) {
            abortUpgrade(QStringLiteral("frame too large on the new connection"));
            return;
        }
        if (m_upIn.size() < int(4 + len))
            return;
        const QByteArray frame = m_upIn.mid(4, int(len));
        m_upIn.remove(0, int(4 + len));
        handleUpFrame(frame);
    }
}

// A plain frame on the new socket, before the write switch: the introduction (initiator) or its
// acknowledgement (responder).
void Connection::handleUpFrame(const QByteArray &frame)
{
    OfflineFrame f;
    if (m_upState != UpIntro || !decodeOfflineFrame(frame, &f) || f.type != OfflineBandwidthUpgrade) {
        abortUpgrade(QStringLiteral("unexpected frame on the new connection"));
        return;
    }
    if (m_role == Sender) {
        if (f.upgradeEvent != UpgradeClientIntroductionAck) {
            abortUpgrade(QStringLiteral("expected an introduction acknowledgement"));
            return;
        }
        uplog(QStringLiteral("ACK received"));
        switchWrite();
    } else {
        if (f.upgradeEvent != UpgradeClientIntroduction || f.introEndpointId != m_peerEndpointId) {
            abortUpgrade(QStringLiteral("bad introduction from ") + f.introEndpointId);
            return;
        }
        const bool p2pEncrypted = m_offer.medium == MediumWifiDirect || m_offer.medium == MediumWifiHotspot;
        m_newPlain = p2pEncrypted && m_cfg.allowPlainUpgrade && f.introSupportsDisablingEncryption;
        writeFrame(m_up, encodeClientIntroductionAck());
        if (!m_up || m_phase >= Closing)
            return;
        uplog(QStringLiteral("introduction received from %1 (encryption off on the new link: %2), ACK sent")
                  .arg(f.introEndpointId, m_newPlain ? "yes" : "no"));
        switchWrite();
    }
}

void Connection::switchWrite()
{
    m_upTimer.stop();
    sendSecure(encodeUpgradeEvent(UpgradeLastWrite));            // still on the old link
    m_prior = m_link;
    m_link = m_up;
    m_up = nullptr;
    m_upState = UpSwitching;
    m_holdWrites = true;
    m_drainedLogged = false;
    uplog(QStringLiteral("switching: LAST_WRITE queued on the old link, old backlog %1 bytes")
              .arg(m_prior ? m_prior->bytesToWrite() : 0));
    m_upTimer.start(UpSwitchMs);        // restarted on every byte read from or written to the old link
    if (m_peerLastWrite)
        sendSafeToClose();
    if (!m_upIn.isEmpty() && m_phase < Closing)
        QTimer::singleShot(0, this, [this] { if (m_link) readDevice(m_link); });
}

void Connection::sendSafeToClose()
{
    if (m_sentSafe || !m_prior)
        return;
    m_sentSafe = true;
    writeSecure(m_prior, encodeUpgradeEvent(UpgradeSafeToClose));    // explicitly the old link
    uplog(QStringLiteral("SAFE_TO_CLOSE queued on the old link, old backlog %1 bytes")
              .arg(m_prior ? m_prior->bytesToWrite() : 0));
    releaseHeld();
    checkSwitchDone();
}

void Connection::releaseHeld()
{
    m_holdWrites = false;
    const QList<QByteArray> held = m_held;
    m_held.clear();
    for (const QByteArray &f : held)
        sendSecure(f);
}

void Connection::checkSwitchDone()
{
    if (m_upState == UpSwitching && m_sentSafe && m_peerSafe)
        finishSwitch(QStringLiteral("both SAFE_TO_CLOSE exchanged"), false);
}

void Connection::finishSwitch(const QString &why, bool forced)
{
    if (m_upState != UpSwitching)
        return;
    m_upTimer.stop();
    uplog(QStringLiteral("upgrade done (%1)%2, old backlog %3 bytes")
              .arg(why, forced ? QStringLiteral(" FORCED") : QString())
              .arg(m_prior ? m_prior->bytesToWrite() : 0));
    if (!m_sentSafe)
        releaseHeld();
    QIODevice *old = m_prior;
    m_prior = nullptr;
    m_upState = UpDone;
    m_upgrading = false;
    m_retireIn = m_in;                  // old-link bytes after the frame being processed
    m_in = m_upIn;                      // frames from the new socket are processed from now on
    m_upIn.clear();
    retireOld(old);
    QTimer::singleShot(0, this, [this] {
        if (m_phase < Closing) {
            processFrames();
            pumpSend();
        }
    });
}

// Nearby: write an unencrypted DISCONNECTION on the old link, read until the peer's one (or its
// close), then close. Never touches the secure channel.
void Connection::retireOld(QIODevice *old)
{
    if (!old)
        return;
    disconnect(old, nullptr, this, nullptr);
    auto *s = qobject_cast<QAbstractSocket *>(old);
    if (s && s->state() == QAbstractSocket::UnconnectedState) {
        old->deleteLater();
        uplog(QStringLiteral("old link already closed by the peer"));
        return;
    }
    m_retiring = old;
    connect(old, &QIODevice::readyRead, this, &Connection::onRetireRead);
    if (s) {
        auto gone = [this, old] {
            if (m_retiring != old)
                return;
            uplog(QStringLiteral("old link closed by the peer"));
            m_retiring = nullptr;
            m_retireTimer.stop();
            old->deleteLater();
        };
        connect(s, &QAbstractSocket::disconnected, this, gone);
        connect(s, static_cast<void (QAbstractSocket::*)(QAbstractSocket::SocketError)>(&QAbstractSocket::error),
                this, [gone](QAbstractSocket::SocketError) { gone(); });
    }
    writeFrame(old, encodeDisconnection());         // plain, not encrypted
    uplog(QStringLiteral("old link: unencrypted DISCONNECTION sent"));
    m_retireTimer.start(RetireMs);
    onRetireRead();
}

void Connection::onRetireRead()
{
    if (!m_retiring)
        return;
    m_retireIn.append(m_retiring->readAll());
    while (m_retiring && m_retireIn.size() >= 4) {
        const qint64 len = frameLength(m_retireIn);
        if (len > MaxFrame) {
            m_retireIn.clear();
            return;
        }
        if (m_retireIn.size() < int(4 + len))
            return;
        const QByteArray frame = m_retireIn.mid(4, int(len));
        m_retireIn.remove(0, int(4 + len));
        OfflineFrame f;
        if (decodeOfflineFrame(frame, &f) && f.type == OfflineDisconnection) {
            uplog(QStringLiteral("old link: peer DISCONNECTION received"));
            closeRetiring(QStringLiteral("peer DISCONNECTION"));
            return;
        }
        uplog(QStringLiteral("old link: ignoring a %1 byte frame after the switch").arg(frame.size()));
    }
}

void Connection::closeRetiring(const QString &why)
{
    m_retireTimer.stop();
    QIODevice *old = m_retiring;
    m_retiring = nullptr;
    if (!old)
        return;
    uplog(QStringLiteral("old link: closing (%1), %2 unsent bytes").arg(why).arg(old->bytesToWrite()));
    disconnect(old, nullptr, this, nullptr);
    auto *s = qobject_cast<QAbstractSocket *>(old);
    if (s) {
        connect(s, &QAbstractSocket::disconnected, s, &QObject::deleteLater);
        s->disconnectFromHost();        // flushes, then closes
    } else {
        old->close();
        old->deleteLater();
        return;
    }
    // Safety net, harmless once old is gone (old is the context object).
    QTimer::singleShot(RetireMs, old, [old, s] {
        if (s->state() == QAbstractSocket::UnconnectedState)
            return;
        if (old->bytesToWrite() > 0)
            printf("quickshare: upgrade old link: dropping %lld unsent bytes\n", qint64(old->bytesToWrite()));
        fflush(stdout);
        s->abort();
        old->deleteLater();
    });
}

// The peer closed the old link during the switch. A Nearby peer does that only after it has read
// our SAFE_TO_CLOSE, so everything we queued on that link was delivered.
void Connection::onPriorClosed()
{
    if (m_upState != UpSwitching || !m_prior)
        return;
    if (m_prior->bytesAvailable() > 0)
        readDevice(m_prior);
    if (m_upState != UpSwitching)
        return;
    uplog(QStringLiteral("old link closed by the peer during the switch (sent safe %1, peer last write %2, peer safe %3)")
              .arg(m_sentSafe).arg(m_peerLastWrite).arg(m_peerSafe));
    finishSwitch(QStringLiteral("old link closed by the peer"), false);
}

void Connection::onUpTimeout()
{
    if (m_phase >= Closing)
        return;
    if (m_upState == UpSwitching) {
        uplog(QStringLiteral("no SAFE_TO_CLOSE after 30 s without old-link progress (sent safe %1, peer last write %2, old backlog %3)")
                  .arg(m_sentSafe).arg(m_peerLastWrite).arg(m_prior ? m_prior->bytesToWrite() : 0));
        finishSwitch(QStringLiteral("switch timed out"), true);
    } else if (m_upState == UpOffering) {
        abortUpgrade(QStringLiteral("the Wi-Fi Direct group was not ready within 35 s"));
    } else if (m_upState == UpOffered) {
        abortUpgrade(QStringLiteral("the sender did not connect within 60 s"));
    } else if (m_upState != UpNone && m_upState != UpDone) {
        abortUpgrade(QStringLiteral("timed out"));
    }
}

void Connection::dropUpSocket()
{
    m_upTimer.stop();
    if (m_up) {
        disconnect(m_up, nullptr, this, nullptr);
        m_up->abort();
        m_up->deleteLater();
        m_up = nullptr;
    }
    m_upIn.clear();
}

void Connection::leaveJoiner()
{
    disconnect(m_joinedConn);
    disconnect(m_joinFailedConn);
    if (m_joinStarted && m_cfg.joiner)
        m_cfg.joiner->leave();
    m_joinStarted = false;
}

// Before the write switch: forget the new connection and carry on over the old link.
void Connection::abortUpgrade(const QString &reason)
{
    if (m_upState == UpNone || m_upState == UpSwitching || m_upState == UpDone)
        return;
    uplog(QStringLiteral("upgrade failed, staying on the old link: %1").arg(reason));
    dropUpSocket();
    m_upState = UpNone;
    m_upgrading = false;
    m_newPlain = false;
    if (m_role == Sender) {
        leaveJoiner();
        if (m_phase == Secure)
            sendSecure(encodeUpgradeFailure(m_upPath.medium));
    } else {
        stopProvider();
    }
    fallback(reason);
    pumpSend();
}

void Connection::endUpgrade()
{
    m_upTimer.stop();
    dropUpSocket();
    m_retireTimer.stop();
    if (m_retiring) {
        disconnect(m_retiring, nullptr, this, nullptr);
        if (auto *s = qobject_cast<QAbstractSocket *>(m_retiring))
            s->abort();
        m_retiring->deleteLater();
        m_retiring = nullptr;
    }
    if (m_prior) {
        disconnect(m_prior, nullptr, this, nullptr);
        if (auto *s = qobject_cast<QAbstractSocket *>(m_prior))
            s->abort();
        m_prior->deleteLater();
        m_prior = nullptr;
    }
    leaveJoiner();
    stopProvider();
}

} // namespace QuickShare
} // namespace MediaShare
