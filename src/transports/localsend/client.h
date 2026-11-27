#pragma once

#include "messages.h"
#include "timeouts.h"
#include "transfersession.h"

#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>

#include <functional>

namespace MediaShare {
namespace LocalSend {

// Fingerprint of a certificate: upper-case hex SHA-256 of its DER encoding (as the official
// apps send it; peers may use either case, so compare case-insensitively).
QString certFingerprint(const QSslCertificate &cert);

// HTTPS (or plain HTTP) client for the LocalSend v2 API. Self-signed certificates are
// accepted; when the caller knows the peer's fingerprint, the certificate must match it.
class Client : public QObject
{
    Q_OBJECT
public:
    explicit Client(QObject *parent = nullptr);

    using RegisterCallback = std::function<void(bool ok, const DeviceInfo &peer)>;

    // POST /register. Tries HTTPS, then HTTP, unless `secure` is known (0 = https, 1 = http, -1 = try both).
    void registerWith(const QHostAddress &host, quint16 port, const DeviceInfo &self,
                      RegisterCallback done, int scheme = -1, int timeoutMs = 3000);

    // Our certificate and key, presented as the TLS client certificate on every HTTPS
    // request. Required by the official apps.
    void setIdentity(const QSslCertificate &cert, const QSslKey &key);

    void setTimeouts(const Timeouts &t) { m_timeouts = t; }
    const Timeouts &timeouts() const { return m_timeouts; }
    // Files uploaded in parallel by one send(); default 3, at least 1.
    void setConcurrency(int n) { m_concurrency = n < 1 ? 1 : n; }
    int concurrency() const { return m_concurrency; }

    // prepare-upload, then one streaming upload per accepted file, up to concurrency() at once.
    // The session must be in Pending state; it is driven to a final state.
    void send(const Peer &peer, const DeviceInfo &self, TransferSession *session,
              const QString &pin = QString());

private:
    friend class SendJob;
    QNetworkReply *post(const Peer &peer, const QString &path, const QUrlQuery &query,
                        const QByteArray &json, QIODevice *body, int timeoutMs);
    QSslConfiguration sslConfiguration() const;
    QNetworkAccessManager m_nam;
    QSslCertificate m_cert;
    QSslKey m_key;
    Timeouts m_timeouts;
    int m_concurrency = 3;
};

} // namespace LocalSend
} // namespace MediaShare
