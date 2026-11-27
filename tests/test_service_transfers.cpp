// The daemon's transfer data and its notification wiring, driven without a bus: fake
// transports, a fake notification sink and a clock the test moves. Covers the transfer
// map of docs/dbus-api.md (phase, speed, time remaining, stalled, expiry, error codes,
// paths) and what reaches the notification sink for requests, sends and receives.

#include "airdropbackend.h"
#include "airdroptransport.h"
#include "faketransport.h"
#include "history.h"
#include "notificationpolicy.h"
#include "service.h"
#include "settings.h"
#include "transportmanager.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QDir>
#include <QtTest>

using namespace MediaShare;

namespace {

const qint64 MiB = 1024 * 1024;

class FakeSink : public NotificationSink
{
public:
    QList<NotificationSpec> published;
    QStringList closed;
    int purged = 0;

    void publish(const NotificationSpec &spec) override { published << spec; }
    void close(const QString &id) override { closed << id; }
    void forget(const QString &) override {}
    void purgeStale() override { ++purged; }

    const NotificationSpec &last() const { return published.last(); }
    int count(const QString &id, NotificationSpec::Kind kind) const
    {
        int n = 0;
        for (const NotificationSpec &s : published)
            if (s.transferId == id && s.kind == kind)
                ++n;
        return n;
    }
    bool hasAction(const QString &name) const
    {
        for (const NotificationAction &a : last().actions)
            if (a.name == name)
                return true;
        return false;
    }
};

// The add-on as the AirDrop transport sees it; the test pushes its signals.
class FakeAirDrop : public AirDropBackend
{
public:
    QString token;
    Probe probe() override { Probe p; p.available = true; p.canSend = p.canReceive = true; return p; }
    void start(const StartOptions &) override { emit stateChanged(QStringLiteral("running"), QString(), QString()); }
    void stop() override { emit stateChanged(QStringLiteral("idle"), QString(), QString()); }
    void setReceive(bool, const QString &) override {}
    QString send(const QString &, const QStringList &) override { return token = QStringLiteral("tok"); }
    void accept(const QString &, const QString &) override {}
    void reject(const QString &) override {}
    void cancel(const QString &) override {}

    void named(const QString &sid) { emit sendStarted(token, sid); }
    void pushPeer(const QString &name)
    {
        Peer p;
        p.id = QStringLiteral("ad-") + name;
        p.name = name;
        p.model = QStringLiteral("iPad");
        emit peerFound(p);
    }
    void pushOffer(const QString &sid, const QString &from, const QList<OfferedFile> &files)
    { emit incomingOffer(sid, from, QStringLiteral("iPad"), files); }
    void pushProgress(const QString &sid, qint64 done, qint64 total) { emit progress(sid, done, total); }
    void pushEnded(const QString &sid, const QString &result, const QString &code = QString(),
                   const QString &error = QString())
    { emit sessionEnded(sid, result, code, error); }
};

struct Rig {
    QTemporaryDir dir;
    Settings settings;
    History history;
    FakeSink sink;
    TransportManager manager;
    FakeTransport *fake;
    FakeAirDrop *addon;
    Service service;
    qint64 clock = 1700000000000LL;
    QList<QVariantMap> changes;
    QList<QVariantMap> requests;

    Rig()
        : dir(QDir::homePath() + QStringLiteral("/mediashare-test-XXXXXX")),
          settings(dir.path() + QStringLiteral("/data")), history(settings.dataDir()),
          fake(new FakeTransport(QStringLiteral("fake"))), addon(new FakeAirDrop),
          service(&settings, &history, &sink, &manager)
    {
        QDir().mkpath(saveDir());
        settings.set(QStringLiteral("saveDir"), saveDir());
        settings.set(QStringLiteral("receiveMode"), QStringLiteral("always"));
        settings.setProtocolEnabled(QStringLiteral("airdrop"), true);
        manager.addTransport(fake);
        manager.addTransport(new AirDropTransport(addon));
        service.setClock([this] { return clock; });
        service.setIdleTimeoutMs(0);
        QObject::connect(&service, &Service::transferChanged,
                         [this](const QVariantMap &m) { changes << m; });
        QObject::connect(&service, &Service::incomingRequest,
                         [this](const QVariantMap &m) { requests << m; });
        service.init();
    }

    QString saveDir() const { return dir.path() + QStringLiteral("/save"); }

    // One second passes: the clock moves and the service's 1 Hz tick runs.
    void second(int n = 1)
    {
        for (int i = 0; i < n; ++i) {
            clock += 1000;
            service.tick();
        }
    }

    Peer remote(const QString &name = QStringLiteral("Pixel 8")) const
    {
        Peer p;
        p.id = QStringLiteral("peer-") + name;
        p.name = name;
        p.deviceType = QStringLiteral("mobile");
        return p;
    }

    static FileItem item(const QString &name, qint64 size, const QString &path = QString())
    {
        FileItem f;
        f.id = name;
        f.name = name;
        f.size = size;
        f.path = path;
        return f;
    }

    TransferSession *incoming(const QList<FileItem> &files, const QString &from = QStringLiteral("Pixel 8"))
    {
        return fake->simulateIncoming(remote(from), files);
    }

    QVariantMap map(const QString &id) const
    {
        for (const QVariantMap &m : service.transfers())
            if (m.value("id").toString() == id)
                return m;
        return QVariantMap();
    }
    QString lastId() const { return requests.isEmpty() ? QString() : requests.last().value("id").toString(); }

    QString writeFile(const QString &name, int bytes)
    {
        const QString path = dir.path() + QLatin1Char('/') + name;
        QFile f(path);
        f.open(QIODevice::WriteOnly);
        f.write(QByteArray(bytes, 'x'));
        return path;
    }

    // Starts a send over the fake transport; returns the transfer id.
    QString startSend(const QStringList &paths)
    {
        fake->announcePeer(remote());
        const QString peerId = service.peers().value(0).value("id").toString();
        QString en, em;
        const QString id = service.send(peerId, paths, QStringLiteral("fake"), &en, &em);
        if (id.isEmpty())
            qWarning("send failed: %s", qPrintable(em));
        return id;
    }
};

} // namespace

class TestServiceTransfers : public QObject
{
    Q_OBJECT

private slots:
    void requestIsAnnouncedWithAClientConnected();
    void secondRequestWhileTheFirstWaitsIsAnnounced();
    void unansweredRequestBecomesMissed();
    void acceptTurnsRequestIntoProgressThenResult();
    void declineClosesTheNotification();
    void speedEtaAndStalled();
    void progressNotificationIsThrottled();
    void sendFromAnyRouteGetsProgressAndResult();
    void failedSendCanBeRetried();
    void cancelByUserAndByPeer();
    void unknownTotalReportsTheRealSizeAtTheEnd();
    void receivedFilePathsAndOpenAction();
    void duplicateOfferIsAnsweredOnce();
    void lastMapSurvivesTheSession();
    void sessionDroppedUnfinishedEndsAsFailed();
    void daemonStaysWhileATransferRuns();
    void airdropSendFinishingIsNotDone();
    void airdropReceiveEstimateAndErrorCodes();
    void shutdownClosesRunningNotifications();
    void historyColumnsAndSettings();
    void firstRunSetting();
    void historyOfAnOlderVersionIsMigrated();
};

// Regression: a connected client (the app, the share sheet polling GetPeers, the command
// line tool) used to suppress the notification.
void TestServiceTransfers::requestIsAnnouncedWithAClientConnected()
{
    Rig r;
    QCOMPARE(r.sink.purged, 1);     // leftovers of a previous run are removed at start
    r.service.clientSeen(QStringLiteral(":1.42"));
    r.incoming({ Rig::item("a.jpg", 2 * MiB), Rig::item("b.jpg", 2 * MiB) });

    QCOMPARE(r.requests.size(), 1);
    QCOMPARE(r.sink.published.size(), 1);
    const NotificationSpec &n = r.sink.last();
    QCOMPARE(n.kind, NotificationSpec::Request);
    QCOMPARE(n.transferId, r.lastId());
    QCOMPARE(n.summary, QStringLiteral("Pixel 8 wants to send you 2 files"));
    QVERIFY(n.preview);
    QVERIFY(r.sink.hasAction("accept"));
    QVERIFY(r.sink.hasAction("decline"));
    QVERIFY(r.sink.hasAction("default"));

    const QVariantMap m = r.requests.first();
    QCOMPARE(m.value("state").toString(), QStringLiteral("awaiting"));
    QCOMPARE(m.value("phase").toString(), QStringLiteral("awaiting-user"));
    QCOMPARE(m.value("expiresAt").toLongLong(), r.clock + 60000);
    QCOMPARE(m.value("createdAt").toLongLong(), r.clock);
    QCOMPARE(m.value("startedAt").toLongLong(), qint64(0));
    QCOMPARE(m.value("fileCount").toInt(), 2);
    QCOMPARE(m.value("etaSec").toLongLong(), qint64(-1));
    QCOMPARE(m.value("saveDir").toString(), r.saveDir());
    QCOMPARE(m.value("kind").toString(), QStringLiteral("files"));
    QCOMPARE(m.value("errorCode").toString(), QString());

    // Waiting does not publish again (that would pop up and sound again).
    r.second(10);
    QCOMPARE(r.sink.published.size(), 1);
}

void TestServiceTransfers::secondRequestWhileTheFirstWaitsIsAnnounced()
{
    Rig r;
    r.incoming({ Rig::item("a.jpg", MiB) });
    r.incoming({ Rig::item("other.pdf", MiB) }, QStringLiteral("MacBook"));
    QCOMPARE(r.requests.size(), 2);
    QCOMPARE(r.sink.published.size(), 2);
    QVERIFY(r.sink.published[0].transferId != r.sink.published[1].transferId);
    QCOMPARE(r.sink.published[1].kind, NotificationSpec::Request);
}

void TestServiceTransfers::unansweredRequestBecomesMissed()
{
    Rig r;
    TransferSession *s = r.incoming({ Rig::item("a.jpg", MiB) });
    const QString id = r.lastId();
    r.second(59);
    QCOMPARE(s->state(), TransferSession::AwaitingAccept);
    r.second();
    QCOMPARE(s->state(), TransferSession::Failed);

    const QVariantMap m = r.map(id);
    QCOMPARE(m.value("state").toString(), QStringLiteral("failed"));    // unchanged for old clients
    QCOMPARE(m.value("phase").toString(), QStringLiteral("missed"));
    QCOMPARE(m.value("errorCode").toString(), QStringLiteral("not-answered"));
    QCOMPARE(m.value("expiresAt").toLongLong(), qint64(0));
    QCOMPARE(m.value("finishedAt").toLongLong(), r.clock);
    QCOMPARE(r.changes.last().value("phase").toString(), QStringLiteral("missed"));

    // The same notification turns into the quiet "missed" entry.
    QCOMPARE(r.sink.published.size(), 2);
    QVERIFY(r.sink.closed.isEmpty());
    QCOMPARE(r.sink.last().transferId, id);
    QCOMPARE(r.sink.last().kind, NotificationSpec::Result);
    QCOMPARE(r.sink.last().summary, QStringLiteral("Missed request from Pixel 8"));
    QVERIFY(!r.sink.last().preview);
    QVERIFY(!r.sink.hasAction("accept"));

    QCOMPARE(r.history.list(1).first().value("result").toString(), QStringLiteral("missed"));
    QCOMPARE(r.history.list(1).first().value("errorCode").toString(), QStringLiteral("not-answered"));
    // Too late now.
    QVERIFY(!r.service.accept(id));
}

void TestServiceTransfers::acceptTurnsRequestIntoProgressThenResult()
{
    Rig r;
    TransferSession *s = r.incoming({ Rig::item("a.bin", 10 * MiB), Rig::item("b.bin", 10 * MiB) });
    const QString id = r.lastId();
    QSignalSpy accepted(s, &TransferSession::accepted);

    r.clock += 3000;
    QVERIFY(r.service.accept(id));      // what the notification's Accept button calls
    QCOMPARE(accepted.count(), 1);
    s->setState(TransferSession::Transferring);     // the transport starts receiving

    QCOMPARE(r.sink.published.size(), 2);
    QVERIFY(r.sink.closed.isEmpty());   // the same notification, replaced in place
    QCOMPARE(r.sink.last().transferId, id);
    QCOMPARE(r.sink.last().kind, NotificationSpec::Progress);
    QVERIFY(r.sink.last().hasProgress);
    QVERIFY(!r.sink.last().preview);
    QVERIFY(r.sink.hasAction("cancel"));
    QCOMPARE(r.map(id).value("phase").toString(), QStringLiteral("transferring"));
    QCOMPARE(r.map(id).value("startedAt").toLongLong(), r.clock);
    QCOMPARE(r.map(id).value("expiresAt").toLongLong(), qint64(0));
    QCOMPARE(r.map(id).value("fileIndex").toInt(), -1);     // no byte yet

    r.clock += 1000;
    s->addProgress(0, 10 * MiB);
    r.clock += 1000;
    s->addProgress(1, 5 * MiB);
    QVariantMap m = r.map(id);
    QCOMPARE(m.value("fileIndex").toInt(), 1);
    QCOMPARE(m.value("filesDone").toInt(), 1);
    QCOMPARE(m.value("totalDone").toLongLong(), 15 * MiB);
    QCOMPARE(r.sink.last().progress, 0.75);

    r.clock += 1000;
    s->addProgress(1, 10 * MiB);
    // All bytes there, the transport has not said "done": never 100 %.
    QCOMPARE(r.map(id).value("phase").toString(), QStringLiteral("transferring"));
    QCOMPARE(r.sink.last().progress, 0.99);

    s->setState(TransferSession::Done);
    m = r.map(id);
    QCOMPARE(m.value("phase").toString(), QStringLiteral("done"));
    QCOMPARE(m.value("finishedAt").toLongLong(), r.clock);
    QCOMPARE(m.value("bytesPerSec").toLongLong(), qint64(0));
    QCOMPARE(m.value("etaSec").toLongLong(), qint64(-1));
    QCOMPARE(m.value("fileIndex").toInt(), -1);
    QCOMPARE(m.value("filesDone").toInt(), 2);

    // One request, progress updates, one result; all under one id, nothing closed.
    QCOMPARE(r.sink.count(id, NotificationSpec::Request), 1);
    QCOMPARE(r.sink.count(id, NotificationSpec::Result), 1);
    QCOMPARE(r.sink.last().kind, NotificationSpec::Result);
    QCOMPARE(r.sink.last().summary, QStringLiteral("Received 2 files from Pixel 8"));
    QVERIFY(!r.sink.last().hasProgress);
    QVERIFY(r.sink.closed.isEmpty());
    for (const NotificationSpec &n : r.sink.published)
        QCOMPARE(n.transferId, id);

    // Nothing more after the result.
    const int total = r.sink.published.size();
    r.second(5);
    QCOMPARE(r.sink.published.size(), total);
}

void TestServiceTransfers::declineClosesTheNotification()
{
    Rig r;
    TransferSession *s = r.incoming({ Rig::item("a.jpg", MiB) });
    const QString id = r.lastId();
    QVERIFY(r.service.reject(id));
    QCOMPARE(s->state(), TransferSession::Rejected);
    QCOMPARE(r.map(id).value("phase").toString(), QStringLiteral("rejected"));
    QCOMPARE(r.map(id).value("errorCode").toString(), QStringLiteral("declined-by-user"));
    QCOMPARE(r.sink.published.size(), 1);
    QCOMPARE(r.sink.closed, QStringList({ id }));
}

void TestServiceTransfers::speedEtaAndStalled()
{
    Rig r;
    TransferSession *s = r.incoming({ Rig::item("big.bin", 100 * MiB) });
    const QString id = r.lastId();
    r.service.accept(id);
    s->setState(TransferSession::Transferring);

    // 2 MiB every second.
    qint64 done = 0;
    for (int i = 0; i < 2; ++i) {
        r.clock += 1000;
        s->addProgress(0, done += 2 * MiB);
    }
    QVariantMap m = r.map(id);
    QCOMPARE(m.value("bytesPerSec").toLongLong(), 2 * MiB);
    QCOMPARE(m.value("etaSec").toLongLong(), qint64(-1));       // under 3 s of data
    QCOMPARE(m.value("stalled").toBool(), false);
    QCOMPARE(m.value("totalExact").toBool(), true);

    r.clock += 1000;
    s->addProgress(0, done += 2 * MiB);
    m = r.map(id);
    QCOMPARE(m.value("etaSec").toLongLong(), qint64(47));       // 94 MiB at 2 MiB/s

    // Nothing arrives any more. Only the tick can tell: the speed falls, then "stalled".
    r.changes.clear();
    r.second();
    QVERIFY(!r.changes.isEmpty());
    qint64 speed = r.changes.last().value("bytesPerSec").toLongLong();
    QVERIFY(speed > 0 && speed < 2 * MiB);
    QCOMPARE(r.changes.last().value("stalled").toBool(), false);
    r.second(3);
    QVERIFY(r.changes.last().value("bytesPerSec").toLongLong() < speed);
    QCOMPARE(r.changes.last().value("stalled").toBool(), false);
    r.second();
    m = r.changes.last();
    QCOMPARE(m.value("stalled").toBool(), true);
    QCOMPARE(m.value("bytesPerSec").toLongLong(), qint64(0));
    QCOMPARE(m.value("etaSec").toLongLong(), qint64(-1));
    QCOMPARE(m.value("phase").toString(), QStringLiteral("transferring"));
    QVERIFY(r.sink.last().body.contains(QStringLiteral("waiting for Pixel 8")));

    // A stalled transfer that does not change is not signalled again every second.
    const int quiet = r.changes.size();
    r.second(3);
    QCOMPARE(r.changes.size(), quiet);

    // Bytes again: recovered at once.
    r.clock += 1000;
    s->addProgress(0, done += MiB);
    m = r.map(id);
    QCOMPARE(m.value("stalled").toBool(), false);
    QVERIFY(m.value("bytesPerSec").toLongLong() > 0);
}

void TestServiceTransfers::progressNotificationIsThrottled()
{
    Rig r;
    TransferSession *s = r.incoming({ Rig::item("big.bin", 1000 * MiB) });
    const QString id = r.lastId();
    r.service.accept(id);
    s->setState(TransferSession::Transferring);
    const int before = r.sink.count(id, NotificationSpec::Progress);
    QCOMPARE(before, 1);

    // 10 s of reports every 100 ms, each a new percent.
    qint64 done = 0;
    for (int i = 0; i < 100; ++i) {
        r.clock += 100;
        s->addProgress(0, done += 5 * MiB);
        if (i % 10 == 9)
            r.service.tick();
    }
    const int updates = r.sink.count(id, NotificationSpec::Progress) - before;
    QVERIFY2(updates <= 10, qPrintable(QString::number(updates)));
    QVERIFY2(updates >= 7, qPrintable(QString::number(updates)));
    // The bus signal keeps its own limit of 4 per second.
    QVERIFY(r.changes.size() <= 45);
}

// Sends started by any caller (app, share sheet, command line) are shown the same way.
void TestServiceTransfers::sendFromAnyRouteGetsProgressAndResult()
{
    Rig r;
    const QString id = r.startSend({ r.writeFile("photo.jpg", 4 * 1024 * 1024) });
    QVERIFY(!id.isEmpty());
    TransferSession *s = r.fake->lastSession();

    QCOMPARE(r.map(id).value("phase").toString(), QStringLiteral("connecting"));
    QCOMPARE(r.sink.published.size(), 1);
    QCOMPARE(r.sink.last().kind, NotificationSpec::Progress);
    QCOMPARE(r.sink.last().summary, QStringLiteral("Sending to Pixel 8"));
    QVERIFY(r.sink.last().progress < 0);
    QVERIFY(r.sink.hasAction("cancel"));
    QVERIFY(r.requests.isEmpty());

    s->setState(TransferSession::AwaitingAccept);
    QCOMPARE(r.map(id).value("phase").toString(), QStringLiteral("awaiting-peer"));
    QCOMPARE(r.map(id).value("expiresAt").toLongLong(), qint64(0));
    QCOMPARE(r.sink.last().body, QStringLiteral("Waiting for Pixel 8 to accept"));
    r.second(29);       // the receiver takes its time; nothing new is published
    QCOMPARE(r.sink.published.size(), 2);

    s->setState(TransferSession::Transferring);
    r.clock += 1000;
    s->addProgress(0, 2 * MiB);
    QCOMPARE(r.sink.last().progress, 0.5);
    QCOMPARE(r.map(id).value("files").value<QList<QVariantMap>>().first().value("path").toString(),
             QString());      // never the source path of a send

    s->setState(TransferSession::Done);
    QCOMPARE(r.sink.last().kind, NotificationSpec::Result);
    QCOMPARE(r.sink.last().summary, QStringLiteral("Sent a file to Pixel 8"));
    QVERIFY(r.sink.last().preview);
    QVERIFY(!r.sink.hasAction("retry"));
    QCOMPARE(r.map(id).value("canRetry").toBool(), false);
    QCOMPARE(r.sink.count(id, NotificationSpec::Result), 1);
    QVERIFY(r.sink.closed.isEmpty());

    // With the app in front "Sent" makes no pop-up; the entry is still there.
    r.service.setUiActive(QStringLiteral(":1.7"), true);
    const QString id2 = r.startSend({ r.writeFile("b.jpg", 1024) });
    r.fake->lastSession()->setState(TransferSession::AwaitingAccept);
    r.fake->lastSession()->setState(TransferSession::Transferring);
    r.fake->lastSession()->setState(TransferSession::Done);
    QCOMPARE(r.sink.last().transferId, id2);
    QVERIFY(!r.sink.last().preview);
    // The UI left the bus: back to normal.
    r.service.clientGone(QStringLiteral(":1.7"));
    const QString id3 = r.startSend({ r.writeFile("c.jpg", 1024) });
    r.fake->lastSession()->setState(TransferSession::AwaitingAccept);
    r.fake->lastSession()->setState(TransferSession::Transferring);
    r.fake->lastSession()->setState(TransferSession::Done);
    QCOMPARE(r.sink.last().transferId, id3);
    QVERIFY(r.sink.last().preview);
}

void TestServiceTransfers::failedSendCanBeRetried()
{
    Rig r;
    const QString path = r.writeFile("doc.pdf", 2048);
    const QString id = r.startSend({ path });
    TransferSession *s = r.fake->lastSession();
    s->setState(TransferSession::AwaitingAccept);
    s->setState(TransferSession::Failed, QStringLiteral("the receiver did not answer in time"));

    QVariantMap m = r.map(id);
    QCOMPARE(m.value("phase").toString(), QStringLiteral("failed"));
    QCOMPARE(m.value("errorCode").toString(), QStringLiteral("no-answer-from-peer"));
    QCOMPARE(m.value("error").toString(), QStringLiteral("the receiver did not answer in time"));
    QCOMPARE(m.value("canRetry").toBool(), true);
    QCOMPARE(r.sink.last().kind, NotificationSpec::Result);
    QCOMPARE(r.sink.last().summary, QStringLiteral("Could not send to Pixel 8"));
    QCOMPARE(r.sink.last().body, QStringLiteral("Pixel 8 did not answer"));
    QVERIFY(r.sink.hasAction("retry"));

    QString en, em;
    QVERIFY(r.service.retry(QStringLiteral("nope"), &en, &em).isEmpty());
    QCOMPARE(en, QStringLiteral("org.mediashare.Error.NotFound"));

    const QString id2 = r.service.retry(id, &en, &em);
    QVERIFY2(!id2.isEmpty(), qPrintable(em));
    QVERIFY(id2 != id);
    QVERIFY(r.fake->lastSession() != s);
    QCOMPARE(r.fake->lastSession()->files().first().path, path);
    QCOMPARE(r.map(id).value("canRetry").toBool(), false);
    QCOMPARE(r.sink.closed, QStringList({ id }));       // the old result is gone
    QCOMPARE(r.sink.last().transferId, id2);
    QCOMPARE(r.sink.last().kind, NotificationSpec::Progress);
    // Once only.
    QVERIFY(r.service.retry(id, &en, &em).isEmpty());

    // Declined by the receiver: a result, and it can be offered again.
    r.fake->lastSession()->setState(TransferSession::AwaitingAccept);
    r.fake->lastSession()->setState(TransferSession::Rejected);
    QCOMPARE(r.map(id2).value("errorCode").toString(), QStringLiteral("declined-by-peer"));
    QCOMPARE(r.sink.last().summary, QStringLiteral("Pixel 8 declined"));
    QVERIFY(r.sink.hasAction("retry"));

    // The file is gone: Retry says so instead of starting.
    QFile::remove(path);
    QVERIFY(r.service.retry(id2, &en, &em).isEmpty());
    QCOMPARE(en, QStringLiteral("org.mediashare.Error.InvalidArgument"));

    // "Try again" must still find the transfer: no idle exit while it is on offer.
    r.settings.set(QStringLiteral("receiveMode"), QStringLiteral("off"));
    QVERIFY(!r.service.hasClients());
    QVERIFY(!r.service.idle());
}

void TestServiceTransfers::cancelByUserAndByPeer()
{
    Rig r;
    // Cancel from the notification's button.
    const QString id = r.startSend({ r.writeFile("a.bin", 4096) });
    TransferSession *s = r.fake->lastSession();
    s->setState(TransferSession::AwaitingAccept);
    s->setState(TransferSession::Transferring);
    QVERIFY(r.service.cancel(id));
    QCOMPARE(r.map(id).value("phase").toString(), QStringLiteral("cancelled"));
    QCOMPARE(r.map(id).value("errorCode").toString(), QStringLiteral("cancelled-by-user"));
    QCOMPARE(r.map(id).value("canRetry").toBool(), false);
    QCOMPARE(r.sink.closed, QStringList({ id }));
    QCOMPARE(r.sink.count(id, NotificationSpec::Result), 0);

    // The sender gives up in the middle of a receive.
    TransferSession *in = r.incoming({ Rig::item("b.bin", 10 * MiB) });
    const QString rid = r.lastId();
    r.service.accept(rid);
    in->setState(TransferSession::Transferring);
    r.clock += 1000;
    in->addProgress(0, MiB);
    in->cancel();
    QCOMPARE(r.map(rid).value("errorCode").toString(), QStringLiteral("cancelled-by-peer"));
    QCOMPARE(r.sink.last().transferId, rid);
    QCOMPARE(r.sink.last().kind, NotificationSpec::Result);
    QCOMPARE(r.sink.last().body, QStringLiteral("Pixel 8 cancelled the transfer"));

    // The sender withdraws a request nobody answered yet: it just disappears.
    TransferSession *w = r.incoming({ Rig::item("c.bin", MiB) });
    const QString wid = r.lastId();
    w->cancel();
    QCOMPARE(r.sink.count(wid, NotificationSpec::Result), 0);
    QVERIFY(r.sink.closed.contains(wid));
}

void TestServiceTransfers::unknownTotalReportsTheRealSizeAtTheEnd()
{
    Rig r;
    TransferSession *s = r.incoming({ Rig::item("clip.mov", 0) });
    const QString id = r.lastId();
    QCOMPARE(r.sink.last().body, QStringLiteral("clip.mov"));   // no size in the request
    r.service.accept(id);
    s->setState(TransferSession::Transferring);

    r.clock += 1000;
    s->addProgress(0, 3 * MiB);
    QVariantMap m = r.map(id);
    QCOMPARE(m.value("totalSize").toLongLong(), qint64(0));
    QCOMPARE(m.value("totalExact").toBool(), false);
    QCOMPARE(m.value("etaSec").toLongLong(), qint64(-1));
    QCOMPARE(m.value("bytesPerSec").toLongLong(), 3 * MiB);
    QCOMPARE(r.sink.last().kind, NotificationSpec::Progress);
    QVERIFY(r.sink.last().progress < 0);                        // no percentage
    QCOMPARE(r.sink.last().body, QStringLiteral("3.0 MB · 3.0 MB/s"));

    r.clock += 1000;
    s->addProgress(0, 5 * MiB);
    s->setState(TransferSession::Done);
    m = r.map(id);
    QCOMPARE(m.value("totalSize").toLongLong(), 5 * MiB);       // what really arrived
    QCOMPARE(m.value("totalExact").toBool(), true);
    QCOMPARE(r.history.list(1).first().value("size").toLongLong(), 5 * MiB);
}

void TestServiceTransfers::receivedFilePathsAndOpenAction()
{
    Rig r;
    TransferSession *s = r.incoming({ Rig::item("report.pdf", 2048) });
    const QString id = r.lastId();
    r.service.accept(id);
    s->setState(TransferSession::Transferring);
    QCOMPARE(r.map(id).value("files").value<QList<QVariantMap>>().first().value("path").toString(),
             QString());

    // The transport saved it under another name (one with that name was there already).
    QFile f(r.saveDir() + QStringLiteral("/report (1).pdf"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(QByteArray(2048, 'x'));
    f.close();
    s->addProgress(0, 2048);
    s->setFilePath(0, f.fileName());
    s->setState(TransferSession::Done);

    const QVariantMap m = r.map(id);
    QCOMPARE(m.value("files").value<QList<QVariantMap>>().first().value("path").toString(), f.fileName());
    const NotificationSpec &n = r.sink.last();
    QCOMPARE(n.summary, QStringLiteral("Received a file from Pixel 8"));
    NotificationAction tap;
    for (const NotificationAction &a : n.actions)
        if (a.name == QLatin1String("default"))
            tap = a;
    QCOMPARE(tap.target, NotificationAction::OpenFile);
    QCOMPARE(tap.argument, QUrl::fromLocalFile(f.fileName()).toString());
    QCOMPARE(r.history.list(1).first().value("paths").toStringList(), QStringList({ f.fileName() }));

    // A transport that reports no path (AirDrop): the file under its name in the save folder.
    TransferSession *s2 = r.incoming({ Rig::item("photo.heic", 100) });
    const QString id2 = r.lastId();
    r.service.accept(id2);
    s2->setState(TransferSession::Transferring);
    QFile g(r.saveDir() + QStringLiteral("/photo.heic"));
    QVERIFY(g.open(QIODevice::WriteOnly));
    g.write(QByteArray(100, 'x'));
    g.close();
    s2->addProgress(0, 100);
    s2->setState(TransferSession::Done);
    QCOMPARE(r.map(id2).value("files").value<QList<QVariantMap>>().first().value("path").toString(),
             g.fileName());
}

void TestServiceTransfers::duplicateOfferIsAnsweredOnce()
{
    Rig r;
    TransferSession *first = r.incoming({ Rig::item("a.jpg", MiB) }, QStringLiteral("MacBook"));
    const QString id1 = r.lastId();
    r.clock += 500;
    TransferSession *second = r.incoming({ Rig::item("a.jpg", MiB) }, QStringLiteral("MacBook"));
    const QString id2 = r.lastId();
    QVERIFY(id1 != id2);
    QCOMPARE(r.requests.size(), 2);             // clients see both
    QCOMPARE(r.sink.published.size(), 1);       // the user is asked once
    r.second(2);
    QCOMPARE(r.sink.published.size(), 1);

    // Accept on the notification (the first id): the newest offer is the live one.
    QSignalSpy accepted(second, &TransferSession::accepted);
    QVERIFY(r.service.accept(id1));
    QCOMPARE(first->state(), TransferSession::Rejected);
    QCOMPARE(accepted.count(), 1);
    second->setState(TransferSession::Transferring);
    QCOMPARE(r.sink.closed, QStringList({ id1 }));
    QCOMPARE(r.sink.last().transferId, id2);
    QCOMPARE(r.sink.last().kind, NotificationSpec::Progress);
}

void TestServiceTransfers::lastMapSurvivesTheSession()
{
    Rig r;
    TransferSession *s = r.incoming({ Rig::item("a.jpg", MiB) });
    const QString id = r.lastId();
    r.service.accept(id);
    s->setState(TransferSession::Transferring);
    s->addProgress(0, MiB);
    s->setState(TransferSession::Done);
    delete s;       // the transport drops its session

    const QVariantMap m = r.map(id);
    QCOMPARE(m.value("state").toString(), QStringLiteral("done"));
    QCOMPARE(m.value("phase").toString(), QStringLiteral("done"));
    QCOMPARE(m.value("fileCount").toInt(), 1);
    QCOMPARE(m.value("totalDone").toLongLong(), MiB);
    r.second(3);    // and the tick copes with it
    QCOMPARE(r.sink.count(id, NotificationSpec::Result), 1);
}

void TestServiceTransfers::sessionDroppedUnfinishedEndsAsFailed()
{
    Rig r;
    const QString id = r.startSend({ r.writeFile("a.bin", 4096) });
    TransferSession *s = r.fake->lastSession();
    s->setState(TransferSession::AwaitingAccept);
    s->setState(TransferSession::Transferring);
    delete s;

    const QVariantMap m = r.map(id);
    QCOMPARE(m.value("state").toString(), QStringLiteral("failed"));
    QCOMPARE(m.value("phase").toString(), QStringLiteral("failed"));
    QCOMPARE(m.value("errorCode").toString(), QStringLiteral("service-stopped"));
    QCOMPARE(r.sink.last().kind, NotificationSpec::Result);
    QVERIFY(r.sink.last().failure);
    QCOMPARE(r.history.list(1).first().value("result").toString(), QStringLiteral("failed"));
    r.second(2);
}

void TestServiceTransfers::daemonStaysWhileATransferRuns()
{
    Rig r;
    r.service.clientSeen(QStringLiteral(":1.9"));
    const QString id = r.startSend({ r.writeFile("a.bin", 4096) });
    TransferSession *s = r.fake->lastSession();
    s->setState(TransferSession::AwaitingAccept);

    // Receiving ends and the share sheet (or the app) closes while the receiver has not
    // answered yet.
    r.settings.set(QStringLiteral("receiveMode"), QStringLiteral("off"));
    r.service.clientGone(QStringLiteral(":1.9"));
    QVERIFY(!r.service.hasClients());
    QVERIFY(!r.service.receiveActive());
    QVERIFY(!r.service.idle());
    QVERIFY(r.fake->isStarted());       // the protocol keeps running for the transfer
    s->setState(TransferSession::Transferring);
    r.second(30);
    QVERIFY(!r.service.idle());
    QCOMPARE(r.sink.last().kind, NotificationSpec::Progress);

    s->addProgress(0, 4096);
    s->setState(TransferSession::Done);
    QVERIFY(r.service.idle());
    QCOMPARE(r.sink.last().kind, NotificationSpec::Result);

    // A waiting request also keeps the daemon: its Accept button must find it.
    r.settings.set(QStringLiteral("receiveMode"), QStringLiteral("always"));
    r.incoming({ Rig::item("b.bin", 10) });
    r.settings.set(QStringLiteral("receiveMode"), QStringLiteral("off"));
    QVERIFY(!r.service.idle());
}

// AirDrop: the upload is written long before the receiver has unpacked and confirmed it.
void TestServiceTransfers::airdropSendFinishingIsNotDone()
{
    Rig r;
    r.addon->pushPeer(QStringLiteral("iPad"));
    QString peerId;
    for (const QVariantMap &p : r.service.peers())
        if (p.value("name").toString() == QLatin1String("iPad"))
            peerId = p.value("id").toString();
    QVERIFY(!peerId.isEmpty());
    QString en, em;
    const QString id = r.service.send(peerId, { r.writeFile("photo.jpg", 74892) }, QStringLiteral("airdrop"),
                                      &en, &em);
    QVERIFY2(!id.isEmpty(), qPrintable(em));
    r.addon->named(QStringLiteral("s1"));
    QCOMPARE(r.map(id).value("phase").toString(), QStringLiteral("awaiting-peer"));

    r.second(29);       // accepted after half a minute
    r.addon->pushProgress(QStringLiteral("s1"), 30000, 74892);
    QCOMPARE(r.map(id).value("phase").toString(), QStringLiteral("transferring"));
    r.clock += 300;
    r.addon->pushProgress(QStringLiteral("s1"), 74892, 74892);

    QVariantMap m = r.map(id);
    QCOMPARE(m.value("state").toString(), QStringLiteral("transferring"));
    QCOMPARE(m.value("phase").toString(), QStringLiteral("finishing"));
    QCOMPARE(m.value("etaSec").toLongLong(), qint64(-1));
    QCOMPARE(m.value("stalled").toBool(), false);
    QCOMPARE(r.sink.last().kind, NotificationSpec::Progress);
    QVERIFY(r.sink.last().progress < 0);
    QCOMPARE(r.sink.last().body, QStringLiteral("Sent. Waiting for iPad to save the files"));

    // Up to a minute of that: never "stalled", never a result.
    r.second(40);
    m = r.map(id);
    QCOMPARE(m.value("phase").toString(), QStringLiteral("finishing"));
    QCOMPARE(m.value("stalled").toBool(), false);
    QCOMPARE(r.sink.count(id, NotificationSpec::Result), 0);

    r.addon->pushEnded(QStringLiteral("s1"), QStringLiteral("delivered"));
    QCOMPARE(r.map(id).value("phase").toString(), QStringLiteral("done"));
    QCOMPARE(r.sink.last().kind, NotificationSpec::Result);
    QCOMPARE(r.sink.last().summary, QStringLiteral("Sent a file to iPad"));
}

void TestServiceTransfers::airdropReceiveEstimateAndErrorCodes()
{
    Rig r;
    // An offer without sizes: the add-on's total is compressed bytes, an estimate.
    AirDropBackend::OfferedFile f;
    f.name = QStringLiteral("IMG_0042.HEIC");
    r.addon->pushOffer(QStringLiteral("k1"), QStringLiteral("iPad"), { f });
    const QString id = r.lastId();
    QCOMPARE(r.sink.last().kind, NotificationSpec::Request);
    QCOMPARE(r.sink.last().body, QStringLiteral("IMG_0042.HEIC"));
    r.service.accept(id);

    r.clock += 1000;
    r.addon->pushProgress(QStringLiteral("k1"), 2 * MiB, 0);     // not even an estimate yet
    QVERIFY(r.sink.last().progress < 0);
    QCOMPARE(r.map(id).value("totalSize").toLongLong(), qint64(0));

    r.clock += 1000;
    r.addon->pushProgress(QStringLiteral("k1"), 5 * MiB, 10 * MiB);
    QVariantMap m = r.map(id);
    QCOMPARE(m.value("totalSize").toLongLong(), 10 * MiB);
    QCOMPARE(m.value("totalExact").toBool(), false);
    QCOMPARE(m.value("etaSec").toLongLong(), qint64(-1));
    r.second();
    QVERIFY2(r.sink.last().body.startsWith(QStringLiteral("about 50 %")), qPrintable(r.sink.last().body));

    // The final progress carries the real size, then the session ends.
    r.clock += 1000;
    r.addon->pushProgress(QStringLiteral("k1"), 10 * MiB + 4096, 10 * MiB + 4096);
    QCOMPARE(r.map(id).value("phase").toString(), QStringLiteral("finishing"));
    r.addon->pushEnded(QStringLiteral("k1"), QStringLiteral("received"));
    m = r.map(id);
    QCOMPARE(m.value("phase").toString(), QStringLiteral("done"));
    QCOMPARE(m.value("totalSize").toLongLong(), 10 * MiB + 4096);
    QCOMPARE(m.value("totalExact").toBool(), true);

    // The sender withdrew its offer.
    r.addon->pushOffer(QStringLiteral("k2"), QStringLiteral("iPad"), { f });
    const QString id2 = r.lastId();
    r.addon->pushEnded(QStringLiteral("k2"), QStringLiteral("failed"), QStringLiteral("withdrawn"),
                       QStringLiteral("the sender cancelled"));
    QCOMPARE(r.map(id2).value("errorCode").toString(), QStringLiteral("cancelled-by-peer"));

    // The upload stalled on the add-on's side.
    r.addon->pushOffer(QStringLiteral("k3"), QStringLiteral("iPad"), { f });
    const QString id3 = r.lastId();
    r.service.accept(id3);
    r.addon->pushEnded(QStringLiteral("k3"), QStringLiteral("failed"), QStringLiteral("receive-failed"),
                       QStringLiteral("the upload stalled: no data for 45 s"));
    QCOMPARE(r.map(id3).value("errorCode").toString(), QStringLiteral("link-lost"));
    QCOMPARE(r.sink.last().summary, QStringLiteral("Could not receive from iPad"));
}

void TestServiceTransfers::shutdownClosesRunningNotifications()
{
    Rig r;
    // A finished one, a running one, a waiting one.
    TransferSession *done = r.incoming({ Rig::item("a.jpg", 10) });
    const QString doneId = r.lastId();
    r.service.accept(doneId);
    done->setState(TransferSession::Transferring);
    done->setState(TransferSession::Done);
    TransferSession *running = r.incoming({ Rig::item("b.jpg", 10 * MiB) });
    const QString runningId = r.lastId();
    r.service.accept(runningId);
    running->setState(TransferSession::Transferring);
    r.incoming({ Rig::item("c.jpg", 10) });
    const QString waitingId = r.lastId();

    r.service.shutdown();
    QStringList closed = r.sink.closed;
    closed.sort();
    QStringList expected({ runningId, waitingId });
    expected.sort();
    QCOMPARE(closed, expected);     // the result stays in the events view
}

void TestServiceTransfers::historyColumnsAndSettings()
{
    Rig r;
    TransferSession *s = r.incoming({ Rig::item("a.bin", 10 * MiB), Rig::item("b.bin", 10 * MiB) });
    const QString id = r.lastId();
    r.service.accept(id);
    s->setState(TransferSession::Transferring);
    s->addProgress(0, 4 * MiB);
    s->setState(TransferSession::Failed, QStringLiteral("timed out"));

    const QVariantMap h = r.history.list(1).first();
    QCOMPARE(h.value("result").toString(), QStringLiteral("failed"));
    QCOMPARE(h.value("errorCode").toString(), QStringLiteral("link-lost"));
    QCOMPARE(h.value("bytesDone").toLongLong(), 4 * MiB);
    QCOMPARE(h.value("size").toLongLong(), 20 * MiB);
    QCOMPARE(h.value("fileCount").toInt(), 2);
    QCOMPARE(h.value("summary").toString(), QStringLiteral("2 files"));
    QCOMPARE(h.value("paths").toStringList(), QStringList());

    // The 10-minute receive mode says when it ends.
    QSignalSpy changed(&r.service, &Service::settingChanged);
    QCOMPARE(r.service.settingsMap().value("receiveUntil").toLongLong(), qint64(0));
    r.settings.set(QStringLiteral("receiveMode"), QStringLiteral("10min"));
    QCOMPARE(r.service.settingsMap().value("receiveUntil").toLongLong(), r.clock + 10 * 60 * 1000);
    r.settings.set(QStringLiteral("receiveMode"), QStringLiteral("off"));
    QCOMPARE(r.service.settingsMap().value("receiveUntil").toLongLong(), qint64(0));
    int untilSignals = 0;
    for (const QList<QVariant> &args : changed)
        if (args.first().toString() == QLatin1String("receiveUntil"))
            ++untilSignals;
    QCOMPARE(untilSignals, 2);
    QVERIFY(!r.service.setSetting(QStringLiteral("receiveUntil"), qint64(5)));
}

void TestServiceTransfers::firstRunSetting()
{
    Rig r;
    QCOMPARE(r.service.settingsMap().value("firstRunDone"), QVariant(false));
    QSignalSpy changed(&r.service, &Service::settingChanged);
    QVERIFY(!r.service.setSetting(QStringLiteral("firstRunDone"), QStringLiteral("yes")));
    QVERIFY(r.service.setSetting(QStringLiteral("firstRunDone"), true));
    QCOMPARE(changed.count(), 1);
    QCOMPARE(changed.first().at(1), QVariant(true));
    QCOMPARE(r.service.settingsMap().value("firstRunDone"), QVariant(true));
    // Kept in the file: a new Settings object reads it back as a bool
    Settings again(r.settings.dataDir());
    QCOMPARE(again.all().value("firstRunDone"), QVariant(true));
}

// A database written before errorCode, bytesDone, fileCount and paths existed.
void TestServiceTransfers::historyOfAnOlderVersionIsMigrated()
{
    QTemporaryDir dir;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("old"));
        db.setDatabaseName(dir.path() + QStringLiteral("/history.sqlite"));
        QVERIFY(db.open());
        QSqlQuery q(db);
        QVERIFY(q.exec(QStringLiteral("CREATE TABLE history ("
                                      "id INTEGER PRIMARY KEY AUTOINCREMENT, direction TEXT, peerName TEXT,"
                                      "protocol TEXT, summary TEXT, size INTEGER, time INTEGER, result TEXT)")));
        QVERIFY(q.exec(QStringLiteral("INSERT INTO history (direction, peerName, protocol, summary, size, time,"
                                      " result) VALUES ('receive', 'Pixel 8', 'localsend', 'a.jpg', 1234,"
                                      " 1700000000000, 'done')")));
        db.close();
    }
    QSqlDatabase::removeDatabase(QStringLiteral("old"));

    for (int run = 0; run < 2; ++run) {     // the second start finds the new columns in place
        History history(dir.path());
        QVERIFY(history.isOpen());
        const QVariantMap old = history.list(0).last();
        QCOMPARE(old.value("summary").toString(), QStringLiteral("a.jpg"));
        QCOMPARE(old.value("size").toLongLong(), qint64(1234));
        QCOMPARE(old.value("result").toString(), QStringLiteral("done"));
        QCOMPARE(old.value("errorCode").toString(), QString());
        QCOMPARE(old.value("bytesDone").toLongLong(), qint64(0));
        QCOMPARE(old.value("fileCount").toInt(), 0);
        QCOMPARE(old.value("paths").toStringList(), QStringList());
        if (run == 0) {
            history.add(QStringLiteral("send"), QStringLiteral("Mac"), QStringLiteral("airdrop"),
                        QStringLiteral("2 files"), 100, QStringLiteral("failed"), QStringLiteral("link-lost"),
                        40, 2, QStringList({ "/a", "/b" }));
        }
        QCOMPARE(history.list(0).size(), 2);
        const QVariantMap added = history.list(1).first();
        QCOMPARE(added.value("errorCode").toString(), QStringLiteral("link-lost"));
        QCOMPARE(added.value("bytesDone").toLongLong(), qint64(40));
        QCOMPARE(added.value("paths").toStringList(), QStringList({ "/a", "/b" }));
    }
}

QTEST_GUILESS_MAIN(TestServiceTransfers)
#include "test_service_transfers.moc"
