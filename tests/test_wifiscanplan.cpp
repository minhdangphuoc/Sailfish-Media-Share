// Channel plan of the helper's frequency-directed Wi-Fi join.
#include "../addons/bluetooth/wifiscanplan.h"

#include <QSet>
#include <QtTest>

using namespace WifiScanPlan;

class TestWifiScanPlan : public QObject
{
    Q_OBJECT
private slots:
    void validFrequencyRange()
    {
        QVERIFY(validFrequency(2412));
        QVERIFY(validFrequency(2484));
        QVERIFY(validFrequency(5180));
        QVERIFY(validFrequency(5885));
        QVERIFY(!validFrequency(0));
        QVERIFY(!validFrequency(1));
        QVERIFY(!validFrequency(2400));
        QVERIFY(!validFrequency(5000));
        QVERIFY(!validFrequency(0xFFFFFFFFu));
    }

    void batchesStayWithinTheDriverLimit()
    {
        const uint offered[] = {0, 2412, 2422, 2484, 5180, 5745};
        for (uint o : offered) {
            const QList<QList<uint>> b = fallbackBatches(o);
            QVERIFY(!b.isEmpty());
            for (const QList<uint> &l : b) {
                QVERIFY(l.size() >= 1);
                QVERIFY(l.size() <= MaxScanChannels);
            }
        }
    }

    void offered24()
    {
        const QList<QList<uint>> b = fallbackBatches(2422);
        QCOMPARE(b.size(), 3);
        QCOMPARE(b.at(2), QList<uint>() << 2422);
        QSet<uint> all;
        for (uint f : b.at(0) + b.at(1))
            all.insert(f);
        QCOMPARE(all.size(), 13);
        for (uint f = 2412; f <= 2472; f += 5)
            QVERIFY(all.contains(f));
    }

    void offered5()
    {
        const QList<QList<uint>> b = fallbackBatches(5180);
        QCOMPARE(b.size(), 5);
        QCOMPARE(b.at(2), QList<uint>() << 5180 << 5200 << 5220 << 5240);
        QCOMPARE(b.at(3), QList<uint>() << 5745 << 5765 << 5785 << 5805 << 5825);
        QCOMPARE(b.at(4), QList<uint>() << 5180);
    }

    void unknownFrequency()
    {
        const QList<QList<uint>> b = fallbackBatches(0);
        QCOMPARE(b.size(), 4);
        QCOMPARE(b.at(2).first(), 5180u);
        QCOMPARE(b.at(3).first(), 5745u);
    }
};

QTEST_APPLESS_MAIN(TestWifiScanPlan)
#include "test_wifiscanplan.moc"
