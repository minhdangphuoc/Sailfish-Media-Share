// Offline checks for the Quick Share bandwidth upgrade: the BANDWIDTH_UPGRADE_NEGOTIATION frames
// (one captured from an Android phone) and a Bluetooth to TCP upgrade between two Connections.
#include "connection.h"
#include "fdlink.h"
#include "messages.h"
#include "upgrade.h"
#include "wifigroupprovider.h"

#include <QDir>
#include <QFile>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QTimer>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

#include <functional>
#include <memory>

#include <cerrno>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace MediaShare;
using namespace MediaShare::QuickShare;

// Listens on 127.0.0.1 and offers that as a Wi-Fi Direct group.
class FakeProvider : public UpgradeProvider
{
    Q_OBJECT
public:
    enum Mode { Ok, Fail, DeadPort };
    explicit FakeProvider(QObject *parent = nullptr) : UpgradeProvider(parent)
    {
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            ++accepted;
            emit incomingSocket(m_server.nextPendingConnection());
        });
    }
    QString unavailableReason() const override { return QString(); }
    bool offer(QString *err) override
    {
        if (mode == Fail) {
            ++offers;
            QTimer::singleShot(0, this, [this] { emit failed(QStringLiteral("test")); });
            return true;
        }
        if (!m_server.listen(QHostAddress::LocalHost, 0)) {
            *err = m_server.errorString();
            return false;
        }
        ++offers;
        const quint16 port = advertisePort ? quint16(advertisePort) : m_server.serverPort();
        if (mode == DeadPort)
            m_server.close();       // nobody listens on the reported port
        QTimer::singleShot(0, this, [this, port] {
            UpgradePath p;
            p.medium = MediumWifiDirect;
            p.ssid = QStringLiteral("DIRECT-TEST");
            p.password = QStringLiteral("secret");
            p.port = port;
            p.frequency = 2412;
            p.gateway = QStringLiteral("127.0.0.1");
            p.supportsClientIntroductionAck = true;
            emit ready(p);
        });
        return true;
    }
    void stop() override { ++stops; m_server.close(); }
    quint16 serverPort() const { return m_server.serverPort(); }
    Mode mode = Ok;
    int offers = 0, accepted = 0, stops = 0;
    int advertisePort = 0;      // when nonzero, the offer advertises this port instead
private:
    QTcpServer m_server;
};

class FakeJoiner : public NetworkJoiner
{
    Q_OBJECT
public:
    explicit FakeJoiner(bool ok, QObject *parent = nullptr) : NetworkJoiner(parent), m_ok(ok) {}
    QString unavailableReason() const override { return QString(); }
    bool busy() const override { return busyFlag; }
    void join(const QString &ssid, const QString &password, int frequencyMHz) override
    {
        ++joins;
        lastSsid = ssid;
        lastPassword = password;
        lastFrequency = frequencyMHz;
        const bool ok = m_ok && failCount <= 0;
        if (!ok)
            --failCount;
        if (delayMs <= 0) {
            answer(ok);
            return;
        }
        const int gen = ++m_gen;
        QTimer::singleShot(delayMs, this, [this, gen, ok] {
            if (gen == m_gen)
                answer(ok);
        });
    }
    void leave() override { ++leaves; ++m_gen; }
    int joins = 0, leaves = 0, lastFrequency = 0;
    int failCount = 0;      // fail the first N joins
    int delayMs = 0;        // answer after this long; a leave() or a newer join() drops the answer
    bool busyFlag = false;
    QString lastSsid, lastPassword;
private:
    void answer(bool ok)
    {
        if (ok)
            emit joined();
        else
            emit failed(QStringLiteral("test failure"));
    }
    bool m_ok;
    int m_gen = 0;
};

// Sits between the sender's and the receiver's old link and forwards both ways, with the Bluetooth
// behaviour that matters here: a close on one side drops what is still buffered for the other.
class LinkRelay : public QObject
{
    Q_OBJECT
public:
    explicit LinkRelay(QObject *parent = nullptr) : QObject(parent)
    {
        int s1[2], s2[2];
        const bool ok = socketpair(AF_UNIX, SOCK_STREAM, 0, s1) == 0 && socketpair(AF_UNIX, SOCK_STREAM, 0, s2) == 0;
        Q_ASSERT(ok);
        Q_UNUSED(ok);
        m_senderFd = s1[0];
        m_receiverFd = s2[1];
        m_a.attachFd(s1[1]);
        m_b.attachFd(s2[0]);
        m_holdTimer.setSingleShot(true);
        connect(&m_holdTimer, &QTimer::timeout, this, [this] { releaseHold(); });
        connect(&m_a, &QIODevice::readyRead, this, [this] {
            const QByteArray d = m_a.readAll();
            if (m_hold)
                m_held.append(d);
            else
                m_b.write(d);
        });
        connect(&m_b, &QIODevice::readyRead, this, [this] { onB(); });
        connect(&m_a, &QAbstractSocket::disconnected, this, [this] { m_held.clear(); m_b.close(); });
        connect(&m_b, &QAbstractSocket::disconnected, this, [this] { m_held.clear(); m_a.close(); });
    }
    int senderFd() const { return m_senderFd; }
    int receiverFd() const { return m_receiverFd; }
    // Buffers sender-to-receiver data for ms milliseconds.
    void holdAtoB(int ms)
    {
        m_hold = true;
        m_holdTimer.start(ms);
    }
    // Inserts a raw length-prefixed frame after the afterFrames-th frame going receiver-to-sender.
    void injectBtoA(int afterFrames, const QByteArray &frame)
    {
        m_injectAfter = afterFrames;
        m_injectFrame = frame;
    }
private:
    void releaseHold()
    {
        m_hold = false;
        if (!m_held.isEmpty())
            m_b.write(m_held);
        m_held.clear();
    }
    void onB()
    {
        m_btoa.append(m_b.readAll());
        while (m_btoa.size() >= 4) {
            const int len = (quint8(m_btoa.at(0)) << 24) | (quint8(m_btoa.at(1)) << 16)
                            | (quint8(m_btoa.at(2)) << 8) | quint8(m_btoa.at(3));
            if (m_btoa.size() < 4 + len)
                break;
            m_a.write(m_btoa.left(4 + len));
            m_btoa.remove(0, 4 + len);
            if (m_injectAfter > 0 && ++m_count == m_injectAfter) {
                m_a.write(m_injectFrame);
                m_injectAfter = 0;
            }
        }
    }

    FdLink m_a, m_b;        // a: the sender's side, b: the receiver's side
    int m_senderFd = -1, m_receiverFd = -1;
    QTimer m_holdTimer;
    bool m_hold = false;
    QByteArray m_held, m_btoa, m_injectFrame;
    int m_injectAfter = 0, m_count = 0;
};

// Forwards TCP connections to the provider's real port and records both directions.
class TcpTap : public QObject
{
    Q_OBJECT
public:
    explicit TcpTap(QObject *parent = nullptr) : QObject(parent)
    {
        const bool ok = m_server.listen(QHostAddress::LocalHost, 0);
        Q_ASSERT(ok);
        Q_UNUSED(ok);
        connect(&m_server, &QTcpServer::newConnection, this, [this] { onConnection(); });
    }
    quint16 serverPort() const { return m_server.serverPort(); }
    std::function<quint16()> backendPort;
    QByteArray up, down;        // sender to receiver, receiver to sender
private:
    void onConnection()
    {
        QTcpSocket *front = m_server.nextPendingConnection();
        auto *back = new QTcpSocket(this);
        auto pending = std::make_shared<QByteArray>();
        auto ready = std::make_shared<bool>(false);
        connect(back, &QTcpSocket::connected, this, [back, pending, ready] {
            *ready = true;
            if (!pending->isEmpty())
                back->write(*pending);
            pending->clear();
        });
        connect(front, &QTcpSocket::readyRead, this, [this, front, back, pending, ready] {
            const QByteArray d = front->readAll();
            up.append(d);
            if (*ready)
                back->write(d);
            else
                pending->append(d);
        });
        connect(back, &QTcpSocket::readyRead, this, [this, front, back] {
            const QByteArray d = back->readAll();
            down.append(d);
            front->write(d);
        });
        connect(front, &QTcpSocket::disconnected, this, [back] { back->disconnectFromHost(); });
        connect(back, &QTcpSocket::disconnected, this, [front] { front->disconnectFromHost(); });
        back->connectToHost(QHostAddress::LocalHost, backendPort());
    }
    QTcpServer m_server;
};

// Sender fd <-> relay: rate-limited sender-to-receiver, unthrottled back. Small kernel buffers and a
// non-blocking read in a 10 ms tick give the sender real backpressure, like an RFCOMM socket.
class SlowRelay : public QObject
{
    Q_OBJECT
public:
    explicit SlowRelay(int rate) : m_rate(rate)
    {
        int s1[2], s2[2];
        const bool ok = socketpair(AF_UNIX, SOCK_STREAM, 0, s1) == 0 && socketpair(AF_UNIX, SOCK_STREAM, 0, s2) == 0;
        Q_ASSERT(ok);
        Q_UNUSED(ok);
        int small = 16 * 1024;
        setsockopt(s1[0], SOL_SOCKET, SO_SNDBUF, &small, sizeof(small));
        setsockopt(s1[1], SOL_SOCKET, SO_RCVBUF, &small, sizeof(small));
        m_senderFd = s1[0];
        m_relayFd = s1[1];
        fcntl(m_relayFd, F_SETFL, fcntl(m_relayFd, F_GETFL, 0) | O_NONBLOCK);
        m_receiverFd = s2[1];
        m_b.attachFd(s2[0]);
        connect(&m_b, &QIODevice::readyRead, this, [this] {
            const QByteArray d = m_b.readAll();
            ssize_t off = 0;
            while (off < d.size()) {
                const ssize_t n = ::write(m_relayFd, d.constData() + off, size_t(d.size() - off));
                if (n > 0)
                    off += n;
                else if (errno != EINTR && errno != EAGAIN)
                    break;
            }
        });
        m_tick.setInterval(10);
        connect(&m_tick, &QTimer::timeout, this, [this] {
            char buf[65536];
            const int want = qMin<int>(int(sizeof(buf)), m_rate / 100);
            const ssize_t n = ::read(m_relayFd, buf, size_t(want));
            if (n > 0) {
                m_b.write(buf, n);
                forwarded += n;
            }
        });
        m_tick.start();
    }
    ~SlowRelay() override { ::close(m_relayFd); }
    int senderFd() const { return m_senderFd; }
    int receiverFd() const { return m_receiverFd; }
    qint64 forwarded = 0;       // sender-to-receiver bytes
private:
    int m_rate;
    int m_senderFd = -1, m_relayFd = -1, m_receiverFd = -1;
    FdLink m_b;
    QTimer m_tick;
};

// Splits a length-prefixed stream into its frames (a trailing partial frame is dropped).
static QList<QByteArray> frames(const QByteArray &stream)
{
    QList<QByteArray> out;
    int pos = 0;
    while (stream.size() - pos >= 4) {
        const int len = (quint8(stream.at(pos)) << 24) | (quint8(stream.at(pos + 1)) << 16)
                        | (quint8(stream.at(pos + 2)) << 8) | quint8(stream.at(pos + 3));
        if (len < 0 || stream.size() - pos - 4 < len)
            break;
        out << stream.mid(pos + 4, len);
        pos += 4 + len;
    }
    return out;
}

struct TransferOptions
{
    QList<int> mediums = QList<int>() << MediumWifiDirect << MediumWifiHotspot;
    bool useProvider = true;
    LinkRelay *relay = nullptr;
    int timeoutMs = 60000;
    std::function<void(Connection *)> beforeStart;
    TcpTap *tap = nullptr;                  // the offer is advertised through this tap
    SlowRelay *slowRelay = nullptr;         // the old link is this relay
    std::function<void(ConnectionConfig *rc, ConnectionConfig *sc)> configure;
    std::function<void()> onFinished;       // called as soon as the session has finished
};

class TestQuickShareUpgrade : public QObject
{
    Q_OBJECT
private:
    // oldBytes: what the sender wrote to the old (Bluetooth) link.
    void runTransfer(FakeJoiner &joiner, FakeProvider &provider, int size, qint64 *oldBytes,
                     const TransferOptions &opt = TransferOptions())
    {
        QTemporaryDir dir;
        QVERIFY2(dir.isValid(), "temp dir");
        const QString src = dir.path() + QStringLiteral("/in.bin");
        QByteArray content(size, 0);
        for (int i = 0; i < content.size(); ++i)
            content[i] = char(i * 7 + 3);
        QFile f(src);
        QVERIFY2(f.open(QIODevice::WriteOnly), "write source");
        f.write(content);
        f.close();
        QDir().mkpath(dir.path() + QStringLiteral("/out"));

        auto *sl = new FdLink;
        auto *rl = new FdLink;
        if (opt.slowRelay) {
            sl->attachFd(opt.slowRelay->senderFd());
            rl->attachFd(opt.slowRelay->receiverFd());
        } else if (opt.relay) {
            sl->attachFd(opt.relay->senderFd());
            rl->attachFd(opt.relay->receiverFd());
        } else {
            int sv[2];
            QCOMPARE(socketpair(AF_UNIX, SOCK_STREAM, 0, sv), 0);
            sl->attachFd(sv[0]);
            rl->attachFd(sv[1]);
        }
        *oldBytes = 0;
        connect(sl, &QIODevice::bytesWritten, this, [oldBytes](qint64 n) { *oldBytes += n; });

        ConnectionConfig rc;
        rc.endpointId = QStringLiteral("RCV1");
        rc.deviceName = QStringLiteral("Receiver");
        rc.saveDir = dir.path() + QStringLiteral("/out");
        rc.medium = QStringLiteral("bluetooth");
        rc.upgradeProvider = opt.useProvider ? &provider : nullptr;
        ConnectionConfig sc = rc;
        sc.endpointId = QStringLiteral("SND1");
        sc.deviceName = QStringLiteral("Sender");
        sc.upgradeProvider = nullptr;
        sc.joiner = &joiner;
        sc.requestMediums = opt.mediums;

        if (opt.tap) {
            opt.tap->backendPort = [&provider] { return provider.serverPort(); };
            provider.advertisePort = opt.tap->serverPort();
        }
        if (opt.configure)
            opt.configure(&rc, &sc);

        Connection receiver(Connection::Receiver, rl, rc);
        connect(&receiver, &Connection::incomingSession, this, [](TransferSession *s) { s->accept(); });
        QSignalSpy got(&receiver, &Connection::fileReceived);

        Peer peer;
        peer.id = QStringLiteral("quickshare:RCV1");
        peer.name = QStringLiteral("Receiver");
        FileItem item;
        item.id = QStringLiteral("1");
        item.name = QStringLiteral("in.bin");
        item.size = content.size();
        item.path = src;
        item.mimeType = QStringLiteral("application/octet-stream");
        TransferSession session(TransferSession::Send, peer, QList<FileItem>() << item);
        Connection sender(Connection::Sender, sl, sc);
        sender.startSend(&session);

        QTRY_VERIFY_WITH_TIMEOUT(session.isFinished(), opt.timeoutMs);
        if (opt.onFinished)
            opt.onFinished();
        QCOMPARE(session.state(), TransferSession::Done);
        QCOMPARE(got.count(), 1);
        QFile out(got.at(0).at(2).toString());
        QVERIFY(out.open(QIODevice::ReadOnly));
        QVERIFY(out.readAll() == content);
        // Both connections end; the joiner must have been released.
        QTest::qWait(300);
    }

private slots:
    void decodeCapturedOffer()
    {
        const QByteArray hex = "0801124708042a430801123f080832370a104449524543542d3831463644333341311208"
                               "50415353574f5244"
                               "18d7d20220a8132a0c3139322e3136382e34392e313a0042004a0038014801";
        OfflineFrame f;
        QVERIFY(decodeOfflineFrame(QByteArray::fromHex(hex), &f));
        QCOMPARE(f.type, int(OfflineBandwidthUpgrade));
        QCOMPARE(f.upgradeEvent, int(UpgradePathAvailable));
        QVERIFY(f.hasPath);
        QCOMPARE(f.path.medium, int(MediumWifiDirect));
        QCOMPARE(f.path.ssid, QStringLiteral("DIRECT-81F6D33A1"));
        QCOMPARE(f.path.password, QStringLiteral("PASSWORD"));
        QCOMPARE(f.path.port, 43351);
        QCOMPARE(f.path.frequency, 2472);
        QCOMPARE(f.path.gateway, QStringLiteral("192.168.49.1"));
        QVERIFY(f.path.supportsDisablingEncryption);
        QVERIFY(f.path.supportsClientIntroductionAck);
    }

    void roundTrip()
    {
        UpgradePath p;
        p.medium = MediumWifiDirect;
        p.ssid = QStringLiteral("DIRECT-ab");
        p.password = QStringLiteral("pw123456");
        p.port = 40000;
        p.frequency = 5180;
        p.gateway = QStringLiteral("192.168.49.1");
        p.supportsClientIntroductionAck = true;
        OfflineFrame f;
        QVERIFY(decodeOfflineFrame(encodeUpgradePathAvailable(p), &f));
        QCOMPARE(f.upgradeEvent, int(UpgradePathAvailable));
        QCOMPARE(f.path.ssid, p.ssid);
        QCOMPARE(f.path.password, p.password);
        QCOMPARE(f.path.port, p.port);
        QCOMPARE(f.path.frequency, p.frequency);
        QCOMPARE(f.path.gateway, p.gateway);
        QVERIFY(!f.path.supportsDisablingEncryption);
        QVERIFY(f.path.supportsClientIntroductionAck);

        p.medium = MediumWifiHotspot;
        QVERIFY(decodeOfflineFrame(encodeUpgradePathAvailable(p), &f));
        QCOMPARE(f.path.medium, int(MediumWifiHotspot));
        QCOMPARE(f.path.ssid, p.ssid);
        QCOMPARE(f.path.gateway, p.gateway);
        QCOMPARE(f.path.frequency, p.frequency);

        p.medium = MediumWifiLan;
        p.gateway = QStringLiteral("10.1.2.3");
        QVERIFY(decodeOfflineFrame(encodeUpgradePathAvailable(p), &f));
        QCOMPARE(f.path.medium, int(MediumWifiLan));
        QCOMPARE(f.path.gateway, p.gateway);
        QCOMPARE(f.path.port, p.port);

        p.medium = MediumWifiDirect;
        p.frequency = -1;
        p.gateway = QStringLiteral("192.168.49.1");
        QVERIFY(decodeOfflineFrame(encodeUpgradePathAvailable(p), &f));
        QCOMPARE(f.path.frequency, -1);

        QVERIFY(decodeOfflineFrame(encodeClientIntroduction(QStringLiteral("AbCd"), false), &f));
        QCOMPARE(f.upgradeEvent, int(UpgradeClientIntroduction));
        QCOMPARE(f.introEndpointId, QStringLiteral("AbCd"));
        QVERIFY(!f.introSupportsDisablingEncryption);
        const QByteArray introOn = encodeClientIntroduction(QStringLiteral("AbCd"), true);
        QVERIFY(decodeOfflineFrame(introOn, &f));
        QVERIFY(f.introSupportsDisablingEncryption);
        QCOMPARE(f.introEndpointId, QStringLiteral("AbCd"));
        QVERIFY(introOn.contains(QByteArray::fromHex("1001")));
        QVERIFY(decodeOfflineFrame(encodeClientIntroductionAck(), &f));
        QCOMPARE(f.upgradeEvent, int(UpgradeClientIntroductionAck));
        QVERIFY(decodeOfflineFrame(encodeUpgradeEvent(UpgradeLastWrite), &f));
        QCOMPARE(f.upgradeEvent, int(UpgradeLastWrite));
        QVERIFY(decodeOfflineFrame(encodeUpgradeEvent(UpgradeSafeToClose), &f));
        QCOMPARE(f.upgradeEvent, int(UpgradeSafeToClose));
        QVERIFY(decodeOfflineFrame(encodeUpgradeFailure(MediumWifiDirect), &f));
        QCOMPARE(f.upgradeEvent, int(UpgradeFailureEvent));
        QCOMPARE(f.path.medium, int(MediumWifiDirect));
    }

    void upgradeOverTcp()
    {
        FakeJoiner joiner(true);
        FakeProvider provider;
        const int size = 6 * 1024 * 1024;
        qint64 oldBytes = 0;
        runTransfer(joiner, provider, size, &oldBytes);
        if (QTest::currentTestFailed())
            return;
        QCOMPARE(provider.offers, 1);
        QCOMPARE(provider.accepted, 1);
        QCOMPARE(joiner.joins, 1);
        QCOMPARE(joiner.lastSsid, QStringLiteral("DIRECT-TEST"));
        QCOMPARE(joiner.lastPassword, QStringLiteral("secret"));
        QCOMPARE(joiner.lastFrequency, 2412);
        QCOMPARE(joiner.leaves, 1);
        QCOMPARE(provider.stops, 1);
        QVERIFY2(oldBytes < size / 2, qPrintable(QStringLiteral("old link carried %1 bytes").arg(oldBytes)));
        // The offer came within the hold window, so (almost) no payload went over the old link.
        QVERIFY2(oldBytes < 64 * 1024, qPrintable(QStringLiteral("old link carried %1 bytes").arg(oldBytes)));
    }

    // No offer at all: the sender holds payload for 3 s, then sends over the old link.
    void noOfferSendsAfterHold()
    {
        FakeJoiner joiner(true);
        FakeProvider provider;
        TransferOptions opt;
        opt.useProvider = false;
        const int size = 2 * 1024 * 1024;
        qint64 oldBytes = 0;
        QElapsedTimer t;
        t.start();
        runTransfer(joiner, provider, size, &oldBytes, opt);
        if (QTest::currentTestFailed())
            return;
        QCOMPARE(joiner.joins, 0);
        QVERIFY(oldBytes > size);
        QVERIFY2(t.elapsed() >= 3000, qPrintable(QStringLiteral("finished after %1 ms").arg(t.elapsed())));
    }

    void joinFailureFallsBack()
    {
        FakeJoiner joiner(false);
        FakeProvider provider;
        const int size = 4 * 1024 * 1024;
        qint64 oldBytes = 0;
        runTransfer(joiner, provider, size, &oldBytes);
        if (QTest::currentTestFailed())
            return;
        QVERIFY(provider.offers >= 1);
        QCOMPARE(provider.accepted, 0);
        QVERIFY(joiner.joins >= 1);
        QVERIFY(joiner.leaves >= 1);
        QCOMPARE(provider.stops, 1);
        QVERIFY(oldBytes > size);
    }

    void groupOfferPath()
    {
        const UpgradePath p = WifiGroupProvider::pathFor(QStringLiteral("DIRECT-ab-MediaShare"),
                                                         QStringLiteral("0123456789abcdef"), 5180,
                                                         QStringLiteral("192.168.49.1"), 40000);
        QCOMPARE(p.medium, int(MediumWifiDirect));
        QCOMPARE(p.gateway, QStringLiteral("192.168.49.1"));
        QCOMPARE(p.port, 40000);
        QCOMPARE(p.frequency, 5180);
        QVERIFY(p.supportsClientIntroductionAck);
        QVERIFY(!p.supportsDisablingEncryption);
        const UpgradePath q = WifiGroupProvider::pathFor(QStringLiteral("DIRECT-ab-MediaShare"),
                                                         QStringLiteral("0123456789abcdef"), 0,
                                                         QStringLiteral("192.168.49.1"), 40000);
        QCOMPARE(q.frequency, -1);
        OfflineFrame f;
        QVERIFY(decodeOfflineFrame(encodeUpgradePathAvailable(p), &f));
        QVERIFY(f.hasPath);
        QVERIFY(QRegularExpression(QStringLiteral("^DIRECT-[a-zA-Z0-9]{2}.*$")).match(f.path.ssid).hasMatch());
        QVERIFY(f.path.ssid.size() <= 32);
        QVERIFY(f.path.password.size() >= 8 && f.path.password.size() <= 64);
        QCOMPARE(f.path.frequency, 5180);
        QCOMPARE(f.path.port, 40000);
        QVERIFY(f.path.supportsClientIntroductionAck);
        QVERIFY(!f.path.supportsDisablingEncryption);
    }

    void hotspotReofferAfterDirectFailure()
    {
        FakeJoiner joiner(true);
        joiner.failCount = 1;
        FakeProvider provider;
        const int size = 16 * 1024 * 1024;
        qint64 oldBytes = 0;
        runTransfer(joiner, provider, size, &oldBytes);
        if (QTest::currentTestFailed())
            return;
        QCOMPARE(joiner.joins, 2);
        QCOMPARE(provider.offers, 1);       // the lease is reused for the hotspot offer
        QCOMPARE(provider.accepted, 1);
        QVERIFY2(oldBytes < size, qPrintable(QStringLiteral("old link carried %1 bytes").arg(oldBytes)));
    }

    void peerWithoutWifiDirect()
    {
        FakeJoiner joiner(true);
        FakeProvider provider;
        TransferOptions opt;
        opt.mediums = QList<int>() << MediumBluetooth;
        qint64 oldBytes = 0;
        runTransfer(joiner, provider, 2 * 1024 * 1024, &oldBytes, opt);
        if (QTest::currentTestFailed())
            return;
        QCOMPARE(provider.offers, 0);
        QCOMPARE(joiner.joins, 0);
    }

    void smallTransferNoUpgrade()
    {
        FakeJoiner joiner(true);
        FakeProvider provider;
        qint64 oldBytes = 0;
        runTransfer(joiner, provider, 200 * 1024, &oldBytes);
        if (QTest::currentTestFailed())
            return;
        QCOMPARE(provider.offers, 0);
    }

    void offerFailureStaysOnBluetooth()
    {
        FakeJoiner joiner(true);
        FakeProvider provider;
        provider.mode = FakeProvider::Fail;
        qint64 oldBytes = 0;
        runTransfer(joiner, provider, 2 * 1024 * 1024, &oldBytes);
        if (QTest::currentTestFailed())
            return;
        QCOMPARE(provider.offers, 1);
        QCOMPARE(joiner.joins, 0);
    }

    void deadPortReportsFailure()
    {
        FakeJoiner joiner(true);
        FakeProvider provider;
        provider.mode = FakeProvider::DeadPort;
        qint64 oldBytes = 0;
        runTransfer(joiner, provider, 4 * 1024 * 1024, &oldBytes);
        if (QTest::currentTestFailed())
            return;
        QVERIFY(joiner.joins >= 1);
        QCOMPARE(provider.accepted, 0);
        QCOMPARE(provider.stops, 1);
    }

    // Issue 1: the peer's LAST_WRITE and SAFE_TO_CLOSE arrive 9 s late (longer than the old 8 s
    // watchdog). The old code forced the switch, closed the old link and the relay dropped the
    // frames still in flight: the sequence numbers got out of step ("bad secure message").
    void slowOldLinkSwitch()
    {
        FakeJoiner joiner(true);
        FakeProvider provider;
        LinkRelay relay;
        connect(&provider, &UpgradeProvider::incomingSocket, this, [&relay](QTcpSocket *) { relay.holdAtoB(9000); },
                Qt::DirectConnection);
        TransferOptions opt;
        opt.relay = &relay;
        opt.timeoutMs = 90000;
        const int size = 4 * 1024 * 1024;
        qint64 oldBytes = 0;
        runTransfer(joiner, provider, size, &oldBytes, opt);
        if (QTest::currentTestFailed())
            return;
        QCOMPARE(provider.accepted, 1);
        QVERIFY2(oldBytes < size, qPrintable(QStringLiteral("old link carried %1 bytes").arg(oldBytes)));
    }

private:
    // Counts the plain PAYLOAD_TRANSFER frames of a stream and adds up their file-chunk bodies.
    static int plainPayloadFrames(const QList<QByteArray> &fs, qint64 *bodyBytes = nullptr)
    {
        int n = 0;
        for (const QByteArray &fr : fs) {
            OfflineFrame f;
            if (decodeOfflineFrame(fr, &f) && f.type == OfflinePayloadTransfer) {
                ++n;
                if (bodyBytes && f.hasChunk)
                    *bodyBytes += f.chunk.body.size();
            }
        }
        return n;
    }

private slots:
    void plainLinkAfterUpgrade()
    {
        FakeJoiner joiner(true);
        FakeProvider provider;
        TcpTap tap;
        TransferOptions opt;
        opt.tap = &tap;
        const int size = 6 * 1024 * 1024;
        qint64 oldBytes = 0;
        runTransfer(joiner, provider, size, &oldBytes, opt);
        if (QTest::currentTestFailed())
            return;
        const QList<QByteArray> up = frames(tap.up), down = frames(tap.down);
        QVERIFY(up.size() > 3);
        OfflineFrame f;
        QVERIFY(decodeOfflineFrame(up.at(0), &f));
        QCOMPARE(f.upgradeEvent, int(UpgradeClientIntroduction));
        QCOMPARE(f.introEndpointId, QStringLiteral("SND1"));
        QVERIFY(f.introSupportsDisablingEncryption);
        for (int i = 1; i < up.size(); ++i) {
            QVERIFY2(decodeOfflineFrame(up.at(i), &f), qPrintable(QStringLiteral("frame %1 is not plain").arg(i)));
            QVERIFY(f.type == OfflinePayloadTransfer || f.type == OfflineKeepAlive || f.type == OfflineDisconnection);
        }
        qint64 body = 0;
        QVERIFY(plainPayloadFrames(up, &body) > 0);
        QVERIFY2(body >= size / 2, qPrintable(QStringLiteral("plain bodies %1").arg(body)));
        QVERIFY(!down.isEmpty());
        QVERIFY(decodeOfflineFrame(down.last(), &f));
        QCOMPARE(f.type, int(OfflineDisconnection));
    }

private:
    void checkEncryptedUpgrade(const std::function<void(ConnectionConfig *, ConnectionConfig *)> &configure)
    {
        FakeJoiner joiner(true);
        FakeProvider provider;
        TcpTap tap;
        TransferOptions opt;
        opt.tap = &tap;
        opt.configure = configure;
        qint64 oldBytes = 0;
        runTransfer(joiner, provider, 6 * 1024 * 1024, &oldBytes, opt);
        if (QTest::currentTestFailed())
            return;
        const QList<QByteArray> up = frames(tap.up);
        QVERIFY(up.size() > 3);
        OfflineFrame f;
        QVERIFY(decodeOfflineFrame(up.at(0), &f));
        QCOMPARE(f.upgradeEvent, int(UpgradeClientIntroduction));
        QVERIFY(!f.introSupportsDisablingEncryption);
        QCOMPARE(plainPayloadFrames(up.mid(1)), 0);
    }

private slots:
    void encryptedLinkWhenOfferDisallows()
    {
        checkEncryptedUpgrade([](ConnectionConfig *rc, ConnectionConfig *) { rc->allowPlainUpgrade = false; });
    }

    void encryptedLinkWhenSenderDisallows()
    {
        checkEncryptedUpgrade([](ConnectionConfig *, ConnectionConfig *sc) { sc->allowPlainUpgrade = false; });
    }

    // P3: after a failed join the Bluetooth backlog is bounded, so the next offer switches at once.
    void backlogAfterFailedJoinDoesNotStallSwitch()
    {
        FakeJoiner joiner(true);
        joiner.failCount = 1;
        joiner.delayMs = 2000;
        FakeProvider provider;
        SlowRelay relay(50000);
        qint64 fwdAtAccept = 0;
        QElapsedTimer sinceAccept;
        connect(&provider, &UpgradeProvider::incomingSocket, this, [&] {
            fwdAtAccept = relay.forwarded;
            sinceAccept.start();
        }, Qt::DirectConnection);
        qint64 fwdAtEnd = 0, ms = 0;
        TransferOptions opt;
        opt.slowRelay = &relay;
        opt.timeoutMs = 90000;
        opt.onFinished = [&] { fwdAtEnd = relay.forwarded; ms = sinceAccept.isValid() ? sinceAccept.elapsed() : -1; };
        qint64 oldBytes = 0;
        runTransfer(joiner, provider, 8 * 1024 * 1024, &oldBytes, opt);
        if (QTest::currentTestFailed())
            return;
        QCOMPARE(provider.accepted, 1);
        QVERIFY2(fwdAtEnd - fwdAtAccept < 64 * 1024,
                 qPrintable(QStringLiteral("%1 bytes went over the old link after the accept").arg(fwdAtEnd - fwdAtAccept)));
        QVERIFY2(ms >= 0 && ms < 5000, qPrintable(QStringLiteral("accept to finished took %1 ms").arg(ms)));
    }

    // P2 interaction: the helper may take up to 37 s to join; the app must wait for it.
    void slowJoinWithinHelperBudget()
    {
        FakeJoiner joiner(true);
        joiner.delayMs = 30000;
        FakeProvider provider;
        TransferOptions opt;
        opt.timeoutMs = 90000;
        const int size = 4 * 1024 * 1024;
        qint64 oldBytes = 0;
        runTransfer(joiner, provider, size, &oldBytes, opt);
        if (QTest::currentTestFailed())
            return;
        QCOMPARE(joiner.joins, 1);
        QCOMPARE(provider.accepted, 1);
        QCOMPARE(provider.offers, 1);
        QVERIFY2(oldBytes < 64 * 1024, qPrintable(QStringLiteral("old link carried %1 bytes").arg(oldBytes)));
    }

    // An unencrypted KEEP_ALIVE on the secure channel is ignored, as Nearby does.
    void clearKeepAliveTolerated()
    {
        FakeJoiner joiner(true);
        FakeProvider provider;
        LinkRelay relay;
        QByteArray frame = encodeKeepAlive(false);
        const quint32 n = quint32(frame.size());
        QByteArray prefixed;
        prefixed.append(char(n >> 24)); prefixed.append(char(n >> 16)); prefixed.append(char(n >> 8)); prefixed.append(char(n));
        prefixed.append(frame);
        relay.injectBtoA(4, prefixed);
        TransferOptions opt;
        opt.relay = &relay;
        opt.useProvider = false;
        opt.mediums = QList<int>() << MediumBluetooth;
        qint64 oldBytes = 0;
        runTransfer(joiner, provider, 1024 * 1024, &oldBytes, opt);
    }

    void loopbackOfferRejectedForRealRemotePeer()
    {
        FakeJoiner joiner(true);
        FakeProvider provider;
        TransferOptions opt;
        opt.configure = [](ConnectionConfig *, ConnectionConfig *sc) {
            sc->remoteAddress = QStringLiteral("AA:BB:CC:DD:EE:FF");
        };
        const int size = 2 * 1024 * 1024;
        qint64 oldBytes = 0;
        runTransfer(joiner, provider, size, &oldBytes, opt);
        if (QTest::currentTestFailed())
            return;
        QCOMPARE(provider.accepted, 0);
        QVERIFY(oldBytes > size);
    }

    void busyJoinerDoesNotStealLease()
    {
        FakeJoiner joiner(true);
        joiner.busyFlag = true;
        FakeProvider provider;
        const int size = 2 * 1024 * 1024;
        qint64 oldBytes = 0;
        runTransfer(joiner, provider, size, &oldBytes);
        if (QTest::currentTestFailed())
            return;
        QCOMPARE(joiner.joins, 0);
        QCOMPARE(joiner.leaves, 0);
        QCOMPARE(provider.accepted, 0);
        QVERIFY(oldBytes > size);
    }
};

QTEST_MAIN(TestQuickShareUpgrade)
#include "test_quickshare_upgrade.moc"
