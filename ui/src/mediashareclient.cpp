#include "mediashareclient.h"
#include "maplistmodel.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QDate>
#include <QDateTime>
#include <QDesktopServices>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QUrl>

namespace {

const QString ServiceName = QStringLiteral("org.mediashare.MediaShare");
const QString ObjectPath = QStringLiteral("/org/mediashare/MediaShare");
const QString InterfaceName = QStringLiteral("org.mediashare.MediaShare1");

// Roles: the first key is the filterable one for peers (protocolIds).
const QStringList PeerRoles = { "id", "name", "deviceType", "protocols", "preferred", "addresses",
                                "lastSeen", "protocolIds", "protocolsText" };
const QStringList ProtocolRoles = { "id", "name", "enabled", "state", "reasonCode", "reasonText",
                                    "experimental", "canSend", "canReceive", "statusText", "discovering" };
const QStringList HistoryRoles = { "id", "direction", "peerName", "protocol", "protocolName", "summary",
                                   "size", "sizeText", "time", "timeText", "result", "day", "dayLabel",
                                   "errorCode", "bytesDone", "bytesDoneText", "fileCount", "paths" };
const QStringList TransferRoles = { "id", "transfer" };

QVariant demarshal(const QDBusArgument &arg);

QVariant demarshalVariant(const QVariant &v)
{
    if (v.userType() == qMetaTypeId<QDBusArgument>())
        return demarshal(qvariant_cast<QDBusArgument>(v));
    if (v.userType() == qMetaTypeId<QDBusVariant>())
        return demarshalVariant(qvariant_cast<QDBusVariant>(v).variant());
    return v;
}

// Generic recursive D-Bus to QVariant conversion (a{sv}, aa{sv}, as, nested).
// `arg` must stay const: on a non-const QDBusArgument, beginMapEntry(), endMapEntry(),
// beginStructure(), endStructure(), endArray() and endMap() pick the *marshalling* (write)
// overloads, which only warn "write from a read-only object" and never advance the read
// position, so the atEnd() loops below spin forever on the UI thread.
QVariant demarshal(const QDBusArgument &arg)
{
    switch (arg.currentType()) {
    case QDBusArgument::BasicType:
        return arg.asVariant();
    case QDBusArgument::VariantType:
        return demarshalVariant(arg.asVariant());
    case QDBusArgument::ArrayType: {
        QVariantList list;
        arg.beginArray();
        while (!arg.atEnd())
            list.append(demarshal(arg));
        arg.endArray();
        // Lists of strings become QStringList so QML sees a plain array of strings.
        bool allStrings = !list.isEmpty();
        for (const QVariant &v : list) {
            if (v.type() != QVariant::String)
                allStrings = false;
        }
        return allStrings ? QVariant(QVariant(list).toStringList()) : QVariant(list);
    }
    case QDBusArgument::MapType: {
        QVariantMap map;
        arg.beginMap();
        while (!arg.atEnd()) {
            arg.beginMapEntry();
            const QString key = demarshal(arg).toString();
            map.insert(key, demarshal(arg));
            arg.endMapEntry();
        }
        arg.endMap();
        return map;
    }
    case QDBusArgument::StructureType: {
        QVariantList list;
        arg.beginStructure();
        while (!arg.atEnd())
            list.append(demarshal(arg));
        arg.endStructure();
        return list;
    }
    default:
        return QVariant();
    }
}

QVariantMap toMap(const QVariant &v)
{
    return demarshalVariant(v).toMap();
}

QList<QVariantMap> toMapList(const QVariant &v)
{
    QList<QVariantMap> out;
    const QVariantList list = demarshalVariant(v).toList();
    for (const QVariant &item : list)
        out.append(item.toMap());
    return out;
}

// One row of the transfers model
QVariantMap transferRow(const QVariantMap &transfer)
{
    QVariantMap row;
    row["id"] = transfer.value("id");
    row["transfer"] = transfer;
    return row;
}

QString normalized(const QString &state)
{
    QString s = state.toLower();
    s.remove(QLatin1Char('-')).remove(QLatin1Char('_'));
    return s;
}

}

MediaShareClient::MediaShareClient(QObject *parent)
    : QObject(parent)
    , m_watcher(new QDBusServiceWatcher(ServiceName, QDBusConnection::sessionBus(),
                                        QDBusServiceWatcher::WatchForOwnerChange, this))
    , m_peerModel(new MapListModel(PeerRoles, this))
    , m_peerProxy(new QSortFilterProxyModel(this))
    , m_protocolModel(new MapListModel(ProtocolRoles, this))
    , m_historyModel(new MapListModel(HistoryRoles, this))
    , m_transferModel(new MapListModel(TransferRoles, this))
{
    m_peerProxy->setSourceModel(m_peerModel);
    m_peerProxy->setSortRole(Qt::UserRole + PeerRoles.indexOf("name"));
    m_peerProxy->setSortCaseSensitivity(Qt::CaseInsensitive);
    m_peerProxy->setFilterRole(Qt::UserRole + PeerRoles.indexOf("protocolIds"));
    m_peerProxy->sort(0);

    connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged,
            this, &MediaShareClient::onServiceOwnerChanged);
}

QObject *MediaShareClient::peers() const { return m_peerProxy; }
QObject *MediaShareClient::protocols() const { return m_protocolModel; }
QObject *MediaShareClient::history() const { return m_historyModel; }
QObject *MediaShareClient::transfers() const { return m_transferModel; }

void MediaShareClient::start()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        //% "No D-Bus session bus"
        emit failed(QString(), QStringLiteral("org.mediashare.Error.NoBus"),
                    qtTrId("media_share-er-no_session_bus"));
        return;
    }
    connectSignals();
    // Asynchronous only: StartServiceByName can take as long as the daemon needs to start
    // (or the bus timeout if it fails), and the UI thread must never wait for that.
    const QString dbus = QStringLiteral("org.freedesktop.DBus");
    QDBusMessage has = QDBusMessage::createMethodCall(dbus, QStringLiteral("/org/freedesktop/DBus"),
                                                      dbus, QStringLiteral("NameHasOwner"));
    has.setArguments({ ServiceName });
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(has), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, dbus]() {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        if (reply.type() == QDBusMessage::ReplyMessage && reply.arguments().value(0).toBool()) {
            setAvailable(true);
            reloadAll();
            return;
        }
        // D-Bus activation: starts media-shared through its .service file.
        // Failure is not fatal; the watcher picks the daemon up when it appears.
        QDBusMessage start = QDBusMessage::createMethodCall(dbus, QStringLiteral("/org/freedesktop/DBus"),
                                                            dbus, QStringLiteral("StartServiceByName"));
        start.setArguments({ ServiceName, 0u });
        QDBusConnection::sessionBus().asyncCall(start);
    });
}

void MediaShareClient::connectSignals()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    const struct { const char *name; const char *slot; } signalSlots[] = {
        { "PeerAdded", SLOT(onPeerAdded(QDBusMessage)) },
        { "PeerChanged", SLOT(onPeerAdded(QDBusMessage)) },
        { "PeerRemoved", SLOT(onPeerRemoved(QDBusMessage)) },
        { "IncomingRequest", SLOT(onIncomingRequest(QDBusMessage)) },
        { "TransferChanged", SLOT(onTransferChanged(QDBusMessage)) },
        { "ProtocolChanged", SLOT(onProtocolChanged(QDBusMessage)) },
        { "SettingChanged", SLOT(onSettingChanged(QDBusMessage)) },
    };
    for (const auto &s : signalSlots)
        bus.connect(ServiceName, ObjectPath, InterfaceName, QLatin1String(s.name), this, s.slot);
}

void MediaShareClient::setAvailable(bool available)
{
    if (m_available == available)
        return;
    m_available = available;
    if (!available) {
        m_peers.clear();
        m_peerModel->setAll({});
        // Running transfers cannot continue without the daemon: show them as failed
        for (int row : m_book.markServiceLost())
            m_transferModel->upsert(transferRow(m_book.at(row)));
        refreshTransferSummary();
        emit peerCountChanged();
    }
    emit availableChanged();
}

void MediaShareClient::onServiceOwnerChanged(const QString &, const QString &, const QString &newOwner)
{
    setAvailable(!newOwner.isEmpty());
    if (!newOwner.isEmpty()) {
        // Transfer ids are only valid within one daemon run
        m_book.clear();
        m_endedByUser.clear();
        m_transferModel->setAll({});
        refreshTransferSummary();
        reloadAll();
    }
}

void MediaShareClient::call(const QString &method, const QVariantList &args,
                            std::function<void(const QDBusMessage &)> done,
                            std::function<void()> error)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(ServiceName, ObjectPath, InterfaceName, method);
    msg.setArguments(args);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, method, done, error]() {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        if (reply.type() == QDBusMessage::ErrorMessage) {
            if (error)
                error();
            emit failed(method, reply.errorName(), reply.errorMessage());
            return;
        }
        if (done)
            done(reply);
    });
}

void MediaShareClient::reloadAll()
{
    call("GetPeers", {}, [this](const QDBusMessage &r) {
        m_peers.clear();
        for (const QVariantMap &p : toMapList(r.arguments().value(0)))
            m_peers.insert(p.value("id").toString(), p);
        rebuildPeers();
    });
    call("GetProtocols", {}, [this](const QDBusMessage &r) {
        m_protocols.clear();
        for (const QVariantMap &p : toMapList(r.arguments().value(0)))
            storeProtocol(p);
        rebuildPeers();
    });
    call("GetSettings", {}, [this](const QDBusMessage &r) {
        m_settings = toMap(r.arguments().value(0));
        emit settingsChanged();
    });
    call("GetTransfers", {}, [this](const QDBusMessage &r) {
        for (const QVariantMap &t : toMapList(r.arguments().value(0)))
            updateTransfer(t);
    });
    loadHistory();
    // The flag is kept per bus client by the daemon and lost when the daemon restarts
    if (m_uiActive)
        reportUiActive();
}

QString MediaShareClient::protocolName(const QString &id) const
{
    return m_protocols.contains(id) ? m_protocols.value(id).value("name").toString() : id;
}

QVariantMap MediaShareClient::decoratePeer(const QVariantMap &peer) const
{
    QVariantMap p = peer;
    const QStringList ids = peer.value("protocols").toStringList();
    QStringList names;
    for (const QString &id : ids) {
        QString name = protocolName(id);
        if (m_protocols.value(id).value("experimental").toBool())
            //% "experimental"
            name += QStringLiteral(" · ") + qtTrId("media_share-la-experimental");
        names << name;
    }
    p["protocolIds"] = QString(QLatin1Char(',') + ids.join(QLatin1Char(',')) + QLatin1Char(','));
    p["protocolsText"] = names.join(QStringLiteral(" · "));
    return p;
}

void MediaShareClient::storePeer(const QVariantMap &peer)
{
    const QString id = peer.value("id").toString();
    const bool isNew = !m_peers.contains(id);
    m_peers.insert(id, peer);
    m_peerModel->upsert(decoratePeer(peer));
    if (isNew)
        emit peerCountChanged();
}

void MediaShareClient::rebuildPeers()
{
    QList<QVariantMap> list;
    for (const QVariantMap &p : m_peers)
        list.append(decoratePeer(p));
    const int old = m_peerModel->rowCount();
    m_peerModel->setAll(list);
    if (old != list.count())
        emit peerCountChanged();
}

void MediaShareClient::storeProtocol(const QVariantMap &protocol)
{
    QVariantMap p = protocol;
    // One line for the Settings row: state word plus the daemon's reason text.
    const QString state = p.value("state").toString();
    QString status;
    if (state == "running")
        //: Protocol state: running and usable
        //% "Ready"
        status = qtTrId("media_share-la-protocol_ready");
    else if (state == "degraded")
        //: Protocol state: running with restrictions
        //% "Limited"
        status = qtTrId("media_share-la-protocol_limited");
    else if (state == "starting")
        //% "Starting"
        status = qtTrId("media_share-la-status_starting");
    else if (state == "stopping")
        //% "Stopping"
        status = qtTrId("media_share-la-status_stopping");
    else if (state == "unavailable")
        //% "Unavailable"
        status = qtTrId("media_share-la-status_unavailable");
    else
        //: Protocol state: switched off or not needed right now
        //% "Off"
        status = qtTrId("media_share-la-status_off");
    if (p.value("reasonCode").toString() == QLatin1String("weak-channel")) {
        // The add-on's text names the channel in English; say what to do, translated.
        const QRegularExpressionMatch m =
                QRegularExpression(QStringLiteral("channel (\\d+)")).match(p.value("reasonText").toString());
        p["reasonText"] = m.hasMatch()
                //% "AirDrop may be unreliable on Wi-Fi channel %1. If it fails, disconnect from the network and keep Wi-Fi on."
                ? qtTrId("media_share-la-channel_hint").arg(m.captured(1))
                //% "AirDrop may be unreliable on this network. If it fails, disconnect from the network and keep Wi-Fi on."
                : qtTrId("media_share-la-channel_hint_unknown");
    }
    const QString reason = p.value("reasonText").toString();
    if (!reason.isEmpty())
        status += QStringLiteral(" · ") + reason;
    p["statusText"] = status;
    m_protocols.insert(p.value("id").toString(), p);
    m_protocolModel->upsert(p);
    emit protocolsSummaryChanged();
}

void MediaShareClient::onPeerAdded(const QDBusMessage &msg)
{
    storePeer(toMap(msg.arguments().value(0)));
}

void MediaShareClient::onPeerRemoved(const QDBusMessage &msg)
{
    const QString id = msg.arguments().value(0).toString();
    if (m_peers.remove(id)) {
        m_peerModel->remove(id);
        emit peerCountChanged();
    }
}

void MediaShareClient::onIncomingRequest(const QDBusMessage &msg)
{
    // The daemon announces the request with a notification. Here it only becomes a card on
    // the transfers page; the app never opens anything for it.
    updateTransfer(toMap(msg.arguments().value(0)));
}

void MediaShareClient::onTransferChanged(const QDBusMessage &msg)
{
    updateTransfer(toMap(msg.arguments().value(0)));
}

void MediaShareClient::onProtocolChanged(const QDBusMessage &msg)
{
    storeProtocol(toMap(msg.arguments().value(0)));
    rebuildPeers();
}

void MediaShareClient::onSettingChanged(const QDBusMessage &msg)
{
    m_settings.insert(msg.arguments().value(0).toString(), demarshalVariant(msg.arguments().value(1)));
    emit settingsChanged();
}

void MediaShareClient::updateTransfer(const QVariantMap &update)
{
    const TransferBook::Change change = m_book.apply(update, QDateTime::currentMSecsSinceEpoch());
    if (change.row < 0)
        return;
    if (change.inserted)
        m_transferModel->insert(change.row, transferRow(change.transfer));
    else if (change.changed)
        m_transferModel->upsert(transferRow(change.transfer));
    refreshTransferSummary();
    if (change.changed)
        emit transferChanged(change.transfer);
    if (change.ended) {
        const QString id = change.transfer.value("id").toString();
        emit transferEnded(change.transfer,
                           m_endedByUser.remove(id)
                           || change.transfer.value("errorCode").toString() == QLatin1String("cancelled-by-user"));
    }
}

void MediaShareClient::refreshTransferSummary()
{
    const QVariantMap active = m_book.value(m_book.activeId());
    if (active != m_active) {
        m_active = active;
        emit activeTransferChanged();
    }
    const int activeCount = m_book.activeCount();
    const int pendingCount = m_book.pendingCount();
    const QString membershipKey = m_book.membershipKey();
    if (activeCount != m_activeCount || pendingCount != m_pendingCount || m_book.count() != m_transferCount
            || membershipKey != m_membershipKey) {
        m_membershipKey = membershipKey;
        m_activeCount = activeCount;
        m_pendingCount = pendingCount;
        m_transferCount = m_book.count();
        emit transferCountsChanged();
    }
}

void MediaShareClient::refreshPeers() { call("RefreshPeers", {}); }

void MediaShareClient::addPeerByAddress(const QString &address)
{
    call("AddPeerByAddress", { address });
}

void MediaShareClient::send(const QString &peerId, const QStringList &files, const QString &transportId)
{
    QVariantMap request;
    request["urls"] = files;
    request["transportId"] = transportId;
    startSend(peerId, request, QString());
}

void MediaShareClient::sendText(const QString &peerId, const QString &text, const QString &)
{
    QVariantMap request;
    request["text"] = text;
    startSend(peerId, request, QString());
}

// request holds either urls and transportId or text; it is kept with the transfer so that a
// failed send can be repeated. replacesId is the failed transfer a retry stands in for.
void MediaShareClient::startSend(const QString &peerId, const QVariantMap &request, const QString &replacesId)
{
    const bool isText = request.contains("text");
    const QVariantList args = isText
            ? QVariantList{ peerId, request.value("text") }
            : QVariantList{ peerId, request.value("urls"), request.value("transportId") };
    QVariantMap placeholder;
    placeholder["peerId"] = peerId;
    placeholder["peerName"] = m_peers.value(peerId).value("name");
    placeholder["kind"] = isText ? QStringLiteral("text") : QStringLiteral("files");
    call(isText ? "SendText" : "Send", args, [this, placeholder, request, replacesId](const QDBusMessage &r) {
        sendAnswered(r.arguments().value(0).toString(), placeholder, request, replacesId);
    });
}

// The daemon returned the id of a new send.
void MediaShareClient::sendAnswered(const QString &id, const QVariantMap &placeholder,
                                    const QVariantMap &request, const QString &replacesId)
{
    if (id.isEmpty())
        return;
    const int row = m_book.setExtra(id, request);
    if (row >= 0) {
        m_transferModel->upsert(transferRow(m_book.at(row)));
    } else {
        // The daemon's first TransferChanged has not arrived yet: list the send at once.
        QVariantMap t = placeholder;
        t["id"] = id;
        t["direction"] = QStringLiteral("send");
        t["state"] = QStringLiteral("pending");
        updateTransfer(t);
    }
    if (!replacesId.isEmpty())
        dismiss(replacesId);
    emit sendStarted(id, m_book.value(id));
}

void MediaShareClient::retry(const QString &transferId)
{
    const QVariantMap t = m_book.value(transferId);
    if (t.isEmpty())
        return;
    const QVariantMap request = m_book.extra(transferId);
    if (t.value("canRetry").toBool()) {
        QVariantMap placeholder;
        for (const char *key : { "peerId", "peerName", "protocol", "kind", "files", "fileCount", "totalSize" })
            placeholder[key] = t.value(key);
        call("Retry", { transferId }, [this, placeholder, request, transferId](const QDBusMessage &r) {
            sendAnswered(r.arguments().value(0).toString(), placeholder, request, transferId);
        });
    } else if (!request.isEmpty()) {
        startSend(t.value("peerId").toString(), request, transferId);
    }
}

void MediaShareClient::setUiActive(bool active)
{
    if (m_uiActive == active)
        return;
    m_uiActive = active;
    if (m_available)
        reportUiActive();
}

void MediaShareClient::reportUiActive()
{
    // No reply wanted: a daemon without the method must not produce an error message here.
    QDBusMessage msg = QDBusMessage::createMethodCall(ServiceName, ObjectPath, InterfaceName,
                                                      QStringLiteral("SetUiActive"));
    msg.setArguments({ m_uiActive });
    QDBusConnection::sessionBus().call(msg, QDBus::NoBlock);
}

void MediaShareClient::dismiss(const QString &transferId)
{
    if (m_book.dismiss(transferId) < 0)
        return;
    m_transferModel->remove(transferId);
    refreshTransferSummary();
}

void MediaShareClient::dismissFinished()
{
    for (const QString &id : m_book.finishedIds())
        dismiss(id);
}

void MediaShareClient::accept(const QString &transferId)
{
    call("Accept", { transferId });
}

void MediaShareClient::reject(const QString &transferId)
{
    m_endedByUser.insert(transferId);
    call("Reject", { transferId }, nullptr, [this, transferId]() { m_endedByUser.remove(transferId); });
}

void MediaShareClient::cancel(const QString &transferId)
{
    m_endedByUser.insert(transferId);
    call("Cancel", { transferId }, nullptr, [this, transferId]() { m_endedByUser.remove(transferId); });
}

void MediaShareClient::loadHistory()
{
    call("GetHistory", { 200 }, [this](const QDBusMessage &r) {
        const QDate today = QDate::currentDate();
        QList<QVariantMap> list;
        for (QVariantMap h : toMapList(r.arguments().value(0))) {
            // time:x is milliseconds since the epoch (as lastSeen), not seconds.
            const QDateTime time = QDateTime::fromMSecsSinceEpoch(h.value("time").toLongLong());
            const QDate date = time.date();
            h["day"] = date.toString(Qt::ISODate);
            if (date == today)
                //% "Today"
                h["dayLabel"] = qtTrId("media_share-la-today");
            else if (date == today.addDays(-1))
                //% "Yesterday"
                h["dayLabel"] = qtTrId("media_share-la-yesterday");
            else
                h["dayLabel"] = QLocale().toString(date, QLocale::ShortFormat);
            h["timeText"] = QLocale().toString(time.time(), QLocale::ShortFormat);
            h["sizeText"] = formatSize(h.value("size").toDouble());
            if (h.contains("bytesDone"))
                h["bytesDoneText"] = formatSize(h.value("bytesDone").toDouble());
            h["protocolName"] = protocolName(h.value("protocol").toString());
            list.append(h);
        }
        m_historyModel->setAll(list);
    });
}

void MediaShareClient::clearHistory()
{
    call("ClearHistory", {}, [this](const QDBusMessage &) { m_historyModel->setAll({}); });
}

void MediaShareClient::removeHistory(const QString &id)
{
    call("RemoveHistory", { id }, [this, id](const QDBusMessage &) { m_historyModel->remove(id); });
}

void MediaShareClient::setProtocolEnabled(const QString &id, bool enabled)
{
    call("SetProtocolEnabled", { id, enabled });
}

void MediaShareClient::runSelfTest(const QString &protocolId)
{
    call("RunSelfTest", { protocolId }, [this, protocolId](const QDBusMessage &r) {
        emit selfTestFinished(protocolId, toMap(r.arguments().value(0)));
    });
}

void MediaShareClient::setSetting(const QString &key, const QVariant &value)
{
    // Optimistic local update; SettingChanged from the daemon confirms it. A refused value
    // (PIN too long, folder not usable) is rolled back.
    const bool hadValue = m_settings.contains(key);
    const QVariant old = m_settings.value(key);
    m_settings.insert(key, value);
    emit settingsChanged();
    call("SetSetting", { key, QVariant::fromValue(QDBusVariant(value)) }, nullptr,
         [this, key, value, hadValue, old]() {
        if (m_settings.value(key) != value)
            return;
        if (hadValue)
            m_settings.insert(key, old);
        else
            m_settings.remove(key);
        emit settingsChanged();
    });
}

QVariantMap MediaShareClient::protocol(const QString &id) const { return m_protocols.value(id); }
QVariantMap MediaShareClient::peer(const QString &id) const { return m_peers.value(id); }
QVariantMap MediaShareClient::transfer(const QString &id) const { return m_book.value(id); }

QString MediaShareClient::runningProtocols() const
{
    QStringList names;
    for (const QVariantMap &p : m_protocols) {
        const QString state = p.value("state").toString();
        if (state == "running" || state == "degraded")
            names << p.value("name").toString();
    }
    return names.join(QStringLiteral(" · "));
}

QString MediaShareClient::channelHint() const
{
    for (const QVariantMap &p : m_protocols) {
        if (p.value("state").toString() == QLatin1String("degraded")
            && p.value("reasonCode").toString() == QLatin1String("weak-channel"))
            return p.value("reasonText").toString();
    }
    return QString();
}

bool MediaShareClient::anyProtocolRunning() const
{
    for (const QVariantMap &p : m_protocols) {
        const QString state = p.value("state").toString();
        if (state == "running" || state == "degraded")
            return true;
    }
    return false;
}

bool MediaShareClient::anyProtocolEnabled() const
{
    for (const QVariantMap &p : m_protocols) {
        if (p.value("enabled").toBool())
            return true;
    }
    return false;
}

bool MediaShareClient::discovering() const
{
    for (const QVariantMap &p : m_protocols) {
        if (p.value("discovering").toBool())
            return true;
    }
    return false;
}

// The daemon's state strings are not enumerated in the contract; compare
// case- and separator-insensitively (done, failed, cancelled, rejected, ...).
bool MediaShareClient::isFinalState(const QString &state) const
{
    const QString s = normalized(state);
    return s == "done" || s == "completed" || s == "finished" || s == "failed" || s == "error"
            || s == "cancelled" || s == "canceled" || s == "rejected" || s == "declined"
            || s == "expired" || s == "busy";
}

bool MediaShareClient::isWaitingState(const QString &state) const
{
    const QString s = normalized(state);
    return s == "pending" || s == "awaitingaccept" || s == "awaiting" || s == "waiting" || s == "connecting" || s.isEmpty();
}

bool MediaShareClient::awaitingReceiver(const QVariantMap &transfer) const
{
    // For AirDrop, 100% only means the bytes left this phone: the receiver still has to
    // unpack them (up to a minute) and the final result arrives with the session end.
    // Other protocols confirm completion differently and are left alone.
    return transfer.value("protocol").toString() == QLatin1String("airdrop")
            && transfer.value("direction").toString() != QLatin1String("receive")
            && normalized(transfer.value("state").toString()) == QLatin1String("transferring")
            && transfer.value("totalSize").toLongLong() > 0
            && transfer.value("totalDone").toLongLong() >= transfer.value("totalSize").toLongLong();
}

QString MediaShareClient::formatSize(double bytes) const
{
    const QLocale l;
    if (bytes < 1024)
        //% "%1 B"
        return qtTrId("media_share-la-size_b").arg(qint64(qMax(0.0, bytes)));
    if (bytes < 1024 * 1024)
        //% "%1 kB"
        return qtTrId("media_share-la-size_kb").arg(l.toString(bytes / 1024, 'f', 1));
    if (bytes < 1024.0 * 1024 * 1024)
        //% "%1 MB"
        return qtTrId("media_share-la-size_mb").arg(l.toString(bytes / (1024 * 1024), 'f', 1));
    //% "%1 GB"
    return qtTrId("media_share-la-size_gb").arg(l.toString(bytes / (1024.0 * 1024 * 1024), 'f', 2));
}

QString MediaShareClient::urlToPath(const QString &url) const
{
    const QUrl u(url);
    return u.isLocalFile() ? u.toLocalFile() : url;
}

void MediaShareClient::openFile(const QString &path)
{
    const QUrl url = path.startsWith(QLatin1String("file:")) ? QUrl(path) : QUrl::fromLocalFile(path);
    if (!QFileInfo::exists(url.toLocalFile())) {
        emit failed(QStringLiteral("OpenFile"), QStringLiteral("org.mediashare.Error.NotFound"), path);
        return;
    }
    const QString service = QStringLiteral("org.sailfishos.fileservice");
    QDBusMessage msg = QDBusMessage::createMethodCall(service, QStringLiteral("/"), service,
                                                      QStringLiteral("openUrl"));
    msg.setArguments({ url.toString() });
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, url]() {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        if (reply.type() == QDBusMessage::ErrorMessage && !QDesktopServices::openUrl(url))
            emit failed(QStringLiteral("OpenFile"), reply.errorName(), reply.errorMessage());
    });
}
