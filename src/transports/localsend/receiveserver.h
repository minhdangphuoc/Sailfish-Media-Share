#pragma once

#include "httpserver.h"
#include "messages.h"
#include "pinguard.h"
#include "transfersession.h"
#include "webshare.h"

#include <QHash>
#include <QObject>
#include <QSslCertificate>
#include <QSslKey>
#include <QSet>
#include <QTimer>

namespace MediaShare {
namespace LocalSend {

// The LocalSend v2 server: HTTPS on one port, self-signed certificate created on first use.
//   GET  /info                 POST /register
//   POST /prepare-upload       POST /upload       POST /cancel
//   POST /prepare-download     GET  /download
// Receiving: prepare-upload raises incomingRequest() with a Receive session in AwaitingAccept
// and holds the HTTP request until the core calls accept() (200), or reject()/cancel() (403).
// Uploads are streamed to FileSink in bounded chunks.
// Sharing: setSharedFiles() makes prepare-download/download serve those files, and
// startWebShare() serves them to browsers on a separate plain-HTTP port.
class ReceiveServer : public QObject
{
    Q_OBJECT
public:
    struct Config {
        QString dataDir;                // cert.pem and key.pem live here (default: app data dir)
        QString saveDir;                // received files (default: Downloads)
        QString pin;                    // empty: no PIN
        HttpOptions http;               // limits and timeouts of the HTTP layer
        int maxSessions = 1;            // concurrent receive sessions; more get 409
        int maxFiles = 10000;           // per prepare-upload
        int maxJsonBytes = 1024 * 1024;
        int acceptTimeoutMs = 60000;    // the user did not answer: 403
        int sessionIdleMs = 120000;     // no request or data for this long: session fails
        int pinAttempts = 3;            // wrong PINs per window and address before 429
        int pinWindowMs = 60000;
    };

    explicit ReceiveServer(QObject *parent = nullptr);
    ~ReceiveServer() override;

    void setConfig(const Config &config);
    Config config() const { return m_cfg; }
    void setPin(const QString &pin);
    void setSaveDir(const QString &dir) { m_cfg.saveDir = dir; }
    // Describes this device in /info and /register replies. The fingerprint is replaced by
    // the certificate's. `download` is set automatically while files are shared.
    void setDeviceInfo(const DeviceInfo &info) { m_info = info; }

    virtual bool listen(quint16 port);
    virtual void close();
    // SHA-256 of the server certificate; this is our LocalSend fingerprint. Creates the
    // certificate if needed; empty if that fails (see lastError()).
    virtual QString fingerprint() const;
    // The same identity as certificate and key (null if it cannot be created). The client
    // presents it as its TLS client certificate.
    QSslCertificate certificate() const;
    QSslKey privateKey() const;
    quint16 serverPort() const { return m_server ? m_server->serverPort() : 0; }
    bool isListening() const { return m_server && m_server->isListening(); }
    QString lastError() const { return m_error; }

    // Files offered for download (API) and on the web page. Each needs id, name and path.
    void setSharedFiles(const QList<FileItem> &files);
    bool startWebShare(quint16 port = 0);
    void stopWebShare();
    quint16 webSharePort() const { return m_web.port(); }

signals:
    void incomingRequest(MediaShare::TransferSession *session);
    // Another device registered with us (POST /register): add it to the peer list.
    void deviceRegistered(const MediaShare::LocalSend::DeviceInfo &info, const QHostAddress &from);
    void fileReceived(MediaShare::TransferSession *session, int fileIndex, const QString &path);
    void downloadFinished(const QString &fileId, const QString &peerAddress, bool ok);

private:
    struct Recv;
    struct Download { QHostAddress ip; QTimer *expiry = nullptr; };

    bool ensureIdentity() const;
    void route(HttpConnection *conn, const HttpRequest &req);
    void handleRegister(HttpConnection *conn, const HttpRequest &req);
    void handlePrepareUpload(HttpConnection *conn, const HttpRequest &req);
    void handleUpload(HttpConnection *conn, const HttpRequest &req);
    void handleCancel(HttpConnection *conn, const HttpRequest &req);
    void handlePrepareDownload(HttpConnection *conn, const HttpRequest &req);
    void handleDownload(HttpConnection *conn, const HttpRequest &req);
    bool checkPin(HttpConnection *conn, const HttpRequest &req);
    void respondJson(HttpConnection *conn, int status, const QJsonObject &o);
    QJsonObject infoJson() const;
    void endSession(Recv *r);
    void touch(Recv *r);

    Config m_cfg;
    DeviceInfo m_info;
    mutable QByteArray m_certPem, m_keyPem;
    mutable QString m_fingerprint;
    mutable QString m_error;
    HttpServer *m_server = nullptr;
    PinGuard m_guard;
    QHash<QString, Recv *> m_recv;
    QHash<QString, Download> m_downloads;
    QList<FileItem> m_shared;
    WebShare m_web;
};

} // namespace LocalSend
} // namespace MediaShare
