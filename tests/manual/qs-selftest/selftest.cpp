#include "connection.h"
#include "mdns.h"
#include "lanmedium.h"
#include "messages.h"
#include "pb.h"
#include "quicksharetransport.h"
#include "ukey2.h"
#include "blez.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <cstdio>

using namespace MediaShare;
using namespace MediaShare::QuickShare;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static void testHkdf()
{
    // RFC 5869 test case 1
    QByteArray ikm(22, char(0x0b));
    QByteArray salt = QByteArray::fromHex("000102030405060708090a0b0c");
    QByteArray info = QByteArray::fromHex("f0f1f2f3f4f5f6f7f8f9");
    QByteArray okm = hkdfSha256(ikm, salt, info, 42);
    CHECK(okm.toHex() == "3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865");
}

static void testFraming()
{
    PbWriter w; w.int64(1, -5); w.string(2, "hi"); w.boolean(3, true);
    PbReader r(w.data());
    CHECK(r.next() && r.int64() == -5);
    CHECK(r.next() && r.string() == "hi");
    CHECK(r.next() && r.boolean());
    CHECK(!r.next() && r.ok());
    PbReader bad(QByteArray("\x0a\xff", 2));
    CHECK(!bad.next() && !bad.ok());

    OfflineFrame f;
    CHECK(decodeOfflineFrame(encodeConnectionRequest("abcd", "Phone", encodeEndpointInfo("Phone", 1)), &f));
    CHECK(f.type == OfflineConnectionRequest && f.endpointId == "abcd");
    QString n; int t; bool hn;
    CHECK(decodeEndpointInfo(f.endpointInfo, &n, &t, &hn) && n == "Phone" && t == 1 && hn);
    CHECK(decodeOfflineFrame(encodeConnectionResponse(true), &f) && f.response == ResponseAccept);
    PayloadHeader h; h.id = -123456789012345LL; h.type = PayloadFile; h.totalSize = 99; h.fileName = "a.bin";
    PayloadChunk c; c.flags = 1; c.offset = 7; c.body = "xyz";
    CHECK(decodeOfflineFrame(encodePayloadTransfer(h, c), &f));
    CHECK(f.type == OfflinePayloadTransfer && f.header.id == h.id && f.header.fileName == "a.bin"
          && f.chunk.offset == 7 && f.chunk.body == "xyz" && f.chunk.flags == 1);
    CHECK(decodeOfflineFrame(encodeKeepAlive(true), &f) && f.type == OfflineKeepAlive && f.ack);
    SharedFile sf; sf.name = "p.jpg"; sf.kind = FileImage; sf.payloadId = 42; sf.size = 1000; sf.mimeType = "image/jpeg";
    SharedText st; st.title = "link"; st.kind = TextUrl; st.payloadId = 43; st.size = 10;
    SharingFrame s;
    CHECK(decodeSharingFrame(encodeIntroduction({sf}, {st}), &s));
    CHECK(s.type == SharingIntroduction && s.files.size() == 1 && s.files[0].name == "p.jpg" && s.files[0].payloadId == 42
          && s.texts.size() == 1 && s.texts[0].kind == TextUrl);
    CHECK(decodeSharingFrame(encodeSharingResponse(StatusAccept), &s) && s.status == StatusAccept);
    CHECK(decodeSharingFrame(encodePairedKeyResult(PairedUnable), &s) && s.pairedStatus == PairedUnable);
}

static void testUkey2()
{
    Ukey2 client(Ukey2::Client), server(Ukey2::Server);
    QByteArray init = client.clientInit();
    CHECK(!init.isEmpty());
    QByteArray sinit = server.serverHandleClientInit(init);
    CHECK(!sinit.isEmpty());
    QByteArray cfin = client.clientHandleServerInit(sinit);
    CHECK(!cfin.isEmpty());
    CHECK(server.serverHandleClientFinish(cfin));
    CHECK(client.isComplete() && server.isComplete());
    CHECK(client.authString() == server.authString() && client.authString().size() == 32);
    CHECK(client.pairingCode() == server.pairingCode() && client.pairingCode().size() == 4);
    printf("  pairing code %s\n", qPrintable(client.pairingCode()));

    SecureChannel c = client.channel(), s = server.channel();
    for (int i = 0; i < 3; ++i) {
        QByteArray plain = encodeKeepAlive(false) + QByteArray(i * 1000, 'x');
        QByteArray enc = c.encrypt(plain), out;
        CHECK(s.decrypt(enc, &out) && out == plain);
        QByteArray enc2 = s.encrypt(plain), out2;
        CHECK(c.decrypt(enc2, &out2) && out2 == plain);
    }
    // tamper
    QByteArray enc = c.encrypt("hello"), out;
    QByteArray bad = enc; bad[bad.size() - 3] = char(bad[bad.size() - 3] ^ 1);
    CHECK(!s.decrypt(bad, &out));
    // replay of an old sequence number
    SecureChannel c2 = client.channel(), s2 = server.channel();
    QByteArray e1 = c2.encrypt("a");
    CHECK(s2.decrypt(e1, &out));
    CHECK(!s2.decrypt(e1, &out));
    // wrong commitment: swap in a different client finish
    Ukey2 c3(Ukey2::Client), s3(Ukey2::Server), c4(Ukey2::Client);
    QByteArray i3 = c3.clientInit(); QByteArray si3 = s3.serverHandleClientInit(i3);
    c4.clientInit(); QByteArray fin4 = c4.clientHandleServerInit(si3);   // other key, other init
    CHECK(!s3.serverHandleClientFinish(fin4));
    // bad next protocol / version rejected
    PbWriter badInit; badInit.int32(1, 2); badInit.bytes(2, QByteArray(32, 'r'));
    PbWriter m; m.varint(1, 2); m.bytes(2, badInit.data());
    Ukey2 s5(Ukey2::Server);
    CHECK(s5.serverHandleClientInit(m.data()).isEmpty() && s5.alertType() == 100);
    CHECK(Ukey2::pinFromAuthString(QByteArray(32, '\0')) == "0000");
}

static void testMdns()
{
    Mdns::Service s;
    s.instance = LanMedium::instanceName("aB3x");
    s.type = LanMedium::serviceType();
    s.host = "qs-ab3x"; s.port = 53318;
    s.txt << "n=AAAA";
    CHECK(LanMedium::endpointIdFromInstance(s.instance) == "aB3x");
    CHECK(LanMedium::endpointIdFromInstance("garbage").isEmpty());
    printf("  instance %s\n", qPrintable(s.instance));
    DnsMessage m = Mdns::buildAnnouncement(s, {QHostAddress("192.168.1.5")}, false);
    QByteArray wire = encodeDnsMessage(m);
    DnsMessage d;
    CHECK(decodeDnsMessage(wire, &d));
    CHECK(d.isResponse() && d.answers.size() == 1 && d.additionals.size() == 3);
    CHECK(d.answers[0].type == DnsPtr && d.answers[0].target == s.instance + "._FC9F5ED42C8A._tcp.local");
    CHECK(d.additionals[0].type == DnsSrv && d.additionals[0].port == 53318 && d.additionals[0].target == "qs-ab3x.local");
    CHECK(d.additionals[1].type == DnsTxt && d.additionals[1].txt.value(0) == "n=AAAA");
    CHECK(d.additionals[2].type == DnsA && d.additionals[2].address == QHostAddress("192.168.1.5"));
    DnsMessage q = Mdns::buildQuery("_FC9F5ED42C8A._tcp.local");
    CHECK(decodeDnsMessage(encodeDnsMessage(q), &d) && !d.isResponse() && d.questions.size() == 1 && d.questions[0].type == DnsPtr);
    // compression pointer: question name "a.local", answer name points to offset 12
    QByteArray p = QByteArray::fromHex("000084000001000100000000") + QByteArray::fromHex("016105") + "local" + QByteArray::fromHex("00" "000c0001")
        + QByteArray::fromHex("c00c" "000c0001" "00000078" "0006" "03626172c00c");
    CHECK(decodeDnsMessage(p, &d) && d.answers.size() == 1 && d.answers[0].name == "a.local" && d.answers[0].target == "bar.a.local");
    // loop and truncation must not hang or crash
    QByteArray loop = QByteArray::fromHex("000000000001000000000000c00c0001" "0001");
    CHECK(!decodeDnsMessage(loop, &d));
    for (int i = 0; i < wire.size(); ++i)
        decodeDnsMessage(wire.left(i), &d);
    // goodbye
    DnsMessage g = Mdns::buildAnnouncement(s, {}, true);
    CHECK(g.answers[0].ttl == 0);
}

struct E2E {
    QTemporaryDir src, dst;
    QString codeRx, codeTx;
};

static void testEndToEnd()
{
    QTemporaryDir src, dst;
    QByteArray big(1500000, 0);
    for (int i = 0; i < big.size(); ++i) big[i] = char((i * 31 + i / 7) & 0xff);
    QFile f1(src.path() + "/big.bin"); f1.open(QIODevice::WriteOnly); f1.write(big); f1.close();
    QFile f2(src.path() + "/empty.txt"); f2.open(QIODevice::WriteOnly); f2.close();
    QFile f3(src.path() + "/small.jpg"); f3.open(QIODevice::WriteOnly); f3.write("jpegdata"); f3.close();

    QTcpServer server;
    CHECK(server.listen(QHostAddress::LocalHost, 0));
    ConnectionConfig rxCfg;
    rxCfg.endpointId = "RxRx"; rxCfg.deviceName = "Receiver"; rxCfg.saveDir = dst.path();
    TransferSession *rxSession = nullptr;
    Connection *rxConn = nullptr;
    QString rxCode, txCode;
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        rxConn = new Connection(Connection::Receiver, server.nextPendingConnection(), rxCfg);
        QObject::connect(rxConn, &Connection::incomingSession, [&](TransferSession *s) {
            rxSession = s;
            rxCode = s->property("pairingCode").toString();
            QTimer::singleShot(50, [s] { s->accept(); });
        });
    });
    ConnectionConfig txCfg;
    txCfg.endpointId = "TxTx"; txCfg.deviceName = "Sender";
    QList<FileItem> items;
    FileItem a; a.name = "big.bin"; a.path = src.path() + "/big.bin"; a.size = big.size(); items << a;
    FileItem b; b.name = "empty.txt"; b.path = src.path() + "/empty.txt"; b.size = 0; items << b;
    FileItem c; c.name = "small.jpg"; c.path = src.path() + "/small.jpg"; c.size = 8; c.mimeType = "image/jpeg"; items << c;
    FileItem t; t.name = "note"; t.path = "hello \xc3\xa9 world"; t.size = 14; t.mimeType = TextMimePlain; items << t;
    FileItem u; u.name = "example.org"; u.path = "https://example.org/x"; u.size = 21; u.mimeType = TextMimeUrl; items << u;
    Peer peer; peer.id = "quickshare:RxRx"; peer.name = "Receiver";
    auto *sock = new QTcpSocket;
    sock->connectToHost(QHostAddress::LocalHost, server.serverPort());
    auto *txConn = new Connection(Connection::Sender, sock, txCfg);
    TransferSession tx(TransferSession::Send, peer, items);
    QObject::connect(txConn, &Connection::pairingCode, [&](TransferSession *, const QString &code) { txCode = code; });
    QList<QVariantMap> texts;
    txConn->startSend(&tx);
    QEventLoop loop;
    QTimer timeout; timeout.setSingleShot(true); timeout.start(20000);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(&tx, &TransferSession::stateChanged, [&](TransferSession::State s) {
        if (s >= TransferSession::Done) QTimer::singleShot(300, &loop, &QEventLoop::quit);
    });
    loop.exec();
    printf("  tx state %d err '%s'; rx state %d codes %s/%s\n", int(tx.state()), qPrintable(tx.error()),
           rxSession ? int(rxSession->state()) : -1, qPrintable(txCode), qPrintable(rxCode));
    CHECK(tx.state() == TransferSession::Done);
    CHECK(rxSession && rxSession->state() == TransferSession::Done);
    CHECK(!rxCode.isEmpty() && rxCode == txCode);
    QFile r1(dst.path() + "/big.bin"); CHECK(r1.open(QIODevice::ReadOnly) && r1.readAll() == big);
    QFile r2(dst.path() + "/empty.txt"); CHECK(r2.open(QIODevice::ReadOnly) && r2.size() == 0);
    QFile r3(dst.path() + "/small.jpg"); CHECK(r3.open(QIODevice::ReadOnly) && r3.readAll() == "jpegdata");
    if (rxSession) {
        QVariantList rt = rxSession->property("receivedTexts").toList();
        CHECK(rt.size() == 2);
        if (rt.size() == 2) {
            CHECK(rt[0].toMap()["text"].toString() == QString::fromUtf8("hello \xc3\xa9 world"));
            CHECK(rt[1].toMap()["text"].toString() == "https://example.org/x" && rt[1].toMap()["kind"].toInt() == TextUrl);
        }
        CHECK(QDir(dst.path()).entryList(QDir::Files).filter(".part").isEmpty());
    }
    delete txConn;
    delete rxConn;
}

static void testReject()
{
    QTemporaryDir src, dst;
    QFile f1(src.path() + "/x.bin"); f1.open(QIODevice::WriteOnly); f1.write("abc"); f1.close();
    QTcpServer server; server.listen(QHostAddress::LocalHost, 0);
    ConnectionConfig rxCfg; rxCfg.endpointId = "RxRx"; rxCfg.deviceName = "R"; rxCfg.saveDir = dst.path();
    Connection *rxConn = nullptr;
    TransferSession *rxS = nullptr;
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        rxConn = new Connection(Connection::Receiver, server.nextPendingConnection(), rxCfg);
        QObject::connect(rxConn, &Connection::incomingSession, [&](TransferSession *s) { rxS = s; QTimer::singleShot(20, [s] { s->reject(); }); });
    });
    ConnectionConfig txCfg; txCfg.endpointId = "TxTx"; txCfg.deviceName = "S";
    FileItem a; a.name = "x.bin"; a.path = src.path() + "/x.bin"; a.size = 3;
    Peer peer; peer.id = "p";
    auto *sock = new QTcpSocket; sock->connectToHost(QHostAddress::LocalHost, server.serverPort());
    auto *txConn = new Connection(Connection::Sender, sock, txCfg);
    TransferSession tx(TransferSession::Send, peer, {a});
    txConn->startSend(&tx);
    QEventLoop loop; QTimer to; to.setSingleShot(true); to.start(10000);
    QObject::connect(&to, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(&tx, &TransferSession::stateChanged, [&](TransferSession::State s) { if (s >= TransferSession::Done) loop.quit(); });
    loop.exec();
    CHECK(tx.state() == TransferSession::Rejected);
    CHECK(rxS && rxS->state() == TransferSession::Rejected);
    CHECK(QDir(dst.path()).entryList(QDir::Files).isEmpty());
    delete txConn; delete rxConn;
}

static void testProbeAndFeatures()
{
    QuickShareTransport t("Test");
    t.setBleBackends(new NoOpBleAdvertiser("Bluetooth advertising not supported"), new NoOpBleScanner("no scan"));
    Availability a = t.probe();
    printf("  probe state %d code '%s' text '%s'\n", int(a.state), qPrintable(a.reasonCode), qPrintable(a.reasonText));
    CHECK(a.state != Availability::Available);
    for (const auto &f : t.features())
        printf("  feature %-24s %s %s\n", qPrintable(f.id), f.available ? "yes" : "no ", qPrintable(f.reason));
    CHECK(t.ports().size() == 2 && t.ports()[0].port == 53318 && t.ports()[1].port == 5353);
    QString why;
    QString p = findLeAdvertisingAdapter(&why);
    printf("  bluez adapter '%s' (%s)\n", qPrintable(p), qPrintable(why));
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    testHkdf(); testFraming(); testUkey2(); testMdns();
    testEndToEnd(); testReject(); testProbeAndFeatures();
    printf(failures ? "FAILURES: %d\n" : "ALL OK\n", failures);
    return failures ? 1 : 0;
}
