// Offline checks for the Bluetooth link plumbing: FdLink over a socketpair, a full Quick Share
// sender to receiver transfer over it, the RFCOMM service UUID, and transport availability.
#include "bleadvert.h"
#include "bluezrfcomm.h"
#include "btconnectable.h"
#include "connection.h"
#include "fdlink.h"
#include "messages.h"
#include "quicksharetransport.h"
#include "ukey2.h"

#include <QCoreApplication>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <sys/socket.h>

using namespace MediaShare;
using namespace MediaShare::QuickShare;

class TestQuickShareFdLink : public QObject
{
    Q_OBJECT
private slots:
    void uuid()
    {
        QCOMPARE(quickShareRfcommUuid(), QStringLiteral("a82efa21-ae5c-3dde-9bbc-f16da7b16c5a"));
    }

    void devicePath()
    {
        QCOMPARE(bluezDevicePath(QStringLiteral("/org/bluez/hci1"), QStringLiteral("aa:bb:cc:dd:ee:0f")),
                 QStringLiteral("/org/bluez/hci1/dev_AA_BB_CC_DD_EE_0F"));
    }

    // Captured from an Android phone on 2026-11-20, device name replaced by a placeholder of equal length.
    void parseAndroidAdvert()
    {
        const QByteArray hex = "48fc9f5e0000003023fc9f5e314947581f2252c36a9f46caf1939dfec9ac5f4296a30d"
                               "546573742070686f6e65203031" "2cbeeb4bb1110000";
        BleAdvert a;
        QVERIFY(parseBleAdvertisement(QByteArray::fromHex(hex), &a));
        QCOMPARE(a.endpointId, QStringLiteral("1IGX"));
        QCOMPARE(a.name, QStringLiteral("Test phone 01"));
        QCOMPARE(a.deviceType, 1);
        QCOMPARE(a.btAddress, QStringLiteral("2C:BE:EB:4B:B1:11"));
    }

    void buildThenParse()
    {
        const QByteArray d = buildBleAdvertisement(QStringLiteral("AbC1"), QStringLiteral("Jolla"), 1,
                                                   QStringLiteral("50:56:a8:06:00:4e"));
        BleAdvert a;
        QVERIFY(parseBleAdvertisement(d, &a));
        QCOMPARE(a.endpointId, QStringLiteral("AbC1"));
        QCOMPARE(a.name, QStringLiteral("Jolla"));
        QCOMPARE(a.btAddress, QStringLiteral("50:56:A8:06:00:4E"));
        QVERIFY(!parseBleAdvertisement(d.left(20), &a));
        QVERIFY(!parseBleAdvertisement(QByteArray("garbage garbage"), &a));
    }

    void sdpRequestAndResponse()
    {
        const QByteArray uuid = uuidBytes(quickShareRfcommUuid());
        QCOMPARE(uuid.size(), 16);
        QCOMPARE(uuid.left(4).toHex(), QByteArray("a82efa21"));
        const QByteArray req = sdpSearchRequest(7, uuid, QByteArray());
        QCOMPARE(quint8(req.at(0)), quint8(0x06));
        QCOMPARE(req.mid(1, 2).toHex(), QByteArray("0007"));
        QCOMPARE(int((quint8(req.at(3)) << 8) | quint8(req.at(4))), req.size() - 5);
        QVERIFY(req.contains(uuid));
        QCOMPARE(quint8(req.at(req.size() - 1)), quint8(0));

        // A record: attribute 0x0004 = DES{ DES{UUID16 L2CAP}, DES{UUID16 RFCOMM, uint8 5} }.
        QByteArray rec = QByteArray::fromHex("3515" "0900" "04" "350c" "3503" "190100" "3505" "190003" "0805");
        QByteArray body = QByteArray::fromHex("35") + char(rec.size()) + rec;      // one record
        QByteArray lists = QByteArray::fromHex("35") + char(body.size()) + body;
        QByteArray pdu;
        pdu.append(char(0x07));
        pdu.append(QByteArray::fromHex("0003"));
        const int plen = 2 + lists.size() + 1;
        pdu.append(char(plen >> 8)); pdu.append(char(plen));
        pdu.append(char(lists.size() >> 8)); pdu.append(char(lists.size()));
        pdu.append(lists);
        pdu.append(char(0));
        QByteArray attrs, cont;
        QVERIFY(sdpParseResponse(pdu, 3, &attrs, &cont));
        QVERIFY(cont.isEmpty());
        QCOMPARE(sdpRfcommChannel(attrs), 5);
        QByteArray a2, c2;
        QVERIFY(!sdpParseResponse(pdu, 4, &a2, &c2));              // wrong transaction id
        QVERIFY(!sdpParseResponse(pdu.left(6), 3, &a2, &c2));      // truncated
        QCOMPARE(sdpRfcommChannel(QByteArray::fromHex("190100")), 0);
    }

    void btHelperProbe()
    {
        QVERIFY(btConnectableReasonFromProbe("{\"apiVersion\":1,\"available\":true}").isEmpty());
        QVERIFY(btConnectableReasonFromProbe("{\"apiVersion\":1,\"available\":false,\"reasonText\":\"no Bluetooth adapter\"}")
                    .contains(QStringLiteral("no Bluetooth adapter")));
        QVERIFY(btConnectableReasonFromProbe("{\"apiVersion\":2,\"available\":true}").isEmpty());
        QVERIFY(btConnectableReasonFromProbe("{\"apiVersion\":4,\"available\":true}").isEmpty());
        QVERIFY(!btConnectableReasonFromProbe("{\"apiVersion\":2,\"available\":true}", 3).isEmpty());
        QVERIFY(btConnectableReasonFromProbe("{\"apiVersion\":3,\"available\":true}", 3).isEmpty());
        QVERIFY(!btConnectableReasonFromProbe("{\"apiVersion\":0,\"available\":true}").isEmpty());
        QVERIFY(!btConnectableReasonFromProbe("not json").isEmpty());
    }

    void bytesBothWays()
    {
        int sv[2];
        QCOMPARE(socketpair(AF_UNIX, SOCK_STREAM, 0, sv), 0);
        FdLink a, b;
        QCOMPARE(a.state(), QAbstractSocket::ConnectingState);
        QSignalSpy connected(&a, &FdLink::connected);
        QVERIFY(a.attachFd(sv[0]));
        QVERIFY(b.attachFd(sv[1]));
        QCOMPARE(connected.count(), 1);
        QCOMPARE(a.state(), QAbstractSocket::ConnectedState);

        QByteArray big(300000, 'x');
        for (int i = 0; i < big.size(); ++i)
            big[i] = char(i * 31);
        a.write(big);
        a.write("tail");
        QByteArray got;
        QTRY_VERIFY_WITH_TIMEOUT((got.append(b.readAll()), got.size() >= big.size() + 4), 5000);
        QCOMPARE(got, big + "tail");
        QCOMPARE(a.bytesToWrite(), qint64(0));

        QSignalSpy gone(&a, &FdLink::disconnected);
        b.write("bye");
        b.disconnectFromHost();
        QTRY_COMPARE_WITH_TIMEOUT(gone.count(), 1, 3000);
        QCOMPARE(a.readAll(), QByteArray("bye"));
        QCOMPARE(a.state(), QAbstractSocket::UnconnectedState);
        QCOMPARE(b.state(), QAbstractSocket::UnconnectedState);
    }

    void failedConnect()
    {
        FdLink l;
        QSignalSpy err(&l, SIGNAL(error(QAbstractSocket::SocketError)));
        QSignalSpy gone(&l, &FdLink::disconnected);
        l.failConnect(QStringLiteral("nope"));
        QCOMPARE(err.count(), 1);
        QCOMPARE(gone.count(), 1);
        QCOMPARE(l.errorString(), QStringLiteral("nope"));
    }

    // The whole Quick Share protocol (UKEY2, introduction, accept, file payload) over a non-TCP stream.
    void transferOverStream()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString src = dir.path() + QStringLiteral("/in.bin");
        QByteArray content(200000, 0);
        for (int i = 0; i < content.size(); ++i)
            content[i] = char(i * 7 + 3);
        QFile f(src);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(content);
        f.close();
        QDir().mkpath(dir.path() + QStringLiteral("/out"));

        int sv[2];
        QCOMPARE(socketpair(AF_UNIX, SOCK_STREAM, 0, sv), 0);
        auto *sl = new FdLink;
        auto *rl = new FdLink;
        sl->attachFd(sv[0]);
        rl->attachFd(sv[1]);

        ConnectionConfig rc;
        rc.endpointId = QStringLiteral("RCV1");
        rc.deviceName = QStringLiteral("Receiver");
        rc.saveDir = dir.path() + QStringLiteral("/out");
        rc.medium = QStringLiteral("bluetooth");
        ConnectionConfig sc = rc;
        sc.endpointId = QStringLiteral("SND1");
        sc.deviceName = QStringLiteral("Sender");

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

        QTRY_VERIFY_WITH_TIMEOUT(session.isFinished(), 20000);
        QCOMPARE(session.state(), TransferSession::Done);
        QCOMPARE(got.count(), 1);
        QFile out(got.at(0).at(2).toString());
        QVERIFY(out.open(QIODevice::ReadOnly));
        QCOMPARE(out.readAll(), content);
    }

    void introductionRejectsSizeOverflow()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        int sv[2];
        QCOMPARE(socketpair(AF_UNIX, SOCK_STREAM, 0, sv), 0);
        FdLink peer;
        auto *rl = new FdLink;
        QVERIFY(peer.attachFd(sv[0]));
        QVERIFY(rl->attachFd(sv[1]));

        ConnectionConfig rc;
        rc.endpointId = QStringLiteral("RCV1");
        rc.deviceName = QStringLiteral("Receiver");
        rc.saveDir = dir.path();
        Connection receiver(Connection::Receiver, rl, rc);
        QSignalSpy incoming(&receiver, &Connection::incomingSession);
        QSignalSpy closed(&receiver, &Connection::closed);

        auto writeFrame = [&peer](const QByteArray &body) {
            const quint32 n = quint32(body.size());
            QByteArray hdr(4, 0);
            hdr[0] = char(n >> 24);
            hdr[1] = char(n >> 16);
            hdr[2] = char(n >> 8);
            hdr[3] = char(n);
            peer.write(hdr);
            peer.write(body);
        };
        QByteArray rxBuf;
        auto readFrame = [&peer, &rxBuf]() -> QByteArray {
            for (int i = 0; i < 100; ++i) {
                rxBuf.append(peer.readAll());
                if (rxBuf.size() >= 4) {
                    const int len = (quint8(rxBuf.at(0)) << 24) | (quint8(rxBuf.at(1)) << 16)
                                    | (quint8(rxBuf.at(2)) << 8) | quint8(rxBuf.at(3));
                    if (rxBuf.size() >= 4 + len) {
                        const QByteArray f = rxBuf.mid(4, len);
                        rxBuf.remove(0, 4 + len);
                        return f;
                    }
                }
                QTest::qWait(10);
            }
            return QByteArray();
        };

        writeFrame(encodeConnectionRequest(QStringLiteral("ATTK"), QStringLiteral("Peer"),
                                           encodeEndpointInfo(QStringLiteral("Peer"), DevicePhone)));
        Ukey2 client(Ukey2::Client);
        writeFrame(client.clientInit());
        const QByteArray serverInit = readFrame();
        QVERIFY(!serverInit.isEmpty());
        const QByteArray finish = client.clientHandleServerInit(serverInit);
        QVERIFY(!finish.isEmpty());
        writeFrame(finish);
        writeFrame(encodeConnectionResponse(true));
        QVERIFY(!readFrame().isEmpty()); // receiver's ConnectionResponse

        SecureChannel ch = client.channel();
        SharedFile sf1, sf2;
        sf1.payloadId = 10;
        sf1.name = QStringLiteral("a.bin");
        sf1.size = 0x5000000000000000LL;
        sf2.payloadId = 11;
        sf2.name = QStringLiteral("b.bin");
        sf2.size = 0x5000000000000000LL; // signed sum would overflow qint64
        const QByteArray intro = encodeIntroduction(QList<SharedFile>() << sf1 << sf2);

        PayloadHeader ph;
        ph.id = 1;
        ph.type = PayloadBytes;
        ph.totalSize = intro.size();
        PayloadChunk pc;
        pc.flags = ChunkLast;
        pc.offset = 0;
        pc.body = intro;
        writeFrame(ch.encrypt(encodePayloadTransfer(ph, pc)));

        QTRY_COMPARE_WITH_TIMEOUT(closed.count(), 1, 5000);
        QCOMPARE(incoming.count(), 0);
    }
};

QTEST_MAIN(TestQuickShareFdLink)
#include "test_quickshare_fdlink.moc"
