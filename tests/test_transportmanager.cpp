// TransportManager keeps a transport running while a session is live, even when a probe
// momentarily reports Unavailable, and still honours an explicit disable.

#include "faketransport.h"
#include "transportmanager.h"
#include "types.h"

#include <QtTest>

using namespace MediaShare;

static FileItem item()
{
    FileItem f;
    f.name = QStringLiteral("a");
    f.size = 10;
    return f;
}

class TestTransportManager : public QObject
{
    Q_OBJECT

private slots:
    void idleTransportStopsOnUnavailable();
    void liveSessionDefersStopOnUnavailable();
    void stopHappensWhenSessionFinishes();
    void recoveredProbeResumesRunning();
    void explicitDisableStopsAtOnce();
    void failedSessionsLetGenuineLossStop();
    void disableWhileStartingStopsAfterStart();
    void disableWhileStartingThatFailsEndsDisabled();
};

namespace {

struct Rig {
    TransportManager m;
    FakeTransport *t;
    Rig() : t(new FakeTransport(QStringLiteral("fake")))
    {
        m.addTransport(t);
        m.setProtocolEnabled(QStringLiteral("fake"), true);
    }
    TransferSession *startSession()
    {
        Peer p;
        p.name = QStringLiteral("Mac");
        return t->send(p, { item() });
    }
    TransportManager::ProtocolState state() const { return m.state(QStringLiteral("fake")); }
};

const Availability gone = Availability::unavailable(QStringLiteral("not-associated"),
                                                    QStringLiteral("Wi-Fi lost"));

} // namespace

void TestTransportManager::idleTransportStopsOnUnavailable()
{
    Rig r;
    QCOMPARE(r.state(), TransportManager::Running);
    r.t->setAvailability(gone);
    QCOMPARE(r.t->stopCount(), 1);
    QCOMPARE(r.state(), TransportManager::Unavailable);
}

void TestTransportManager::liveSessionDefersStopOnUnavailable()
{
    Rig r;
    TransferSession *s = r.startSession();
    s->setState(TransferSession::AwaitingAccept);
    s->setState(TransferSession::Transferring);
    r.t->setAvailability(gone);
    QCOMPARE(r.t->stopCount(), 0);
    QVERIFY(!s->isFinished());
    QCOMPARE(r.state(), TransportManager::Degraded);
    QCOMPARE(r.m.reason(QStringLiteral("fake")), QStringLiteral("Wi-Fi lost"));
    // The registry keeps working: sending is still possible to peers already known.
    r.m.probe();
    QCOMPARE(r.t->stopCount(), 0);
}

void TestTransportManager::stopHappensWhenSessionFinishes()
{
    Rig r;
    TransferSession *s = r.startSession();
    s->setState(TransferSession::AwaitingAccept);
    r.t->setAvailability(gone);
    QCOMPARE(r.t->stopCount(), 0);
    s->setState(TransferSession::Transferring);
    s->setState(TransferSession::Done);
    QCOMPARE(r.t->stopCount(), 1);
    QCOMPARE(r.state(), TransportManager::Unavailable);
}

void TestTransportManager::recoveredProbeResumesRunning()
{
    Rig r;
    TransferSession *s = r.startSession();
    s->setState(TransferSession::AwaitingAccept);
    r.t->setAvailability(gone);
    QCOMPARE(r.state(), TransportManager::Degraded);
    r.t->setAvailability(Availability::available());
    QCOMPARE(r.state(), TransportManager::Running);
    QCOMPARE(r.t->stopCount(), 0);
    s->cancel();
    QCOMPARE(r.t->stopCount(), 0);
    QCOMPARE(r.state(), TransportManager::Running);
}

void TestTransportManager::explicitDisableStopsAtOnce()
{
    Rig r;
    TransferSession *s = r.startSession();
    s->setState(TransferSession::AwaitingAccept);
    r.t->setAvailability(gone);
    QCOMPARE(r.t->stopCount(), 0);
    r.m.setProtocolEnabled(QStringLiteral("fake"), false);
    QCOMPARE(r.t->stopCount(), 1);
    QCOMPARE(r.state(), TransportManager::Disabled);
}

void TestTransportManager::failedSessionsLetGenuineLossStop()
{
    Rig r;
    TransferSession *s = r.startSession();
    s->setState(TransferSession::AwaitingAccept);
    // A genuine loss fails the sessions first, then reports Unavailable.
    s->setState(TransferSession::Failed, QStringLiteral("add-on stopped"));
    r.t->setAvailability(gone);
    QCOMPARE(r.t->stopCount(), 1);
}

void TestTransportManager::disableWhileStartingStopsAfterStart()
{
    TransportManager m;
    auto *t = new FakeTransport(QStringLiteral("fake"));
    t->setDeferStartStop(true);
    m.addTransport(t);
    m.setProtocolEnabled(QStringLiteral("fake"), true);
    QCOMPARE(m.state(QStringLiteral("fake")), TransportManager::Starting);
    // Switched off before the (slow) start is confirmed: it must not stay running.
    m.setProtocolEnabled(QStringLiteral("fake"), false);
    QCOMPARE(t->stopCount(), 0);
    t->finishStart();
    QCOMPARE(t->stopCount(), 1);
    QCOMPARE(m.state(QStringLiteral("fake")), TransportManager::Stopping);
    t->finishStop();
    QCOMPARE(m.state(QStringLiteral("fake")), TransportManager::Disabled);
}

void TestTransportManager::disableWhileStartingThatFailsEndsDisabled()
{
    TransportManager m;
    auto *t = new FakeTransport(QStringLiteral("fake"));
    t->setDeferStartStop(true);
    t->setStartFails(QStringLiteral("no radio"));
    m.addTransport(t);
    m.setProtocolEnabled(QStringLiteral("fake"), true);
    m.setProtocolEnabled(QStringLiteral("fake"), false);
    t->finishStart();
    QCOMPARE(t->stopCount(), 0);
    QCOMPARE(m.state(QStringLiteral("fake")), TransportManager::Disabled);
}

QTEST_MAIN(TestTransportManager)
#include "test_transportmanager.moc"
