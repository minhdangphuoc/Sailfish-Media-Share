#include "client.h"

#include "filetransfer.h"

#include <QNetworkReply>
#include <QPointer>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QTimer>

namespace MediaShare {
namespace LocalSend {

QString certFingerprint(const QSslCertificate &cert)
{
    // Upper case, as the official LocalSend apps send it. Compare case-insensitively.
    return QString::fromLatin1(cert.digest(QCryptographicHash::Sha256).toHex().toUpper());
}

Client::Client(QObject *parent) : QObject(parent), m_nam(this) {}

void Client::setIdentity(const QSslCertificate &cert, const QSslKey &key)
{
    m_cert = cert;
    m_key = key;
}

QSslConfiguration Client::sslConfiguration() const
{
    QSslConfiguration cfg = QSslConfiguration::defaultConfiguration();
    // TLS 1.2 at most. With OpenSSL 1.1.1, every TLS 1.3 ClientHello calls Qt 5.6's PSK client
    // callback; in QNAM's HTTP thread that emits preSharedKeyAuthenticationRequired through a
    // blocking queued connection to the main thread while Qt holds a process-wide mutex
    // (_q_sslErrorList) across SSL_connect. A TLS handshake started in the main thread at the
    // same moment (ReceiveServer accepting a peer) waits for that mutex: both threads hang
    // for good. Seen on the device; tests/manual/ls-diag "deadlock" reproduces it at once.
    cfg.setProtocol(QSsl::TlsV1_2);
    // The official apps (LocalSend 1.17, protocol 2.2) require a client certificate and
    // abort the handshake with "certificate required" without one.
    if (!m_cert.isNull() && !m_key.isNull()) {
        cfg.setLocalCertificate(m_cert);
        cfg.setPrivateKey(m_key);
    }
    return cfg;
}

// Common request setup: URL, TLS handling, timeout.
static QNetworkReply *startRequest(QNetworkAccessManager &nam, const QSslConfiguration &ssl,
                                   const QUrl &url,
                                   const QString &expectedFingerprint, const QByteArray &json,
                                   QIODevice *body, qint64 bodySize, int timeoutMs)
{
    QNetworkRequest req(url);
    if (url.scheme() == QLatin1String("https"))
        req.setSslConfiguration(ssl);
    req.setRawHeader("Accept", "application/json");
    if (body) {
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
        req.setHeader(QNetworkRequest::ContentLengthHeader, bodySize);
    } else {
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    }
    QNetworkReply *reply = body ? nam.post(req, body) : nam.post(req, json);

    // Self-signed certificates are expected. Accept them unless we know whose cert to expect.
    QObject::connect(reply, &QNetworkReply::sslErrors, reply,
        [reply, expectedFingerprint](const QList<QSslError> &) {
            const QSslCertificate cert = reply->sslConfiguration().peerCertificate();
            if (expectedFingerprint.isEmpty()
                || certFingerprint(cert).compare(expectedFingerprint, Qt::CaseInsensitive) == 0)
                reply->ignoreSslErrors();
        });
    if (timeoutMs > 0) {
        // Timeout covers the whole request for short calls; uploads pass 0.
        QTimer::singleShot(timeoutMs, reply, [reply] {
            if (reply->isRunning())
                reply->abort();
        });
    }
    return reply;
}

static QUrl makeUrl(const QString &scheme, const QString &host, quint16 port, const QString &path,
                    const QUrlQuery &query)
{
    QUrl url;
    url.setScheme(scheme);
    url.setHost(host);
    url.setPort(port);
    url.setPath(QString::fromLatin1(ApiBase) + path);
    url.setQuery(query);
    return url;
}

QNetworkReply *Client::post(const Peer &peer, const QString &path, const QUrlQuery &query,
                            const QByteArray &json, QIODevice *body, int timeoutMs)
{
    const QUrl url = makeUrl(peer.secure ? QStringLiteral("https") : QStringLiteral("http"),
                             peer.addresses.value(0), peer.port, path, query);
    return startRequest(m_nam, sslConfiguration(), url, peer.secure ? peer.fingerprint : QString(), json, body,
                        body ? body->size() : 0, timeoutMs);
}

void Client::registerWith(const QHostAddress &host, quint16 port, const DeviceInfo &self,
                          RegisterCallback done, int scheme, int timeoutMs)
{
    const bool https = scheme != 1;
    QUrl url = makeUrl(https ? QStringLiteral("https") : QStringLiteral("http"), host.toString(),
                       port, QStringLiteral("/register"), QUrlQuery());
    QNetworkReply *reply = startRequest(m_nam, sslConfiguration(), url, QString(), self.toBytes(), nullptr, 0, timeoutMs);
    QPointer<Client> guard(this);
    connect(reply, &QNetworkReply::finished, this, [=] {
        reply->deleteLater();
        DeviceInfo info;
        if (reply->error() == QNetworkReply::NoError
            && DeviceInfo::fromBytes(reply->readAll(), &info)) {
            done(true, info);
        } else if (scheme == -1 && guard) {
            registerWith(host, port, self, done, 1, timeoutMs);   // fall back to plain HTTP
        } else {
            done(false, DeviceInfo());
        }
    });
}

// Drives one outgoing transfer.
class SendJob : public QObject
{
public:
    SendJob(Client *client, const Peer &peer, const DeviceInfo &self, TransferSession *session,
            const QString &pin)
        : QObject(session), m_client(client), m_peer(peer), m_self(self), m_session(session),
          m_pin(pin)
    {
        connect(session, &TransferSession::cancelRequested, this, [this] { onCancel(); });
    }

    void start()
    {
        PrepareUploadRequest req;
        req.info = m_self;
        for (const FileItem &f : m_session->files()) {
            FileMeta m;
            m.id = f.id;
            m.fileName = f.name;
            m.size = f.size;
            m.fileType = f.mimeType.isEmpty() ? QStringLiteral("application/octet-stream") : f.mimeType;
            m.sha256 = f.sha256;
            req.files << m;
        }
        m_session->setState(TransferSession::AwaitingAccept);
        // The receiver may wait for its user, so the cap is long.
        m_reply = m_client->post(m_peer, QStringLiteral("/prepare-upload"), prepareUploadQuery(m_pin),
                                 req.toBytes(), nullptr, m_client->timeouts().prepareMs);
        connect(m_reply, &QNetworkReply::finished, this, [this] { onPrepared(); });
    }

private:
    struct Upload {
        int index = 0;
        QNetworkReply *reply = nullptr;
        FileSource *source = nullptr;
        QTimer *stall = nullptr;
    };

    void sendCancel()
    {
        if (m_sessionId.isEmpty())
            return;
        // Tell the receiver; the reply is not interesting.
        QNetworkReply *r = m_client->post(m_peer, QStringLiteral("/cancel"), cancelQuery(m_sessionId),
                                          QByteArray("{}"), nullptr, m_client->timeouts().cancelMs);
        connect(r, &QNetworkReply::finished, r, &QObject::deleteLater);
    }

    void abortAll()
    {
        if (m_reply) {
            m_reply->disconnect(this);
            m_reply->abort();
            m_reply->deleteLater();
            m_reply = nullptr;
        }
        const QList<Upload *> ups = m_uploads.values();
        m_uploads.clear();
        for (Upload *u : ups) {
            u->reply->disconnect(this);
            u->reply->abort();
            u->reply->deleteLater();
            u->source->deleteLater();
            u->stall->deleteLater();
            delete u;
        }
    }

    void fail(const QString &why)
    {
        if (m_ended)
            return;
        m_ended = true;
        abortAll();
        sendCancel();
        m_session->setState(TransferSession::Failed, why);
        deleteLater();
    }

    void onCancel()
    {
        if (m_ended)
            return;
        m_ended = true;
        sendCancel();
        abortAll();
        deleteLater();
    }

    void onPrepared()
    {
        QNetworkReply *r = m_reply;
        m_reply = nullptr;
        r->deleteLater();
        const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 204) {            // nothing to upload
            m_ended = true;
            m_session->setState(TransferSession::Transferring);
            m_session->setState(TransferSession::Done);
            deleteLater();
            return;
        }
        if (status == 403) { m_ended = true; m_session->setState(TransferSession::Rejected); deleteLater(); return; }
        if (status == 401) return fail(QStringLiteral("PIN required or wrong"));
        if (status == 409) return fail(QStringLiteral("receiver is busy with another transfer"));
        if (status == 429) return fail(QStringLiteral("too many requests"));
        PrepareUploadResponse resp;
        if (r->error() != QNetworkReply::NoError || status != 200
            || !PrepareUploadResponse::fromBytes(r->readAll(), &resp))
            return fail(r->error() != QNetworkReply::NoError ? r->errorString()
                                                             : QStringLiteral("unexpected reply (HTTP %1)").arg(status));
        m_sessionId = resp.sessionId;
        m_tokens = resp.tokens;
        m_session->setState(TransferSession::Transferring);
        m_next = 0;
        uploadMore();
    }

    // Start uploads until `concurrency` are running or no accepted file is left.
    void uploadMore()
    {
        while (!m_ended && m_uploads.size() < m_client->concurrency()) {
            while (m_next < m_session->files().size()
                   && !m_tokens.contains(m_session->files().at(m_next).id))
                ++m_next;                   // receiver skipped this file
            if (m_next >= m_session->files().size())
                break;
            launch(m_next++);
        }
        if (!m_ended && m_uploads.isEmpty() && m_next >= m_session->files().size()) {
            m_ended = true;
            m_session->setState(TransferSession::Done);
            deleteLater();
        }
    }

    void launch(int index)
    {
        const FileItem &f = m_session->files().at(index);
        auto *source = new FileSource(f.path, this);
        if (!source->open()) {
            delete source;
            fail(QStringLiteral("cannot read %1").arg(f.path));
            return;
        }
        if (source->size() != f.size) {     // changed since it was announced
            delete source;
            fail(QStringLiteral("%1 changed while sending").arg(f.name));
            return;
        }
        UploadQuery q{m_sessionId, f.id, m_tokens.value(f.id)};
        auto *u = new Upload;
        u->index = index;
        u->source = source;
        u->reply = m_client->post(m_peer, QStringLiteral("/upload"), q.toQuery(), QByteArray(), source, 0);
        u->stall = new QTimer(this);
        u->stall->setSingleShot(true);
        const int stallMs = m_client->timeouts().uploadStallMs;
        QNetworkReply *reply = u->reply;
        m_uploads.insert(reply, u);
        connect(u->stall, &QTimer::timeout, this, [reply] { if (reply->isRunning()) reply->abort(); });
        if (stallMs > 0)
            u->stall->start(stallMs);
        connect(reply, &QNetworkReply::uploadProgress, this, [this, u, index, stallMs](qint64 sent, qint64) {
            m_session->addProgress(index, sent);
            if (stallMs > 0)
                u->stall->start(stallMs);
        });
        connect(reply, &QNetworkReply::finished, this, [this, reply] { onUploaded(reply); });
    }

    void onUploaded(QNetworkReply *r)
    {
        Upload *u = m_uploads.take(r);
        if (!u || m_ended)
            return;
        const int index = u->index;
        r->deleteLater();
        u->source->deleteLater();
        u->stall->deleteLater();
        delete u;
        const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (r->error() != QNetworkReply::NoError || status != 200)
            return fail(r->error() != QNetworkReply::NoError ? r->errorString()
                                                             : QStringLiteral("upload refused (HTTP %1)").arg(status));
        m_session->addProgress(index, m_session->files().at(index).size);
        uploadMore();
    }

    Client *m_client;
    Peer m_peer;
    DeviceInfo m_self;
    TransferSession *m_session;
    QString m_pin;
    QString m_sessionId;
    QMap<QString, QString> m_tokens;
    QNetworkReply *m_reply = nullptr;
    QHash<QNetworkReply *, Upload *> m_uploads;
    int m_next = 0;
    bool m_ended = false;
};

void Client::send(const Peer &peer, const DeviceInfo &self, TransferSession *session,
                  const QString &pin)
{
    (new SendJob(this, peer, self, session, pin))->start();
}

} // namespace LocalSend
} // namespace MediaShare
