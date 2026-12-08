#pragma once

// UKEY2 handshake (P256_SHA512, next protocol "AES_256_CBC-HMAC_SHA256") and the
// SecureMessage / DeviceToDeviceMessage channel that follows it. OpenSSL based.
// Behaviour follows the NearDrop write-up and the UKEY2 README; see third_party/nearby-protos.

#include <QByteArray>
#include <QString>

namespace MediaShare {
namespace QuickShare {

class SecureChannel
{
public:
    bool isReady() const { return !m_encKey.isEmpty(); }
    void setKeys(const QByteArray &encKey, const QByteArray &sendHmacKey,
                 const QByteArray &decKey, const QByteArray &recvHmacKey);

    // plain: a serialized OfflineFrame. Returns the serialized SecureMessage, or empty on error.
    QByteArray encrypt(const QByteArray &plain);
    // Returns false on a bad signature, bad padding, bad structure or wrong sequence number.
    bool decrypt(const QByteArray &secureMessage, QByteArray *plain);

private:
    QByteArray m_encKey, m_sendHmacKey, m_decKey, m_recvHmacKey;
    qint32 m_sendSeq = 0;
    qint32 m_recvSeq = 0;
};

class Ukey2
{
public:
    enum Role { Client, Server };
    explicit Ukey2(Role role);
    ~Ukey2();
    Ukey2(const Ukey2 &) = delete;
    Ukey2 &operator=(const Ukey2 &) = delete;

    // Client: first message (M1 body, a serialized Ukey2Message). Empty on failure.
    QByteArray clientInit();
    // Client: consume ServerInit, derive keys, return ClientFinish frame to send. Empty on failure.
    QByteArray clientHandleServerInit(const QByteArray &serverInitFrame);

    // Server: consume ClientInit, return the ServerInit frame. Empty on failure (alertType set).
    QByteArray serverHandleClientInit(const QByteArray &clientInitFrame);
    // Server: consume ClientFinish, verify commitment, derive keys. False on failure.
    bool serverHandleClientFinish(const QByteArray &clientFinishFrame);

    bool isComplete() const { return m_complete; }
    QString error() const { return m_error; }
    // Alert type to send to the peer after a server-side failure, 0 if none.
    int alertType() const { return m_alert; }
    // Serialized Ukey2Message ALERT for the given alert type.
    static QByteArray alertFrame(int type);

    // Valid when complete.
    QByteArray authString() const { return m_auth; }       // 32 bytes
    QString pairingCode() const;                           // 4 digits shown on both devices
    SecureChannel channel() const { return m_channel; }

    static QString pinFromAuthString(const QByteArray &auth);

private:
    bool deriveKeys(const QByteArray &peerPublicKeyGeneric);
    bool makeKey();
    QByteArray ownPublicKeyGeneric() const;
    bool fail(const QString &why, int alert = 0);

    Role m_role;
    void *m_ecKey = nullptr;             // EC_KEY *, kept opaque so users do not need OpenSSL headers
    QByteArray m_m1;                     // ClientInit frame as sent / received
    QByteArray m_m2;                     // ServerInit frame as sent / received
    QByteArray m_clientFinish;           // client: our ClientFinish frame
    QByteArray m_commitment;             // server: commitment from ClientInit
    QByteArray m_auth;
    SecureChannel m_channel;
    bool m_complete = false;
    QString m_error;
    int m_alert = 0;
};

// Helpers exposed for tests.
QByteArray hkdfSha256(const QByteArray &ikm, const QByteArray &salt, const QByteArray &info, int length);
QByteArray randomBytes(int n);

} // namespace QuickShare
} // namespace MediaShare
