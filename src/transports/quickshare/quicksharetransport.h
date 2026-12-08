#pragma once

#include "bluezrfcomm.h"
#include "btconnectable.h"
#include "blez.h"
#include "connection.h"
#include "connmanjoiner.h"
#include "lanmedium.h"
#include "medium.h"
#include "transport.h"
#include "wifigroupprovider.h"

#include <QHash>
#include <QElapsedTimer>
#include <QSet>
#include <QList>
#include <QTimer>

namespace MediaShare {

// Google Quick Share on Android, compatible subset. Everyone visibility only (Contacts and
// Your devices need Google servers). Mediums: Wi-Fi LAN and Bluetooth classic (RFCOMM); bandwidth
// Wi-Fi upgrades plug in through QuickShare::NetworkJoiner and UpgradeProvider. Works with no shared network when Bluetooth is usable.
class QuickShareTransport : public Transport
{
    Q_OBJECT
public:
    static const quint16 DefaultPort = 53318;

    explicit QuickShareTransport(const QString &deviceName, QObject *parent = nullptr);
    ~QuickShareTransport() override;

    QString id() const override { return QStringLiteral("quickshare"); }
    Capabilities capabilities() const override;
    Availability probe() override;
    void start() override;
    void stop() override;
    QList<PortRule> ports() const override;
    TransferSession *send(const Peer &peer, const QList<FileItem> &files) override;
    bool hasActiveSessions() const override { return !m_conns.isEmpty(); }

    void setSaveDir(const QString &dir) { m_saveDir = dir; }
    void setPort(quint16 port) { m_port = port; }
    void setDeviceName(const QString &name);
    // Live receive toggle: when off, discovery and sending keep working while incoming
    // connections, LAN/Bluetooth advertising and the connectable lease are stopped.
    void setReceiveEnabled(bool enabled);
    // Keep BLE scanning running while a UI client is actively looking for peers.
    void setActiveScanning(bool active);
    // Call after a connectivity or Bluetooth change.
    void networkChanged();
    // Advertise BLE (and scan) for a while so Android phones show this device and start their
    // own mDNS service. No-op when BlueZ cannot do it.
    void wakePeers(int ms = 15000);

    // Per-feature capability report (what works, what is missing and why).
    struct Feature {
        QString id;          // lan-receive, lan-send, ble-advertise, ble-scan, bluetooth,
                             // upgrade-hotspot, upgrade-wifi-direct,
                             // upgrade-wifi-direct-receive, text-links,
                             // visibility-contacts, visibility-your-devices
        QString title;
        bool available = false;
        QString reason;      // empty when available
    };
    QList<Feature> features();

    // For tests and for later mediums.
    void setBleBackends(QuickShare::BleAdvertiser *advertiser, QuickShare::BleScanner *scanner,
                        QuickShare::BleAdvertiser *nearbyAdvertiser = nullptr);
    void setLanQueryIntervalMs(int ms) { m_lanQueryIntervalMs = qMax(0, ms); }
    int bleLanQueryCount() const { return m_bleLanQueries; }
    QString endpointId() const { return m_endpointId; }

signals:
    // Both devices show this code; the user compares them before accepting.
    void pairingCodeReady(MediaShare::TransferSession *session, const QString &code);
    void fileReceived(MediaShare::TransferSession *session, int index, const QString &path);
    void textReceived(MediaShare::TransferSession *session, int kind, const QString &title, const QString &text);

private:
    void attach(QuickShare::Connection *conn);
    void onIncomingLink(QIODevice *device, const QString &remote);
    void onEndpointFound(const QuickShare::Endpoint &e);
    void onEndpointLost(const QString &id);
    void refreshBle(bool force);
    void connectScanner();
    void onBleAdvert(const QString &address, const QByteArray &data);
    void expireBluetoothPeers();
    void transferStarted(QuickShare::Connection *conn);
    void transferEnded(QuickShare::Connection *conn);
    bool startLanDiscovery(QString *error);
    void syncReceiveState();
    QuickShare::Advertisement advertisement() const;
    QuickShare::ConnectionConfig connectionConfig(const QString &remote) const;

    QString m_deviceName;
    QString m_saveDir;
    QString m_endpointId;
    quint16 m_port = DefaultPort;
    bool m_running = false;
    bool m_receiveEnabled = true;
    bool m_activeScanning = false;
    bool m_lanAdvActive = false;
    bool m_lanDiscActive = false;
    bool m_btActive = false;
    bool m_bleNearbyActive = false;

    QuickShare::LanMedium m_lan;
    QuickShare::BluezRfcommMedium m_bluetooth;
    QuickShare::BtConnectable m_connectable;
    QuickShare::BleAdvertiser *m_bleAdv = nullptr;
    QuickShare::BleScanner *m_bleScan = nullptr;
    QuickShare::BleAdvertiser *m_bleNearby = nullptr;   // Nearby receiver advertisement (UUID 0xFEF3)
    QHash<QString, qint64> m_btSeen;                    // endpoint id -> last seen (ms), Bluetooth peers
    QTimer m_btExpire;
    QuickShare::ConnmanJoiner m_joiner;       // Wi-Fi upgrade when sending over Bluetooth
    QuickShare::WifiGroupProvider m_group;    // Wi-Fi Direct group when receiving over Bluetooth
    qint64 m_bleCheckedMs = 0;
    bool m_bleInjected = false;
    QTimer m_wakeTimer;
    QElapsedTimer m_lanRefreshTimer;
    int m_lanQueryIntervalMs = 5000;
    int m_bleLanQueries = 0;

    QHash<QString, QuickShare::Endpoint> m_endpoints;   // peer id -> endpoint
    QList<QuickShare::Connection *> m_conns;
    QSet<QuickShare::Connection *> m_active;            // connections with a transfer under way
    bool m_blePaused = false;                           // BLE stopped while a transfer runs
    bool m_bleWakePending = false;                      // wakePeers() was wanted while paused
};

} // namespace MediaShare
