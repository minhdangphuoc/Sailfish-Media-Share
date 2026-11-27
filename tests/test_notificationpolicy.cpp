// NotificationPolicy decides what is shown outside the app for a transfer. The sink is a
// fake that records what was published, so these tests need no notification service.

#include "notificationpolicy.h"

#include <QTranslator>
#include <QtTest>

using namespace MediaShare;

namespace {

class FakeSink : public NotificationSink
{
public:
    QList<NotificationSpec> published;
    QStringList closed;
    QStringList forgotten;
    int purged = 0;

    void publish(const NotificationSpec &spec) override { published << spec; }
    void close(const QString &id) override { closed << id; }
    void forget(const QString &id) override { forgotten << id; }
    void purgeStale() override { ++purged; }

    const NotificationSpec &last() const { return published.last(); }
};

// Stands in for the compiled catalogue: knows two ids, like a translation that is not complete.
class FakeCatalogue : public QTranslator
{
public:
    bool isEmpty() const override { return false; }
    QString translate(const char *, const char *sourceText, const char *, int n) const override
    {
        if (!qstrcmp(sourceText, "media_share-no-request_files"))
            return n == 1 ? QStringLiteral("%1 schickt %n Datei") : QStringLiteral("%1 schickt %n Dateien");
        if (!qstrcmp(sourceText, "media_share-no-action_accept"))
            return QStringLiteral("Annehmen");
        return QString();
    }
};

const qint64 MiB = 1024 * 1024;

QVariantMap fileMap(const QString &name, qint64 size, const QString &path = QString())
{
    QVariantMap f;
    f["name"] = name;
    f["size"] = size;
    f["path"] = path;
    return f;
}

// A transfer map as the daemon builds it (docs/dbus-api.md), with only what the policy reads.
QVariantMap transfer(const QString &id, const QString &direction, const QString &phase,
                     const QVariantList &files, qint64 done = 0)
{
    QVariantMap t;
    qint64 total = 0;
    for (const QVariant &f : files)
        total += f.toMap().value("size").toLongLong();
    t["id"] = id;
    t["direction"] = direction;
    t["peerName"] = QStringLiteral("Pixel 8");
    t["protocol"] = QStringLiteral("localsend");
    t["phase"] = phase;
    t["files"] = files;
    t["totalSize"] = total;
    t["totalDone"] = done;
    t["totalExact"] = total > 0;
    t["bytesPerSec"] = qint64(0);
    t["etaSec"] = qint64(-1);
    t["stalled"] = false;
    t["startedAt"] = qint64(0);
    t["errorCode"] = QString();
    t["error"] = QString();
    t["saveDir"] = direction == "receive" ? QStringLiteral("/home/u/Downloads") : QString();
    t["kind"] = QStringLiteral("files");
    t["canRetry"] = false;
    return t;
}

QVariantList threeFiles()
{
    return QVariantList() << fileMap("IMG_1.jpg", 4 * MiB) << fileMap("IMG_2.jpg", 4 * MiB)
                          << fileMap("IMG_3.jpg", 4 * MiB);
}

QVariantList oneFile(const QString &path = QString())
{
    return QVariantList() << fileMap("report.pdf", 10 * MiB, path);
}

const NotificationAction *findAction(const NotificationSpec &n, const QString &name)
{
    for (const NotificationAction &a : n.actions)
        if (a.name == name)
            return &a;
    return nullptr;
}

QStringList actionNames(const NotificationSpec &n)
{
    QStringList names;
    for (const NotificationAction &a : n.actions)
        names << a.name;
    return names;
}

} // namespace

class TestNotificationPolicy : public QObject
{
    Q_OBJECT

private slots:
    void requestIsPublishedWithActions();
    void requestWordingForOneFileAndUnknownSize();
    void requestIsPublishedOnce();
    void acceptTurnsTheSameNotificationIntoProgress();
    void progressIsThrottledToOnePerSecond();
    void unchangedPercentIsNotPublished();
    void phaseChangeIsPublishedAtOnce();
    void unknownTotalShowsBytesAndSpeed();
    void estimatedTotalSaysAbout();
    void stalledAndTimeRemaining();
    void finishingIsIndeterminateAndNeverFull();
    void sendGetsProgressFromItsStart();
    void receivedOneFileOpensIt();
    void receivedSeveralFilesOpensTheApp();
    void sentIsQuietWhileTheUiIsInFront();
    void failedSendOffersRetry();
    void declinedByPeerIsAResult();
    void missedRequestIsQuiet();
    void userActionsCloseWithoutResult();
    void withdrawnRequestIsClosed();
    void peerCancelDuringTransferIsAFailure();
    void nothingAfterTheResult();
    void duplicateRequestIsAnnouncedOnce();
    void purgeShutdownDismissAndForget();
    void formatting();
    void textsComeFromTheCatalogueWithEnglishFallback();
};

void TestNotificationPolicy::requestIsPublishedWithActions()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    p.update(transfer("t1", "receive", "awaiting-user", threeFiles()), 1000);

    QCOMPARE(sink.published.size(), 1);
    const NotificationSpec &n = sink.last();
    QCOMPARE(n.transferId, QStringLiteral("t1"));
    QCOMPARE(n.kind, NotificationSpec::Request);
    QCOMPARE(n.urgency, NotificationSpec::Critical);
    QVERIFY(n.preview);
    QVERIFY(!n.hasProgress);    // a progress value would suppress the pop-up
    QCOMPARE(n.summary, QStringLiteral("Pixel 8 wants to send you 3 files"));
    QCOMPARE(n.body, QStringLiteral("IMG_1.jpg, IMG_2.jpg and 1 more · 12.0 MB"));
    QCOMPARE(actionNames(n), QStringList({ "decline", "accept", "default" }));
    QCOMPARE(findAction(n, "accept")->target, NotificationAction::Accept);
    QCOMPARE(findAction(n, "decline")->target, NotificationAction::Decline);
    QCOMPARE(findAction(n, "default")->target, NotificationAction::OpenTransfer);
    QCOMPARE(findAction(n, "default")->argument, QStringLiteral("t1"));
    QVERIFY(!findAction(n, "accept")->label.isEmpty());
}

void TestNotificationPolicy::requestWordingForOneFileAndUnknownSize()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    p.update(transfer("t1", "receive", "awaiting-user", QVariantList() << fileMap("a.heic", 0)), 0);
    QCOMPARE(sink.last().summary, QStringLiteral("Pixel 8 wants to send you a file"));
    QCOMPARE(sink.last().body, QStringLiteral("a.heic"));   // no "0 B" for an unknown size
}

void TestNotificationPolicy::requestIsPublishedOnce()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    const QVariantMap t = transfer("t1", "receive", "awaiting-user", threeFiles());
    for (int i = 0; i < 60; ++i)
        p.update(t, i * 1000);      // the service's tick, for the whole accept window
    QCOMPARE(sink.published.size(), 1);
}

void TestNotificationPolicy::acceptTurnsTheSameNotificationIntoProgress()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    p.update(transfer("t1", "receive", "awaiting-user", threeFiles()), 0);
    p.update(transfer("t1", "receive", "transferring", threeFiles(), 3 * MiB), 100);

    QCOMPARE(sink.published.size(), 2);
    QVERIFY(sink.closed.isEmpty());     // replaced in place, never closed and reopened
    const NotificationSpec &n = sink.last();
    QCOMPARE(n.transferId, QStringLiteral("t1"));
    QCOMPARE(n.kind, NotificationSpec::Progress);
    QCOMPARE(n.urgency, NotificationSpec::Low);
    QVERIFY(!n.preview);
    QVERIFY(n.hasProgress);
    QCOMPARE(n.progress, 0.25);
    QCOMPARE(n.summary, QStringLiteral("Receiving from Pixel 8"));
    QCOMPARE(n.body, QStringLiteral("25 % · 3.0 MB of 12.0 MB"));
    QCOMPARE(actionNames(n), QStringList({ "cancel", "default" }));
    QCOMPARE(findAction(n, "cancel")->target, NotificationAction::Cancel);
}

void TestNotificationPolicy::progressIsThrottledToOnePerSecond()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    const QVariantList files = QVariantList() << fileMap("big.bin", 1000 * MiB);
    // 10 s of updates four times a second, each with a new percent.
    int n = 0;
    for (qint64 ms = 0; ms < 10000; ms += 250)
        p.update(transfer("t1", "receive", "transferring", files, (++n) * 20 * MiB), ms);
    QCOMPARE(sink.published.size(), 10);
    for (int i = 1; i < sink.published.size(); ++i)
        QVERIFY(sink.published[i].progress > sink.published[i - 1].progress);

    // The final update is always sent, however soon after the last one.
    QVariantMap done = transfer("t1", "receive", "done", files, 1000 * MiB);
    p.update(done, 9760);
    QCOMPARE(sink.published.size(), 11);
    QCOMPARE(sink.last().kind, NotificationSpec::Result);
}

void TestNotificationPolicy::unchangedPercentIsNotPublished()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    const QVariantList files = QVariantList() << fileMap("big.bin", 1000 * MiB);
    p.update(transfer("t1", "send", "transferring", files, 100 * MiB), 0);
    // Bytes move, the whole percent does not: nothing new to show for 5 s.
    for (int i = 1; i <= 5; ++i)
        p.update(transfer("t1", "send", "transferring", files, 100 * MiB + i * MiB), i * 1000);
    QCOMPARE(sink.published.size(), 1);
    p.update(transfer("t1", "send", "transferring", files, 110 * MiB), 6000);
    QCOMPARE(sink.published.size(), 2);
}

void TestNotificationPolicy::phaseChangeIsPublishedAtOnce()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    p.update(transfer("t1", "send", "awaiting-peer", oneFile()), 0);
    p.update(transfer("t1", "send", "transferring", oneFile(), MiB), 10);
    p.update(transfer("t1", "send", "finishing", oneFile(), 10 * MiB), 20);
    QCOMPARE(sink.published.size(), 3);
}

void TestNotificationPolicy::unknownTotalShowsBytesAndSpeed()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    const QVariantList files = QVariantList() << fileMap("clip.mov", 0);
    QVariantMap t = transfer("t1", "receive", "transferring", files, 5 * MiB + 600 * 1024);
    t["bytesPerSec"] = qint64(2 * MiB + 100 * 1024);
    p.update(t, 0);
    const NotificationSpec &n = sink.last();
    QVERIFY(n.hasProgress);
    QVERIFY(n.progress < 0);                    // total unknown: indeterminate
    QCOMPARE(n.body, QStringLiteral("5.6 MB · 2.1 MB/s"));
    QVERIFY(!n.body.contains(QLatin1Char('%')));

    // Updates follow the shown amount of bytes, still at most one per second.
    t["totalDone"] = 5 * MiB + 610 * 1024;      // still "5.6 MB"
    p.update(t, 2000);
    QCOMPARE(sink.published.size(), 1);
    t["totalDone"] = 6 * MiB;
    p.update(t, 2500);
    QCOMPARE(sink.published.size(), 2);
    t["totalDone"] = 7 * MiB;
    p.update(t, 2900);
    QCOMPARE(sink.published.size(), 2);
    p.update(t, 3500);
    QCOMPARE(sink.published.size(), 3);
}

void TestNotificationPolicy::estimatedTotalSaysAbout()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    QVariantMap t = transfer("t1", "receive", "transferring", oneFile(), 5 * MiB);
    t["totalExact"] = false;
    t["bytesPerSec"] = qint64(MiB);
    p.update(t, 0);
    QCOMPARE(sink.last().body, QStringLiteral("about 50 % · 5.0 MB · 1.0 MB/s"));
    QCOMPARE(sink.last().progress, 0.5);
}

void TestNotificationPolicy::stalledAndTimeRemaining()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    QVariantMap t = transfer("t1", "receive", "transferring", oneFile(), 5 * MiB);
    t["bytesPerSec"] = qint64(MiB);
    t["etaSec"] = qint64(95);
    p.update(t, 0);
    QCOMPARE(sink.last().body, QStringLiteral("50 % · 5.0 MB of 10.0 MB · about 2 min left"));

    t["stalled"] = true;
    t["bytesPerSec"] = qint64(0);
    t["etaSec"] = qint64(-1);
    p.update(t, 5000);
    QCOMPARE(sink.published.size(), 2);     // same percent, but the state changed
    QVERIFY(sink.last().body.endsWith(QStringLiteral("waiting for Pixel 8…")));
    QCOMPARE(sink.last().progress, 0.5);    // the bar keeps its value
}

void TestNotificationPolicy::finishingIsIndeterminateAndNeverFull()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    // Every byte written, still transferring: 99 % at most.
    p.update(transfer("t1", "send", "transferring", oneFile(), 10 * MiB), 0);
    QCOMPARE(sink.last().progress, 0.99);
    QVERIFY(sink.last().body.startsWith(QStringLiteral("99 %")));

    p.update(transfer("t1", "send", "finishing", oneFile(), 10 * MiB), 100);
    QCOMPARE(sink.last().kind, NotificationSpec::Progress);
    QVERIFY(sink.last().progress < 0);
    QCOMPARE(sink.last().body, QStringLiteral("Sent. Waiting for Pixel 8 to save the files"));
    QVERIFY(findAction(sink.last(), "cancel"));

    p.update(transfer("t2", "receive", "finishing", oneFile(), 10 * MiB), 100);
    QCOMPARE(sink.last().body, QStringLiteral("Saving…"));
}

void TestNotificationPolicy::sendGetsProgressFromItsStart()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    p.update(transfer("t1", "send", "connecting", oneFile()), 0);
    QCOMPARE(sink.published.size(), 1);
    QCOMPARE(sink.last().kind, NotificationSpec::Progress);
    QCOMPARE(sink.last().summary, QStringLiteral("Sending to Pixel 8"));
    QVERIFY(sink.last().progress < 0);
    QVERIFY(!sink.last().preview);

    p.update(transfer("t1", "send", "awaiting-peer", oneFile()), 10);
    QCOMPARE(sink.last().body, QStringLiteral("Waiting for Pixel 8 to accept"));
    QVERIFY(sink.last().progress < 0);
    // Waiting for the peer for a minute does not publish again.
    for (int i = 1; i < 60; ++i)
        p.update(transfer("t1", "send", "awaiting-peer", oneFile()), i * 1000);
    QCOMPARE(sink.published.size(), 2);
}

void TestNotificationPolicy::receivedOneFileOpensIt()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    p.update(transfer("t1", "receive", "transferring", oneFile(), MiB), 0);
    p.update(transfer("t1", "receive", "done", oneFile("/home/u/Downloads/report.pdf"), 10 * MiB), 500);

    const NotificationSpec &n = sink.last();
    QCOMPARE(n.kind, NotificationSpec::Result);
    QCOMPARE(n.urgency, NotificationSpec::Normal);
    QVERIFY(n.preview);
    QVERIFY(!n.hasProgress);
    QVERIFY(!n.failure);
    QCOMPARE(n.summary, QStringLiteral("Received a file from Pixel 8"));
    QCOMPARE(n.body, QStringLiteral("report.pdf"));
    QCOMPARE(findAction(n, "default")->target, NotificationAction::OpenFile);
    QCOMPARE(findAction(n, "default")->argument, QStringLiteral("file:///home/u/Downloads/report.pdf"));
    QCOMPARE(findAction(n, "show")->target, NotificationAction::OpenTransfer);
    QVERIFY(!findAction(n, "cancel"));

    // No path known (the transport could not tell): the tap opens the app.
    p.update(transfer("t2", "receive", "done", oneFile(), 10 * MiB), 500);
    QCOMPARE(findAction(sink.last(), "default")->target, NotificationAction::OpenTransfer);
}

void TestNotificationPolicy::receivedSeveralFilesOpensTheApp()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    p.update(transfer("t1", "receive", "done", threeFiles(), 12 * MiB), 0);
    const NotificationSpec &n = sink.last();
    QCOMPARE(n.summary, QStringLiteral("Received 3 files from Pixel 8"));
    QCOMPARE(n.body, QStringLiteral("/home/u/Downloads"));
    QCOMPARE(actionNames(n), QStringList({ "default" }));
    QCOMPARE(findAction(n, "default")->target, NotificationAction::OpenTransfer);
}

void TestNotificationPolicy::sentIsQuietWhileTheUiIsInFront()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    p.update(transfer("t1", "send", "done", threeFiles(), 12 * MiB), 0);
    QCOMPARE(sink.last().summary, QStringLiteral("Sent 3 files to Pixel 8"));
    QVERIFY(sink.last().preview);

    p.setUiActive(true);
    p.update(transfer("t2", "send", "done", oneFile(), 10 * MiB), 0);
    QCOMPARE(sink.last().summary, QStringLiteral("Sent a file to Pixel 8"));
    QVERIFY(!sink.last().preview);          // still published: the entry exists

    // Everything else is announced the same way with a UI in front.
    p.update(transfer("t3", "receive", "awaiting-user", oneFile()), 0);
    QVERIFY(sink.last().preview);
    p.update(transfer("t4", "receive", "done", oneFile(), 10 * MiB), 0);
    QVERIFY(sink.last().preview);

    QVariantMap text = transfer("t5", "send", "done", QVariantList() << fileMap("message.txt", 12), 12);
    text["kind"] = QStringLiteral("text");
    p.setUiActive(false);
    p.update(text, 0);
    QCOMPARE(sink.last().summary, QStringLiteral("Sent a message to Pixel 8"));
}

void TestNotificationPolicy::failedSendOffersRetry()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    p.update(transfer("t1", "send", "transferring", oneFile(), MiB), 0);
    QVariantMap t = transfer("t1", "send", "failed", oneFile(), MiB);
    t["errorCode"] = QStringLiteral("link-lost");
    t["error"] = QStringLiteral("timed out");
    t["canRetry"] = true;
    p.update(t, 100);

    const NotificationSpec &n = sink.last();
    QCOMPARE(n.kind, NotificationSpec::Result);
    QVERIFY(n.failure);
    QVERIFY(n.preview);
    QVERIFY(!n.hasProgress);
    QCOMPARE(n.summary, QStringLiteral("Could not send to Pixel 8"));
    QCOMPARE(n.body, QStringLiteral("The connection to Pixel 8 was lost"));
    QCOMPARE(findAction(n, "retry")->target, NotificationAction::Retry);
    QCOMPARE(findAction(n, "retry")->argument, QStringLiteral("t1"));
    QCOMPARE(findAction(n, "default")->target, NotificationAction::OpenTransfer);

    // A failed receive cannot be tried again from here.
    QVariantMap r = transfer("t2", "receive", "failed", oneFile(), MiB);
    r["errorCode"] = QStringLiteral("no-space");
    r["startedAt"] = qint64(5);
    p.update(r, 100);
    QCOMPARE(sink.last().summary, QStringLiteral("Could not receive from Pixel 8"));
    QCOMPARE(sink.last().body, QStringLiteral("Not enough storage space"));
    QVERIFY(!findAction(sink.last(), "retry"));

    // An unknown code falls back to the transport's text.
    QVariantMap u = transfer("t3", "send", "failed", oneFile());
    u["errorCode"] = QStringLiteral("unknown");
    u["error"] = QStringLiteral("unexpected reply (HTTP 500)");
    p.update(u, 100);
    QCOMPARE(sink.last().body, QStringLiteral("unexpected reply (HTTP 500)"));
}

void TestNotificationPolicy::declinedByPeerIsAResult()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    p.update(transfer("t1", "send", "awaiting-peer", oneFile()), 0);
    QVariantMap t = transfer("t1", "send", "rejected", oneFile());
    t["errorCode"] = QStringLiteral("declined-by-peer");
    t["canRetry"] = true;
    p.update(t, 100);
    QCOMPARE(sink.last().kind, NotificationSpec::Result);
    QCOMPARE(sink.last().summary, QStringLiteral("Pixel 8 declined"));
    QCOMPARE(sink.last().body, QStringLiteral("report.pdf"));
    QVERIFY(sink.last().failure);
    QVERIFY(findAction(sink.last(), "retry"));
    QVERIFY(sink.closed.isEmpty());
}

void TestNotificationPolicy::missedRequestIsQuiet()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    p.update(transfer("t1", "receive", "awaiting-user", threeFiles()), 0);
    QVariantMap t = transfer("t1", "receive", "missed", threeFiles());
    t["errorCode"] = QStringLiteral("not-answered");
    p.update(t, 60000);

    QCOMPARE(sink.published.size(), 2);
    QVERIFY(sink.closed.isEmpty());         // the request entry becomes the "missed" entry
    const NotificationSpec &n = sink.last();
    QCOMPARE(n.transferId, QStringLiteral("t1"));
    QCOMPARE(n.kind, NotificationSpec::Result);
    QCOMPARE(n.summary, QStringLiteral("Missed request from Pixel 8"));
    QVERIFY(!n.preview);
    QCOMPARE(n.urgency, NotificationSpec::Normal);
    QCOMPARE(actionNames(n), QStringList({ "default" }));   // nothing left to accept
}

void TestNotificationPolicy::userActionsCloseWithoutResult()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    // Declined by the user.
    p.update(transfer("t1", "receive", "awaiting-user", oneFile()), 0);
    QVariantMap t = transfer("t1", "receive", "rejected", oneFile());
    t["errorCode"] = QStringLiteral("declined-by-user");
    p.update(t, 100);
    QCOMPARE(sink.published.size(), 1);
    QCOMPARE(sink.closed, QStringList({ "t1" }));

    // Cancelled by the user while running.
    p.update(transfer("t2", "send", "transferring", oneFile(), MiB), 0);
    QVariantMap c = transfer("t2", "send", "cancelled", oneFile(), MiB);
    c["errorCode"] = QStringLiteral("cancelled-by-user");
    p.update(c, 100);
    QCOMPARE(sink.published.size(), 2);
    QCOMPARE(sink.closed, QStringList({ "t1", "t2" }));
}

void TestNotificationPolicy::withdrawnRequestIsClosed()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    p.update(transfer("t1", "receive", "awaiting-user", oneFile()), 0);
    QVariantMap t = transfer("t1", "receive", "cancelled", oneFile());
    t["errorCode"] = QStringLiteral("cancelled-by-peer");
    p.update(t, 4000);
    QCOMPARE(sink.published.size(), 1);
    QCOMPARE(sink.closed, QStringList({ "t1" }));
}

void TestNotificationPolicy::peerCancelDuringTransferIsAFailure()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    QVariantMap run = transfer("t1", "receive", "transferring", oneFile(), MiB);
    run["startedAt"] = qint64(10);
    p.update(run, 0);
    QVariantMap t = transfer("t1", "receive", "cancelled", oneFile(), MiB);
    t["startedAt"] = qint64(10);
    t["errorCode"] = QStringLiteral("cancelled-by-peer");
    p.update(t, 100);
    QCOMPARE(sink.last().kind, NotificationSpec::Result);
    QVERIFY(sink.last().failure);
    QCOMPARE(sink.last().body, QStringLiteral("Pixel 8 cancelled the transfer"));
    QVERIFY(sink.closed.isEmpty());
}

void TestNotificationPolicy::nothingAfterTheResult()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    const QVariantMap done = transfer("t1", "receive", "done", threeFiles(), 12 * MiB);
    p.update(done, 0);
    p.update(done, 5000);       // a late or repeated map
    p.update(transfer("t1", "receive", "transferring", threeFiles(), MiB), 6000);
    QCOMPARE(sink.published.size(), 1);
    QVERIFY(sink.closed.isEmpty());
}

void TestNotificationPolicy::duplicateRequestIsAnnouncedOnce()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    const QVariantMap a = transfer("t1", "receive", "awaiting-user", threeFiles());
    const QVariantMap b = transfer("t2", "receive", "awaiting-user", threeFiles());
    p.update(a, 0);
    p.update(b, 500);           // the same offer again
    p.update(b, 1500);
    QCOMPARE(sink.published.size(), 1);

    // A different offer from the same peer is a request of its own.
    p.update(transfer("t3", "receive", "awaiting-user", oneFile()), 600);
    QCOMPARE(sink.published.size(), 2);
    QCOMPARE(sink.last().transferId, QStringLiteral("t3"));

    // The duplicate that is accepted (the newest is the live one) shows its progress.
    QVariantMap rejected = transfer("t1", "receive", "rejected", threeFiles());
    rejected["errorCode"] = QStringLiteral("declined-by-user");
    p.update(rejected, 2000);
    p.update(transfer("t2", "receive", "transferring", threeFiles(), MiB), 2000);
    QCOMPARE(sink.closed, QStringList({ "t1" }));
    QCOMPARE(sink.last().transferId, QStringLiteral("t2"));
    QCOMPARE(sink.last().kind, NotificationSpec::Progress);

    // The first is withdrawn while its twin still waits: the twin is announced after all.
    FakeSink sink2;
    NotificationPolicy q(&sink2);
    q.update(a, 0);
    q.update(b, 500);
    QVariantMap gone = transfer("t1", "receive", "cancelled", threeFiles());
    gone["errorCode"] = QStringLiteral("cancelled-by-peer");
    q.update(gone, 1000);
    q.update(b, 1500);
    QCOMPARE(sink2.published.size(), 2);
    QCOMPARE(sink2.last().transferId, QStringLiteral("t2"));
    QCOMPARE(sink2.last().kind, NotificationSpec::Request);

    // Both expire: one "missed" entry.
    FakeSink sink3;
    NotificationPolicy m(&sink3);
    m.update(a, 0);
    m.update(b, 500);
    QVariantMap missedA = transfer("t1", "receive", "missed", threeFiles());
    missedA["errorCode"] = QStringLiteral("not-answered");
    QVariantMap missedB = missedA;
    missedB["id"] = QStringLiteral("t2");
    m.update(missedA, 60000);
    m.update(missedB, 60000);
    QCOMPARE(sink3.published.size(), 2);
    QCOMPARE(sink3.last().transferId, QStringLiteral("t1"));
}

void TestNotificationPolicy::purgeShutdownDismissAndForget()
{
    FakeSink sink;
    NotificationPolicy p(&sink);
    p.start();
    QCOMPARE(sink.purged, 1);

    p.update(transfer("req", "receive", "awaiting-user", oneFile()), 0);
    p.update(transfer("run", "send", "transferring", oneFile(), MiB), 0);
    p.update(transfer("res", "receive", "done", threeFiles(), 12 * MiB), 0);
    QVariantMap failed = transfer("old", "send", "failed", oneFile());
    failed["errorCode"] = QStringLiteral("link-lost");
    p.update(failed, 0);

    // Retry replaced the failed send: its result goes away.
    p.dismiss("old");
    QCOMPARE(sink.closed, QStringList({ "old" }));

    // The daemon dropped a finished transfer: what is shown stays.
    p.forget("res");
    QCOMPARE(sink.forgotten, QStringList({ "res" }));
    QCOMPARE(sink.closed.size(), 1);

    // Exit: nothing may keep offering Accept or Cancel.
    sink.closed.clear();
    p.shutdown();
    sink.closed.sort();
    QCOMPARE(sink.closed, QStringList({ "req", "run" }));
}

void TestNotificationPolicy::formatting()
{
    QCOMPARE(NotificationPolicy::formatBytes(0), QStringLiteral("0 B"));
    QCOMPARE(NotificationPolicy::formatBytes(74892), QStringLiteral("73 kB"));
    QCOMPARE(NotificationPolicy::formatBytes(13002342), QStringLiteral("12.4 MB"));
    QCOMPARE(NotificationPolicy::formatBytes(3LL * 1024 * MiB), QStringLiteral("3.00 GB"));
    QCOMPARE(NotificationPolicy::formatEta(-1), QString());
    QCOMPARE(NotificationPolicy::formatEta(4), QStringLiteral("a few seconds left"));
    QCOMPARE(NotificationPolicy::formatEta(27), QStringLiteral("about 30 s left"));
    QCOMPARE(NotificationPolicy::formatEta(200), QStringLiteral("about 3 min left"));
    QCOMPARE(NotificationPolicy::formatEta(4800), QStringLiteral("about 1 h 20 min left"));
}

void TestNotificationPolicy::textsComeFromTheCatalogueWithEnglishFallback()
{
    // No catalogue: the English text in the code, never the id
    QCOMPARE(trId("media_share-no-request_files", "%1 wants to send you %n files", 3),
             QStringLiteral("%1 wants to send you 3 files"));
    QCOMPARE(trId("media_share-no-action_accept", "Accept"), QStringLiteral("Accept"));

    FakeCatalogue catalogue;
    QVERIFY(QCoreApplication::installTranslator(&catalogue));
    FakeSink sink;
    NotificationPolicy p(&sink);
    p.update(transfer("t1", "receive", "awaiting-user", threeFiles()), 0);
    const NotificationSpec n = sink.last();
    QCOMPARE(n.summary, QStringLiteral("Pixel 8 schickt 3 Dateien"));
    QCOMPARE(findAction(n, "accept")->label, QStringLiteral("Annehmen"));
    // An id the catalogue lacks stays English
    QCOMPARE(findAction(n, "decline")->label, QStringLiteral("Decline"));
    QCoreApplication::removeTranslator(&catalogue);

    FakeSink english;
    NotificationPolicy q(&english);
    q.update(transfer("t2", "receive", "awaiting-user", threeFiles()), 0);
    QCOMPARE(english.last().summary, QStringLiteral("Pixel 8 wants to send you 3 files"));
}

QTEST_GUILESS_MAIN(TestNotificationPolicy)
#include "test_notificationpolicy.moc"
