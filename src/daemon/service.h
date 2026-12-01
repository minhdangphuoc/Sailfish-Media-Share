#pragma once

#include "history.h"
#include "notificationpolicy.h"
#include "settings.h"
#include "transferprogress.h"
#include "transportmanager.h"

#include <QDBusContext>
#include <QElapsedTimer>
#include <functional>
#include <QHash>
#include <QSet>
#include <QTimer>
#include <QVariantMap>

class QDBusServiceWatcher;

namespace MediaShare {

namespace LocalSend { class ReceiveServer; }

// The daemon's logic behind the D-Bus interface. Plain Qt types only, so it can be
// driven from tests without a bus. Error reporting for the bus is done by the adaptor
// from the `error` out-parameters.
// QDBusContext sits here and not on the Adaptor: QtDBus sets the call context on the object
// that owns an adaptor (QDBusContextPrivate::set skips to the adaptor's parent), so a
// QDBusContext base on the adaptor never gets one and message() dereferences null.
class Service : public QObject, public QDBusContext
{
    Q_OBJECT
public:
    // `sink` shows the notifications (the Notifier, or a fake in tests); not owned.
    Service(Settings *settings, History *history, NotificationSink *sink, TransportManager *manager,
            QObject *parent = nullptr);

    // Not owned. Handed to the LocalSend transport only while receiving is wanted.
    void setLocalSendServer(LocalSend::ReceiveServer *server);
    // Quit when idle for this long (ms); 0 disables.
    void setIdleTimeoutMs(int ms) { m_idleTimeoutMs = ms; }
    // Keep AirDrop alive across brief window-focus changes (ms); 0 disables.
    void setAirDropHoldMs(int ms);
    // Apply settings to transports and start what should run. Call once after wiring.
    void init();
    // Daemon exit: closes the request and progress notifications (results stay).
    void shutdown();
    // Time source in ms since the epoch; tests replace it and call tick() themselves.
    void setClock(std::function<qint64()> clock) { m_clock = clock; }
    // Runs once a second while a transfer is unfinished: accept-window expiry, speed
    // decay, the stalled flag and pending notification updates.
    void tick();

    // Clients: a bus peer that uses the UI-ish methods counts as connected until it leaves.
    void clientSeen(const QString &busName);
    void clientGone(const QString &busName);
    bool hasClients() const { return !m_clients.isEmpty(); }
    bool isClient(const QString &busName) const { return m_clients.contains(busName); }
    // A UI reports whether it is the foreground application. Cleared by clientGone().
    void setUiActive(const QString &busName, bool active);
    // Screen lock state from MCE (tklock_mode_ind): hides receiving on all protocols
    // while locked without interrupting in-flight transfers.
    void setScreenLocked(bool locked);
    bool screenLocked() const { return m_screenLocked; }

public slots:
    void onMceLockMode(const QString &mode);

public:

    // D-Bus method bodies.
    QList<QVariantMap> peers() const;
    QString send(const QString &peerId, const QStringList &files, const QString &transportId,
                 QString *errName, QString *errMsg);
    QString sendText(const QString &peerId, const QString &text, QString *errName, QString *errMsg);
    bool accept(const QString &transferId);
    bool reject(const QString &transferId);
    bool cancel(const QString &transferId);
    // Sends a failed send again; returns the new transfer id, or empty with the error set.
    QString retry(const QString &transferId, QString *errName, QString *errMsg);
    QVariantMap settingsMap() const;
    QList<QVariantMap> transfers() const;
    QList<QVariantMap> protocols() const;
    bool setProtocolEnabled(const QString &id, bool enabled);
    void refreshPeers();
    void wakeQuickShare(int ms = 15000);
    QString addPeerByAddress(const QString &address);   // error text, empty on success
    QVariantMap runSelfTest(const QString &protocolId);
    bool setSetting(const QString &key, const QVariant &value);

    Settings *settings() const { return m_settings; }
    History *history() const { return m_history; }
    TransportManager *manager() const { return m_manager; }

    bool receiveActive() const;
    bool idle() const;

signals:
    void peerAdded(const QVariantMap &peer);
    void peerChanged(const QVariantMap &peer);
    void peerRemoved(const QString &id);
    void incomingRequest(const QVariantMap &transfer);
    void transferChanged(const QVariantMap &transfer);
    void protocolChanged(const QVariantMap &protocol);
    void settingChanged(const QString &key, const QVariant &value);
    void quitRequested();

private:
    struct Record {
        QString id;
        int seq = 0;                // arrival order
        TransferSession *session = nullptr;   // null once the transport dropped it
        QString protocol;
        QString peerId;
        QString peerName;
        QString saveDir;            // receive: where the files go
        QString tempFile;           // SendText payload, removed when finished
        QString text;               // SendText: kept for Retry
        bool isText = false;
        QList<FileItem> sendItems;  // send: kept for Retry
        QTimer *throttle = nullptr;
        qint64 lastEmitMs = 0;
        qint64 createdMs = 0;
        qint64 startedMs = 0;       // transferring began
        qint64 finishedMs = 0;
        qint64 expiresMs = 0;       // end of the accept window of an incoming request
        ProgressTracker tracker;
        QVariantMap last;           // the map as last built; all there is once the session is gone
        bool announced = false;     // IncomingRequest was emitted
        bool cancelledByUser = false;
        bool retried = false;
        bool settling = false;      // finish() is moving files; no emit in between
        bool recorded = false;
        bool pendingEmit = false;
    };

    QString track(TransferSession *s, const QString &protocol, const QString &peerId,
                  const QString &tempFile = QString());
    void onIncoming(TransferSession *s);
    QString sendItems(const MergedPeer &peer, const QList<FileItem> &items, const QString &transportId,
                      const QString &tempFile, QString *errName, QString *errMsg,
                      const QString *text = nullptr);
    void announce(Record &r);
    void onSessionState(const QString &id);
    void onSessionProgress(const QString &id);
    void onSessionDetail(const QString &id);
    void onSessionGone(const QString &id);
    void emitTransfer(Record &r);
    void finish(Record &r);
    void record(Record &r);
    QVariantMap transferMap(const Record &r) const;
    QVariantMap currentMap(const Record &r) const { return r.session ? transferMap(r) : r.last; }
    bool awaitingUser(const Record &r) const;
    QStringList twins(const Record &r) const;
    QVariantMap peerMap(const QString &mergedId) const;
    QVariantMap protocolMap(const QString &id) const;
    Record *find(const QString &id);
    bool setReceiveMode(const QString &mode);
    void apply();               // bring transports in line with clients, mode and transfers
    void applyPin();
    void sortReceived(Record &r);
    void checkIdle();
    qint64 now() const { return m_clock(); }

    Settings *m_settings;
    History *m_history;
    NotificationPolicy m_policy;
    TransportManager *m_manager;
    LocalSend::ReceiveServer *m_lsServer = nullptr;

    QHash<QString, Record> m_transfers;
    QSet<QString> m_clients;
    QSet<QString> m_uiActive;   // bus names of UIs that are the foreground application
    std::function<qint64()> m_clock;
    QTimer m_tick;              // 1 Hz while a transfer is unfinished
    int m_next = 1;
    // Part of every transfer id, different in each daemon run: a UI still holding an id from
    // a previous run must get "not found", never act on another transfer with the same number.
    QString m_runTag;
    bool m_recvApplied = false;
    QTimer m_idleTick;
    QElapsedTimer m_idleSince;
    bool m_idleRunning = false;
    int m_idleTimeoutMs = 60000;
    QTimer m_airdropHold;
    int m_airdropHoldMs = 45000;
    bool m_hadAirDropTransfer = false;
    bool m_screenLocked = false;
};

} // namespace MediaShare
