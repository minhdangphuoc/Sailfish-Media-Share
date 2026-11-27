#ifndef MEDIASHARECLIENT_H
#define MEDIASHARECLIENT_H

#include <QDBusMessage>
#include <functional>
#include <QDBusVariant>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QStringList>
#include <QVariantMap>

#include "transferbook.h"

class MapListModel;
class QDBusServiceWatcher;

// QML facade for the org.mediashare.MediaShare1 D-Bus contract (docs/dbus-api.md).
// All calls are asynchronous. If the daemon is absent, "available" is false and
// the models are empty; the client retries by itself when the service appears.
class MediaShareClient : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(QObject *peers READ peers CONSTANT)
    Q_PROPERTY(QObject *protocols READ protocols CONSTANT)
    Q_PROPERTY(QObject *history READ history CONSTANT)
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY settingsChanged)
    // Every transfer of this session, newest first: roles "id" and "transfer" (the daemon's map
    // plus phase, finished, percent, etaShown, fileCount and, for our own sends, urls/transportId/text).
    // Rows are updated in place, so delegates are not rebuilt on progress.
    Q_PROPERTY(QObject *transfers READ transfers CONSTANT)
    // The oldest running transfer; does not flip between concurrent transfers. Empty map when idle.
    Q_PROPERTY(QVariantMap activeTransfer READ activeTransfer NOTIFY activeTransferChanged)
    Q_PROPERTY(int activeTransferCount READ activeTransferCount NOTIFY transferCountsChanged)
    Q_PROPERTY(int pendingRequestCount READ pendingRequestCount NOTIFY transferCountsChanged)
    Q_PROPERTY(int transferCount READ transferCount NOTIFY transferCountsChanged)
    // Snapshots of the same transfers as lists of maps: running ones (oldest first), requests
    // waiting for an answer (order of arrival), finished ones (newest first). They notify when a
    // transfer is added, removed or changes phase, not on progress: use "transfers" or
    // "activeTransfer" for values that move.
    Q_PROPERTY(QVariantList activeTransfers READ activeTransfers NOTIFY transferCountsChanged)
    Q_PROPERTY(QVariantList pendingRequests READ pendingRequests NOTIFY transferCountsChanged)
    Q_PROPERTY(QVariantList recentTransfers READ recentTransfers NOTIFY transferCountsChanged)
    Q_PROPERTY(int peerCount READ peerCount NOTIFY peerCountChanged)
    Q_PROPERTY(QString runningProtocols READ runningProtocols NOTIFY protocolsSummaryChanged)
    Q_PROPERTY(QString channelHint READ channelHint NOTIFY protocolsSummaryChanged)
    Q_PROPERTY(bool anyProtocolRunning READ anyProtocolRunning NOTIFY protocolsSummaryChanged)
    Q_PROPERTY(bool anyProtocolEnabled READ anyProtocolEnabled NOTIFY protocolsSummaryChanged)
    Q_PROPERTY(bool discovering READ discovering NOTIFY protocolsSummaryChanged)

public:
    explicit MediaShareClient(QObject *parent = nullptr);

    bool available() const { return m_available; }
    QObject *peers() const;
    QObject *protocols() const;
    QObject *history() const;
    QVariantMap settings() const { return m_settings; }
    QObject *transfers() const;
    QVariantMap activeTransfer() const { return m_active; }
    int activeTransferCount() const { return m_activeCount; }
    int pendingRequestCount() const { return m_pendingCount; }
    int transferCount() const { return m_transferCount; }
    QVariantList activeTransfers() const { return m_book.activeTransfers(); }
    QVariantList pendingRequests() const { return m_book.pendingRequests(); }
    QVariantList recentTransfers() const { return m_book.recentTransfers(); }
    int peerCount() const { return m_peers.count(); }
    QString runningProtocols() const;
    QString channelHint() const;
    bool anyProtocolRunning() const;
    bool anyProtocolEnabled() const;
    bool discovering() const;

    Q_INVOKABLE void start();
    Q_INVOKABLE void refreshPeers();
    Q_INVOKABLE void addPeerByAddress(const QString &address);
    Q_INVOKABLE void send(const QString &peerId, const QStringList &files, const QString &transportId = QString());
    // The daemon's SendText has no protocol argument: transportId is accepted so that the
    // pages can pass the "Via" choice, and is ignored (the daemon chooses).
    Q_INVOKABLE void sendText(const QString &peerId, const QString &text,
                              const QString &transportId = QString());
    Q_INVOKABLE void accept(const QString &transferId);
    Q_INVOKABLE void reject(const QString &transferId);
    Q_INVOKABLE void cancel(const QString &transferId);
    // Sends the files or the text of an unsuccessful send again; the new transfer takes the old
    // one's place in the list. Uses the daemon's Retry when the transfer says canRetry, else the
    // request this process remembered (transfer.urls or transfer.text).
    Q_INVOKABLE void retry(const QString &transferId);
    // Tells the daemon whether this window is the foreground application (SetUiActive).
    Q_INVOKABLE void setUiActive(bool active);
    // Removes a finished transfer from the list of this session.
    Q_INVOKABLE void dismiss(const QString &transferId);
    Q_INVOKABLE void dismissFinished();
    Q_INVOKABLE void loadHistory();
    Q_INVOKABLE void clearHistory();
    Q_INVOKABLE void removeHistory(const QString &id);
    Q_INVOKABLE void setProtocolEnabled(const QString &id, bool enabled);
    Q_INVOKABLE void runSelfTest(const QString &protocolId);
    Q_INVOKABLE void setSetting(const QString &key, const QVariant &value);
    Q_INVOKABLE QVariantMap protocol(const QString &id) const;
    Q_INVOKABLE QVariantMap peer(const QString &id) const;
    Q_INVOKABLE QVariantMap transfer(const QString &id) const;
    Q_INVOKABLE bool isFinalState(const QString &state) const;
    Q_INVOKABLE bool isWaitingState(const QString &state) const;
    // An AirDrop send whose bytes are all written but the receiver has not confirmed yet.
    Q_INVOKABLE bool awaitingReceiver(const QVariantMap &transfer) const;
    Q_INVOKABLE QString formatSize(double bytes) const;
    Q_INVOKABLE QString urlToPath(const QString &url) const;
    // Opens a received file (absolute path or file URL) in the application for its type:
    // through the platform's file service, which also works from the sandbox, and directly
    // when that service does not answer. Emits failed("OpenFile", ...) when neither works.
    Q_INVOKABLE void openFile(const QString &path);

signals:
    void availableChanged();
    void settingsChanged();
    void activeTransferChanged();
    void peerCountChanged();
    void protocolsSummaryChanged();
    void transferCountsChanged();
    void sendStarted(const QString &transferId, const QVariantMap &transfer);
    void transferChanged(const QVariantMap &transfer);
    // Only for a change this client saw from a running to a final phase; not for finished
    // transfers listed at start. causedByUser: this user cancelled or declined it.
    void transferEnded(const QVariantMap &transfer, bool causedByUser);
    void selfTestFinished(const QString &protocolId, const QVariantMap &result);
    // A D-Bus call failed. errorName is the D-Bus error (org.mediashare.Error.NoRoute, ...).
    void failed(const QString &method, const QString &errorName, const QString &message);

private slots:
    void onServiceOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);
    void onPeerAdded(const QDBusMessage &msg);
    void onPeerRemoved(const QDBusMessage &msg);
    void onIncomingRequest(const QDBusMessage &msg);
    void onTransferChanged(const QDBusMessage &msg);
    void onProtocolChanged(const QDBusMessage &msg);
    void onSettingChanged(const QDBusMessage &msg);

private:
    void connectSignals();
    void setAvailable(bool available);
    void reloadAll();
    void call(const QString &method, const QVariantList &args,
              std::function<void(const QDBusMessage &)> done = nullptr,
              std::function<void()> error = nullptr);
    void storePeer(const QVariantMap &peer);
    void rebuildPeers();
    void storeProtocol(const QVariantMap &protocol);
    void updateTransfer(const QVariantMap &transfer);
    void startSend(const QString &peerId, const QVariantMap &request, const QString &replacesId);
    void sendAnswered(const QString &id, const QVariantMap &placeholder, const QVariantMap &request,
                      const QString &replacesId);
    void reportUiActive();
    void refreshTransferSummary();
    QVariantMap decoratePeer(const QVariantMap &peer) const;
    QString protocolName(const QString &id) const;

    bool m_available = false;
    QDBusServiceWatcher *m_watcher;
    MapListModel *m_peerModel;
    QSortFilterProxyModel *m_peerProxy;
    MapListModel *m_protocolModel;
    MapListModel *m_historyModel;
    MapListModel *m_transferModel;
    TransferBook m_book;
    QMap<QString, QVariantMap> m_peers;
    QMap<QString, QVariantMap> m_protocols;
    QVariantMap m_settings;
    QVariantMap m_active;
    int m_activeCount = 0;
    int m_pendingCount = 0;
    int m_transferCount = 0;
    QString m_membershipKey;
    bool m_uiActive = false;
    // Transfers this user cancelled or declined from this process
    QSet<QString> m_endedByUser;
};

#endif
