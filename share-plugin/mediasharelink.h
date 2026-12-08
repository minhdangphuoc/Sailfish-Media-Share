#ifndef MEDIASHARELINK_H
#define MEDIASHARELINK_H

#include <QDBusConnection>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class QDBusPendingCallWatcher;

// One private session-bus connection to the Media Share daemon.
//
// The daemon counts a bus peer as a connected UI client from its first GetPeers until the peer
// leaves the bus, and keeps discovery (and, in receive mode "app", the listeners) running for
// that long. The share sheet lives in a system process that stays on the bus after the sheet has
// closed, so the sheet uses its own connection and drops it when it is hidden or destroyed.
//
// The object is not owned by the QML item: after release() it finishes a Send or Cancel that is
// still on its way (so a cancel pressed just before the sheet closed is still carried out), then
// leaves the bus and deletes itself.
class MediaShareDaemonSession : public QObject
{
    Q_OBJECT
public:
    explicit MediaShareDaemonSession(QObject *parent = nullptr);
    ~MediaShareDaemonSession() override;

    bool released() const { return m_released; }
    bool busy() const { return m_sendPending || m_cancelPending; }

    void refresh();
    bool send(const QString &method, const QString &peerId, const QVariantList &arguments);
    void cancel();
    void release();
    // Undo release() for a session that is still finishing a Send or Cancel.
    void resume();

signals:
    void peersReceived(const QVariantList &peers);
    void protocolsReceived(const QVariantList &protocols);
    void refreshFailed(const QString &errorName, const QString &message);
    void sendStarted(const QString &transferId);
    void sendFailed(const QString &errorName, const QString &message);
    void cancelFinished(bool ok, const QString &errorName, const QString &message);

private:
    QDBusPendingCallWatcher *call(const QString &method, const QVariantList &arguments = QVariantList());
    void sendCancel();
    void finishIfReleased();

    QString m_connectionName;
    QDBusConnection m_connection;
    QString m_transferId;
    bool m_refreshPending = false;
    bool m_uiActiveSent = false;
    bool m_sendPending = false;
    bool m_cancelRequested = false;
    bool m_cancelPending = false;
    bool m_released = false;
};

// QML side of the share sheet (type DaemonLink in org.mediashare.share 1.0).
class MediaShareLink : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
public:
    explicit MediaShareLink(QObject *parent = nullptr);
    ~MediaShareLink() override;

    // True while the sheet is on screen. Turning it off leaves the bus (see the session class).
    bool active() const { return m_active; }
    void setActive(bool active);

    // Sorts the shared resources (paths, file URLs, links, text or content maps) into what the
    // daemon can send. Folders are replaced by the files inside them. Returns
    // { files: [path], contents: [map], text: string, names: [string], count: int,
    //   totalSize: number, sizeKnown: bool, tooMany: bool, skipped: int }.
    // text is sent with SendText when it is all there is; contents are written to files by the
    // sheet (ShareAction.writeContentToFile) first.
    Q_INVOKABLE QVariantMap inspect(const QVariantList &resources) const;

    // Asks for the peer and protocol lists; answered by peersReceived and protocolsReceived, or
    // by refreshFailed. Does nothing while inactive.
    Q_INVOKABLE void refresh();
    // Issue the one send of this sheet. False when a send was already issued and is still pending
    // or running, or when the link is inactive.
    Q_INVOKABLE bool send(const QString &peerId, const QStringList &files);
    Q_INVOKABLE bool sendText(const QString &peerId, const QString &text);
    // Cancels the send issued here, also when the daemon has not returned its id yet.
    // Answered by cancelFinished.
    Q_INVOKABLE void cancel();

signals:
    void activeChanged();
    void peersReceived(const QVariantList &peers);
    void protocolsReceived(const QVariantList &protocols);
    void refreshFailed(const QString &errorName, const QString &message);
    void sendStarted(const QString &transferId);
    void sendFailed(const QString &errorName, const QString &message);
    void cancelFinished(bool ok, const QString &errorName, const QString &message);

private:
    MediaShareDaemonSession *session();

    QPointer<MediaShareDaemonSession> m_session;
    bool m_active = false;
};

#endif
