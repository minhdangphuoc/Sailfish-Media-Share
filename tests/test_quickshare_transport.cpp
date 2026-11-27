#include "bleadvert.h"
#include "faketransport.h"
#include "history.h"
#include "notificationpolicy.h"
#include "quicksharetransport.h"
#include "service.h"
#include "settings.h"
#include "transportmanager.h"

#include <QCoreApplication>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using namespace MediaShare;
using namespace MediaShare::QuickShare;

namespace {

class FakeBleAdvertiser : public BleAdvertiser
{
public:
    explicit FakeBleAdvertiser(QObject *parent = nullptr) : BleAdvertiser(parent) {}
    QString unavailableReason() const override { return QString(); }
    bool startUuid(const QString &, const QByteArray &, bool, QString *) override { ++starts; active = true; return true; }
    void stop() override { if (active) { ++stops; active = false; } }
    int starts = 0;
    int stops = 0;
    bool active = false;
};

class FakeBleScanner : public BleScanner
{
public:
    explicit FakeBleScanner(QObject *parent = nullptr) : BleScanner(parent) {}
    QString unavailableReason() const override { return QString(); }
    bool start(QString *) override { stop(); ++starts; active = true; return true; }
    void stop() override { if (active) { ++stops; active = false; } }
    void emitAdvert(const QString &addr, const QByteArray &data) { emit nearbyAdvertSeen(addr, data); }
    int starts = 0;
    int stops = 0;
    bool active = false;
};

class NullSink : public NotificationSink
{
public:
    void publish(const NotificationSpec &) override {}
    void close(const QString &) override {}
    void forget(const QString &) override {}
    void purgeStale() override {}
};

} // namespace

class TestQuickShareTransport : public QObject
{
    Q_OBJECT

private slots:
    void bleDiscoveryAndActiveScanning()
    {
        QuickShareTransport qs(QStringLiteral("Jolla"));
        auto *adv = new FakeBleAdvertiser;
        auto *scan = new FakeBleScanner;
        qs.setBleBackends(adv, scan);

        QSignalSpy found(&qs, &Transport::peerFound);
        qs.start();
        QVERIFY(scan->active);

        // Active scanning keeps scanner alive even after wake timer fires.
        qs.setActiveScanning(true);
        qs.wakePeers(30);
        QTest::qWait(80);
        QVERIFY(scan->active);

        // Turning active scanning off stops the scanner once wake timer is done.
        qs.setActiveScanning(false);
        QTRY_VERIFY_WITH_TIMEOUT(!scan->active, 1000);

        // Simulated Android BLE receiver advertisement (0xFEF3).
        qs.setActiveScanning(true);
        Peer got;
        QObject::connect(&qs, &Transport::peerFound, &qs, [&](const Peer &p) { got = p; });
        const QByteArray ad = buildBleAdvertisement(QStringLiteral("AND1"), QStringLiteral("Pixel"),
                                                    DevicePhone, QStringLiteral("11:22:33:44:55:66"));
        scan->emitAdvert(QStringLiteral("AA:BB:CC:DD:EE:FF"), ad);
        QCOMPARE(found.count(), 1);
        QCOMPARE(got.id, QStringLiteral("quickshare:AND1"));
        QCOMPARE(got.name, QStringLiteral("Pixel"));
        QVERIFY(got.addresses.isEmpty());

        qs.stop();
        QVERIFY(!scan->active);
    }

    void activeScanningBeforeStart()
    {
        QuickShareTransport qs(QStringLiteral("Jolla"));
        auto *adv = new FakeBleAdvertiser;
        auto *scan = new FakeBleScanner;
        auto *nearby = new FakeBleAdvertiser;
        qs.setBleBackends(adv, scan, nearby);

        // Calling setActiveScanning(true) before start() must still start BLE scanning on start()
        // and keep it running after wakePeers() expires.
        qs.setActiveScanning(true);
        QVERIFY(!scan->active);
        qs.start();
        QVERIFY(scan->active);

        qs.wakePeers(30);
        QTest::qWait(80);
        QVERIFY(scan->active);

        qs.stop();
        QVERIFY(!scan->active);
    }

    void serviceRunsQuickShareSendOnlyWhenReceiveOff()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Settings settings(dir.path());
        settings.set(QStringLiteral("receiveMode"), QStringLiteral("off"));
        History history(dir.path());
        NullSink sink;
        TransportManager mgr;
        auto *qs = new QuickShareTransport(QStringLiteral("Jolla"));
        auto *adv = new FakeBleAdvertiser;
        auto *scan = new FakeBleScanner;
        qs->setBleBackends(adv, scan);
        mgr.addTransport(qs);

        Service svc(&settings, &history, &sink, &mgr);
        svc.setIdleTimeoutMs(0);
        svc.init();

        // No client and receive off -> disabled.
        QCOMPARE(mgr.state(QStringLiteral("quickshare")), TransportManager::Disabled);

        // UI client connects while receiveMode is "off" -> Quick Share starts in send-only mode.
        svc.clientSeen(QStringLiteral(":1.42"));
        QTRY_VERIFY(mgr.state(QStringLiteral("quickshare")) == TransportManager::Running
                    || mgr.state(QStringLiteral("quickshare")) == TransportManager::Degraded);
        QVERIFY(scan->active);

        // UI foreground toggles active scanning.
        svc.setUiActive(QStringLiteral(":1.42"), true);
        QVERIFY(scan->active);
        svc.setUiActive(QStringLiteral(":1.42"), false);

        // Turning receiveMode to "app" does not stop/restart Quick Share.
        QSignalSpy stopped(qs, &Transport::stopped);
        settings.set(QStringLiteral("receiveMode"), QStringLiteral("app"));
        QCOMPARE(stopped.count(), 0);

        svc.clientGone(QStringLiteral(":1.42"));
    }

    void airDropYieldsRadioDuringQuickShareTransfer()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Settings settings(dir.path());
        settings.setProtocolEnabled(QStringLiteral("airdrop"), true);
        settings.set(QStringLiteral("receiveMode"), QStringLiteral("always"));
        History history(dir.path());
        NullSink sink;
        TransportManager mgr;
        auto *qs = new FakeTransport(QStringLiteral("quickshare"));
        auto *ad = new FakeTransport(QStringLiteral("airdrop"));
        mgr.addTransport(qs);
        mgr.addTransport(ad);

        Service svc(&settings, &history, &sink, &mgr);
        svc.setIdleTimeoutMs(0);
        svc.init();

        QCOMPARE(mgr.state(QStringLiteral("airdrop")), TransportManager::Running);
        QCOMPARE(mgr.state(QStringLiteral("quickshare")), TransportManager::Running);

        // Incoming Quick Share request arrives -> AirDrop immediately yields the radio.
        Peer sender;
        sender.id = QStringLiteral("quickshare:S1");
        sender.transportId = QStringLiteral("quickshare");
        sender.name = QStringLiteral("Android");
        FileItem item;
        item.id = QStringLiteral("0");
        item.name = QStringLiteral("big.pdf");
        item.size = 2 * 1024 * 1024;
        TransferSession *session = qs->simulateIncoming(sender, { item });

        QCOMPARE(mgr.state(QStringLiteral("airdrop")), TransportManager::Disabled);
        QVERIFY(settings.protocolEnabled(QStringLiteral("airdrop")));

        // Transfer finishes -> AirDrop resumes automatically.
        session->setState(TransferSession::Transferring);
        session->setState(TransferSession::Done);
        QCOMPARE(mgr.state(QStringLiteral("airdrop")), TransportManager::Running);
    }
};

QTEST_MAIN(TestQuickShareTransport)
#include "test_quickshare_transport.moc"
