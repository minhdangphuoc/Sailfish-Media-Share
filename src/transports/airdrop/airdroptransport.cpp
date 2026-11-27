#include "airdroptransport.h"

#include "filetransfer.h"

#include <QVariant>
#include <memory>

namespace MediaShare {

static const char *const kUnknownSize = "airdropUnknownSize";

namespace {

const quint16 kReceivePort = 8771;   // owly receiver, on awdl0 (docs/airdrop-addon-api.md)
const quint16 kMdnsPort = 5353;

QString modelToDeviceType(const QString &model, const QString &name)
{
    const QString s = (model + QLatin1Char(' ') + name).toLower();
    if (s.contains(QLatin1String("iphone")) || s.contains(QLatin1String("ipad"))
        || s.contains(QLatin1String("ipod")) || s.contains(QLatin1String("watch")))
        return QStringLiteral("mobile");
    return QStringLiteral("desktop");
}

Availability mapProbe(const AirDropBackend::Probe &p)
{
    if (p.available) {
        // Works, but the Wi-Fi channel makes Apple devices unlikely to see us: surface it
        // as Degraded (still running), not as a failure.
        if (!p.hintCode.isEmpty())
            return Availability::degraded(p.hintCode, p.hintText);
        return Availability::available();
    }
    return Availability::unavailable(p.reasonCode, p.reasonText);
}

} // namespace

AirDropTransport::AirDropTransport(AirDropBackend *backend, QObject *parent)
    : Transport(parent), m_backend(backend)
{
    if (!m_backend) {
        // Defensive: no backend means the add-on can never be reached. Stay
        // permanently unavailable rather than crash on any later call.
        m_availability = Availability::unavailable(
            QStringLiteral("missing-addon"),
            QStringLiteral("the AirDrop add-on client is not available"));
        return;
    }
    m_backend->setParent(this);
    connect(m_backend, &AirDropBackend::stateChanged, this, &AirDropTransport::onBackendState);
    connect(m_backend, &AirDropBackend::peerFound, this, &AirDropTransport::onPeerFound);
    connect(m_backend, &AirDropBackend::peerLost, this, &AirDropTransport::onPeerLost);
    connect(m_backend, &AirDropBackend::incomingOffer, this, &AirDropTransport::onIncomingOffer);
    connect(m_backend, &AirDropBackend::sendStarted, this, &AirDropTransport::onSendStarted);
    connect(m_backend, &AirDropBackend::sendFailed, this, &AirDropTransport::onSendFailed);
    connect(m_backend, &AirDropBackend::progress, this, &AirDropTransport::onProgress);
    connect(m_backend, &AirDropBackend::sessionEnded, this, &AirDropTransport::onSessionEnded);
    m_availability = mapProbe(m_backend->probe());
}

Capabilities AirDropTransport::capabilities() const
{
    Capabilities c;
    c.send = true;
    c.receive = true;
    return c;
}

Availability AirDropTransport::probe()
{
    if (!m_backend)
        return m_availability;
    if (m_dropped) {
        m_dropped = false;
        return m_availability;
    }
    m_availability = mapProbe(m_backend->probe());
    return m_availability;
}

QList<PortRule> AirDropTransport::ports() const
{
    // Scoped to awdl0, owned by the add-on package; never opened on wlan0/cellular.
    return {
        { QStringLiteral("tcp"), kReceivePort, QStringLiteral("awdl0") },
        { QStringLiteral("udp"), kMdnsPort, QStringLiteral("awdl0") },
    };
}

void AirDropTransport::start()
{
    if (!m_backend) {
        emit startFailed(m_availability.reasonText);
        return;
    }
    m_starting = true;
    m_stopping = false;
    m_dropped = false;
    AirDropBackend::StartOptions opts;
    opts.name = m_alias;
    opts.receive = m_receiveEnabled;
    opts.saveDir = m_saveDir;
    m_backend->start(opts);
}

void AirDropTransport::stop()
{
    failAll(QStringLiteral("AirDrop stopped"), QStringLiteral("service-stopped"));
    if (!m_backend) {
        m_running = false;
        emit stopped();
        return;
    }
    m_stopping = true;
    m_starting = false;
    m_backend->stop();
}

void AirDropTransport::setSaveDir(const QString &dir)
{
    m_saveDir = dir;
    if (m_running && m_backend)
        m_backend->setReceive(m_receiveEnabled, m_saveDir);
}

void AirDropTransport::setReceiveEnabled(bool enable)
{
    if (m_receiveEnabled == enable)
        return;
    m_receiveEnabled = enable;
    if (m_running && m_backend)
        m_backend->setReceive(enable, m_saveDir);
}

void AirDropTransport::setDiscoveryEnabled(bool enable)
{
    if (m_discoveryEnabled == enable)
        return;
    m_discoveryEnabled = enable;
    if (m_running && m_backend)
        m_backend->setDiscovery(enable);
}

void AirDropTransport::onBackendState(const QString &state, const QString &code, const QString &text)
{
    if (state == QLatin1String("running")) {
        if (m_starting) {
            m_starting = false;
            m_running = true;
            m_availability = Availability::available();
            if (m_backend && !m_discoveryEnabled)
                m_backend->setDiscovery(false);
            emit started();
        }
    } else if (state == QLatin1String("idle")) {
        if (m_stopping) {
            m_stopping = false;
            m_running = false;
            emit stopped();
        } else if (m_starting) {
            // The add-on went (or stayed) idle instead of coming up.
            m_starting = false;
            emit startFailed(text.isEmpty() ? QStringLiteral("the AirDrop add-on did not start") : text);
        } else if (m_running) {
            // Unexpected drop: settle sessions and let the manager take us down.
            m_running = false;
            m_dropped = true;
            m_availability = Availability::unavailable(
                code.isEmpty() ? QStringLiteral("helper-failure") : code,
                text.isEmpty() ? QStringLiteral("the AirDrop add-on stopped") : text);
            failAll(text.isEmpty() ? QStringLiteral("the AirDrop add-on stopped") : text,
                    code == QLatin1String("link-lost") ? code : QStringLiteral("service-stopped"));
            emit availabilityChanged(m_availability);
        }
    } else if (state == QLatin1String("error")) {
        if (m_stopping) {
            // The add-on is gone or Stop failed: nothing is left to wait for.
            m_stopping = false;
            m_running = false;
            emit stopped();
        } else if (m_starting) {
            m_starting = false;
            emit startFailed(text);
        } else if (m_running) {
            m_running = false;
            m_dropped = true;
            m_availability = Availability::unavailable(
                code.isEmpty() ? QStringLiteral("helper-failure") : code, text);
            failAll(text, code == QLatin1String("link-lost") ? code
                                                             : QStringLiteral("service-stopped"));
            emit availabilityChanged(m_availability);
        }
    }
    // "starting"/"stopping" are informational.
}

void AirDropTransport::onPeerFound(const AirDropBackend::Peer &p)
{
    Peer peer;
    peer.id = p.id;
    peer.transportId = id();
    peer.name = p.name;
    peer.deviceType = modelToDeviceType(p.model, p.name);
    if (!p.address.isEmpty())
        peer.addresses << p.address;
    peer.port = 8770;                 // AirDrop receivers listen here
    peer.fingerprint = p.mac;         // stable-ish identity for merging
    peer.secure = true;
    peer.lastSeen = QDateTime::currentDateTime();
    emit peerFound(peer);
}

void AirDropTransport::onPeerLost(const QString &peerId)
{
    emit peerLost(peerId);
}

void AirDropTransport::onIncomingOffer(const QString &sessionId, const QString &fromName,
                                       const QString &fromModel,
                                       const QList<AirDropBackend::OfferedFile> &offered)
{
    if (!m_running || !m_receiveEnabled) {
        m_backend->reject(sessionId);
        return;
    }
    QList<FileItem> files;
    int n = 0;
    for (const AirDropBackend::OfferedFile &of : offered) {
        FileItem f;
        f.id = QStringLiteral("f%1").arg(n++);
        f.name = sanitizeFileName(of.name);
        f.size = of.size;
        f.mimeType = of.type;
        files << f;
    }
    Peer from;
    from.id = QStringLiteral("airdrop-peer:") + sessionId;
    from.transportId = id();
    from.name = fromName;
    from.deviceType = modelToDeviceType(fromModel, fromName);
    from.secure = true;
    from.lastSeen = QDateTime::currentDateTime();

    auto *s = new TransferSession(TransferSession::Receive, from, files, this);
    // Offered sizes that sum to 0 are unknown: the add-on's progress total then sets
    // the session total (see docs/airdrop-addon-api.md).
    if (!files.isEmpty() && s->totalBytes() == 0)
        s->setProperty(kUnknownSize, true);
    s->setState(TransferSession::AwaitingAccept);
    track(sessionId, s);
    watchIdle(s);

    auto awaitingAccept = std::make_shared<bool>(true);
    connect(s, &TransferSession::accepted, this, [this, sessionId, s, awaitingAccept] {
        *awaitingAccept = false;
        if (s->setState(TransferSession::Transferring))
            m_backend->accept(sessionId, m_saveDir);
    });
    connect(s, &TransferSession::stateChanged, this,
            [this, sessionId, s, awaitingAccept](TransferSession::State st) {
                if (st == TransferSession::Rejected
                    || (st == TransferSession::Failed && *awaitingAccept
                        && !s->property("airdropEnded").toBool())) {
                    *awaitingAccept = false;
                    m_backend->reject(sessionId);
                }
            });
    emit incomingRequest(s);
}

void AirDropTransport::onProgress(const QString &sessionId, qint64 done, qint64 total)
{
    TransferSession *s = m_sessions.value(sessionId);
    if (!s) {
        if (!m_pending.isEmpty())
            m_early[sessionId].done = done;   // sendStarted() for it is still on its way
        return;
    }
    // A send is AwaitingAccept until the remote accepts; the first progress means it did.
    if (s->direction() == TransferSession::Send && s->state() == TransferSession::AwaitingAccept)
        s->setState(TransferSession::Transferring);
    // Offered sizes were unknown: the add-on's total (the upload's size, in archive
    // bytes when that is all it knows) is the best there is, so show it.
    // That total is an estimate (compressed bytes) until the final progress, which
    // carries the real size of what was saved.
    if (total > 0 && s->property(kUnknownSize).toBool()) {
        s->setTotalExact(false);
        s->setTotalBytes(total);
    }
    applyOverallProgress(s, done);
    // Every byte is written, but the transfer is not over: the receiver still unpacks and
    // confirms (up to about a minute for a send). Only sessionEnded() makes it Done.
    s->setFinishing(s->totalBytes() > 0 && s->transferredBytes() >= s->totalBytes());
}

void AirDropTransport::onSessionEnded(const QString &sessionId, const QString &result,
                                      const QString &code, const QString &error)
{
    TransferSession *s = m_sessions.value(sessionId);
    if (!s) {
        if (!m_pending.isEmpty()) {
            Early &e = m_early[sessionId];
            e.ended = true;
            e.result = result;
            e.code = code;
            e.error = error;
        }
        return;
    }
    endSession(s, result, code, error);
}

// The add-on's failure codes that have a stable meaning for the app (docs/dbus-api.md,
// errorCode). Anything else is left to the daemon's reading of the text.
static QString errorCodeFor(const QString &addonCode)
{
    if (addonCode == QLatin1String("withdrawn"))
        return QStringLiteral("cancelled-by-peer");
    if (addonCode == QLatin1String("link-lost"))
        return addonCode;
    return QString();
}

void AirDropTransport::endSession(TransferSession *s, const QString &result, const QString &code,
                                  const QString &error)
{
    s->setProperty("airdropEnded", true);
    if (result == QLatin1String("delivered") || result == QLatin1String("received")) {
        if (s->state() == TransferSession::AwaitingAccept)
            s->setState(TransferSession::Transferring);
        // Unknown total: what was transferred is the size.
        if (s->property(kUnknownSize).toBool() && s->state() == TransferSession::Transferring
            && s->transferredBytes() > 0)
            s->setTotalBytes(s->transferredBytes());
        s->setTotalExact(true);
        s->setState(TransferSession::Done);
    } else if (result == QLatin1String("declined")) {
        if (!s->setState(TransferSession::Rejected))
            s->setState(TransferSession::Failed, QStringLiteral("declined"),
                        QStringLiteral("declined-by-peer"));
    } else if (result == QLatin1String("cancelled")) {
        s->setState(TransferSession::Cancelled);
    } else {
        s->setState(TransferSession::Failed, error.isEmpty() ? result : error, errorCodeFor(code));
    }
}

TransferSession *AirDropTransport::track(const QString &sessionId, TransferSession *s)
{
    m_sessions.insert(sessionId, s);
    connect(s, &TransferSession::stateChanged, this, [this, sessionId, s](TransferSession::State) {
        if (s->isFinished())
            m_sessions.remove(sessionId);
    });
    connect(s, &TransferSession::cancelRequested, this,
            [this, sessionId] { m_backend->cancel(sessionId); });
    return s;
}

void AirDropTransport::applyOverallProgress(TransferSession *s, qint64 done)
{
    if (s->state() != TransferSession::Transferring)
        return;
    // The add-on reports honest original-file bytes overall; spread them across the
    // files in order so per-file progress is monotonic and sums to `done`.
    qint64 remaining = qMax<qint64>(0, done);
    const QList<FileItem> &files = s->files();
    // Nothing is known about the size (and the add-on gave no total): count the bytes
    // on the first file; the total is set when the transfer ends.
    if (s->totalBytes() == 0 && !files.isEmpty()) {
        s->addProgress(0, remaining);
        return;
    }
    for (int i = 0; i < files.size(); ++i) {
        const qint64 give = qBound<qint64>(0, remaining, files[i].size);
        s->addProgress(i, give);
        remaining -= give;
    }
}

void AirDropTransport::failAll(const QString &reason, const QString &errorCode)
{
    QList<TransferSession *> live = m_sessions.values();
    live += m_pending.values();
    m_sessions.clear();
    m_early.clear();
    // m_pending keeps its tokens: a late sendStarted() finds the session finished and
    // cancels the add-on's orphan.
    for (TransferSession *s : live) {
        s->setProperty("airdropEnded", true);
        if (!s->isFinished())
            s->setState(TransferSession::Failed, reason, errorCode);
    }
}

bool AirDropTransport::hasActiveSessions() const
{
    for (TransferSession *s : m_sessions)
        if (!s->isFinished())
            return true;
    for (TransferSession *s : m_pending)
        if (!s->isFinished())
            return true;
    return false;
}

void AirDropTransport::watchIdle(TransferSession *s)
{
    connect(s, &TransferSession::stateChanged, this, [this, s](TransferSession::State) {
        if (s->isFinished() && !hasActiveSessions())
            emit sessionsIdle();
    });
}

TransferSession *AirDropTransport::send(const Peer &peer, const QList<FileItem> &files)
{
    auto *s = new TransferSession(TransferSession::Send, peer, files, this);
    if (!m_backend) {
        s->setState(TransferSession::Failed, QStringLiteral("the AirDrop add-on is not available"));
        return s;
    }
    QStringList paths;
    for (const FileItem &f : files)
        paths << f.path;
    const QString token = m_backend->send(peer.name, paths);
    if (token.isEmpty()) {
        s->setState(TransferSession::Failed, QStringLiteral("could not start AirDrop send"));
        return s;
    }
    // The add-on may take many seconds to name the session (BLE wake-up, discovery); it
    // is tracked from the token until sendStarted() arrives, even if that is late.
    m_pending.insert(token, s);
    watchIdle(s);
    s->setState(TransferSession::AwaitingAccept);
    return s;
}

void AirDropTransport::onSendStarted(const QString &token, const QString &sessionId)
{
    TransferSession *s = m_pending.take(token);
    if (!s || s->isFinished()) {
        // Cancelled or failed locally while the reply was in flight: the add-on is
        // already sending. Stop the orphan.
        m_early.remove(sessionId);
        m_backend->cancel(sessionId);
        return;
    }
    track(sessionId, s);
    const Early e = m_early.take(sessionId);
    if (e.done >= 0)
        onProgress(sessionId, e.done, 0);
    if (e.ended)
        onSessionEnded(sessionId, e.result, e.code, e.error);
    if (m_pending.isEmpty())
        m_early.clear();
}

void AirDropTransport::onSendFailed(const QString &token, const QString &error)
{
    TransferSession *s = m_pending.take(token);
    if (m_pending.isEmpty())
        m_early.clear();
    if (!s || s->isFinished())
        return;
    s->setState(TransferSession::Failed,
                error.isEmpty() ? QStringLiteral("could not start AirDrop send")
                                : QStringLiteral("could not start AirDrop send: ") + error);
}

} // namespace MediaShare
