// Mock-driven tests for AirDropTransport: the add-on API is faked in-process, so
// these run with no radio, no D-Bus and no hardware. They cover the state-machine
// mapping the handoff calls for: availability/probe, discovery, send (accept,
// decline, progress, cancel), incoming offer (accept, reject), and settling of
// sessions and peers when the add-on errors or stops.

#include "airdropbackend.h"
#include "airdroptransport.h"
#include "transfersession.h"
#include "transportmanager.h"
#include "types.h"

#include <QtTest>

using namespace MediaShare;

// A fake add-on the test drives directly. It records calls and exposes emit*
// helpers to push the signals the real add-on would send.
class FakeBackend : public AirDropBackend
{
public:
    Probe probeResult;
    int startCount = 0;
    int stopCount = 0;
    StartOptions lastStart;
    bool receiveEnabled = false;
    QString receiveSaveDir;
    QString lastSendName;
    QStringList lastSendFiles;
    QString nextSessionId = QStringLiteral("s1");
    QString lastToken;
    int sendCount = 0;
    QString acceptedId, acceptedDir, rejectedId, cancelledId;

    Probe probe() override { return probeResult; }
    void start(const StartOptions &o) override { ++startCount; lastStart = o; receiveEnabled = o.receive; }
    void stop() override { ++stopCount; }
    void setReceive(bool e, const QString &d) override { receiveEnabled = e; receiveSaveDir = d; }
    QString send(const QString &name, const QStringList &files) override
    {
        lastSendName = name;
        lastSendFiles = files;
        lastToken = QStringLiteral("tok%1").arg(++sendCount);
        return lastToken;
    }
    // The add-on named the session (the D-Bus Send reply). Tests call this right after
    // t.send() for the usual quick reply, or later to model a slow Send.
    void completeSend(const QString &id = QString())
    { emit sendStarted(lastToken, id.isEmpty() ? nextSessionId : id); }
    void failSend(const QString &err) { emit sendFailed(lastToken, err); }
    void accept(const QString &id, const QString &dir) override { acceptedId = id; acceptedDir = dir; }
    void reject(const QString &id) override { rejectedId = id; }
    void cancel(const QString &id) override { cancelledId = id; }

    void pushState(const QString &s, const QString &c = QString(), const QString &t = QString())
    { emit stateChanged(s, c, t); }
    void pushPeerFound(const Peer &p) { emit peerFound(p); }
    void pushPeerLost(const QString &id) { emit peerLost(id); }
    void pushOffer(const QString &id, const QString &name, const QString &model,
                   const QList<OfferedFile> &files)
    { emit incomingOffer(id, name, model, files); }
    void pushProgress(const QString &id, qint64 d, qint64 t) { emit progress(id, d, t); }
    void pushEnded(const QString &id, const QString &result, const QString &err = QString())
    { emit sessionEnded(id, result, QString(), err); }
};

static FileItem file(const QString &name, qint64 size, const QString &path = QString())
{
    FileItem f;
    f.name = name;
    f.size = size;
    f.path = path.isEmpty() ? QStringLiteral("/tmp/") + name : path;
    return f;
}

class TestAirDropTransport : public QObject
{
    Q_OBJECT

private slots:
    void probeMapsAvailability();
    void channelHintDegradesButDoesNotBlock();
    void nullBackendIsUnavailable();
    void startSucceedsOnRunning();
    void startFailsOnError();
    void startFailsWhenAddonStaysIdle();
    void discoveryMapsPeers();
    void sendHappyPath();
    void sendDeclined();
    void sendCancellation();
    void incomingAcceptAndReceive();
    void incomingNamesAreSafeFileNames();
    void incomingReject();
    void unansweredOfferTimeoutRejectsBackend();
    void unknownOfferedSizeFollowsProgressTotal();
    void knownOfferedSizeIgnoresProgressTotal();
    void unknownSizeFinishesWithTransferredBytes();
    void receiveGatedWhileReceiveOff();
    void errorWhileRunningSettlesSessions();
    void slowSendReplyStillTracksSession();
    void eventsBeforeSendReplyAreReplayed();
    void sendFailureReportsError();
    void cancelBeforeReplyCancelsOrphan();
    void stopBeforeReplyCancelsOrphan();
    void activeSessionsAndIdleSignal();
    void errorWhileStoppingSettlesStop();
    void addonLossIsTakenDownEvenIfProbeRecovers();
};

void TestAirDropTransport::channelHintDegradesButDoesNotBlock()
{
    auto *b = new FakeBackend;
    b->probeResult.available = true;
    b->probeResult.hintCode = QStringLiteral("weak-channel");
    b->probeResult.hintText = QStringLiteral("Wi-Fi is on channel 36");
    AirDropTransport t(b);
    const Availability a = t.probe();
    QCOMPARE(a.state, Availability::Degraded);
    QCOMPARE(a.reasonCode, QStringLiteral("weak-channel"));
    QCOMPARE(a.reasonText, QStringLiteral("Wi-Fi is on channel 36"));

    // A hint never turns an unavailable probe into anything but unavailable.
    b->probeResult.available = false;
    b->probeResult.reasonCode = QStringLiteral("not-associated");
    QCOMPARE(t.probe().state, Availability::Unavailable);
    QCOMPARE(t.probe().reasonCode, QStringLiteral("not-associated"));
}

void TestAirDropTransport::probeMapsAvailability()
{
    auto *b = new FakeBackend;
    b->probeResult.available = true;
    AirDropTransport t(b);
    QCOMPARE(t.probe().state, Availability::Available);

    b->probeResult.available = false;
    b->probeResult.reasonCode = QStringLiteral("stock-driver");
    b->probeResult.reasonText = QStringLiteral("no monitor");
    const Availability a = t.probe();
    QCOMPARE(a.state, Availability::Unavailable);
    QCOMPARE(a.reasonCode, QStringLiteral("stock-driver"));

    // Capabilities are honest: send and receive.
    QVERIFY(t.capabilities().send);
    QVERIFY(t.capabilities().receive);

    // Ports are scoped to awdl0, never global.
    const QList<PortRule> ports = t.ports();
    QCOMPARE(ports.size(), 2);
    for (const PortRule &p : ports)
        QCOMPARE(p.iface, QStringLiteral("awdl0"));
}

void TestAirDropTransport::nullBackendIsUnavailable()
{
    AirDropTransport t(nullptr);
    QCOMPARE(t.probe().state, Availability::Unavailable);
    QCOMPARE(t.probe().reasonCode, QStringLiteral("missing-addon"));

    // start()/stop()/send() must not crash with no backend.
    QSignalSpy failed(&t, &Transport::startFailed);
    QSignalSpy stopped(&t, &Transport::stopped);
    t.start();
    QCOMPARE(failed.count(), 1);
    t.stop();
    QCOMPARE(stopped.count(), 1);
    Peer peer;
    peer.name = QStringLiteral("Mac");
    TransferSession *s = t.send(peer, { file(QStringLiteral("a"), 1) });
    QVERIFY(s);
    QCOMPARE(s->state(), TransferSession::Failed);
}

void TestAirDropTransport::startSucceedsOnRunning()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    QSignalSpy started(&t, &Transport::started);
    QSignalSpy failed(&t, &Transport::startFailed);
    t.setAlias(QStringLiteral("My Phone"));
    t.start();
    QCOMPARE(b->startCount, 1);
    QCOMPARE(b->lastStart.name, QStringLiteral("My Phone"));
    QCOMPARE(started.count(), 0);     // not yet
    b->pushState(QStringLiteral("starting"));
    QCOMPARE(started.count(), 0);
    b->pushState(QStringLiteral("running"));
    QCOMPARE(started.count(), 1);
    QCOMPARE(failed.count(), 0);
}

void TestAirDropTransport::startFailsOnError()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    QSignalSpy started(&t, &Transport::started);
    QSignalSpy failed(&t, &Transport::startFailed);
    t.start();
    b->pushState(QStringLiteral("error"), QStringLiteral("wrong-channel"),
                 QStringLiteral("associate on channel 149"));
    QCOMPARE(failed.count(), 1);
    QCOMPARE(failed.at(0).at(0).toString(), QStringLiteral("associate on channel 149"));
    QCOMPARE(started.count(), 0);
}

void TestAirDropTransport::startFailsWhenAddonStaysIdle()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    QSignalSpy started(&t, &Transport::started);
    QSignalSpy failed(&t, &Transport::startFailed);
    t.start();
    b->pushState(QStringLiteral("idle"));   // e.g. the add-on restarted mid-start
    QCOMPARE(failed.count(), 1);
    QCOMPARE(started.count(), 0);
}

void TestAirDropTransport::discoveryMapsPeers()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    Peer captured;
    int found = 0;
    QString lost;
    connect(&t, &Transport::peerFound, &t, [&](const Peer &p) { captured = p; ++found; });
    connect(&t, &Transport::peerLost, &t, [&](const QString &id) { lost = id; });
    t.start();
    b->pushState(QStringLiteral("running"));

    AirDropBackend::Peer ap;
    ap.id = QStringLiteral("R1");
    ap.name = QStringLiteral("Jane's iPhone");
    ap.model = QStringLiteral("iPhone15,2");
    ap.address = QStringLiteral("fe80::1%awdl0");
    ap.mac = QStringLiteral("aa:bb:cc:dd:ee:01");
    b->pushPeerFound(ap);
    QCOMPARE(found, 1);
    QCOMPARE(captured.id, QStringLiteral("R1"));
    QCOMPARE(captured.transportId, QStringLiteral("airdrop"));
    QCOMPARE(captured.deviceType, QStringLiteral("mobile"));
    QCOMPARE(captured.fingerprint, QStringLiteral("aa:bb:cc:dd:ee:01"));
    QVERIFY(captured.addresses.contains(QStringLiteral("fe80::1%awdl0")));

    b->pushPeerLost(QStringLiteral("R1"));
    QCOMPARE(lost, QStringLiteral("R1"));
}

void TestAirDropTransport::sendHappyPath()
{
    auto *b = new FakeBackend;
    b->nextSessionId = QStringLiteral("snd1");
    AirDropTransport t(b);
    t.start();
    b->pushState(QStringLiteral("running"));

    Peer peer;
    peer.id = QStringLiteral("R1");
    peer.name = QStringLiteral("Jane's iPhone");
    TransferSession *s = t.send(peer, { file(QStringLiteral("a.png"), 100),
                                        file(QStringLiteral("b.png"), 50) });
    b->completeSend();
    QVERIFY(s);
    QCOMPARE(b->lastSendName, QStringLiteral("Jane's iPhone"));
    QCOMPARE(b->lastSendFiles.size(), 2);
    QCOMPARE(s->state(), TransferSession::AwaitingAccept);

    // First progress means the remote accepted: move to Transferring and track bytes.
    b->pushProgress(QStringLiteral("snd1"), 120, 150);
    QCOMPARE(s->state(), TransferSession::Transferring);
    QCOMPARE(s->transferredBytes(), qint64(120));     // honest original-file bytes
    QCOMPARE(s->fileTransferred(0), qint64(100));      // first file full
    QCOMPARE(s->fileTransferred(1), qint64(20));       // overflow into second

    b->pushProgress(QStringLiteral("snd1"), 150, 150);
    QCOMPARE(s->transferredBytes(), qint64(150));

    b->pushEnded(QStringLiteral("snd1"), QStringLiteral("delivered"));
    QCOMPARE(s->state(), TransferSession::Done);
}

void TestAirDropTransport::sendDeclined()
{
    auto *b = new FakeBackend;
    b->nextSessionId = QStringLiteral("snd2");
    AirDropTransport t(b);
    Peer peer;
    peer.name = QStringLiteral("Mac");
    TransferSession *s = t.send(peer, { file(QStringLiteral("a"), 10) });
    b->completeSend();
    QCOMPARE(s->state(), TransferSession::AwaitingAccept);
    b->pushEnded(QStringLiteral("snd2"), QStringLiteral("declined"));
    QCOMPARE(s->state(), TransferSession::Rejected);
}

void TestAirDropTransport::sendCancellation()
{
    auto *b = new FakeBackend;
    b->nextSessionId = QStringLiteral("snd3");
    AirDropTransport t(b);
    Peer peer;
    peer.name = QStringLiteral("Mac");
    TransferSession *s = t.send(peer, { file(QStringLiteral("a"), 10) });
    b->completeSend();
    s->cancel();   // user cancels
    QCOMPARE(b->cancelledId, QStringLiteral("snd3"));
    QCOMPARE(s->state(), TransferSession::Cancelled);
}

void TestAirDropTransport::incomingAcceptAndReceive()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    t.setSaveDir(QStringLiteral("/home/me/Downloads"));
    t.setReceiveEnabled(true);
    t.start();
    b->pushState(QStringLiteral("running"));

    TransferSession *incoming = nullptr;
    connect(&t, &Transport::incomingRequest, &t, [&](TransferSession *s) { incoming = s; });

    QList<AirDropBackend::OfferedFile> files;
    AirDropBackend::OfferedFile of;
    of.name = QStringLiteral("photo.jpg");
    of.size = 200;
    files << of;
    b->pushOffer(QStringLiteral("rcv1"), QStringLiteral("Sam's Mac"), QStringLiteral("MacBookPro"),
                 files);

    QVERIFY(incoming);
    QCOMPARE(incoming->direction(), TransferSession::Receive);
    QCOMPARE(incoming->state(), TransferSession::AwaitingAccept);
    QCOMPARE(incoming->peer().name, QStringLiteral("Sam's Mac"));
    QCOMPARE(incoming->totalBytes(), qint64(200));

    incoming->accept();
    QCOMPARE(b->acceptedId, QStringLiteral("rcv1"));
    QCOMPARE(b->acceptedDir, QStringLiteral("/home/me/Downloads"));
    QCOMPARE(incoming->state(), TransferSession::Transferring);

    b->pushProgress(QStringLiteral("rcv1"), 200, 200);
    QCOMPARE(incoming->transferredBytes(), qint64(200));
    b->pushEnded(QStringLiteral("rcv1"), QStringLiteral("received"));
    QCOMPARE(incoming->state(), TransferSession::Done);
}

void TestAirDropTransport::incomingNamesAreSafeFileNames()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    t.setReceiveEnabled(true);
    t.start();
    b->pushState(QStringLiteral("running"));
    TransferSession *incoming = nullptr;
    connect(&t, &Transport::incomingRequest, &t, [&](TransferSession *s) { incoming = s; });

    AirDropBackend::OfferedFile offered;
    offered.name = QStringLiteral("../../Documents/photo.jpg");
    b->pushOffer(QStringLiteral("unsafe-name"), QStringLiteral("Sam"), QStringLiteral("Mac"), { offered });

    QVERIFY(incoming);
    QCOMPARE(incoming->files().first().name, QStringLiteral("_.._Documents_photo.jpg"));
}

// Offers an incoming session of one file of `size` bytes and accepts it.
static TransferSession *acceptOffer(AirDropTransport &t, FakeBackend *b, const QString &sid, qint64 size)
{
    TransferSession *incoming = nullptr;
    QMetaObject::Connection c = QObject::connect(&t, &Transport::incomingRequest, &t,
                                                 [&](TransferSession *s) { incoming = s; });
    QList<AirDropBackend::OfferedFile> files;
    AirDropBackend::OfferedFile of;
    of.name = QStringLiteral("ipad.png");
    of.size = size;
    files << of;
    b->pushOffer(sid, QStringLiteral("iPad"), QStringLiteral("iPad"), files);
    QObject::disconnect(c);
    if (incoming)
        incoming->accept();
    return incoming;
}

void TestAirDropTransport::unknownOfferedSizeFollowsProgressTotal()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    t.setReceiveEnabled(true);
    t.start();
    b->pushState(QStringLiteral("running"));
    TransferSession *s = acceptOffer(t, b, QStringLiteral("u1"), 0);
    QVERIFY(s);
    QCOMPARE(s->totalBytes(), qint64(0));

    QList<QPair<qint64, qint64>> seen;
    connect(s, &TransferSession::progress, s,
            [&](qint64 d, qint64 tot) { seen << qMakePair(d, tot); });
    b->pushProgress(QStringLiteral("u1"), 500, 2000);
    QCOMPARE(s->totalBytes(), qint64(2000));
    QCOMPARE(s->transferredBytes(), qint64(500));
    QCOMPARE(s->fileTransferred(0), qint64(500));
    QCOMPARE(s->files().first().size, qint64(2000));
    QVERIFY(!seen.isEmpty());
    QCOMPARE(seen.last(), qMakePair(qint64(500), qint64(2000)));
    b->pushProgress(QStringLiteral("u1"), 1500, 2000);
    QCOMPARE(s->transferredBytes(), qint64(1500));
    QCOMPARE(s->totalBytes(), qint64(2000));
    // No total at all (chunked, unknown offer): bytes only, nothing to scale.
    b->pushProgress(QStringLiteral("u1"), 1600, 0);
    QCOMPARE(s->totalBytes(), qint64(2000));
}

void TestAirDropTransport::knownOfferedSizeIgnoresProgressTotal()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    t.setReceiveEnabled(true);
    t.start();
    b->pushState(QStringLiteral("running"));
    TransferSession *s = acceptOffer(t, b, QStringLiteral("k1"), 1000);
    QVERIFY(s);
    b->pushProgress(QStringLiteral("k1"), 400, 1000);
    QCOMPARE(s->totalBytes(), qint64(1000));
    QCOMPARE(s->transferredBytes(), qint64(400));
    // A total that disagrees does not resize a known offer.
    b->pushProgress(QStringLiteral("k1"), 600, 5000);
    QCOMPARE(s->totalBytes(), qint64(1000));
    QCOMPARE(s->transferredBytes(), qint64(600));
    b->pushProgress(QStringLiteral("k1"), 1000, 1000);
    b->pushEnded(QStringLiteral("k1"), QStringLiteral("received"));
    QCOMPARE(s->state(), TransferSession::Done);
    QCOMPARE(s->totalBytes(), qint64(1000));
    QCOMPARE(s->transferredBytes(), qint64(1000));
}

void TestAirDropTransport::unknownSizeFinishesWithTransferredBytes()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    t.setReceiveEnabled(true);
    t.start();
    b->pushState(QStringLiteral("running"));
    // The final progress differs from the running total (archive vs file bytes).
    TransferSession *s = acceptOffer(t, b, QStringLiteral("f1"), 0);
    QVERIFY(s);
    b->pushProgress(QStringLiteral("f1"), 1000, 2000);
    b->pushProgress(QStringLiteral("f1"), 1890, 1890);
    b->pushEnded(QStringLiteral("f1"), QStringLiteral("received"));
    QCOMPARE(s->state(), TransferSession::Done);
    QCOMPARE(s->totalBytes(), qint64(1890));
    QCOMPARE(s->transferredBytes(), qint64(1890));

    // Ended with progress but no matching final total: the total follows what arrived.
    TransferSession *s2 = acceptOffer(t, b, QStringLiteral("f2"), 0);
    QVERIFY(s2);
    b->pushProgress(QStringLiteral("f2"), 700, 0);
    b->pushEnded(QStringLiteral("f2"), QStringLiteral("received"));
    QCOMPARE(s2->state(), TransferSession::Done);
    QCOMPARE(s2->totalBytes(), qint64(700));
    QCOMPARE(s2->transferredBytes(), qint64(700));

    // Nothing arrived: stays 0.
    TransferSession *s3 = acceptOffer(t, b, QStringLiteral("f3"), 0);
    QVERIFY(s3);
    b->pushEnded(QStringLiteral("f3"), QStringLiteral("received"));
    QCOMPARE(s3->state(), TransferSession::Done);
    QCOMPARE(s3->totalBytes(), qint64(0));
}

void TestAirDropTransport::incomingReject()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    t.setReceiveEnabled(true);
    t.start();
    b->pushState(QStringLiteral("running"));
    TransferSession *incoming = nullptr;
    connect(&t, &Transport::incomingRequest, &t, [&](TransferSession *s) { incoming = s; });
    b->pushOffer(QStringLiteral("rcv2"), QStringLiteral("Sam"), QStringLiteral("Mac"),
                 { });
    QVERIFY(incoming);
    incoming->reject();
    QCOMPARE(b->rejectedId, QStringLiteral("rcv2"));
    QCOMPARE(incoming->state(), TransferSession::Rejected);
}

void TestAirDropTransport::receiveGatedWhileReceiveOff()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    t.start();
    b->pushState(QStringLiteral("running"));
    QSignalSpy incoming(&t, &Transport::incomingRequest);
    b->pushOffer(QStringLiteral("off1"), QStringLiteral("Sam"), QStringLiteral("Mac"), {});
    QCOMPARE(incoming.count(), 0);
    QCOMPARE(b->rejectedId, QStringLiteral("off1"));
    // Toggling receive while running reaches the add-on live, no restart.
    QCOMPARE(b->startCount, 1);
    t.setReceiveEnabled(true);
    QVERIFY(b->receiveEnabled);
    QCOMPARE(b->startCount, 1);     // no restart
    t.setReceiveEnabled(false);
    QVERIFY(!b->receiveEnabled);
    QCOMPARE(b->startCount, 1);
}

void TestAirDropTransport::errorWhileRunningSettlesSessions()
{
    auto *b = new FakeBackend;
    b->nextSessionId = QStringLiteral("snd9");
    AirDropTransport t(b);
    t.start();
    b->pushState(QStringLiteral("running"));

    Availability lastAvail;
    int availChanges = 0;
    connect(&t, &Transport::availabilityChanged, &t,
            [&](const Availability &a) { lastAvail = a; ++availChanges; });

    Peer peer;
    peer.name = QStringLiteral("Mac");
    TransferSession *s = t.send(peer, { file(QStringLiteral("a"), 10) });
    b->completeSend();
    QVERIFY(!s->isFinished());

    // The add-on's session falls over: active sessions fail and the transport goes
    // unavailable so the manager takes it down.
    b->pushState(QStringLiteral("error"), QStringLiteral("helper-failure"),
                 QStringLiteral("link lost"));
    QCOMPARE(s->state(), TransferSession::Failed);
    QCOMPARE(availChanges, 1);
    QCOMPARE(lastAvail.state, Availability::Unavailable);
}

void TestAirDropTransport::slowSendReplyStillTracksSession()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    Peer peer;
    peer.name = QStringLiteral("Mac");
    TransferSession *s = t.send(peer, { file(QStringLiteral("a"), 10) });
    // No reply yet: waiting, not failed, and counted as live.
    QCOMPARE(s->state(), TransferSession::AwaitingAccept);
    QVERIFY(t.hasActiveSessions());
    b->completeSend(QStringLiteral("late1"));   // the reply arrives late
    b->pushProgress(QStringLiteral("late1"), 10, 10);
    QCOMPARE(s->state(), TransferSession::Transferring);
    b->pushEnded(QStringLiteral("late1"), QStringLiteral("delivered"));
    QCOMPARE(s->state(), TransferSession::Done);
    QVERIFY(!t.hasActiveSessions());
}

void TestAirDropTransport::eventsBeforeSendReplyAreReplayed()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    Peer peer;
    peer.name = QStringLiteral("Mac");
    TransferSession *s = t.send(peer, { file(QStringLiteral("a"), 10) });
    // Signals can overtake the reply on the bus.
    b->pushProgress(QStringLiteral("e1"), 10, 10);
    b->pushEnded(QStringLiteral("e1"), QStringLiteral("delivered"));
    QCOMPARE(s->state(), TransferSession::AwaitingAccept);
    b->completeSend(QStringLiteral("e1"));
    QCOMPARE(s->transferredBytes(), qint64(10));
    QCOMPARE(s->state(), TransferSession::Done);
}

void TestAirDropTransport::sendFailureReportsError()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    Peer peer;
    peer.name = QStringLiteral("Mac");
    TransferSession *s = t.send(peer, { file(QStringLiteral("a"), 10) });
    b->failSend(QStringLiteral("NotFound"));
    QCOMPARE(s->state(), TransferSession::Failed);
    QVERIFY(s->error().contains(QStringLiteral("NotFound")));
    QVERIFY(!t.hasActiveSessions());
}

void TestAirDropTransport::cancelBeforeReplyCancelsOrphan()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    Peer peer;
    peer.name = QStringLiteral("Mac");
    TransferSession *s = t.send(peer, { file(QStringLiteral("a"), 10) });
    s->cancel();
    QCOMPARE(s->state(), TransferSession::Cancelled);
    QVERIFY(b->cancelledId.isEmpty());          // no session id to cancel yet
    b->completeSend(QStringLiteral("orph1"));   // the add-on had already started it
    QCOMPARE(b->cancelledId, QStringLiteral("orph1"));
}

void TestAirDropTransport::stopBeforeReplyCancelsOrphan()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    t.start();
    b->pushState(QStringLiteral("running"));
    Peer peer;
    peer.name = QStringLiteral("Mac");
    TransferSession *s = t.send(peer, { file(QStringLiteral("a"), 10) });
    t.stop();
    QCOMPARE(s->state(), TransferSession::Failed);
    b->completeSend(QStringLiteral("orph2"));
    QCOMPARE(b->cancelledId, QStringLiteral("orph2"));
}

void TestAirDropTransport::activeSessionsAndIdleSignal()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    QVERIFY(!t.hasActiveSessions());
    int idle = 0;
    connect(&t, &Transport::sessionsIdle, &t, [&] { ++idle; });
    Peer peer;
    peer.name = QStringLiteral("Mac");
    TransferSession *s = t.send(peer, { file(QStringLiteral("a"), 10) });
    b->completeSend(QStringLiteral("act1"));
    QVERIFY(t.hasActiveSessions());
    QCOMPARE(idle, 0);
    b->pushEnded(QStringLiteral("act1"), QStringLiteral("delivered"));
    QCOMPARE(s->state(), TransferSession::Done);
    QVERIFY(!t.hasActiveSessions());
    QCOMPARE(idle, 1);
}

void TestAirDropTransport::errorWhileStoppingSettlesStop()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    t.start();
    b->pushState(QStringLiteral("running"));
    QSignalSpy stopped(&t, &Transport::stopped);
    t.stop();
    QCOMPARE(stopped.count(), 0);
    b->pushState(QStringLiteral("error"), QStringLiteral("helper-failure"), QStringLiteral("gone"));
    QCOMPARE(stopped.count(), 1);
}

void TestAirDropTransport::addonLossIsTakenDownEvenIfProbeRecovers()
{
    // The add-on dies while running and is restarted by the system at once, so the very
    // next Probe says "available" again. The manager must still see the loss and stop
    // the transport instead of showing a dead session as running.
    auto *b = new FakeBackend;
    b->probeResult.available = true;
    auto *t = new AirDropTransport(b);
    TransportManager m;
    m.addTransport(t);
    m.setProtocolEnabled(QStringLiteral("airdrop"), true);
    b->pushState(QStringLiteral("running"));
    QCOMPARE(m.state(QStringLiteral("airdrop")), TransportManager::Running);

    b->pushState(QStringLiteral("error"), QStringLiteral("helper-failure"),
                 QStringLiteral("the AirDrop add-on stopped"));
    QCOMPARE(b->stopCount, 1);
    QCOMPARE(m.state(QStringLiteral("airdrop")), TransportManager::Stopping);
    // The (restarted) add-on acknowledges the Stop; the manager starts a fresh session.
    b->pushState(QStringLiteral("idle"));
    QCOMPARE(m.state(QStringLiteral("airdrop")), TransportManager::Starting);
    QCOMPARE(b->startCount, 2);
}

void TestAirDropTransport::unansweredOfferTimeoutRejectsBackend()
{
    auto *b = new FakeBackend;
    AirDropTransport t(b);
    t.setReceiveEnabled(true);
    t.start();
    b->pushState(QStringLiteral("running"));
    TransferSession *incoming = nullptr;
    connect(&t, &Transport::incomingRequest, &t, [&](TransferSession *s) { incoming = s; });

    AirDropBackend::OfferedFile of;
    of.name = QStringLiteral("video.mov");
    of.size = 1024;
    b->pushOffer(QStringLiteral("timeout1"), QStringLiteral("MacBook"), QStringLiteral("Mac"), { of });
    QVERIFY(incoming);

    incoming->setState(TransferSession::Failed, QStringLiteral("Not answered in time"),
                       QStringLiteral("not-answered"));
    QCOMPARE(b->rejectedId, QStringLiteral("timeout1"));
}

QTEST_MAIN(TestAirDropTransport)
#include "test_airdroptransport.moc"
