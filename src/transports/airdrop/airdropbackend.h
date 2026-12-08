#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

namespace MediaShare {

// The structured session API of the privileged AirDrop add-on, as the transport
// sees it (see docs/airdrop-addon-api.md). Abstract so the transport can be driven
// by a real system-D-Bus client or an in-process fake in tests. Methods are
// fire-and-start: results and progress arrive as signals, and none of them may block
// the caller's event loop for long. probe() alone is synchronous (short timeout,
// cached) and must never touch the radio.
class AirDropBackend : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    // Mirrors the add-on's Probe() JSON. available() is true only when every
    // prerequisite holds; reasonCode is the actionable state otherwise.
    struct Probe {
        bool available = false;
        QString reasonCode;     // missing-addon, addon-version, stock-driver,
                                // not-associated, wrong-channel, radio-busy, helper-failure
        QString reasonText;
        // Set while `available` is true when AirDrop works but is unlikely to find or
        // reach Apple devices (e.g. "weak-channel"). A warning, never a block.
        QString hintCode;
        QString hintText;
        bool canSend = false;
        bool canReceive = false;
    };

    struct Peer {
        QString id;             // stable for the session; survives an AWDL address change
        QString name;
        QString model;
        QString address;        // scoped IPv6, e.g. "fe80::...%awdl0"
        QString mac;
    };

    struct OfferedFile {
        QString name;
        qint64 size = 0;
        QString type;
    };

    struct StartOptions {
        QString name;           // display name shown to receivers
        bool receive = false;   // surface incoming offers
        QString saveDir;        // where received files go
    };

    // Cheap, synchronous, no radio. Returns a Probe with reasonCode "missing-addon"
    // when the add-on is not reachable.
    virtual Probe probe() = 0;

    virtual void start(const StartOptions &opts) = 0;
    virtual void stop() = 0;
    virtual void setReceive(bool enable, const QString &saveDir) = 0;
    virtual void setDiscovery(bool enable) { Q_UNUSED(enable); }

    // Starts a send and returns a non-empty request token at once; it never blocks on the
    // add-on. The add-on's sessionId follows in sendStarted(token, sessionId), or the
    // request fails with sendFailed(token, error). Both are emitted later from the event
    // loop, never from inside send(). Progress and sessionEnded carry the sessionId and
    // may be emitted right after sendStarted.
    virtual QString send(const QString &name, const QStringList &files) = 0;

    virtual void accept(const QString &sessionId, const QString &saveDir) = 0;
    virtual void reject(const QString &sessionId) = 0;
    virtual void cancel(const QString &sessionId) = 0;

signals:
    void sendStarted(const QString &token, const QString &sessionId);
    void sendFailed(const QString &token, const QString &error);
    // state: idle|starting|running|stopping|error
    void stateChanged(const QString &state, const QString &reasonCode, const QString &reasonText);
    void peerFound(const MediaShare::AirDropBackend::Peer &peer);
    void peerLost(const QString &peerId);
    void incomingOffer(const QString &sessionId, const QString &fromName, const QString &fromModel,
                       const QList<MediaShare::AirDropBackend::OfferedFile> &files);
    void progress(const QString &sessionId, qint64 done, qint64 total);
    // result: delivered|declined|received|failed|cancelled
    void sessionEnded(const QString &sessionId, const QString &result, const QString &code,
                      const QString &error);
};

} // namespace MediaShare
