#pragma once

#include "airdropbackend.h"

#include <QElapsedTimer>

class QDBusInterface;
class QDBusPendingCallWatcher;
class QDBusServiceWatcher;

namespace MediaShare {

// AirDropBackend over the system D-Bus service org.mediashare.AirDrop (the
// privileged add-on). probe() is cached with a short TTL so the manager can call
// it on every re-evaluation without a bus round-trip each time, and never touches
// the radio. When the add-on is not installed/reachable, probe() reports
// reasonCode "missing-addon". Every call except Probe is asynchronous with a timeout
// sized to the add-on's work (Start and Send can take many seconds), so the daemon's
// event loop is never blocked by a slow add-on.
class AirDropDBusBackend : public AirDropBackend
{
    Q_OBJECT
public:
    explicit AirDropDBusBackend(QObject *parent = nullptr);

    Probe probe() override;
    void start(const StartOptions &opts) override;
    void stop() override;
    void setReceive(bool enable, const QString &saveDir) override;
    void setDiscovery(bool enable) override;
    QString send(const QString &name, const QStringList &files) override;
    void accept(const QString &sessionId, const QString &saveDir) override;
    void reject(const QString &sessionId) override;
    void cancel(const QString &sessionId) override;

private slots:
    void onDbusState(const QString &state, const QString &code, const QString &text);
    void onDbusPeerFound(const QString &peerJson);
    void onDbusPeerLost(const QString &peerId);
    void onDbusIncomingOffer(const QString &sessionId, const QString &fromJson,
                             const QString &filesJson);
    void onDbusProgress(const QString &sessionId, qlonglong done, qlonglong total);
    void onDbusSessionEnded(const QString &sessionId, const QString &result, const QString &code,
                            const QString &error);
    void onAddonGone();

private:
    void refreshProbe();
    QDBusPendingCallWatcher *callAsync(const QString &method, const QList<QVariant> &args,
                                       int timeoutMs);

    qint64 m_nextToken = 1;

    QDBusInterface *m_iface = nullptr;
    QDBusServiceWatcher *m_watcher = nullptr;   // the add-on leaving the bus (crash, stop)
    Probe m_probe;
    QElapsedTimer m_probeAge;   // invalid until the first refresh
};

} // namespace MediaShare
