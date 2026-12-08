#pragma once

#include "airdropbackend.h"
#include "transport.h"

#include <QHash>

namespace MediaShare {

// Maps the privileged AirDrop add-on's session API (AirDropBackend) onto the
// Transport/TransferSession model. The transport is unprivileged: all radio and
// protocol work happens in the add-on. probe() is cheap (the backend caches it)
// and never touches the radio. See docs/airdrop-addon-api.md.
class AirDropTransport : public Transport
{
    Q_OBJECT
public:
    // Takes ownership of the backend (main.cpp passes a system-D-Bus backend,
    // tests a fake).
    explicit AirDropTransport(AirDropBackend *backend, QObject *parent = nullptr);

    QString id() const override { return QStringLiteral("airdrop"); }
    Capabilities capabilities() const override;
    Availability probe() override;
    void start() override;
    void stop() override;
    QList<PortRule> ports() const override;
    TransferSession *send(const Peer &peer, const QList<FileItem> &files) override;
    bool hasActiveSessions() const override;

    // Display name shown to receivers; applies on the next start().
    void setAlias(const QString &name) { m_alias = name; }
    // Where received files go; applied live.
    void setSaveDir(const QString &dir);
    // Global Receive wish. Discovery and sending run even while this is false; only
    // incoming offers are gated by it. Applied live without dropping the session.
    void setReceiveEnabled(bool enable);
    // Outgoing discovery (BLE wake advert + AWDL /Discover polling). Can be paused
    // when no UI client is active while receiving stays on.
    void setDiscoveryEnabled(bool enable);

private:
    void onBackendState(const QString &state, const QString &code, const QString &text);
    void onPeerFound(const AirDropBackend::Peer &p);
    void onPeerLost(const QString &peerId);
    void onIncomingOffer(const QString &sessionId, const QString &fromName, const QString &fromModel,
                         const QList<AirDropBackend::OfferedFile> &files);
    void onSendStarted(const QString &token, const QString &sessionId);
    void onSendFailed(const QString &token, const QString &error);
    void onProgress(const QString &sessionId, qint64 done, qint64 total);
    void onSessionEnded(const QString &sessionId, const QString &result, const QString &code,
                        const QString &error);

    TransferSession *track(const QString &sessionId, TransferSession *s);
    void applyOverallProgress(TransferSession *s, qint64 done);
    void failAll(const QString &reason, const QString &errorCode);
    void watchIdle(TransferSession *s);
    void endSession(TransferSession *s, const QString &result, const QString &code,
                    const QString &error);

    AirDropBackend *m_backend;
    QString m_alias;
    QString m_saveDir;
    bool m_discoveryEnabled = true;
    bool m_receiveEnabled = false;
    bool m_starting = false;
    bool m_stopping = false;
    bool m_running = false;
    // The session was lost: the next probe() reports that loss, not a fresh answer, so
    // the manager stops (and may restart) us even if the add-on is already back.
    bool m_dropped = false;
    Availability m_availability;
    QHash<QString, TransferSession *> m_sessions;   // add-on sessionId -> session
    // Sends the add-on has not named a session for yet (request token -> session).
    QHash<QString, TransferSession *> m_pending;
    // Progress/end events that arrived for a sessionId before sendStarted() named it.
    struct Early {
        qint64 done = -1;
        bool ended = false;
        QString result, code, error;
    };
    QHash<QString, Early> m_early;
};

} // namespace MediaShare
