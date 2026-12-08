#include "quicksharetransport.h"

#include "bleadvert.h"
#include "ukey2.h"

#include <QDateTime>
#include <QDir>
#include <QStandardPaths>

#include <cstdio>

namespace MediaShare {

using namespace QuickShare;

static const int MaxConnections = 4;
static const qint64 BleRecheckMs = 30000;

static QString makeEndpointId()
{
    static const char alphabet[] = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
    const QByteArray r = randomBytes(4);
    if (r.size() != 4)
        return QString();
    QString id;
    for (int i = 0; i < 4; ++i)
        id.append(QLatin1Char(alphabet[quint8(r.at(i)) % 62]));
    return id;
}

QuickShareTransport::QuickShareTransport(const QString &deviceName, QObject *parent)
    : Transport(parent), m_deviceName(deviceName), m_endpointId(makeEndpointId()),
      m_lan(this), m_bluetooth(this), m_joiner(this), m_group(this)
{
    m_saveDir = QDir::homePath() + QStringLiteral("/Downloads");
    m_lan.setEndpointFilterSelf(m_endpointId);
    connect(&m_lan, &Medium::incomingLink, this, &QuickShareTransport::onIncomingLink);
    connect(&m_lan, &Medium::endpointFound, this, &QuickShareTransport::onEndpointFound);
    connect(&m_lan, &Medium::endpointLost, this, &QuickShareTransport::onEndpointLost);
    connect(&m_bluetooth, &Medium::incomingLink, this, &QuickShareTransport::onIncomingLink);
    connect(&m_bluetooth, &Medium::endpointFound, this, &QuickShareTransport::onEndpointFound);
    connect(&m_bluetooth, &Medium::endpointLost, this, &QuickShareTransport::onEndpointLost);
    m_btExpire.setInterval(10000);
    connect(&m_btExpire, &QTimer::timeout, this, &QuickShareTransport::expireBluetoothPeers);
    m_wakeTimer.setSingleShot(true);
    connect(&m_wakeTimer, &QTimer::timeout, this, [this] {
        if (m_bleAdv) m_bleAdv->stop();
        if (!m_activeScanning && m_bleScan) m_bleScan->stop();
    });
}

QuickShareTransport::~QuickShareTransport() {}

Capabilities QuickShareTransport::capabilities() const
{
    Capabilities c;
    c.send = true;
    c.receive = true;
    c.pin = false;
    c.text = true;
    return c;
}

void QuickShareTransport::setBleBackends(BleAdvertiser *advertiser, BleScanner *scanner,
                                         BleAdvertiser *nearbyAdvertiser)
{
    if (m_bleAdv) m_bleAdv->deleteLater();
    if (m_bleScan) m_bleScan->deleteLater();
    if (m_bleNearby) m_bleNearby->deleteLater();
    m_bleAdv = advertiser;
    m_bleScan = scanner;
    m_bleNearby = nearbyAdvertiser;
    if (m_bleAdv) m_bleAdv->setParent(this);
    if (m_bleScan) m_bleScan->setParent(this);
    if (m_bleNearby) m_bleNearby->setParent(this);
    m_bleInjected = true;
    connectScanner();
}

void QuickShareTransport::connectScanner()
{
    if (!m_bleScan)
        return;
    connect(m_bleScan, &BleScanner::nearbyDeviceSeen, this, [this] {
        if (m_running && m_lanDiscActive
            && (!m_lanRefreshTimer.isValid() || m_lanRefreshTimer.elapsed() >= m_lanQueryIntervalMs)) {
            m_lanRefreshTimer.start();
            ++m_bleLanQueries;
            m_lan.queryOnce();
        }
    });
    connect(m_bleScan, &BleScanner::nearbyAdvertSeen, this, &QuickShareTransport::onBleAdvert);
}

void QuickShareTransport::onBleAdvert(const QString &address, const QByteArray &data)
{
    BleAdvert a;
    if (!m_running || !parseBleAdvertisement(data, &a) || a.endpointId == m_endpointId
        || a.name.isEmpty() || a.btAddress.isEmpty())
        return;                                  // hidden devices need Google certificates
    Q_UNUSED(address);                           // random and rotating, the classic address is in the record
    m_btSeen.insert(a.endpointId, QDateTime::currentMSecsSinceEpoch());
    const QString peerId = QStringLiteral("quickshare:") + a.endpointId;
    const auto known = m_endpoints.constFind(peerId);
    if (known != m_endpoints.constEnd() && known->medium != m_bluetooth.id())
        return;                                  // already reachable over Wi-Fi, which is faster
    Endpoint e;
    e.id = a.endpointId;
    e.name = a.name;
    e.deviceType = a.deviceType;
    e.medium = m_bluetooth.id();
    e.btAddress = a.btAddress;
    onEndpointFound(e);
}

void QuickShareTransport::expireBluetoothPeers()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const QStringList ids = m_btSeen.keys();
    for (const QString &id : ids) {
        if (now - m_btSeen.value(id) < 60000)
            continue;
        m_btSeen.remove(id);
        const auto it = m_endpoints.constFind(QStringLiteral("quickshare:") + id);
        if (it != m_endpoints.constEnd() && it->medium == m_bluetooth.id())
            onEndpointLost(id);
    }
}

void QuickShareTransport::refreshBle(bool force)
{
    if (m_bleInjected)
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!force && m_bleAdv && now - m_bleCheckedMs < BleRecheckMs)
        return;
    if (m_wakeTimer.isActive() || m_activeScanning || m_bleNearbyActive)
        return;                                  // do not swap backends while advertising or scanning
    if (m_bleAdv) { m_bleAdv->stop(); m_bleAdv->deleteLater(); }
    if (m_bleNearby) { m_bleNearby->stop(); m_bleNearby->deleteLater(); }
    if (m_bleScan) { m_bleScan->stop(); m_bleScan->deleteLater(); }
    m_bleAdv = createBleAdvertiser(this);
    m_bleNearby = createBleAdvertiser(this);
    m_bleScan = createBleScanner(this);
    connectScanner();
    m_bleCheckedMs = now;
}

QList<QuickShareTransport::Feature> QuickShareTransport::features()
{
    refreshBle(false);
    QList<Feature> out;
    auto add = [&out](const QString &id, const QString &title, const QString &reason) {
        Feature f;
        f.id = id; f.title = title; f.reason = reason; f.available = reason.isEmpty();
        out << f;
    };
    const QString lan = m_lan.unavailableReason();
    add(QStringLiteral("lan-receive"), QStringLiteral("Receive over Wi-Fi"), lan);
    add(QStringLiteral("lan-send"), QStringLiteral("Send over Wi-Fi"), lan);
    add(QStringLiteral("ble-advertise"), QStringLiteral("Bluetooth advertising"),
        m_bleAdv ? m_bleAdv->unavailableReason() : QStringLiteral("not checked"));
    add(QStringLiteral("ble-scan"), QStringLiteral("Bluetooth scanning"),
        m_bleScan ? m_bleScan->unavailableReason() : QStringLiteral("not checked"));
    add(QStringLiteral("bluetooth"), QStringLiteral("Bluetooth transfer"), m_bluetooth.unavailableReason());
    add(QStringLiteral("bluetooth-receive"), QStringLiteral("Receive over Bluetooth"),
        m_bluetooth.unavailableReason().isEmpty() ? m_connectable.unavailableReason() : m_bluetooth.unavailableReason());
    add(QStringLiteral("bluetooth-discovery"), QStringLiteral("Find phones over Bluetooth"),
        m_bluetooth.canDiscover() ? QString() : QStringLiteral("not implemented yet"));
    add(QStringLiteral("upgrade-hotspot"), QStringLiteral("Wi-Fi hotspot upgrade"), m_joiner.unavailableReason());
    add(QStringLiteral("upgrade-wifi-direct"), QStringLiteral("Wi-Fi Direct upgrade"), m_joiner.unavailableReason());
    add(QStringLiteral("upgrade-wifi-direct-receive"), QStringLiteral("Receive over Wi-Fi Direct"),
        m_group.unavailableReason());
    add(QStringLiteral("text-links"), QStringLiteral("Text and links"), QString());
    add(QStringLiteral("visibility-contacts"), QStringLiteral("Contacts visibility"),
        QStringLiteral("needs a Google account and Google servers"));
    add(QStringLiteral("visibility-your-devices"), QStringLiteral("Your devices visibility"),
        QStringLiteral("needs a Google account and Google servers"));
    return out;
}

Availability QuickShareTransport::probe()
{
    if (m_endpointId.isEmpty())
        return Availability::unavailable(QStringLiteral("random-failed"),
            QStringLiteral("secure random bytes are unavailable"));
    const QString lan = m_lan.unavailableReason();
    const QString bt = m_bluetooth.unavailableReason();
    const bool addonMissing = !m_connectable.unavailableReason().isEmpty()
                              || !m_joiner.unavailableReason().isEmpty()
                              || !m_group.unavailableReason().isEmpty();
    if (!lan.isEmpty() && !bt.isEmpty())
        return Availability::unavailable(QStringLiteral("no-network"),
            QStringLiteral("%1; Bluetooth: %2").arg(lan, bt));
    if (!lan.isEmpty()) {
        if (addonMissing) {
            return Availability::degraded(QStringLiteral("missing-addon"),
                QStringLiteral("%1; Bluetooth only (Wi-Fi Direct needs the Bluetooth add-on)").arg(lan));
        }
        const QString ble = m_bleAdv ? m_bleAdv->unavailableReason() : QStringLiteral("not checked");
        const QString scan = m_bleScan ? m_bleScan->unavailableReason() : QStringLiteral("not checked");
        if (ble.isEmpty() && scan.isEmpty())
            return Availability::available();
        return Availability::degraded(QStringLiteral("bluetooth-off"),
            QStringLiteral("%1; Bluetooth discovery: %2%3").arg(lan, ble,
                scan.isEmpty() ? QString() : QStringLiteral("; scanning: %1").arg(scan)));
    }
    if (!bt.isEmpty()) {
        return Availability::degraded(QStringLiteral("bluetooth-off"),
            QStringLiteral("Bluetooth is off (%1); using Wi-Fi network only").arg(bt));
    }
    if (addonMissing) {
        return Availability::degraded(QStringLiteral("missing-addon"),
            QStringLiteral("Bluetooth add-on not installed; offline Quick Share and Wi-Fi Direct are unavailable, using Wi-Fi network only"));
    }
    const QList<Feature> f = features();
    QStringList missing;
    bool bleAdvMissing = false;
    for (const Feature &x : f) {
        if (x.available || x.id.startsWith(QLatin1String("visibility-")) || x.id.startsWith(QLatin1String("upgrade-"))
            || x.id == QLatin1String("bluetooth-discovery"))
            continue;
        if (x.id == QLatin1String("ble-advertise"))
            bleAdvMissing = true;
        missing << QStringLiteral("%1 (%2)").arg(x.title, x.reason);
    }
    if (bleAdvMissing) {
        return Availability::degraded(QStringLiteral("ble-advertise"),
            QStringLiteral("Bluetooth advertising not supported, open Quick Share on the other phone first. Missing: ")
            + missing.join(QStringLiteral("; ")));
    }
    return Availability::available();
}

QList<PortRule> QuickShareTransport::ports() const
{
    return { { QStringLiteral("tcp"), m_port }, { QStringLiteral("udp"), 5353 } };
}

ConnectionConfig QuickShareTransport::connectionConfig(const QString &remote) const
{
    ConnectionConfig c;
    c.endpointId = m_endpointId;
    c.deviceName = m_deviceName;
    c.deviceType = DevicePhone;
    c.saveDir = m_saveDir;
    c.remoteAddress = remote;
    // MEDIASHARE_QS_MEDIUMS="3,5,8" announces those upgrade mediums when sending.
    const QStringList mediums = QString::fromLocal8Bit(qgetenv("MEDIASHARE_QS_MEDIUMS"))
                                    .split(QLatin1Char(','), QString::SkipEmptyParts);
    for (const QString &m : mediums)
        c.requestMediums << m.toInt();
    c.sessionParent = const_cast<QuickShareTransport *>(this);
    if (qEnvironmentVariableIsSet("MEDIASHARE_QS_KEEP_ENCRYPTION"))
        c.allowPlainUpgrade = false;   // testing: A/B control, keeps SecureMessage on the new link
    return c;
}

Advertisement QuickShareTransport::advertisement() const
{
    Advertisement ad;
    ad.endpointId = m_endpointId;
    ad.deviceName = m_deviceName;
    ad.deviceType = DevicePhone;
    ad.port = m_port;
    return ad;
}

bool QuickShareTransport::startLanDiscovery(QString *error)
{
    if (m_lanDiscActive)
        return true;
    if (qEnvironmentVariableIsSet("MEDIASHARE_QS_NO_LAN")) {   // testing: force the Bluetooth path
        if (error) *error = QStringLiteral("Wi-Fi disabled by MEDIASHARE_QS_NO_LAN");
        return false;
    }
    if (!m_lan.startDiscovery(error))
        return false;
    m_lanDiscActive = true;
    return true;
}

void QuickShareTransport::setDeviceName(const QString &name)
{
    if (m_deviceName == name)
        return;
    m_deviceName = name;
    if (!m_running || !m_receiveEnabled)
        return;
    if (m_lanAdvActive) {
        m_lan.stopAdvertising();
        m_lanAdvActive = false;
    }
    if (m_bleNearby && m_bleNearbyActive) {
        m_bleNearby->stop();
        m_bleNearbyActive = false;
    }
    syncReceiveState();
}

void QuickShareTransport::setReceiveEnabled(bool enabled)
{
    if (m_receiveEnabled == enabled)
        return;
    m_receiveEnabled = enabled;
    syncReceiveState();
}

void QuickShareTransport::setActiveScanning(bool active)
{
    if (m_activeScanning == active)
        return;
    m_activeScanning = active;
    if (!m_running)
        return;
    if (m_activeScanning) {
        if (!m_blePaused) {
            refreshBle(false);
            QString err;
            if (m_bleScan && m_bleScan->unavailableReason().isEmpty())
                m_bleScan->start(&err);
        }
    } else if (!m_wakeTimer.isActive() && m_bleScan) {
        m_bleScan->stop();
    }
}

void QuickShareTransport::syncReceiveState()
{
    if (!m_running)
        return;
    if (m_receiveEnabled) {
        if (!m_lanAdvActive && !qEnvironmentVariableIsSet("MEDIASHARE_QS_NO_LAN")
            && m_lan.unavailableReason().isEmpty()) {
            QString err;
            m_lan.setPort(m_port);
            if (m_lan.startAdvertising(advertisement(), &err))
                m_lanAdvActive = true;
            else if (!err.isEmpty())
                printf("quickshare: Wi-Fi advertise: %s\n", qPrintable(err));
        }
        if (!m_btActive) {
            QString btErr;
            m_btActive = m_bluetooth.startAdvertising(advertisement(), &btErr);
            if (!m_btActive && !btErr.isEmpty()) {
                printf("quickshare: Bluetooth link unavailable: %s\n", qPrintable(btErr));
                fflush(stdout);
            }
        }
        if (m_btActive) {
            m_connectable.acquire();     // lets an Android phone page us; needs the optional add-on
            if (!m_blePaused && !m_bleNearbyActive) {
                refreshBle(false);
                if (m_bleNearby && m_bleNearby->unavailableReason().isEmpty()) {
                    const QString mac = bluetoothAdapterAddress();
                    if (!mac.isEmpty()) {
                        QString nerr;
                        m_bleNearbyActive = m_bleNearby->startUuid(nearbyBleUuid(),
                                buildBleAdvertisement(m_endpointId, m_deviceName, DevicePhone, mac),
                                true, &nerr);
                        if (!nerr.isEmpty()) {
                            printf("quickshare: BLE receiver advertisement: %s\n", qPrintable(nerr));
                            fflush(stdout);
                        }
                    }
                }
            }
        }
    } else {
        if (m_bleNearby && m_bleNearbyActive) {
            m_bleNearby->stop();
            m_bleNearbyActive = false;
        }
        if (m_btActive) {
            m_connectable.release();
            m_bluetooth.stopAdvertising();
            m_btActive = false;
        }
        if (m_lanAdvActive) {
            m_lan.stopAdvertising();
            m_lanAdvActive = false;
        }
    }
}

void QuickShareTransport::start()
{
    if (m_running) {
        emit started();
        return;
    }
    QString lanErr;
    const bool lan = startLanDiscovery(&lanErr);
    const QString btErr = m_bluetooth.unavailableReason();
    if (!lan && !btErr.isEmpty()) {
        emit startFailed(QStringLiteral("Wi-Fi: %1; Bluetooth: %2").arg(lanErr, btErr));
        return;
    }
    m_running = true;
    if (lan)
        m_lanRefreshTimer.start();
    syncReceiveState();
    m_btExpire.start();
    emit started();
    if (m_activeScanning && !m_blePaused) {
        refreshBle(false);
        QString err;
        if (m_bleScan && m_bleScan->unavailableReason().isEmpty())
            m_bleScan->start(&err);
    }
    wakePeers();
}

void QuickShareTransport::stop()
{
    m_running = false;
    m_lanRefreshTimer.invalidate();
    m_wakeTimer.stop();
    m_btExpire.stop();
    m_btSeen.clear();
    m_blePaused = false;
    m_bleWakePending = false;
    m_bleNearbyActive = false;
    if (m_bleNearby) m_bleNearby->stop();
    if (m_bleAdv) m_bleAdv->stop();
    if (m_bleScan) m_bleScan->stop();
    const QList<Connection *> conns = m_conns;
    for (Connection *c : conns) {
        if (c->session())
            c->session()->cancel();
        c->abort(QStringLiteral("Quick Share stopped"));
    }
    if (m_lanDiscActive) {
        m_lan.stopDiscovery();
        m_lanDiscActive = false;
    }
    if (m_lanAdvActive) {
        m_lan.stopAdvertising();
        m_lanAdvActive = false;
    }
    if (m_btActive) {
        m_connectable.release();
        m_bluetooth.stopAdvertising();
        m_btActive = false;
    }
    const QStringList ids = m_endpoints.keys();
    m_endpoints.clear();
    for (const QString &id : ids)
        emit peerLost(id);
    emit stopped();
}

void QuickShareTransport::networkChanged()
{
    refreshBle(true);
    if (!m_running)
        return;
    if (!m_lanDiscActive && m_lan.unavailableReason().isEmpty()) {
        QString err;
        if (!startLanDiscovery(&err))
            printf("quickshare: Wi-Fi link unavailable: %s\n", qPrintable(err));
        else
            m_lanRefreshTimer.start();
    } else if (m_lanDiscActive) {
        m_lan.refresh();
        m_lanRefreshTimer.start();
    }
    syncReceiveState();
    if (m_activeScanning && !m_blePaused && m_bleScan && m_bleScan->unavailableReason().isEmpty()) {
        QString err;
        m_bleScan->start(&err);
    }
}

// Diagnostic only: MEDIASHARE_QS_PAUSE_BLE=1 pauses this app's LE scanning and advertising while a
// transfer runs, to measure Wi-Fi/Bluetooth coexistence. Off by default: discovery and other
// transfers must keep working in parallel.
void QuickShareTransport::transferStarted(Connection *conn)
{
    if (!m_running || m_active.contains(conn) || !qEnvironmentVariableIsSet("MEDIASHARE_QS_PAUSE_BLE"))
        return;
    m_active.insert(conn);
    if (m_blePaused)
        return;
    m_blePaused = true;
    m_bleWakePending = m_wakeTimer.isActive();
    m_wakeTimer.stop();
    m_btExpire.stop();
    m_bleNearbyActive = false;
    if (m_bleAdv) m_bleAdv->stop();
    if (m_bleNearby) m_bleNearby->stop();
    if (m_bleScan) m_bleScan->stop();
    printf("quickshare: BLE paused for the transfer\n");
    fflush(stdout);
}

void QuickShareTransport::transferEnded(Connection *conn)
{
    if (!m_active.remove(conn) || !m_active.isEmpty() || !m_blePaused)
        return;
    m_blePaused = false;
    printf("quickshare: BLE resumed\n");
    fflush(stdout);
    if (!m_running)
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (auto it = m_btSeen.begin(); it != m_btSeen.end(); ++it)
        it.value() = now;       // scanning was off: do not expire peers for the silence
    m_btExpire.start();
    syncReceiveState();
    if (m_activeScanning && m_bleScan && m_bleScan->unavailableReason().isEmpty()) {
        QString err;
        m_bleScan->start(&err);
    }
    if (m_bleWakePending)
        wakePeers();
    m_bleWakePending = false;
}

void QuickShareTransport::wakePeers(int ms)
{
    if (!m_running)
        return;
    if (m_blePaused) {
        m_bleWakePending = true;
        return;
    }
    if (m_wakeTimer.isActive()) {
        m_wakeTimer.start(ms);
        return;
    }
    refreshBle(false);
    QString err;
    bool any = false;
    if (m_bleAdv && m_bleAdv->unavailableReason().isEmpty()) {
        any = m_bleAdv->start(quickShareWakeServiceData(), &err) || any;
        if (!err.isEmpty()) { printf("quickshare: BLE advertise: %s\n", qPrintable(err)); fflush(stdout); }
    }
    if (!m_activeScanning && m_bleScan && m_bleScan->unavailableReason().isEmpty())
        any = m_bleScan->start(&err) || any;
    if (any)
        m_wakeTimer.start(ms);
}

void QuickShareTransport::onIncomingLink(QIODevice *device, const QString &remote)
{
    if (!m_running || !m_receiveEnabled || m_conns.size() >= MaxConnections) {
        delete device;
        return;
    }
    ConnectionConfig cfg = connectionConfig(remote);
    if (sender() == &m_bluetooth) {
        cfg.medium = m_bluetooth.id();
        cfg.upgradeProvider = &m_group;     // receiving over Bluetooth: host a Wi-Fi Direct group
    }
    attach(new Connection(Connection::Receiver, device, cfg, this));
}

void QuickShareTransport::attach(Connection *conn)
{
    m_conns << conn;
    connect(conn, &Connection::incomingSession, this, &Transport::incomingRequest);
    connect(conn, &Connection::pairingCode, this, &QuickShareTransport::pairingCodeReady);
    connect(conn, &Connection::fileReceived, this, &QuickShareTransport::fileReceived);
    connect(conn, &Connection::textReceived, this, &QuickShareTransport::textReceived);
    connect(conn, &Connection::accepted, this, [this, conn] { transferStarted(conn); });
    connect(conn, &Connection::closed, this, [this, conn] {
        m_conns.removeAll(conn);
        transferEnded(conn);
        if (m_conns.isEmpty())
            emit sessionsIdle();
        conn->deleteLater();
    });
}

TransferSession *QuickShareTransport::send(const Peer &peer, const QList<FileItem> &files)
{
    auto *session = new TransferSession(TransferSession::Send, peer, files, this);
    Endpoint e = m_endpoints.value(peer.id);
    if (e.id.isEmpty()) {
        e.id = peer.id;
        e.medium = m_lan.id();
        e.addresses = peer.addresses;
        e.port = peer.port;
    }
    if (!m_running || m_conns.size() >= MaxConnections) {
        session->setState(TransferSession::Failed, QStringLiteral("Quick Share is not running or busy"));
        return session;
    }
    const bool viaBluetooth = e.medium == m_bluetooth.id();
    QIODevice *link = viaBluetooth ? m_bluetooth.openLink(e, this) : m_lan.openLink(e, this);
    if (!link) {
        session->setState(TransferSession::Failed, QStringLiteral("no address for this device"));
        return session;
    }
    ConnectionConfig cfg = connectionConfig(viaBluetooth ? e.btAddress : e.addresses.value(0));
    cfg.medium = e.medium.isEmpty() ? m_lan.id() : e.medium;
    if (viaBluetooth && !m_joiner.busy()
        && (!m_lan.unavailableReason().isEmpty() || m_joiner.canCoexistWithLan())) {
        // Only run JoinWifi while wlan0 is up when mediashare-btd supports isolated p2p0 joins,
        // so existing Wi-Fi/LAN connections and default routes are never disrupted.
        cfg.joiner = &m_joiner;
        if (cfg.requestMediums.isEmpty())
            cfg.requestMediums << MediumWifiDirect << MediumWifiHotspot;
    }
    auto *conn = new Connection(Connection::Sender, link, cfg, this);
    attach(conn);
    conn->startSend(session);
    return session;
}

void QuickShareTransport::onEndpointFound(const Endpoint &e)
{
    Peer p;
    p.id = QStringLiteral("quickshare:") + e.id;
    p.transportId = id();
    p.name = e.name;
    p.deviceType = e.deviceType == DeviceLaptop ? QStringLiteral("desktop") : QStringLiteral("mobile");
    p.addresses = e.addresses;
    p.port = e.port;
    p.secure = true;
    p.lastSeen = QDateTime::currentDateTime();
    m_endpoints.insert(p.id, e);
    emit peerFound(p);
}

void QuickShareTransport::onEndpointLost(const QString &endpointId)
{
    const QString peerId = QStringLiteral("quickshare:") + endpointId;
    if (m_endpoints.remove(peerId) > 0)
        emit peerLost(peerId);
}

} // namespace MediaShare
