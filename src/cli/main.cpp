// Small harness for manual tests against desktop or Android LocalSend.
//   mediashare-cli list [seconds]
//   mediashare-cli send <name-or-ip> <file...>
//   mediashare-cli bt-spike listen [seconds] | scan [seconds]   (Quick Share over Bluetooth capture)
//   mediashare-cli bt-spike offer [seconds]   (hold a Wi-Fi Direct group from the add-on, for device checks)
//   mediashare-cli bt-spike bench loop <MB> [enc]            both Connection roles, Bluetooth-like socketpair + loopback TCP upgrade
//   mediashare-cli bt-spike bench send <host> <port> <MB> [plain|enc|raw]   sender data path into a TCP sink
//   mediashare-cli bt-spike bench sink <port> <seconds> [plain|enc|raw]     receiver data path from a TCP source
//   mediashare-cli bt-spike bench gen <file> <MB> [plain|enc]               the byte stream "bench send" sends, as a file
// Environment: MEDIASHARE_QS_NO_LAN=1 forces Bluetooth only; MEDIASHARE_QS_KEEP_ENCRYPTION=1 keeps SecureMessage
// on the upgraded link (A/B control for the negotiated plain link).
#include "airdroptransport.h"
#include "connection.h"
#include "filetransfer.h"
#include "ukey2.h"
#include "bleadvert.h"
#include "blez.h"
#include "bluezrfcomm.h"
#include "fdlink.h"
#include "quicksharetransport.h"
#include "wifigroupprovider.h"
#include "localsendtransport.h"
#include "receiveserver.h"
#include "transportmanager.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QFileInfo>
#include <memory>
#include <QMimeDatabase>
#include <QTextStream>
#include <QTimer>

#include <ctime>
#include <sys/socket.h>

using namespace MediaShare;

static QTextStream out(stdout);

// ---- bt-spike bench: throughput test tooling, no library changes ----

namespace {

using namespace MediaShare::QuickShare;

double cpuSeconds()
{
    struct timespec ts;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

QByteArray benchKey(int i)
{
    return QCryptographicHash::hash("mediashare-bench-" + QByteArray::number(i), QCryptographicHash::Sha256);
}

QByteArray lengthPrefixed(const QByteArray &d)
{
    QByteArray o;
    const quint32 n = quint32(d.size());
    o.append(char(n >> 24)); o.append(char(n >> 16)); o.append(char(n >> 8)); o.append(char(n));
    o.append(d);
    return o;
}

const char BenchOutDir[] = "/tmp/mediashare-bench-out";

// The frames of one benchmark file, in wire order: chunk bodies only (raw), length-prefixed
// PayloadTransfer frames (plain) or the same SecureMessage-encrypted (enc).
class BenchStream
{
public:
    BenchStream(int mb, const QString &mode) : m_mode(mode), m_total(qint64(mb) << 20)
    {
        m_chan.setKeys(benchKey(1), benchKey(2), benchKey(3), benchKey(4));
        m_header.id = 1;
        m_header.type = PayloadFile;
        m_header.totalSize = m_total;
        m_header.fileName = QStringLiteral("bench.bin");
        m_body = QByteArray(ChunkSize, 'x');
    }
    bool atEnd() const { return m_offset > m_total; }
    QByteArray next()
    {
        PayloadChunk c;
        c.offset = m_offset;
        if (m_offset >= m_total) {
            m_offset = m_total + 1;
            if (m_mode == QLatin1String("raw"))
                return QByteArray();
            c.offset = m_total;
            c.flags = ChunkLast;
        } else {
            c.body = m_body;
            m_offset += m_body.size();
            if (m_mode == QLatin1String("raw"))
                return c.body;
        }
        const QByteArray plain = encodePayloadTransfer(m_header, c);
        return lengthPrefixed(m_mode == QLatin1String("enc") ? m_chan.encrypt(plain) : plain);
    }
private:
    QString m_mode;
    qint64 m_total;
    qint64 m_offset = 0;
    SecureChannel m_chan;
    PayloadHeader m_header;
    QByteArray m_body;
};

// Receiver side of "bench loop": listens on loopback and offers that as a Wi-Fi Direct group.
class LoopProvider : public UpgradeProvider
{
public:
    explicit LoopProvider(QObject *parent) : UpgradeProvider(parent)
    {
        connect(&m_server, &QTcpServer::newConnection, this, [this] { emit incomingSocket(m_server.nextPendingConnection()); });
    }
    QString unavailableReason() const override { return QString(); }
    bool offer(QString *err) override
    {
        if (!m_server.listen(QHostAddress::LocalHost, 0)) {
            *err = m_server.errorString();
            return false;
        }
        const quint16 port = m_server.serverPort();
        QTimer::singleShot(0, this, [this, port] {
            UpgradePath p;
            p.medium = MediumWifiDirect;
            p.ssid = QStringLiteral("DIRECT-bench");
            p.password = QStringLiteral("benchbench1");
            p.port = port;
            p.frequency = 2412;
            p.gateway = QStringLiteral("127.0.0.1");
            p.supportsClientIntroductionAck = true;
            emit ready(p);
        });
        return true;
    }
    void stop() override { m_server.close(); }
private:
    QTcpServer m_server;
};

class LoopJoiner : public NetworkJoiner
{
public:
    explicit LoopJoiner(QObject *parent) : NetworkJoiner(parent) {}
    QString unavailableReason() const override { return QString(); }
    void join(const QString &, const QString &, int) override { QTimer::singleShot(0, this, [this] { emit joined(); }); }
    void leave() override {}
};

int benchLoop(QCoreApplication &app, int mb, bool enc)
{
    if (mb < 2) {
        out << "bench loop needs at least 2 MB (smaller transfers are not upgraded)\n";
        return 2;
    }
    const QString src = QStringLiteral("/tmp/mediashare-bench-in.bin");
    const QString outDir = QString::fromLatin1(BenchOutDir);
    QDir(outDir).removeRecursively();
    QDir().mkpath(outDir);
    {
        QFile f(src);
        if (!f.open(QIODevice::WriteOnly))
            return 1;
        QByteArray block(1 << 20, 0);
        for (int i = 0; i < block.size(); ++i)
            block[i] = char(i * 7 + 3);
        for (int i = 0; i < mb; ++i)
            f.write(block);
    }
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0)
        return 1;
    auto *sl = new FdLink;
    auto *rl = new FdLink;
    sl->attachFd(sv[0]);
    rl->attachFd(sv[1]);

    LoopProvider provider(&app);
    LoopJoiner joiner(&app);
    ConnectionConfig rc;
    rc.endpointId = QStringLiteral("RCV1");
    rc.deviceName = QStringLiteral("Receiver");
    rc.saveDir = outDir;
    rc.medium = QStringLiteral("bluetooth");
    rc.upgradeProvider = &provider;
    rc.allowPlainUpgrade = !enc;
    ConnectionConfig sc = rc;
    sc.endpointId = QStringLiteral("SND1");
    sc.deviceName = QStringLiteral("Sender");
    sc.upgradeProvider = nullptr;
    sc.joiner = &joiner;
    sc.requestMediums = QList<int>() << MediumWifiDirect;

    QElapsedTimer t;
    double c0 = 0;
    bool done = false;
    Connection receiver(Connection::Receiver, rl, rc);
    QObject::connect(&receiver, &Connection::incomingSession, &app, [&](TransferSession *s) {
        s->accept();
        t.start();
        c0 = cpuSeconds();
    });
    QObject::connect(&receiver, &Connection::fileReceived, &app, [&](TransferSession *, int, const QString &) {
        const double secs = t.elapsed() / 1000.0;
        out << QStringLiteral("bench loop: %1 MB in %2 s = %3 MB/s (accept to file received, new link %4), cpu %5 s\n")
                   .arg(mb).arg(secs, 0, 'f', 3).arg(mb / secs, 0, 'f', 1)
                   .arg(enc ? "encrypted" : "plain").arg(cpuSeconds() - c0, 0, 'f', 3);
        out.flush();
        done = true;
        QTimer::singleShot(200, &app, &QCoreApplication::quit);
    });
    Peer peer;
    peer.id = QStringLiteral("quickshare:RCV1");
    peer.name = QStringLiteral("Receiver");
    FileItem item;
    item.id = QStringLiteral("1");
    item.name = QStringLiteral("in.bin");
    item.size = qint64(mb) << 20;
    item.path = src;
    item.mimeType = QStringLiteral("application/octet-stream");
    TransferSession session(TransferSession::Send, peer, QList<FileItem>() << item);
    Connection sender(Connection::Sender, sl, sc);
    sender.startSend(&session);
    QTimer::singleShot(120000, &app, &QCoreApplication::quit);
    app.exec();
    QFile::remove(src);
    QDir(outDir).removeRecursively();
    return done ? 0 : 2;
}

int benchSend(QCoreApplication &app, const QString &host, int port, int mb, const QString &mode)
{
    BenchStream stream(mb, mode);
    QTcpSocket s;
    s.setSocketOption(QAbstractSocket::LowDelayOption, 1);
    QElapsedTimer t;
    double c0 = 0;
    auto pump = [&] {
        while (!stream.atEnd() && s.bytesToWrite() < 512 * 1024)
            s.write(stream.next());
        if (stream.atEnd() && s.bytesToWrite() == 0 && s.state() == QAbstractSocket::ConnectedState) {
            const double secs = t.elapsed() / 1000.0;
            out << QStringLiteral("bench send %1: %2 MB into the kernel in %3 s = %4 MB/s, cpu %5 s\n")
                       .arg(mode).arg(mb).arg(secs, 0, 'f', 3).arg(mb / secs, 0, 'f', 1).arg(cpuSeconds() - c0, 0, 'f', 3);
            out.flush();
            s.disconnectFromHost();
        }
    };
    QObject::connect(&s, &QTcpSocket::connected, &app, [&] { t.start(); c0 = cpuSeconds(); pump(); });
    QObject::connect(&s, &QTcpSocket::bytesWritten, &app, [&](qint64) { pump(); });
    QObject::connect(&s, &QTcpSocket::disconnected, &app, &QCoreApplication::quit);
    QObject::connect(&s, static_cast<void (QAbstractSocket::*)(QAbstractSocket::SocketError)>(&QAbstractSocket::error), &app,
                     [&](QAbstractSocket::SocketError) {
                         out << "socket error " << s.errorString() << "\n";
                         out.flush();
                         app.quit();
                     });
    s.connectToHost(host, quint16(port));
    QTimer::singleShot(150000, &app, &QCoreApplication::quit);
    return app.exec();
}

int benchSink(QCoreApplication &app, int port, int secs, const QString &mode)
{
    QTcpServer server;
    if (!server.listen(QHostAddress::Any, quint16(port))) {
        out << "listen failed: " << server.errorString() << "\n";
        return 1;
    }
    const QString outDir = QString::fromLatin1(BenchOutDir);
    QDir(outDir).removeRecursively();
    QDir().mkpath(outDir);
    const bool raw = mode == QLatin1String("raw");
    SecureChannel chan;
    chan.setKeys(benchKey(3), benchKey(4), benchKey(1), benchKey(2));
    FileSink sink(outDir, QStringLiteral("bench.bin"));
    QByteArray buf;
    qint64 total = 0;         // raw: bytes received; otherwise payload bytes written
    QElapsedTimer t;
    double c0 = 0;
    qint64 lastMs = 0;
    bool reported = false, failed = false;
    auto report = [&](const char *note) {
        if (reported)
            return;
        reported = true;
        const double secs2 = qMax<qint64>(lastMs, 1) / 1000.0;
        out << QStringLiteral("bench sink %1: %2 MB payload in %3 s = %4 MB/s (first to last byte), cpu %5 s%6\n")
                   .arg(mode).arg(total / 1048576.0, 0, 'f', 2).arg(secs2, 0, 'f', 3).arg(total / 1048576.0 / secs2, 0, 'f', 2)
                   .arg(cpuSeconds() - c0, 0, 'f', 3).arg(note);
        out.flush();
        QDir(outDir).removeRecursively();
        QTimer::singleShot(0, &app, &QCoreApplication::quit);
    };
    QObject::connect(&server, &QTcpServer::newConnection, &app, [&] {
        QTcpSocket *s = server.nextPendingConnection();
        if (!sink.open() && !raw)
            out << "cannot open the output file\n";
        QObject::connect(s, &QTcpSocket::readyRead, s, [&, s] {
            if (!t.isValid()) {
                t.start();
                c0 = cpuSeconds();
            }
            const QByteArray d = s->readAll();
            lastMs = t.elapsed();
            if (raw) {
                total += d.size();
                return;
            }
            buf.append(d);
            while (!failed && !reported && buf.size() >= 4) {
                const quint32 len = (quint32(quint8(buf.at(0))) << 24) | (quint32(quint8(buf.at(1))) << 16)
                                    | (quint32(quint8(buf.at(2))) << 8) | quint8(buf.at(3));
                if (len > 5u * 1024 * 1024) {
                    failed = true;
                    report(" (ABORTED: frame too large)");
                    return;
                }
                if (buf.size() < int(4 + len))
                    break;
                QByteArray frame = buf.mid(4, int(len));
                buf.remove(0, int(4 + len));
                QByteArray plain = frame;
                if (mode == QLatin1String("enc") && !chan.decrypt(frame, &plain)) {
                    failed = true;
                    report(" (ABORTED: decrypt failed)");
                    return;
                }
                OfflineFrame f;
                if (!decodeOfflineFrame(plain, &f) || f.type != OfflinePayloadTransfer || !f.hasChunk || f.chunk.offset != total) {
                    failed = true;
                    report(" (ABORTED: bad frame or offset)");
                    return;
                }
                if (!f.chunk.body.isEmpty() && !sink.write(f.chunk.body)) {
                    failed = true;
                    report(" (ABORTED: write failed)");
                    return;
                }
                total += f.chunk.body.size();
                if (f.chunk.flags & ChunkLast) {
                    sink.finish();
                    report("");
                }
            }
        });
        QObject::connect(s, &QTcpSocket::disconnected, s, [&] {
            if (raw)
                report("");
            else if (!reported)
                report(" (ABORTED: connection closed before the last chunk)");
        });
    });
    QTimer::singleShot(secs * 1000, &app, &QCoreApplication::quit);
    const int rc = app.exec();
    if (!reported)
        QDir(outDir).removeRecursively();
    return failed ? 2 : rc;
}

int benchGen(const QString &path, int mb, const QString &mode)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        out << "cannot write " << path << "\n";
        return 1;
    }
    BenchStream stream(mb, mode);
    while (!stream.atEnd())
        f.write(stream.next());
    out << "bench gen " << mode << ": " << f.size() << " bytes in " << path << "\n";
    return 0;
}

int bench(QCoreApplication &app, const QStringList &args)
{
    const QString what = args.value(2);
    const QString usage = QStringLiteral("usage: bt-spike bench loop <MB> [enc] | send <host> <port> <MB> [plain|enc|raw] | "
                                         "sink <port> <seconds> [plain|enc|raw] | gen <file> <MB> [plain|enc]\n");
    auto modeOk = [](const QString &m, bool allowRaw) {
        return m == QLatin1String("plain") || m == QLatin1String("enc") || (allowRaw && m == QLatin1String("raw"));
    };
    if (what == QLatin1String("loop") && args.size() >= 4)
        return benchLoop(app, args.at(3).toInt(), args.value(4) == QLatin1String("enc"));
    if (what == QLatin1String("send") && args.size() >= 6) {
        const QString mode = args.value(6, QStringLiteral("plain"));
        if (modeOk(mode, true) && args.at(5).toInt() > 0)
            return benchSend(app, args.at(3), args.at(4).toInt(), args.at(5).toInt(), mode);
    } else if (what == QLatin1String("sink") && args.size() >= 5) {
        const QString mode = args.value(5, QStringLiteral("plain"));
        if (modeOk(mode, true))
            return benchSink(app, args.at(3).toInt(), args.at(4).toInt(), mode);
    } else if (what == QLatin1String("gen") && args.size() >= 5) {
        const QString mode = args.value(5, QStringLiteral("plain"));
        if (modeOk(mode, false) && args.at(4).toInt() > 0)
            return benchGen(args.at(3), args.at(4).toInt(), mode);
    }
    out << usage;
    return 2;
}

} // namespace

// Spike S-A1 (docs/quickshare-offline-design.md): what does a real Android phone do?
static int btSpike(QCoreApplication &app, const QStringList &args)
{
    using namespace MediaShare::QuickShare;
    const QString mode = args.value(1);
    if (mode == QLatin1String("bench"))
        return bench(app, args);
    const int secs = args.value(mode == "send" ? 4 : 2, mode == "send" ? "90" : "120").toInt();
    if (mode == "send") {
        // bt-spike send <file> [name-substring] [seconds]: find a Quick Share receiver by its BLE
        // advertisement and send over Bluetooth. MEDIASHARE_QS_NO_LAN=1 forces Bluetooth only.
        const QFileInfo fi(args.value(2));
        if (!fi.isFile()) {
            out << "usage: bt-spike send <file> [name-substring]\n";
            return 2;
        }
        const QString want = args.value(3);
        FileItem f;
        f.id = QStringLiteral("1");
        f.name = fi.fileName();
        f.size = fi.size();
        f.path = fi.absoluteFilePath();
        f.mimeType = QMimeDatabase().mimeTypeForFile(fi).name();
        auto *qs = new QuickShareTransport(QStringLiteral("Jolla Media Share"), &app);
        auto sent = std::make_shared<bool>(false);
        QObject::connect(qs, &Transport::peerFound, &app, [qs, f, want, sent, &app](const Peer &p) {
            out << "PEER " << p.name << " (" << p.id << ")\n";
            out.flush();
            if (*sent || (!want.isEmpty() && !p.name.contains(want, Qt::CaseInsensitive)))
                return;
            *sent = true;
            out << "sending " << f.name << " to " << p.name << "\n";
            out.flush();
            TransferSession *s = qs->send(p, QList<FileItem>() << f);
            QObject::connect(s, &TransferSession::stateChanged, &app, [s, &app](TransferSession::State st) {
                out << "state " << st << " " << s->error() << "\n";
                out.flush();
                if (s->isFinished())
                    QTimer::singleShot(500, &app, &QCoreApplication::quit);
            });
        });
        QObject::connect(qs, &QuickShareTransport::pairingCodeReady, &app,
                         [](TransferSession *, const QString &c) { out << "pairing code " << c << "\n"; out.flush(); });
        QObject::connect(qs, &Transport::startFailed, &app, [](const QString &e) { out << "start failed: " << e << "\n"; out.flush(); });
        qs->start();
        auto *t = new QTimer(&app);
        QObject::connect(t, &QTimer::timeout, qs, [qs] { qs->wakePeers(20000); });
        t->start(15000);
    } else if (mode == "receive") {
        // The real transport, auto-accepting, saving to /tmp. MEDIASHARE_QS_NO_LAN=1 forces Bluetooth only.
        auto *qs = new QuickShareTransport(QStringLiteral("Jolla Media Share"), &app);
        qs->setSaveDir(QStringLiteral("/tmp"));
        QObject::connect(qs, &Transport::incomingRequest, &app, [](TransferSession *s) {
            out << "REQUEST from " << s->peer().name << ", " << s->files().size() << " item(s), accepting\n";
            out.flush();
            QObject::connect(s, &TransferSession::stateChanged, s, [s](TransferSession::State st) {
                out << "state " << st << " " << s->error() << "\n";
                out.flush();
            });
            s->accept();
        });
        QObject::connect(qs, &QuickShareTransport::fileReceived, &app,
                         [](TransferSession *, int, const QString &path) { out << "SAVED " << path << "\n"; out.flush(); });
        QObject::connect(qs, &QuickShareTransport::pairingCodeReady, &app,
                         [](TransferSession *, const QString &c) { out << "pairing code " << c << "\n"; out.flush(); });
        QObject::connect(qs, &Transport::startFailed, &app, [](const QString &e) { out << "start failed: " << e << "\n"; out.flush(); });
        QObject::connect(qs, &Transport::started, &app, [qs] { out << "started, endpoint " << qs->endpointId() << "\n"; out.flush(); });
        qs->start();
        // keep advertising for the whole run
        auto *t = new QTimer(&app);
        QObject::connect(t, &QTimer::timeout, qs, [qs] { qs->wakePeers(20000); });
        t->start(15000);
    } else if (mode == "offer") {
        // bt-spike offer [seconds]: ask the add-on for a Wi-Fi Direct group, hold it, release it.
        const int hold = args.value(2, "60").toInt();
        auto *wg = new WifiGroupProvider(&app);
        out << "unavailable: " << (wg->unavailableReason().isEmpty() ? QString("no") : wg->unavailableReason()) << "\n";
        QObject::connect(wg, &UpgradeProvider::ready, &app, [](const UpgradePath &p) {
            out << "OFFER medium " << p.medium << " ssid " << p.ssid << " freq " << p.frequency << " gateway "
                << p.gateway << " port " << p.port << " password " << p.password.size() << " chars\n";
            out.flush();
        });
        QObject::connect(wg, &UpgradeProvider::failed, &app, [](const QString &why) {
            out << "OFFER FAILED " << why << "\n";
            out.flush();
        });
        QObject::connect(wg, &UpgradeProvider::incomingSocket, &app, [](QTcpSocket *s) {
            out << "UPGRADE SOCKET from " << s->peerAddress().toString() << "\n";
            out.flush();
            delete s;
        });
        QString err;
        if (!wg->offer(&err)) {
            out << "OFFER FAILED " << err << "\n";
            return 1;
        }
        out.flush();
        QTimer::singleShot(hold * 1000, &app, [wg, &app] {
            wg->stop();
            out << "released\n";
            out.flush();
            QTimer::singleShot(1000, &app, &QCoreApplication::quit);
        });
        return app.exec();
    } else if (mode == "listen") {
        auto *bt = new BluezRfcommMedium(&app);
        out << "bluetooth: " << (bt->unavailableReason().isEmpty() ? QString("usable") : bt->unavailableReason())
            << "  uuid " << quickShareRfcommUuid() << "\n";
        QString err;
        Advertisement ad;
        if (!bt->startAdvertising(ad, &err)) {
            out << "register failed: " << err << "\n";
            return 1;
        }
        out << "profile registered, waiting for an RFCOMM connection\n";
        // Advertise 0xFE2C so Android sees us, and log whatever it does.
        BleAdvertiser *adv = createBleAdvertiser(&app);
        QString aerr;
        out << "ble advertise: " << (adv->start(quickShareWakeServiceData(), &aerr) ? QString("started") : aerr) << "\n";
        out.flush();
        QObject::connect(bt, &Medium::incomingLink, &app, [](QIODevice *dev, const QString &remote) {
            out << "INCOMING from " << remote << "\n";
            out.flush();
            auto *l = static_cast<FdLink *>(dev);
            QObject::connect(l, &QIODevice::readyRead, l, [l] {
                const QByteArray d = l->readAll();
                out << "RX " << d.size() << " bytes: " << d.left(96).toHex() << "\n";
                out.flush();
            });
            QObject::connect(l, &QAbstractSocket::disconnected, l, [] { out << "link closed\n"; out.flush(); });
        });
    } else if (mode == "scan") {
        BleScanner *sc = createBleScanner(&app);
        QString err;
        if (!sc->start(&err)) {
            out << "scan failed: " << err << "\n";
            return 1;
        }
        out << "scanning for 0xFE2C service data\n";
        out.flush();
        QObject::connect(sc, &BleScanner::nearbyAdvertSeen, &app, [](const QString &addr, const QByteArray &d) {
            BleAdvert a;
            const bool ok = parseBleAdvertisement(d, &a);
            out << "FEF3 " << addr << " len " << d.size() << " parsed " << ok;
            if (ok)
                out << " id " << a.endpointId << " name '" << a.name << "' bt " << a.btAddress;
            out << "\n";
            out.flush();
        });
        QObject::connect(sc, &BleScanner::nearbyDeviceSeen, &app, [](const QString &addr, const QByteArray &d) {
            out << "SEEN " << addr << " len " << d.size() << " data " << d.toHex() << "\n";
            out.flush();
        });
    } else {
        out << "usage: mediashare-cli bt-spike listen|scan [seconds]\n";
        return 2;
    }
    QTimer::singleShot(secs * 1000, &app, &QCoreApplication::quit);
    return app.exec();
}

static void printPeers(TransportManager &m)
{
    for (const MergedPeer &p : m.registry()->peers())
        out << p.name << "  " << p.addresses.join(",") << "  [" << p.protocols.join(",") << "]\n";
    out.flush();
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments().mid(1);
    if (!args.isEmpty() && args[0] == "bt-spike")
        return btSpike(app, args);
    if (args.isEmpty() || (args[0] != "list" && args[0] != "send")) {
        out << "usage: mediashare-cli list [seconds] | send <name-or-ip> <file...>\n";
        return 2;
    }

    TransportManager manager;
    auto *ls = new LocalSendTransport(QStringLiteral("Media Share CLI"));
    // Not listening; only the persistent certificate (app data dir), which the official
    // apps require as TLS client certificate.
    ls->setIdentitySource(new LocalSend::ReceiveServer(&app));
    manager.addTransport(ls);
    // The CLI has no system-bus add-on client: AirDrop reports "missing-addon".
    manager.addTransport(new AirDropTransport(nullptr));
    manager.setProtocolEnabled("localsend", true);
    manager.setProtocolEnabled("airdrop", true);
    for (const QString &id : manager.protocolIds())
        out << id << ": state " << manager.state(id) << " " << manager.reason(id) << "\n";
    out.flush();

    if (args[0] == "list") {
        const int secs = args.value(1, "5").toInt();
        QTimer::singleShot(secs * 1000, &app, [&] { printPeers(manager); app.quit(); });
        return app.exec();
    }

    if (args.size() < 3) {
        out << "send needs a target and at least one file\n";
        return 2;
    }
    const QString target = args[1];
    QList<FileItem> files;
    int n = 0;
    for (const QString &path : args.mid(2)) {
        QFileInfo fi(path);
        if (!fi.isFile()) {
            out << "not a file: " << path << "\n";
            return 2;
        }
        FileItem f;
        f.id = QString::number(++n);
        f.name = fi.fileName();
        f.size = fi.size();
        f.path = fi.absoluteFilePath();
        f.mimeType = QMimeDatabase().mimeTypeForFile(fi).name();
        files << f;
    }
    QHostAddress ip(target);
    if (!ip.isNull())
        ls->addAddress(ip);

    int exitCode = 1;
    TransferSession *session = nullptr;
    auto trySend = [&] {
        if (session)
            return;
        for (const MergedPeer &p : manager.registry()->peers()) {
            if (p.name.contains(target, Qt::CaseInsensitive) || p.addresses.contains(target)) {
                out << "sending to " << p.name << "\n";
                out.flush();
                session = manager.send(p.id, files);
                QObject::connect(session, &TransferSession::progress, [](qint64 d, qint64 t) {
                    out << "\r" << d << "/" << t << " bytes" << flush;
                });
                QObject::connect(session, &TransferSession::stateChanged,
                                 [&](TransferSession::State s) {
                    out << "\nstate " << s << " " << session->error() << "\n";
                    out.flush();
                    if (session->isFinished()) {
                        exitCode = s == TransferSession::Done ? 0 : 1;
                        app.quit();
                    }
                });
                return;
            }
        }
    };
    QObject::connect(manager.registry(), &PeerRegistry::peerAdded, trySend);
    QObject::connect(manager.registry(), &PeerRegistry::peerChanged, trySend);
    QTimer::singleShot(30000, &app, [&] {
        if (!session) {
            out << "peer not found\n";
            out.flush();
            app.quit();
        }
    });
    app.exec();
    return exitCode;
}
