// Client-side transfer logic of the UI (ui/src/transferbook.*). The file has no QObject and
// needs QtCore only, so it is compiled into this test directly.
#include "../ui/src/transferbook.cpp"

#include <QtTest>

class TestTransferBook : public QObject
{
    Q_OBJECT

private:
    static QVariantMap transfer(const QString &id, const QString &direction, const QString &state,
                                qint64 done = 0, qint64 total = 0)
    {
        QVariantMap t;
        t["id"] = id;
        t["direction"] = direction;
        t["state"] = state;
        t["totalDone"] = done;
        t["totalSize"] = total;
        return t;
    }

private slots:
    void phaseFromDaemonField()
    {
        QVariantMap t = transfer("t1", "send", "transferring");
        t["phase"] = "finishing";
        QCOMPARE(TransferLogic::phaseOf(t), QString("finishing"));
        t["phase"] = "something-new";
        QCOMPARE(TransferLogic::phaseOf(t), QString("transferring"));
    }

    void phaseFallbackFromState_data()
    {
        QTest::addColumn<QString>("direction");
        QTest::addColumn<QString>("state");
        QTest::addColumn<QString>("phase");
        QTest::newRow("send pending") << "send" << "pending" << "awaiting-peer";
        QTest::newRow("receive pending") << "receive" << "pending" << "connecting";
        QTest::newRow("incoming request") << "receive" << "awaiting" << "awaiting-user";
        QTest::newRow("transferring") << "receive" << "transferring" << "transferring";
        QTest::newRow("done") << "send" << "done" << "done";
        QTest::newRow("completed") << "send" << "Completed" << "done";
        QTest::newRow("failed") << "send" << "failed" << "failed";
        QTest::newRow("cancelled") << "send" << "canceled" << "cancelled";
        QTest::newRow("rejected") << "send" << "rejected" << "rejected";
        QTest::newRow("expired") << "receive" << "expired" << "missed";
        QTest::newRow("empty") << "send" << "" << "awaiting-peer";
    }

    void phaseFallbackFromState()
    {
        QFETCH(QString, direction);
        QFETCH(QString, state);
        QFETCH(QString, phase);
        QCOMPARE(TransferLogic::phaseOf(transfer("t1", direction, state)), phase);
    }

    void airdropSendWithAllBytesWrittenIsFinishing()
    {
        QVariantMap t = transfer("t1", "send", "transferring", 100, 100);
        t["protocol"] = "airdrop";
        QCOMPARE(TransferLogic::phaseOf(t), QString("finishing"));
        t["protocol"] = "localsend";
        QCOMPARE(TransferLogic::phaseOf(t), QString("transferring"));
        t["protocol"] = "airdrop";
        t["direction"] = "receive";
        QCOMPARE(TransferLogic::phaseOf(t), QString("transferring"));
    }

    void percentIsCappedUntilDone()
    {
        QCOMPARE(TransferLogic::percentOf(transfer("t", "send", "", 0, 200), "transferring"), 0);
        QCOMPARE(TransferLogic::percentOf(transfer("t", "send", "", 99, 200), "transferring"), 49);
        QCOMPARE(TransferLogic::percentOf(transfer("t", "send", "", 200, 200), "transferring"), 99);
        QCOMPARE(TransferLogic::percentOf(transfer("t", "send", "", 300, 200), "finishing"), 99);
        QCOMPARE(TransferLogic::percentOf(transfer("t", "send", "", 200, 200), "done"), 100);
    }

    void percentUnknownTotal()
    {
        QCOMPARE(TransferLogic::percentOf(transfer("t", "receive", "", 5000, 0), "transferring"), -1);
        // Done is done even when the size was never known
        QCOMPARE(TransferLogic::percentOf(transfer("t", "receive", "", 5000, 0), "done"), 100);
    }

    void etaBuckets()
    {
        QCOMPARE(TransferLogic::etaBucket(-1), qint64(-1));
        QCOMPARE(TransferLogic::etaBucket(0), qint64(5));
        QCOMPARE(TransferLogic::etaBucket(9), qint64(5));
        QCOMPARE(TransferLogic::etaBucket(10), qint64(10));
        QCOMPARE(TransferLogic::etaBucket(27), qint64(30));
        QCOMPARE(TransferLogic::etaBucket(54), qint64(50));
        QCOMPARE(TransferLogic::etaBucket(57), qint64(60));
        QCOMPARE(TransferLogic::etaBucket(100), qint64(120));
        QCOMPARE(TransferLogic::etaBucket(3580), qint64(3600));
        QCOMPARE(TransferLogic::etaBucket(4700), qint64(4800));
    }

    void etaUsesDaemonValue()
    {
        QVariantMap t = transfer("t", "send", "transferring", 10, 100);
        t["etaSec"] = 42;
        QCOMPARE(TransferLogic::rawEta(t, "transferring", 0, 0), qint64(42));
        t["etaSec"] = -1;
        t["bytesPerSec"] = 10;
        QCOMPARE(TransferLogic::rawEta(t, "transferring", 0, 100000), qint64(-1));
        t["etaSec"] = 42;
        t["stalled"] = true;
        QCOMPARE(TransferLogic::rawEta(t, "transferring", 0, 0), qint64(-1));
        t["stalled"] = false;
        QCOMPARE(TransferLogic::rawEta(t, "finishing", 0, 0), qint64(-1));
    }

    void etaFallbackIsGated()
    {
        const qint64 mb = 1024 * 1024;
        QVariantMap t = transfer("t", "send", "transferring", 2 * mb, 102 * mb);
        t["bytesPerSec"] = mb;
        // Under 3 s of data
        QCOMPARE(TransferLogic::rawEta(t, "transferring", 1000, 3000), qint64(-1));
        QCOMPARE(TransferLogic::rawEta(t, "transferring", 1000, 4000), qint64(100));
        // Under 1 MB and under 2 %
        t["totalDone"] = mb / 2;
        QCOMPARE(TransferLogic::rawEta(t, "transferring", 1000, 9000), qint64(-1));
        // Estimated total: no time remaining
        t["totalDone"] = 2 * mb;
        t["totalExact"] = false;
        QCOMPARE(TransferLogic::rawEta(t, "transferring", 1000, 9000), qint64(-1));
        // Unknown total
        t["totalExact"] = true;
        t["totalSize"] = 0;
        QCOMPARE(TransferLogic::rawEta(t, "transferring", 1000, 9000), qint64(-1));
    }

    void etaSmoothing()
    {
        EtaSmoother eta;
        QCOMPARE(eta.update(-1, 0), qint64(-1));
        QCOMPARE(eta.update(120, 1000), qint64(120));
        // Not twice within 2 s
        QCOMPARE(eta.update(60, 2000), qint64(120));
        QCOMPARE(eta.update(60, 3000), qint64(60));
        // Up only when over 20 % higher
        QCOMPARE(eta.update(70, 6000), qint64(60));
        QCOMPARE(eta.update(100, 9000), qint64(120));
        // Down freely once the 2 s have passed
        QCOMPARE(eta.update(30, 12000), qint64(30));
        // Hidden at once
        QCOMPARE(eta.update(-1, 12100), qint64(-1));
        QCOMPARE(eta.update(40, 12200), qint64(40));
    }

    void newestFirstAndUpdatedInPlace()
    {
        TransferBook book;
        TransferBook::Change c = book.apply(transfer("t1", "send", "transferring", 1, 10), 0);
        QVERIFY(c.inserted);
        QCOMPARE(c.row, 0);
        c = book.apply(transfer("t2", "receive", "transferring", 1, 10), 0);
        QVERIFY(c.inserted);
        QCOMPARE(c.row, 0);
        QCOMPARE(book.indexOf("t1"), 1);

        c = book.apply(transfer("t1", "send", "transferring", 5, 10), 500);
        QVERIFY(!c.inserted);
        QVERIFY(c.changed);
        QCOMPARE(c.row, 1);
        QCOMPARE(c.transfer.value("percent").toInt(), 50);
        QCOMPARE(c.transfer.value("phase").toString(), QString("transferring"));
        QCOMPARE(book.count(), 2);

        c = book.apply(transfer("t1", "send", "transferring", 5, 10), 600);
        QVERIFY(!c.changed);
        QCOMPARE(book.apply(QVariantMap(), 0).row, -1);
    }

    void activeTransferIsStable()
    {
        TransferBook book;
        book.apply(transfer("t1", "send", "transferring", 1, 10), 0);
        book.apply(transfer("t2", "receive", "transferring", 1, 10), 0);
        for (int i = 2; i < 9; ++i) {
            book.apply(transfer(i % 2 ? "t1" : "t2", i % 2 ? "send" : "receive", "transferring", i, 10), i);
            QCOMPARE(book.activeId(), QString("t1"));
        }
        QCOMPARE(book.activeCount(), 2);
        book.apply(transfer("t1", "send", "done", 10, 10), 20);
        QCOMPARE(book.activeId(), QString("t2"));
        QCOMPARE(book.activeCount(), 1);
        book.apply(transfer("t2", "receive", "failed", 4, 10), 30);
        QCOMPARE(book.activeId(), QString());
    }

    void waitingRequestIsNotActive()
    {
        TransferBook book;
        book.apply(transfer("t1", "receive", "awaiting"), 0);
        QCOMPARE(book.activeId(), QString());
        QCOMPARE(book.activeCount(), 0);
        QCOMPARE(book.pendingCount(), 1);
        book.apply(transfer("t1", "receive", "transferring", 1, 10), 10);
        QCOMPARE(book.pendingCount(), 0);
        QCOMPARE(book.activeId(), QString("t1"));
    }

    void endedOnlyForObservedChange()
    {
        TransferBook book;
        // Finished transfers listed by GetTransfers at start or after a reconnect
        QVERIFY(!book.apply(transfer("t1", "send", "failed"), 0).ended);
        QVERIFY(!book.apply(transfer("t1", "send", "failed"), 10).ended);

        QVERIFY(!book.apply(transfer("t2", "send", "transferring", 1, 10), 0).ended);
        QVERIFY(book.apply(transfer("t2", "send", "failed", 1, 10), 10).ended);
        QVERIFY(!book.apply(transfer("t2", "send", "failed", 1, 10), 20).ended);
    }

    void extraDataSurvivesUpdates()
    {
        TransferBook book;
        QVariantMap extra;
        extra["urls"] = QStringList{ "file:///a" };
        // Reply of Send before the first TransferChanged
        QCOMPARE(book.setExtra("t1", extra), -1);
        TransferBook::Change c = book.apply(transfer("t1", "send", "pending"), 0);
        QCOMPARE(c.transfer.value("urls").toStringList(), QStringList{ "file:///a" });
        c = book.apply(transfer("t1", "send", "failed"), 10);
        QCOMPARE(c.transfer.value("urls").toStringList(), QStringList{ "file:///a" });

        // And the other order
        book.apply(transfer("t2", "send", "pending"), 0);
        QCOMPARE(book.setExtra("t2", extra), 0);
        QCOMPARE(book.value("t2").value("urls").toStringList(), QStringList{ "file:///a" });
    }

    void dismissedTransferStaysAway()
    {
        TransferBook book;
        book.apply(transfer("t1", "send", "failed"), 0);
        book.apply(transfer("t2", "send", "transferring", 1, 10), 0);
        QCOMPARE(book.finishedIds(), QStringList{ "t1" });
        QCOMPARE(book.dismiss("t1"), 1);
        QCOMPARE(book.dismiss("t1"), -1);
        QCOMPARE(book.apply(transfer("t1", "send", "failed"), 10).row, -1);
        QCOMPARE(book.count(), 1);
        // A new daemon run may use the id again
        book.clear();
        QCOMPARE(book.apply(transfer("t1", "send", "pending"), 20).row, 0);
    }

    void serviceLost()
    {
        TransferBook book;
        book.apply(transfer("t1", "send", "done", 10, 10), 0);
        book.apply(transfer("t2", "receive", "transferring", 1, 10), 0);
        QCOMPARE(book.markServiceLost(), QList<int>{ 0 });
        QCOMPARE(book.value("t2").value("phase").toString(), QString("failed"));
        QCOMPARE(book.value("t2").value("errorCode").toString(), QString("service-stopped"));
        QCOMPARE(book.value("t1").value("phase").toString(), QString("done"));
        QCOMPARE(book.activeId(), QString());
    }

    void listsByPhase()
    {
        TransferBook book;
        book.apply(transfer("t1", "send", "transferring", 1, 10), 0);
        book.apply(transfer("t2", "receive", "awaiting"), 0);
        book.apply(transfer("t3", "receive", "transferring", 1, 10), 0);
        book.apply(transfer("t4", "receive", "awaiting"), 0);
        book.apply(transfer("t5", "send", "done", 10, 10), 0);
        book.apply(transfer("t6", "send", "failed"), 0);

        auto ids = [](const QVariantList &list) {
            QStringList out;
            for (const QVariant &v : list)
                out << v.toMap().value("id").toString();
            return out;
        };
        QCOMPARE(ids(book.activeTransfers()), (QStringList{ "t1", "t3" }));
        QCOMPARE(ids(book.pendingRequests()), (QStringList{ "t2", "t4" }));
        QCOMPARE(ids(book.recentTransfers()), (QStringList{ "t6", "t5" }));

        // Progress does not change the membership key, a phase change does
        const QString key = book.membershipKey();
        book.apply(transfer("t1", "send", "transferring", 5, 10), 10);
        QCOMPARE(book.membershipKey(), key);
        book.apply(transfer("t1", "send", "done", 10, 10), 20);
        QVERIFY(book.membershipKey() != key);
    }

    void fileCountFallback()
    {
        TransferBook book;
        QVariantMap t = transfer("t1", "receive", "awaiting");
        t["files"] = QVariantList{ QVariantMap(), QVariantMap(), QVariantMap() };
        QCOMPARE(book.apply(t, 0).transfer.value("fileCount").toInt(), 3);
        t["fileCount"] = 7;
        QCOMPARE(book.apply(t, 10).transfer.value("fileCount").toInt(), 7);
    }
};

QTEST_APPLESS_MAIN(TestTransferBook)
#include "test_transferbook.moc"
