// Speed smoothing, time remaining, the stalled flag and the error code mapping of the
// daemon's transfer data. The clock is a number the test moves.

#include "transferprogress.h"

#include <QtTest>

using namespace MediaShare;

namespace {
const qint64 MiB = 1024 * 1024;
}

class TestTransferProgress : public QObject
{
    Q_OBJECT

private slots:
    void speedIsSmoothed();
    void speedDecaysWithoutProgress();
    void stalledAfterFiveSecondsAndRecovers();
    void etaNeedsEnoughData();
    void etaOnlyForAnExactTotal();
    void errorCodes_data();
    void errorCodes();
};

void TestTransferProgress::speedIsSmoothed()
{
    ProgressTracker t;
    qint64 now = 100000;
    qint64 done = 0;
    t.start(now, done);
    QCOMPARE(t.bytesPerSec(now), qint64(0));

    // 2 MiB/s for 3 s.
    for (int i = 0; i < 3; ++i) {
        now += 1000;
        done += 2 * MiB;
        t.update(now, done);
    }
    QCOMPARE(t.bytesPerSec(now), 2 * MiB);

    // One slow second moves the average by 30 % of the difference, not all the way.
    now += 1000;
    done += MiB;
    t.update(now, done);
    QCOMPARE(t.bytesPerSec(now), qint64(0.3 * MiB + 0.7 * 2 * MiB + 0.5));

    // Reports within the same second do not add samples.
    const qint64 before = t.bytesPerSec(now);
    t.update(now + 200, done + 10 * MiB);
    QCOMPARE(t.bytesPerSec(now + 200), before);
}

void TestTransferProgress::speedDecaysWithoutProgress()
{
    ProgressTracker t;
    qint64 now = 0;
    t.start(now, 0);
    t.update(now += 1000, 4 * MiB);
    qint64 last = t.bytesPerSec(now);
    QCOMPARE(last, 4 * MiB);
    for (int i = 0; i < 4; ++i) {
        t.update(now += 1000, 4 * MiB);     // the tick, no new bytes
        QVERIFY(t.bytesPerSec(now) < last);
        last = t.bytesPerSec(now);
    }
    QVERIFY(last > 0);
    t.update(now += 1000, 4 * MiB);
    QCOMPARE(t.bytesPerSec(now), qint64(0));    // stalled: no stale speed on screen
}

void TestTransferProgress::stalledAfterFiveSecondsAndRecovers()
{
    ProgressTracker t;
    t.start(0, 0);
    t.update(1000, MiB);
    QVERIFY(!t.stalled(1000));
    QVERIFY(!t.stalled(5999));
    QVERIFY(t.stalled(6000));
    QCOMPARE(t.etaSec(6000, MiB, 100 * MiB, true), qint64(-1));

    t.update(7000, 2 * MiB);
    QVERIFY(!t.stalled(7000));
    QVERIFY(t.bytesPerSec(7000) > 0);
}

void TestTransferProgress::etaNeedsEnoughData()
{
    ProgressTracker t;
    const qint64 total = 100 * MiB;
    t.start(0, 0);
    t.update(1000, 2 * MiB);
    t.update(2000, 4 * MiB);
    QCOMPARE(t.etaSec(2000, 4 * MiB, total, true), qint64(-1));     // under 3 s of data
    t.update(3000, 6 * MiB);
    QCOMPARE(t.etaSec(3000, 6 * MiB, total, true), qint64(47));     // 94 MiB at 2 MiB/s

    // Slow start: 3 s gone, but under 1 MiB and under 2 %.
    ProgressTracker slow;
    slow.start(0, 0);
    for (int i = 1; i <= 4; ++i)
        slow.update(i * 1000, i * 100 * 1024);
    QCOMPARE(slow.etaSec(4000, 400 * 1024, total, true), qint64(-1));
    // A small file reaches 2 % long before 1 MiB.
    QVERIFY(slow.etaSec(4000, 400 * 1024, 2 * MiB, true) > 0);

    // Nothing left: no time remaining to show.
    QCOMPARE(t.etaSec(3000, total, total, true), qint64(-1));
}

void TestTransferProgress::etaOnlyForAnExactTotal()
{
    ProgressTracker t;
    t.start(0, 0);
    for (int i = 1; i <= 5; ++i)
        t.update(i * 1000, i * 2 * MiB);
    QVERIFY(t.etaSec(5000, 10 * MiB, 100 * MiB, true) > 0);
    QCOMPARE(t.etaSec(5000, 10 * MiB, 100 * MiB, false), qint64(-1));   // estimate
    QCOMPARE(t.etaSec(5000, 10 * MiB, 0, false), qint64(-1));           // unknown
}

void TestTransferProgress::errorCodes_data()
{
    QTest::addColumn<bool>("send");
    QTest::addColumn<QString>("state");
    QTest::addColumn<QString>("transportCode");
    QTest::addColumn<QString>("error");
    QTest::addColumn<bool>("byUser");
    QTest::addColumn<QString>("code");

    QTest::newRow("done") << true << "done" << "" << "" << false << "";
    QTest::newRow("running") << true << "transferring" << "" << "" << false << "";
    QTest::newRow("send declined") << true << "rejected" << "" << "" << false << "declined-by-peer";
    QTest::newRow("receive declined") << false << "rejected" << "" << "" << false << "declined-by-user";
    QTest::newRow("cancel by user") << true << "cancelled" << "" << "" << true << "cancelled-by-user";
    QTest::newRow("cancel by peer") << false << "cancelled" << "" << "" << false << "cancelled-by-peer";
    QTest::newRow("accept window") << false << "failed" << "not-answered" << "Not answered in time"
                                   << false << "not-answered";
    QTest::newRow("localsend accept timer") << false << "failed" << "" << "Not answered in time"
                                            << false << "not-answered";
    QTest::newRow("transport code wins") << true << "failed" << "link-lost" << "declined" << false
                                         << "link-lost";
    QTest::newRow("quickshare no answer") << true << "failed" << ""
                                          << "the receiver did not answer in time" << false
                                          << "no-answer-from-peer";
    QTest::newRow("quickshare declined") << true << "failed" << "" << "the receiver declined" << false
                                         << "declined-by-peer";
    QTest::newRow("no space") << true << "failed" << "" << "the receiver has not enough space" << false
                              << "no-space";
    QTest::newRow("idle timeout") << false << "failed" << "" << "timed out" << false << "link-lost";
    QTest::newRow("connect timeout") << true << "failed" << "" << "connect timed out" << false
                                     << "peer-unreachable";
    QTest::newRow("airdrop stall") << true << "failed" << "" << "the upload stalled: no bytes for 45 s"
                                   << false << "link-lost";
    QTest::newRow("pin") << true << "failed" << "" << "PIN required or wrong" << false << "pin-required";
    QTest::newRow("busy") << true << "failed" << "" << "receiver is busy with another transfer" << false
                          << "peer-busy";
    QTest::newRow("checksum") << false << "failed" << "" << "sha256 mismatch" << false << "checksum";
    QTest::newRow("write") << false << "failed" << "" << "cannot create file: denied" << false
                           << "write-failed";
    QTest::newRow("read") << true << "failed" << "" << "cannot read /home/u/a.jpg" << false
                          << "file-unreadable";
    QTest::newRow("stopped") << true << "failed" << "" << "AirDrop stopped" << false << "service-stopped";
    QTest::newRow("other") << true << "failed" << "" << "unexpected reply (HTTP 500)" << false
                           << "unknown";
    QTest::newRow("no text") << true << "failed" << "" << "" << false << "unknown";
}

void TestTransferProgress::errorCodes()
{
    QFETCH(bool, send);
    QFETCH(QString, state);
    QFETCH(QString, transportCode);
    QFETCH(QString, error);
    QFETCH(bool, byUser);
    QFETCH(QString, code);
    QCOMPARE(transferErrorCode(send, state, transportCode, error, byUser), code);
}

QTEST_APPLESS_MAIN(TestTransferProgress)
#include "test_transferprogress.moc"
