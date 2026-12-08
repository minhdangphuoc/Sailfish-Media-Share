#include "service.h"

#include "airdroptransport.h"
#include "localsendtransport.h"
#ifdef MEDIASHARE_WITH_QUICKSHARE
#include "quicksharetransport.h"
#endif

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QMimeDatabase>
#include <QNetworkInterface>
#include <QPointer>
#include <QTcpSocket>
#include <QUrl>
#include <cstdio>
#include <memory>

namespace MediaShare {

static bool svcDevLogEnabled()
{
#ifdef MEDIASHARE_DEV_LOGS
    return true;
#else
    return qEnvironmentVariableIsSet("MEDIASHARE_DEV_LOG");
#endif
}

static void svcLog(const QString &msg)
{
    if (!svcDevLogEnabled())
        return;
    static QElapsedTimer s_clock;
    if (!s_clock.isValid())
        s_clock.start();
    const qint64 ms = s_clock.elapsed();
    printf("mediashare: [+%lld.%03lld s] %s\n", ms / 1000, ms % 1000, qPrintable(msg));
    fflush(stdout);
}

static const int FinishedKeepMs = 10 * 60 * 1000;
static const int EmitIntervalMs = 250;   // <= 4 progress signals per second per transfer
static const int ModeWindowMs = 10 * 60 * 1000;
static const int AcceptWindowMs = 60 * 1000;   // an incoming request nobody answers expires
static const int TickMs = 1000;

static QString stateName(TransferSession::State s)
{
    switch (s) {
    case TransferSession::Pending:        return QStringLiteral("pending");
    case TransferSession::AwaitingAccept: return QStringLiteral("awaiting");
    case TransferSession::Transferring:   return QStringLiteral("transferring");
    case TransferSession::Done:           return QStringLiteral("done");
    case TransferSession::Failed:         return QStringLiteral("failed");
    case TransferSession::Cancelled:      return QStringLiteral("cancelled");
    case TransferSession::Rejected:       return QStringLiteral("rejected");
    }
    return QString();
}

static QString protoStateName(TransportManager::ProtocolState s)
{
    switch (s) {
    case TransportManager::Disabled:    return QStringLiteral("disabled");
    case TransportManager::Unavailable: return QStringLiteral("unavailable");
    case TransportManager::Starting:    return QStringLiteral("starting");
    case TransportManager::Running:     return QStringLiteral("running");
    case TransportManager::Degraded:    return QStringLiteral("degraded");
    case TransportManager::Stopping:    return QStringLiteral("stopping");
    }
    return QString();
}

static QString protoDisplayName(const QString &id)
{
    if (id == QLatin1String("localsend")) return QStringLiteral("LocalSend");
    if (id == QLatin1String("quickshare")) return QStringLiteral("Quick Share");
    if (id == QLatin1String("airdrop")) return QStringLiteral("AirDrop");
    return id;
}

static LocalSendTransport *localSend(TransportManager *m)
{
    return qobject_cast<LocalSendTransport *>(m->transport(QStringLiteral("localsend")));
}

static AirDropTransport *airDrop(TransportManager *m)
{
    return qobject_cast<AirDropTransport *>(m->transport(QStringLiteral("airdrop")));
}

static QuickShareTransport *quickShare(TransportManager *m)
{
#ifdef MEDIASHARE_WITH_QUICKSHARE
    return qobject_cast<QuickShareTransport *>(m->transport(QStringLiteral("quickshare")));
#else
    Q_UNUSED(m);
    return nullptr;
#endif
}

Service::Service(Settings *settings, History *history, NotificationSink *sink,
                 TransportManager *manager, QObject *parent)
    : QObject(parent), m_settings(settings), m_history(history), m_policy(sink),
      m_manager(manager),
      m_runTag(QString::number(QDateTime::currentMSecsSinceEpoch() % (36LL * 36 * 36 * 36), 36)),
      m_clock([] { return QDateTime::currentMSecsSinceEpoch(); })
{
    connect(m_manager->registry(), &PeerRegistry::peerAdded, this,
            [this](const QString &id) {
                const QVariantMap p = peerMap(id);
                svcLog(QStringLiteral("peer added: %1 name=%2 protocols=[%3] preferred=%4")
                           .arg(id, p.value(QStringLiteral("name")).toString(),
                                p.value(QStringLiteral("protocols")).toStringList().join(QLatin1Char(',')),
                                p.value(QStringLiteral("preferred")).toString()));
                emit peerAdded(p);
            });
    connect(m_manager->registry(), &PeerRegistry::peerChanged, this,
            [this](const QString &id) { emit peerChanged(peerMap(id)); });
    connect(m_manager->registry(), &PeerRegistry::peerRemoved, this, [this](const QString &id) {
        svcLog(QStringLiteral("peer removed: %1").arg(id));
        emit peerRemoved(id);
    });
    connect(m_manager, &TransportManager::protocolChanged, this,
            [this](const QString &id) { emit protocolChanged(protocolMap(id)); });
    connect(m_manager, &TransportManager::incomingRequest, this, &Service::onIncoming);

    connect(m_settings, &Settings::changed, this, [this](const QString &key, const QVariant &v) {
        if (key == QLatin1String("pin")) {
            applyPin();
        }
        emit settingChanged(key, v);
        apply();
    });

    // The tick compares transfer maps; their file lists need a comparator for that.
    if (!QMetaType::hasRegisteredComparators<QList<QVariantMap>>())
        QMetaType::registerEqualsComparator<QList<QVariantMap>>();
    m_tick.setInterval(TickMs);
    connect(&m_tick, &QTimer::timeout, this, &Service::tick);

    m_idleTick.setInterval(5000);
    connect(&m_idleTick, &QTimer::timeout, this, &Service::checkIdle);

    m_airdropHold.setSingleShot(true);
    connect(&m_airdropHold, &QTimer::timeout, this, [this] {
        svcLog(QStringLiteral("airdrop cooldown hold expired"));
        apply();
    });
}

void Service::setAirDropHoldMs(int ms)
{
    m_airdropHoldMs = qMax(0, ms);
    if (m_airdropHoldMs == 0 && m_airdropHold.isActive()) {
        m_airdropHold.stop();
        apply();
    }
}

void Service::setLocalSendServer(LocalSend::ReceiveServer *server)
{
    m_lsServer = server;
    if (LocalSendTransport *ls = localSend(m_manager))
        ls->setIdentitySource(server);
}

void Service::init()
{
    m_policy.start();   // notifications a previous run left behind
    applyPin();
    apply();
    m_idleTick.start();
}

void Service::shutdown()
{
    m_policy.shutdown();
}

QVariantMap Service::settingsMap() const
{
    return m_settings->all();
}

bool Service::receiveActive() const
{
    // Quick Share and LocalSend stay ready to receive while the app is open
    // (including when minimized to Cover / running in the background), and hide
    // when the app is closed or the screen is locked. AirDrop uses its own
    // active/hold gate in apply().
    return m_settings->receiveMode() == QLatin1String("app")
        && (hasClients() || !m_uiActive.isEmpty())
        && !m_screenLocked;
}

bool Service::idle() const
{
    if (hasClients() || receiveActive())
        return false;
    // Never while a transfer runs or a request waits. A failed send also keeps the
    // daemon (not the protocols) for as long as its "Try again" can still work.
    for (const Record &r : m_transfers)
        if (!r.recorded || r.last.value(QStringLiteral("canRetry")).toBool())
            return false;
    return true;
}

void Service::checkIdle()
{
    if (m_idleTimeoutMs <= 0)
        return;
    if (!idle()) {
        m_idleRunning = false;
        return;
    }
    if (!m_idleRunning) {
        m_idleRunning = true;
        m_idleSince.start();
    } else if (m_idleSince.elapsed() >= m_idleTimeoutMs) {
        emit quitRequested();
    }
}

void Service::applyPin()
{
    if (LocalSendTransport *ls = localSend(m_manager))
        ls->setPin(m_settings->pin());
}

// Protocols run while a UI client is connected, receiving is wanted, or a transfer is active.
// The user's per-protocol switch is remembered separately in Settings.
void Service::apply()
{
    bool active = false;
    bool airdropTransfer = false;
    bool nonAirDropTransfer = false;
    for (const Record &r : m_transfers) {
        if (!r.recorded) {
            active = true;
            if (r.protocol == QLatin1String("airdrop"))
                airdropTransfer = true;
            else
                nonAirDropTransfer = true;
        }
    }
    const bool uiActive = !m_uiActive.isEmpty() && !m_screenLocked;
    const bool recv = receiveActive();
    const bool run = uiActive || recv || active;
    const bool recvChanged = recv != m_recvApplied;

    if (m_hadAirDropTransfer && !airdropTransfer && !uiActive && !nonAirDropTransfer
        && !m_screenLocked && m_airdropHoldMs > 0
        && m_settings->protocolEnabled(QStringLiteral("airdrop"))
        && m_manager->transport(QStringLiteral("airdrop")) != nullptr) {
        m_airdropHold.start(m_airdropHoldMs);
    }
    m_hadAirDropTransfer = airdropTransfer;
    if (m_screenLocked || nonAirDropTransfer || !m_settings->protocolEnabled(QStringLiteral("airdrop")))
        m_airdropHold.stop();

    const bool airdropHold = m_airdropHold.isActive();
    // Never abort an in-flight AirDrop transfer if another protocol starts sending;
    // only yield AirDrop when it has no active transfer of its own.
    const bool airdropKeep = airdropTransfer || (!nonAirDropTransfer && (uiActive || airdropHold));

    if (recvChanged) {
        m_recvApplied = recv;
        if (LocalSendTransport *ls = localSend(m_manager))
            ls->setReceiveServer(recv ? m_lsServer : nullptr);
    }
    // AirDrop and Quick Share, like LocalSend, can run send-only: discovery and sending
    // work while global Receive is off, and incoming offers are gated by a live receive
    // toggle that needs no restart.
    if (AirDropTransport *ad = airDrop(m_manager)) {
        ad->setReceiveEnabled(m_settings->receiveMode() == QLatin1String("app") && airdropKeep);
        ad->setDiscoveryEnabled(uiActive || airdropHold);
    }
    if (QuickShareTransport *qs = quickShare(m_manager))
        qs->setReceiveEnabled(recv);
    for (const QString &id : m_manager->protocolIds()) {
        // LocalSend, AirDrop and Quick Share can be run send-only (their receiver is toggled live).
        // Any other receive-capable protocol listens as soon as it starts, so it runs
        // only while receiving is wanted.
        // AirDrop holds an AWDL monitor/off-channel lease on the single Wi-Fi radio, which
        // blocks Quick Share Wi-Fi Direct P2P GO/client and degrades LAN throughput; yield
        // AirDrop while another protocol has an active transfer, then resume afterwards.
        Transport *t = m_manager->transport(id);
        const bool isAirDrop = id == QLatin1String("airdrop");
        const bool sendCapableWhileRecvOff =
            id == QLatin1String("localsend") || isAirDrop || id == QLatin1String("quickshare");
        const bool needsRecv = !sendCapableWhileRecvOff && t && t->capabilities().receive;
        const bool pausedForRadio = isAirDrop && nonAirDropTransfer && !airdropTransfer;
        const bool want = isAirDrop
            ? (airdropKeep && m_settings->protocolEnabled(id))
            : (!pausedForRadio && (needsRecv ? (recv || active) : run)
               && m_settings->protocolEnabled(id));
        // The listener is opened or closed in start()/stop(), so a change of the receive
        // wish needs a restart of a running protocol — except AirDrop and Quick Share,
        // which toggle their receiver live above without dropping discovery or in-flight sends.
        if (recvChanged && want && m_manager->isEnabled(id)
            && !isAirDrop && id != QLatin1String("quickshare"))
            m_manager->setProtocolEnabled(id, false);
        m_manager->setProtocolEnabled(id, want);
    }
}

void Service::clientSeen(const QString &busName)
{
    if (m_clients.contains(busName))
        return;
    m_clients.insert(busName);
    svcLog(QStringLiteral("client connected: %1 (clients=%2)").arg(busName).arg(m_clients.size()));
    apply();
    if (QuickShareTransport *qs = quickShare(m_manager))
        qs->wakePeers(15000);
}

void Service::clientGone(const QString &busName)
{
    setUiActive(busName, false);
    if (m_clients.remove(busName)) {
        svcLog(QStringLiteral("client gone: %1 (clients=%2)").arg(busName).arg(m_clients.size()));
        apply();
    }
}

void Service::setScreenLocked(bool locked)
{
    if (m_screenLocked == locked)
        return;
    m_screenLocked = locked;
    svcLog(QStringLiteral("screenLocked=%1").arg(locked ? QStringLiteral("true") : QStringLiteral("false")));
    if (locked)
        m_airdropHold.stop();
    apply();
}

void Service::onMceLockMode(const QString &mode)
{
    setScreenLocked(mode == QLatin1String("locked"));
}

void Service::setUiActive(const QString &busName, bool active)
{
    const bool wasUiActive = !m_uiActive.isEmpty();
    if (active)
        m_uiActive.insert(busName);
    else
        m_uiActive.remove(busName);
    const bool uiActive = !m_uiActive.isEmpty();
    svcLog(QStringLiteral("uiActive(%1)=%2 (activeUis=%3)")
               .arg(busName, active ? QStringLiteral("true") : QStringLiteral("false"))
               .arg(m_uiActive.size()));
    m_policy.setUiActive(uiActive);
    if (uiActive != wasUiActive) {
        if (uiActive) {
            m_airdropHold.stop();
        } else if (m_airdropHoldMs > 0
                   && m_settings->protocolEnabled(QStringLiteral("airdrop"))
                   && m_manager->transport(QStringLiteral("airdrop")) != nullptr) {
            m_airdropHold.start(m_airdropHoldMs);
        }
        apply();
    }
    if (QuickShareTransport *qs = quickShare(m_manager)) {
        qs->setActiveScanning(uiActive);
        if (active)
            qs->wakePeers(20000);
    }
}

QVariantMap Service::peerMap(const QString &mergedId) const
{
    const MergedPeer p = m_manager->registry()->peer(mergedId);
    QVariantMap m;
    m["id"] = p.id;
    m["name"] = p.name;
    m["deviceType"] = p.deviceType;
    m["protocols"] = p.protocols;
    m["preferred"] = p.preferred;
    m["addresses"] = p.addresses;
    qint64 seen = 0;
    for (const Peer &mp : p.members)
        seen = qMax(seen, mp.lastSeen.toMSecsSinceEpoch());
    m["lastSeen"] = seen;
    return m;
}

QList<QVariantMap> Service::peers() const
{
    QList<QVariantMap> out;
    for (const MergedPeer &p : m_manager->registry()->peers())
        out << peerMap(p.id);
    return out;
}

QVariantMap Service::protocolMap(const QString &id) const
{
    QVariantMap m;
    Transport *t = m_manager->transport(id);
    const TransportManager::ProtocolState st = m_manager->state(id);
    m["id"] = id;
    m["name"] = protoDisplayName(id);
    m["enabled"] = m_settings->protocolEnabled(id);
    m["state"] = protoStateName(st);
    const Availability a = m_manager->availability(id);
    const bool show = st == TransportManager::Unavailable || st == TransportManager::Degraded;
    m["reasonCode"] = show ? a.reasonCode : QString();
    m["reasonText"] = m_manager->reason(id);
    m["experimental"] = id == QLatin1String("airdrop");
    m["canSend"] = t && t->capabilities().send;
    m["canReceive"] = t && t->capabilities().receive;
    return m;
}

QList<QVariantMap> Service::protocols() const
{
    QList<QVariantMap> out;
    for (const QString &id : m_manager->protocolIds())
        out << protocolMap(id);
    return out;
}

bool Service::setProtocolEnabled(const QString &id, bool enabled)
{
    if (!m_manager->transport(id))
        return false;
    m_settings->setProtocolEnabled(id, enabled);
    apply();
    emit protocolChanged(protocolMap(id));   // "enabled" may change without a state change
    return true;
}

void Service::refreshPeers()
{
    m_manager->probe();
    if (LocalSendTransport *ls = localSend(m_manager))
        ls->networkChanged();
    if (QuickShareTransport *qs = quickShare(m_manager)) {
        qs->networkChanged();
        qs->wakePeers(20000);
    }
}

void Service::wakeQuickShare(int ms)
{
    if (QuickShareTransport *qs = quickShare(m_manager))
        qs->wakePeers(ms);
}

QString Service::addPeerByAddress(const QString &address)
{
    QHostAddress a(address.trimmed());
    if (a.isNull())
        return QStringLiteral("not an IP address: ") + address;
    LocalSendTransport *ls = localSend(m_manager);
    if (!ls)
        return QStringLiteral("LocalSend is not available");
    if (m_manager->state(QStringLiteral("localsend")) != TransportManager::Running
        && m_manager->state(QStringLiteral("localsend")) != TransportManager::Degraded)
        return QStringLiteral("LocalSend is not running");
    ls->addAddress(a);
    return QString();
}

QVariantMap Service::runSelfTest(const QString &id)
{
    QVariantMap m;
    Transport *t = m_manager->transport(id);
    m["protocol"] = id;
    if (!t) {
        m["ok"] = false;
        m["reasonText"] = QStringLiteral("unknown protocol");
        return m;
    }
    const Availability a = t->probe();
    const TransportManager::ProtocolState st = m_manager->state(id);
    QStringList checks;
    bool ok = a.state != Availability::Unavailable;
    checks << QStringLiteral("probe: ") + (a.state == Availability::Available ? "available"
              : a.state == Availability::Degraded ? "degraded" : "unavailable");
    checks << QStringLiteral("state: ") + protoStateName(st);
    const bool live = st == TransportManager::Running || st == TransportManager::Degraded;
    if (live) {
        for (const PortRule &p : t->ports()) {
            if (p.protocol != QLatin1String("tcp"))
                continue;
            QTcpSocket s;
            QHostAddress target(QHostAddress::LocalHost);
            if (id == QLatin1String("airdrop")) {
                const QNetworkInterface awdl = QNetworkInterface::interfaceFromName(QStringLiteral("awdl0"));
                for (const QNetworkAddressEntry &entry : awdl.addressEntries()) {
                    if (entry.ip().protocol() == QAbstractSocket::IPv6Protocol) {
                        target = entry.ip();
                        if (target.scopeId().isEmpty())
                            target.setScopeId(QStringLiteral("awdl0"));
                        break;
                    }
                }
            }
            s.connectToHost(target, p.port);
            const bool up = s.waitForConnected(500);
            checks << QStringLiteral("tcp %1 listening: %2").arg(p.port).arg(up ? "yes" : "no");
            // A transport without a receive server legitimately has nothing on its port.
            const bool receiving = t->capabilities().receive
                && ((id != QLatin1String("quickshare") && id != QLatin1String("airdrop")) || receiveActive());
            if (!up && receiving)
                ok = false;
        }
    } else {
        ok = false;
        checks << QStringLiteral("not running");
    }
    m["ok"] = ok;
    m["state"] = protoStateName(st);
    m["reasonCode"] = a.reasonCode;
    m["reasonText"] = a.reasonText;
    m["checks"] = checks;
    return m;
}

bool Service::setSetting(const QString &key, const QVariant &value)
{
    return m_settings->set(key, value);
}

// ---- transfers -------------------------------------------------------------------------

QString Service::track(TransferSession *s, const QString &protocol, const QString &peerId,
                       const QString &tempFile)
{
    Record r;
    r.seq = m_next++;
    r.id = QStringLiteral("t%1-%2").arg(m_runTag).arg(r.seq);
    r.session = s;
    r.protocol = protocol;
    r.peerId = peerId;
    r.peerName = s->peer().name;
    r.tempFile = tempFile;
    if (s->direction() == TransferSession::Receive)
        r.saveDir = m_settings->saveDir();
    else
        r.sendItems = s->files();
    r.createdMs = now();
    r.throttle = new QTimer(this);
    r.throttle->setSingleShot(true);
    const QString id = r.id;
    connect(r.throttle, &QTimer::timeout, this, [this, id] {
        if (Record *rec = find(id))
            if (rec->pendingEmit)
                emitTransfer(*rec);
    });
    connect(s, &TransferSession::stateChanged, this, [this, id] { onSessionState(id); });
    connect(s, &TransferSession::progress, this, [this, id] { onSessionProgress(id); });
    connect(s, &TransferSession::detailChanged, this, [this, id] { onSessionDetail(id); });
    connect(s, &QObject::destroyed, this, [this, id] { onSessionGone(id); });
    m_transfers.insert(id, r);
    if (!m_tick.isActive())
        m_tick.start();
    return id;
}

Service::Record *Service::find(const QString &id)
{
    auto it = m_transfers.find(id);
    return it == m_transfers.end() ? nullptr : &it.value();
}

bool Service::awaitingUser(const Record &r) const
{
    return r.session && r.session->direction() == TransferSession::Receive
           && r.session->state() == TransferSession::AwaitingAccept;
}

static QString phaseName(const TransferSession *s, const QString &errorCode)
{
    const bool send = s->direction() == TransferSession::Send;
    switch (s->state()) {
    case TransferSession::Pending:        return QStringLiteral("connecting");
    case TransferSession::AwaitingAccept: return send ? QStringLiteral("awaiting-peer")
                                                      : QStringLiteral("awaiting-user");
    case TransferSession::Transferring:   return s->isFinishing() ? QStringLiteral("finishing")
                                                                  : QStringLiteral("transferring");
    case TransferSession::Done:           return QStringLiteral("done");
    case TransferSession::Failed:
        return !send && errorCode == QLatin1String("not-answered") ? QStringLiteral("missed")
                                                                   : QStringLiteral("failed");
    case TransferSession::Cancelled:      return QStringLiteral("cancelled");
    case TransferSession::Rejected:       return QStringLiteral("rejected");
    }
    return QString();
}

// The transfer as docs/dbus-api.md describes it. Needs the session; once the transport
// dropped it, Record::last is all there is (currentMap()).
QVariantMap Service::transferMap(const Record &r) const
{
    QVariantMap m;
    const TransferSession *s = r.session;
    const TransferSession::State st = s->state();
    const bool send = s->direction() == TransferSession::Send;
    const bool transferring = st == TransferSession::Transferring;
    const qint64 nowMs = now();
    const QString state = stateName(st);
    const QString errorCode = transferErrorCode(send, state, s->errorCode(), s->error(),
                                                r.cancelledByUser);
    m["id"] = r.id;
    m["direction"] = send ? "send" : "receive";
    m["peerId"] = r.peerId;
    m["peerName"] = r.peerName;
    m["protocol"] = r.protocol;
    m["state"] = state;
    m["phase"] = phaseName(s, errorCode);

    QList<QVariantMap> files;
    const QList<FileItem> &items = s->files();
    int filesDone = 0;
    int fileIndex = -1;
    for (int i = 0; i < items.size(); ++i) {
        QVariantMap f;
        const qint64 done = s->fileTransferred(i);
        f["name"] = items[i].name;
        f["size"] = items[i].size;
        f["done"] = done;
        QString fs = QStringLiteral("pending");
        if (st == TransferSession::Done || (items[i].size > 0 && done >= items[i].size))
            fs = QStringLiteral("done");
        else if (st == TransferSession::Failed || st == TransferSession::Cancelled
                 || st == TransferSession::Rejected)
            fs = QStringLiteral("failed");
        else if (done > 0)
            fs = QStringLiteral("transferring");
        f["state"] = fs;
        const bool complete = fs == QLatin1String("done");
        if (complete)
            ++filesDone;
        else if (fileIndex < 0)
            fileIndex = i;
        // Where a received file is now; never the source path of a send.
        // Checked on disk only once the transfer ended: this runs several times a second
        f["path"] = !send && complete && !items[i].path.isEmpty()
                    && (!s->isFinished() || QFileInfo::exists(items[i].path))
                        ? items[i].path : QString();
        files << f;
    }
    m["files"] = QVariant::fromValue(files);   // aa{sv} on the bus
    const qint64 done = s->transferredBytes();
    // A total that was never known is, in the end, what arrived.
    const qint64 total = st == TransferSession::Done && s->totalBytes() == 0 ? done : s->totalBytes();
    const bool stalled = transferring && !s->isFinishing() && r.tracker.stalled(nowMs);
    const bool exact = total > 0 && (s->totalExact() || st == TransferSession::Done);
    m["totalSize"] = total;
    m["totalDone"] = done;
    m["totalExact"] = exact;
    m["stalled"] = stalled;
    m["bytesPerSec"] = transferring && !s->isFinishing() ? r.tracker.bytesPerSec(nowMs) : 0;
    m["etaSec"] = transferring && !s->isFinishing() ? r.tracker.etaSec(nowMs, done, total, exact)
                                                    : qint64(-1);
    m["fileIndex"] = transferring && done > 0 ? fileIndex : -1;
    m["fileCount"] = items.size();
    m["filesDone"] = filesDone;
    m["createdAt"] = r.createdMs;
    m["startedAt"] = r.startedMs;
    m["finishedAt"] = r.finishedMs;
    m["expiresAt"] = awaitingUser(r) ? r.expiresMs : qint64(0);
    m["errorCode"] = errorCode;
    m["error"] = s->error();
    m["saveDir"] = r.saveDir;
    m["code"] = s->property("pairingCode").toString();   // Quick Share sets it on the session
    m["kind"] = r.isText ? "text" : "files";
    m["canRetry"] = send && !r.retried && !r.cancelledByUser
                    && (st == TransferSession::Failed || st == TransferSession::Rejected
                        || st == TransferSession::Cancelled);
    return m;
}

QList<QVariantMap> Service::transfers() const
{
    QList<QVariantMap> out;
    for (const Record &r : m_transfers)
        out << currentMap(r);
    return out;
}

void Service::emitTransfer(Record &r)
{
    if (!r.session)
        return;
    const qint64 nowMs = now();
    if (r.session->state() == TransferSession::Transferring)
        r.tracker.update(nowMs, r.session->transferredBytes());
    r.lastEmitMs = nowMs;
    r.pendingEmit = false;
    r.last = transferMap(r);
    emit transferChanged(r.last);
    m_policy.update(r.last, nowMs);
}

void Service::onSessionProgress(const QString &id)
{
    Record *r = find(id);
    if (!r || !r->session || r->settling)
        return;
    const qint64 nowMs = now();
    if (r->session->state() == TransferSession::Transferring)
        r->tracker.update(nowMs, r->session->transferredBytes());
    const qint64 wait = EmitIntervalMs - (nowMs - r->lastEmitMs);
    if (wait <= 0) {
        emitTransfer(*r);
    } else if (!r->pendingEmit) {
        r->pendingEmit = true;
        r->throttle->start(int(wait));
    }
}

// Finishing began or ended, the total turned out to be an estimate, or a file got its
// final path. A change of phase goes out at once, like a state change.
void Service::onSessionDetail(const QString &id)
{
    Record *r = find(id);
    if (!r || !r->session || r->settling)
        return;
    const bool wasFinishing = r->last.value(QStringLiteral("phase")).toString()
                              == QLatin1String("finishing");
    if (r->session->isFinishing() != wasFinishing) {
        r->throttle->stop();
        emitTransfer(*r);
    } else {
        onSessionProgress(id);
    }
}

void Service::onSessionState(const QString &id)
{
    Record *r = find(id);
    if (!r || !r->session)
        return;
    const qint64 nowMs = now();
    r->throttle->stop();
    if (r->session->state() == TransferSession::Transferring && r->startedMs == 0) {
        r->startedMs = nowMs;
        r->tracker.start(nowMs, r->session->transferredBytes());
    }
    if (r->session->isFinished()) {
        svcLog(QStringLiteral("transfer %1 (%2 %3) -> %4 (%5/%6 bytes, code=%7, err=%8)")
                   .arg(id, r->protocol,
                        r->session->direction() == TransferSession::Send ? QStringLiteral("send")
                                                                         : QStringLiteral("receive"),
                        stateName(r->session->state()))
                   .arg(r->session->transferredBytes())
                   .arg(r->session->totalBytes())
                   .arg(r->session->errorCode(), r->session->error()));
        finish(*r);         // moves received files first, so the final map has their paths
        return;
    }
    if (awaitingUser(*r) && !r->announced) {
        svcLog(QStringLiteral("transfer %1 (%2 receive) awaiting user accept (%3 files, %4 bytes)")
                   .arg(id, r->protocol)
                   .arg(r->session->files().size())
                   .arg(r->session->totalBytes()));
        announce(*r);
        return;
    }
    svcLog(QStringLiteral("transfer %1 (%2) -> %3")
               .arg(id, r->protocol, stateName(r->session->state())));
    emitTransfer(*r);   // state changes are never throttled
    apply();
}

// The transport deleted the session. Finished: the last map stays readable. Unfinished:
// nothing more will come, so the transfer ends here as failed.
void Service::onSessionGone(const QString &id)
{
    Record *r = find(id);
    if (!r)
        return;
    r->session = nullptr;
    if (!r->tempFile.isEmpty()) {
        QFile::remove(r->tempFile);
        r->tempFile.clear();
    }
    if (r->recorded)
        return;
    r->throttle->stop();
    r->finishedMs = now();
    const bool send = r->last.value(QStringLiteral("direction")).toString() == QLatin1String("send");
    r->last["state"] = QStringLiteral("failed");
    r->last["phase"] = QStringLiteral("failed");
    r->last["errorCode"] = QStringLiteral("service-stopped");
    r->last["error"] = QStringLiteral("the connection was closed");
    r->last["finishedAt"] = r->finishedMs;
    r->last["expiresAt"] = qint64(0);
    r->last["bytesPerSec"] = qint64(0);
    r->last["etaSec"] = qint64(-1);
    r->last["stalled"] = false;
    r->last["fileIndex"] = -1;
    r->last["canRetry"] = send && !r->sendItems.isEmpty();
    if (r->last.value(QStringLiteral("id")).toString().isEmpty()) {
        // Dropped before anything was reported.
        r->last["id"] = r->id;
        r->last["direction"] = send ? "send" : "receive";
        r->last["peerName"] = r->peerName;
        r->last["protocol"] = r->protocol;
    }
    record(*r);
    svcLog(QStringLiteral("transfer %1 (%2) session destroyed mid-transfer -> failed").arg(id, r->protocol));
    emit transferChanged(r->last);
    m_policy.update(r->last, r->finishedMs);
    apply();
}

void Service::finish(Record &r)
{
    if (r.recorded)
        return;
    TransferSession *s = r.session;
    r.finishedMs = now();
    r.settling = true;
    if (s->direction() == TransferSession::Receive && s->state() == TransferSession::Done) {
        // A transport that does not report where it saved a file (AirDrop) saves it
        // under its name in the save folder.
        const QList<FileItem> items = s->files();
        for (int i = 0; i < items.size(); ++i) {
            const QString guess = r.saveDir + QLatin1Char('/') + items[i].name;
            if (items[i].path.isEmpty() && !items[i].name.isEmpty() && QFileInfo(guess).isFile())
                s->setFilePath(i, guess);
        }
        if (m_settings->sortPictures())
            sortReceived(r);
    }
    r.settling = false;
    if (!r.tempFile.isEmpty())
        QFile::remove(r.tempFile);
    r.lastEmitMs = r.finishedMs;
    r.pendingEmit = false;
    r.last = transferMap(r);
    record(r);
    emit transferChanged(r.last);
    m_policy.update(r.last, r.finishedMs);
    apply();
}

// History row and the end of the record's life, from the final map.
void Service::record(Record &r)
{
    r.recorded = true;
    const QVariantMap &m = r.last;
    QStringList names, paths;
    for (const QVariantMap &f : NotificationPolicy::files(m)) {
        names << f.value(QStringLiteral("name")).toString();
        if (!f.value(QStringLiteral("path")).toString().isEmpty())
            paths << f.value(QStringLiteral("path")).toString();
    }
    const QString summary = names.size() == 1 ? names.first()
                                               : trId("media_share-no-history_files", "%n files", names.size());
    const QString phase = m.value(QStringLiteral("phase")).toString();
    m_history->add(m.value(QStringLiteral("direction")).toString(), r.peerName, r.protocol, summary,
                   m.value(QStringLiteral("totalSize")).toLongLong(),
                   phase == QLatin1String("missed") ? phase : m.value(QStringLiteral("state")).toString(),
                   m.value(QStringLiteral("errorCode")).toString(),
                   m.value(QStringLiteral("totalDone")).toLongLong(), names.size(), paths);
    const QString id = r.id;
    QTimer::singleShot(FinishedKeepMs, this, [this, id] {
        auto it = m_transfers.find(id);
        if (it != m_transfers.end()) {
            delete it->throttle;
            m_transfers.erase(it);
            m_policy.forget(id);   // what is shown stays in the events view
        }
    });
}

void Service::tick()
{
    const qint64 nowMs = now();
    bool unfinished = false;
    const QStringList ids = m_transfers.keys();   // a state change below may add or end transfers
    for (const QString &id : ids) {
        Record *r = find(id);
        if (!r || r->recorded || !r->session)
            continue;
        // Nobody answered: fail with a reason (the transport tells the sender) and
        // record it, instead of leaving the request waiting until the sender gives up.
        if (awaitingUser(*r) && r->expiresMs > 0 && nowMs >= r->expiresMs) {
            r->session->setState(TransferSession::Failed, QStringLiteral("Not answered in time"),
                                 QStringLiteral("not-answered"));
            continue;
        }
        unfinished = true;
        if (r->pendingEmit) {   // an update is on its way; send it if it is due
            if (nowMs - r->lastEmitMs >= EmitIntervalMs) {
                r->throttle->stop();
                emitTransfer(*r);
            }
            continue;
        }
        if (r->session->state() == TransferSession::Transferring)
            r->tracker.update(nowMs, r->session->transferredBytes());
        const QVariantMap m = transferMap(*r);
        if (m != r->last) {
            // Speed fell, the transfer stalled or recovered, or the time remaining moved.
            r->lastEmitMs = nowMs;
            r->last = m;
            emit transferChanged(m);
        }
        // Also without a change: a throttled notification update gets its turn here.
        m_policy.update(r->last, nowMs);
    }
    if (!unfinished)
        m_tick.stop();
}

// Images go to ~/Pictures/MediaShare so the Gallery shows them.
void Service::sortReceived(Record &r)
{
    static const QStringList exts = { "jpg", "jpeg", "png", "gif", "webp", "heic", "heif", "bmp" };
    const QString dir = QDir::homePath() + QStringLiteral("/Pictures/MediaShare");
    const QList<FileItem> items = r.session->files();
    for (int i = 0; i < items.size(); ++i) {
        const FileItem &f = items[i];
        QFileInfo fi(f.path);
        if (f.path.isEmpty() || fi.isSymLink() || !fi.isFile() || !exts.contains(fi.suffix().toLower()))
            continue;
        QDir().mkpath(dir);
        QString target = dir + "/" + fi.fileName();
        for (int n = 1; QFileInfo::exists(target); ++n)
            target = QStringLiteral("%1/%2 (%3).%4").arg(dir, fi.completeBaseName()).arg(n).arg(fi.suffix());
        if (QFile::rename(f.path, target)) {
            r.session->setFilePath(i, target);
        } else if (QFile::copy(f.path, target)) {
            QFile::remove(f.path);
            r.session->setFilePath(i, target);
        }
    }
}

static QString toLocalPath(const QString &s)
{
    if (s.contains(QLatin1String("://"))) {
        const QUrl u(s);
        return u.isLocalFile() ? u.toLocalFile() : QString();
    }
    return s;
}

static const char *ErrInvalid = "org.mediashare.Error.InvalidArgument";
static const char *ErrNoRoute = "org.mediashare.Error.NoRoute";
static const char *ErrNotFound = "org.mediashare.Error.NotFound";

QString Service::send(const QString &peerId, const QStringList &files, const QString &transportId,
                      QString *errName, QString *errMsg)
{
    QString ignoredName, ignoredMsg;
    if (!errName) errName = &ignoredName;
    if (!errMsg) errMsg = &ignoredMsg;
    const MergedPeer peer = m_manager->registry()->peer(peerId);
    if (peer.id.isEmpty()) {
        *errName = ErrNoRoute;
        *errMsg = QStringLiteral("unknown peer: ") + peerId;
        return QString();
    }
    if (files.isEmpty()) {
        *errName = ErrInvalid;
        *errMsg = QStringLiteral("no files");
        return QString();
    }
    QList<FileItem> items;
    QMimeDatabase mime;
    for (const QString &f : files) {
        const QString path = toLocalPath(f);
        const QFileInfo fi(path);
        if (path.isEmpty() || !fi.isFile() || !fi.isReadable()) {
            *errName = ErrInvalid;
            *errMsg = QStringLiteral("not a readable file: ") + f;
            return QString();
        }
        FileItem it;
        it.id = QString::number(items.size());
        it.name = fi.fileName();
        it.size = fi.size();
        it.mimeType = mime.mimeTypeForFile(fi).name();
        it.path = fi.absoluteFilePath();
        items << it;
    }
    return sendItems(peer, items, transportId, QString(), errName, errMsg);
}

QString Service::sendItems(const MergedPeer &peer, const QList<FileItem> &items,
                           const QString &transportId, const QString &tempFile,
                           QString *errName, QString *errMsg, const QString *text)
{
    QString ignoredName, ignoredMsg;
    if (!errName) errName = &ignoredName;
    if (!errMsg) errMsg = &ignoredMsg;
    TransferSession *s = m_manager->send(peer.id, items, transportId);
    if (!s) {
        *errName = ErrNoRoute;
        *errMsg = transportId.isEmpty() ? QStringLiteral("no running protocol reaches this device")
                                        : QStringLiteral("protocol %1 is not running or does not reach this device")
                                              .arg(transportId);
        if (!tempFile.isEmpty())
            QFile::remove(tempFile);
        return QString();
    }
    // The transport that carried it is the first live one in the peer's protocol order.
    QString proto = transportId;
    if (proto.isEmpty()) {
        for (const QString &p : peer.protocols) {
            const auto st = m_manager->state(p);
            if (st == TransportManager::Running || st == TransportManager::Degraded) {
                proto = p;
                break;
            }
        }
    }
    const QString id = track(s, proto, peer.id, tempFile);
    svcLog(QStringLiteral("send %1 via %2 -> %3 (%4 items)")
               .arg(id, proto, peer.name)
               .arg(items.size()));
    m_transfers[id].peerName = peer.name;
    if (text) {     // kept for Retry: the temporary file is removed when the transfer ends
        m_transfers[id].isText = true;
        m_transfers[id].text = *text;
    }
    if (s->state() != TransferSession::Pending) {   // already moved on before we connected
        onSessionState(id);
    } else {
        emitTransfer(m_transfers[id]);
        apply();
    }
    return id;
}

QString Service::sendText(const QString &peerId, const QString &text, QString *errName, QString *errMsg)
{
    QString ignoredName, ignoredMsg;
    if (!errName) errName = &ignoredName;
    if (!errMsg) errMsg = &ignoredMsg;
    const MergedPeer peer = m_manager->registry()->peer(peerId);
    if (peer.id.isEmpty()) {
        *errName = ErrNoRoute;
        *errMsg = QStringLiteral("unknown peer: ") + peerId;
        return QString();
    }
    // Text goes as a small message.txt, which every LocalSend client shows as a message.
    const QString dir = m_settings->dataDir() + QStringLiteral("/tmp");
    QDir().mkpath(dir);
    const QString path = QStringLiteral("%1/message-%2.txt").arg(dir).arg(m_next);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        *errName = ErrInvalid;
        *errMsg = QStringLiteral("cannot write temporary file");
        return QString();
    }
    f.write(text.toUtf8());
    f.close();
    FileItem it;
    it.id = QStringLiteral("0");
    it.name = QStringLiteral("message.txt");
    it.size = QFileInfo(path).size();
    it.mimeType = QStringLiteral("text/plain");
    it.path = path;
    return sendItems(peer, { it }, QString(), path, errName, errMsg, &text);
}

// A request started waiting for the user: tell the clients and, always, the user.
void Service::announce(Record &r)
{
    r.announced = true;
    r.expiresMs = now() + AcceptWindowMs;
    r.lastEmitMs = now();
    r.last = transferMap(r);
    emit incomingRequest(r.last);
    m_policy.update(r.last, r.lastEmitMs);
    apply();
}

void Service::onIncoming(TransferSession *s)
{
    const QString id = track(s, s->peer().transportId, s->peer().id);
    Record &r = m_transfers[id];
    if (awaitingUser(r))
        announce(r);    // otherwise onSessionState() does it when the session gets there
    else
        apply();
}

// The other waiting requests that are the same offer (it can arrive twice).
QStringList Service::twins(const Record &r) const
{
    QStringList out;
    const QString key = NotificationPolicy::requestKey(currentMap(r));
    for (const Record &o : m_transfers)
        if (o.id != r.id && awaitingUser(o) && NotificationPolicy::requestKey(currentMap(o)) == key)
            out << o.id;
    return out;
}

bool Service::accept(const QString &transferId)
{
    Record *r = find(transferId);
    if (!r || !awaitingUser(*r))
        return false;
    // Of an offer that arrived twice the newest is the live one: accept that, decline
    // the rest.
    QString target = transferId;
    int newest = r->seq;
    QStringList others = twins(*r);
    for (const QString &id : others) {
        const Record *o = find(id);
        if (o && o->seq > newest) {
            newest = o->seq;
            target = id;
        }
    }
    others << transferId;
    others.removeAll(target);
    for (const QString &id : others)
        if (Record *o = find(id))
            if (awaitingUser(*o))
                o->session->reject();
    r = find(target);
    if (!r || !awaitingUser(*r))
        return false;
    r->session->accept();
    return true;
}

bool Service::reject(const QString &transferId)
{
    Record *r = find(transferId);
    if (!r || !awaitingUser(*r))
        return false;
    QStringList all = twins(*r);
    all << transferId;
    for (const QString &id : all)
        if (Record *o = find(id))
            if (awaitingUser(*o))
                o->session->reject();
    return true;
}

bool Service::cancel(const QString &transferId)
{
    Record *r = find(transferId);
    if (!r || !r->session || r->session->isFinished())
        return false;
    r->cancelledByUser = true;
    r->session->cancel();
    return true;
}

QString Service::retry(const QString &transferId, QString *errName, QString *errMsg)
{
    QString ignoredName, ignoredMsg;
    if (!errName) errName = &ignoredName;
    if (!errMsg) errMsg = &ignoredMsg;
    Record *r = find(transferId);
    if (!r || !currentMap(*r).value(QStringLiteral("canRetry")).toBool()) {
        *errName = ErrNotFound;
        *errMsg = QStringLiteral("no failed send to try again: ") + transferId;
        return QString();
    }
    const MergedPeer peer = m_manager->registry()->peer(r->peerId);
    if (peer.id.isEmpty()) {
        *errName = ErrNoRoute;
        *errMsg = QStringLiteral("the device is no longer nearby");
        return QString();
    }
    QString id;
    if (r->isText) {
        id = sendText(peer.id, r->text, errName, errMsg);
    } else {
        for (const FileItem &f : r->sendItems) {
            const QFileInfo fi(f.path);
            if (!fi.isFile() || !fi.isReadable()) {
                *errName = ErrInvalid;
                *errMsg = QStringLiteral("not a readable file: ") + f.path;
                return QString();
            }
        }
        id = sendItems(peer, r->sendItems, r->protocol, QString(), errName, errMsg);
    }
    if (id.isEmpty())
        return id;
    r = find(transferId);   // the hash may have grown
    if (!r)
        return id;
    r->retried = true;
    r->last["canRetry"] = false;
    emit transferChanged(r->last);
    m_policy.dismiss(transferId);   // the new transfer has its own notification
    return id;
}

} // namespace MediaShare
