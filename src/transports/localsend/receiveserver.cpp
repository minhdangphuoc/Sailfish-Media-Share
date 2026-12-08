#include "receiveserver.h"

#include "certificate.h"
#include "client.h"
#include "filetransfer.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QPointer>
#include <QSharedPointer>
#include <QSslCertificate>
#include <QSslKey>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>

namespace MediaShare {
namespace LocalSend {

static QString randomToken()
{
    QFile f(QStringLiteral("/dev/urandom"));
    QByteArray b;
    if (f.open(QIODevice::ReadOnly))
        b = f.read(16);
    if (b.size() != 16)
        b = QUuid::createUuid().toRfc4122();
    return QString::fromLatin1(b.toHex());
}

static void respondError(HttpConnection *conn, int status, const QString &message)
{
    if (!conn)
        return;
    QJsonObject o;
    o[QStringLiteral("message")] = message;
    conn->respond(status, "application/json", QJsonDocument(o).toJson(QJsonDocument::Compact));
}

struct ReceiveServer::Recv : public QObject
{
    explicit Recv(QObject *parent) : QObject(parent), idle(this), acceptTimer(this)
    {
        idle.setSingleShot(true);
        acceptTimer.setSingleShot(true);
    }
    QString id;
    TransferSession *ts = nullptr;
    QHostAddress ip;
    bool accepted = false;
    QHash<QString, QString> tokens;         // fileId -> token, filled on accept
    QHash<QString, int> index;              // fileId -> position in the session
    QHash<QString, FileMeta> meta;
    QSet<QString> done, active;
    QSet<HttpConnection *> uploads;
    QPointer<HttpConnection> pending;       // the held prepare-upload request
    QTimer idle, acceptTimer;
};

ReceiveServer::ReceiveServer(QObject *parent) : QObject(parent)
{
}

ReceiveServer::~ReceiveServer() { close(); }

void ReceiveServer::setConfig(const Config &config)
{
    m_cfg = config;
    m_guard.setPin(m_cfg.pin);
    m_guard.setLimits(m_cfg.pinAttempts, m_cfg.pinWindowMs);
}

void ReceiveServer::setPin(const QString &pin)
{
    m_cfg.pin = pin;
    m_guard.setPin(pin);
}

bool ReceiveServer::ensureIdentity() const
{
    if (!m_fingerprint.isEmpty())
        return true;
    QString dir = m_cfg.dataDir;
    if (dir.isEmpty())
        dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/localsend");
    if (!loadOrCreateIdentity(dir, &m_certPem, &m_keyPem, &m_error))
        return false;
    m_fingerprint = certFingerprint(QSslCertificate(m_certPem));
    return true;
}

QString ReceiveServer::fingerprint() const
{
    return ensureIdentity() ? m_fingerprint : QString();
}

QSslCertificate ReceiveServer::certificate() const
{
    return ensureIdentity() ? QSslCertificate(m_certPem) : QSslCertificate();
}

QSslKey ReceiveServer::privateKey() const
{
    return ensureIdentity() ? QSslKey(m_keyPem, QSsl::Ec) : QSslKey();
}

bool ReceiveServer::listen(quint16 port)
{
    close();
    if (!ensureIdentity())
        return false;
    if (m_cfg.saveDir.isEmpty())
        m_cfg.saveDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    m_guard.setPin(m_cfg.pin);
    m_guard.setLimits(m_cfg.pinAttempts, m_cfg.pinWindowMs);
    m_server = new HttpServer(m_cfg.http, [this](HttpConnection *c, const HttpRequest &r) { route(c, r); }, this);
    m_server->setIdentity(QSslCertificate(m_certPem), QSslKey(m_keyPem, QSsl::Ec));
    if (!m_server->listen(QHostAddress::AnyIPv4, port)) {
        m_error = m_server->errorString();
        delete m_server;
        m_server = nullptr;
        return false;
    }
    return true;
}

void ReceiveServer::close()
{
    if (!m_server)
        return;
    m_server->close();
    const auto sessions = m_recv.values();
    for (Recv *r : sessions) {
        r->ts->cancel();            // reaches endSession through stateChanged
        endSession(r);              // in case the session was already finished
    }
    m_server->shutdown();
    m_server->deleteLater();
    m_server = nullptr;
    for (auto it = m_downloads.begin(); it != m_downloads.end(); ++it)
        it->expiry->deleteLater();
    m_downloads.clear();
}

void ReceiveServer::setSharedFiles(const QList<FileItem> &files)
{
    m_shared = files;
}

QJsonObject ReceiveServer::infoJson() const
{
    DeviceInfo i = m_info;
    i.fingerprint = fingerprint();
    i.protocol = QStringLiteral("https");
    if (isListening())
        i.port = serverPort();
    i.download = !m_shared.isEmpty();
    i.announce = false;
    return i.toJson();
}

void ReceiveServer::respondJson(HttpConnection *conn, int status, const QJsonObject &o)
{
    if (conn)
        conn->respond(status, "application/json", QJsonDocument(o).toJson(QJsonDocument::Compact));
}

bool ReceiveServer::checkPin(HttpConnection *conn, const HttpRequest &req)
{
    const QString pin = req.query.queryItemValue(QStringLiteral("pin"), QUrl::FullyDecoded);
    switch (m_guard.check(req.peer, pin)) {
    case PinGuard::Ok:
        return true;
    case PinGuard::Wrong:
        respondError(conn, 401, QStringLiteral("PIN required or invalid"));
        return false;
    case PinGuard::Limited:
        respondError(conn, 429, QStringLiteral("too many attempts"));
        return false;
    }
    return false;
}

void ReceiveServer::route(HttpConnection *conn, const HttpRequest &req)
{
    const QString base = QString::fromLatin1(ApiBase) + QLatin1Char('/');
    if (!req.path.startsWith(base)) {
        respondError(conn, 404, QStringLiteral("not found"));
        return;
    }
    const QString ep = req.path.mid(base.size());
    const bool post = req.method == "POST";
    const bool get = req.method == "GET";
    if (ep == QLatin1String("info")) {
        if (!get) return respondError(conn, 405, QStringLiteral("method not allowed"));
        if (req.contentLength > 0) return respondError(conn, 400, QStringLiteral("unexpected body"));
        respondJson(conn, 200, infoJson());
    } else if (ep == QLatin1String("register")) {
        if (!post) return respondError(conn, 405, QStringLiteral("method not allowed"));
        handleRegister(conn, req);
    } else if (ep == QLatin1String("prepare-upload")) {
        if (!post) return respondError(conn, 405, QStringLiteral("method not allowed"));
        handlePrepareUpload(conn, req);
    } else if (ep == QLatin1String("upload")) {
        if (!post) return respondError(conn, 405, QStringLiteral("method not allowed"));
        handleUpload(conn, req);
    } else if (ep == QLatin1String("cancel")) {
        if (!post) return respondError(conn, 405, QStringLiteral("method not allowed"));
        handleCancel(conn, req);
    } else if (ep == QLatin1String("prepare-download")) {
        if (!post) return respondError(conn, 405, QStringLiteral("method not allowed"));
        handlePrepareDownload(conn, req);
    } else if (ep == QLatin1String("download")) {
        if (!get) return respondError(conn, 405, QStringLiteral("method not allowed"));
        handleDownload(conn, req);
    } else {
        respondError(conn, 404, QStringLiteral("not found"));
    }
}

void ReceiveServer::handleRegister(HttpConnection *conn, const HttpRequest &req)
{
    const QHostAddress from = req.peer;
    conn->bufferBody(m_cfg.maxJsonBytes, [this, conn, from](const QByteArray &body) {
        DeviceInfo info;
        if (!DeviceInfo::fromBytes(body, &info))
            return respondError(conn, 400, QStringLiteral("invalid body"));
        if (info.fingerprint != fingerprint())
            emit deviceRegistered(info, from);
        respondJson(conn, 200, infoJson());
    });
}

void ReceiveServer::touch(Recv *r)
{
    if (r->accepted)
        r->idle.start(m_cfg.sessionIdleMs);
}

void ReceiveServer::endSession(Recv *r)
{
    if (m_recv.remove(r->id) == 0)
        return;
    r->idle.stop();
    r->acceptTimer.stop();
    const auto uploads = r->uploads.values();
    r->uploads.clear();
    for (HttpConnection *c : uploads)
        c->abort();
    r->deleteLater();
}

void ReceiveServer::handlePrepareUpload(HttpConnection *conn, const HttpRequest &req)
{
    QPointer<HttpConnection> pconn(conn);
    conn->bufferBody(m_cfg.maxJsonBytes, [this, pconn, req](const QByteArray &body) {
        HttpConnection *conn = pconn.data();
        if (!conn)
            return;
        PrepareUploadRequest pr;
        if (!PrepareUploadRequest::fromBytes(body, &pr) || pr.files.isEmpty()
            || pr.files.size() > m_cfg.maxFiles)
            return respondError(conn, 400, QStringLiteral("invalid request body"));
        QSet<QString> ids;
        for (const FileMeta &f : pr.files)
            if (f.id.size() > 128 || ids.contains(f.id))
                return respondError(conn, 400, QStringLiteral("invalid file id"));
            else
                ids.insert(f.id);
        if (!checkPin(conn, req))
            return;
        if (m_recv.size() >= m_cfg.maxSessions)
            return respondError(conn, 409, QStringLiteral("blocked by another session"));

        Peer peer;
        peer.id = QStringLiteral("localsend:") + pr.info.fingerprint;
        peer.transportId = QStringLiteral("localsend");
        peer.name = pr.info.alias;
        peer.deviceType = pr.info.deviceType;
        peer.addresses << req.peer.toString();
        peer.port = pr.info.port;
        peer.fingerprint = pr.info.fingerprint;
        peer.lastSeen = QDateTime::currentDateTime();

        QList<FileItem> items;
        for (const FileMeta &m : pr.files) {
            FileItem it;
            it.id = m.id;
            it.name = sanitizeFileName(m.fileName);
            it.size = m.size;
            it.mimeType = m.fileType;
            it.path = m_cfg.saveDir + QLatin1Char('/') + it.name;
            it.sha256 = m.sha256.toLower();
            items << it;
        }

        auto *r = new Recv(this);
        r->id = randomToken();
        r->ip = req.peer;
        r->pending = conn;
        r->ts = new TransferSession(TransferSession::Receive, peer, items, this);
        for (int i = 0; i < pr.files.size(); ++i) {
            r->index.insert(pr.files[i].id, i);
            FileMeta m = pr.files[i];
            m.sha256 = items[i].sha256;
            r->meta.insert(m.id, m);
        }
        m_recv.insert(r->id, r);
        r->ts->setState(TransferSession::AwaitingAccept);

        QPointer<Recv> pr_(r);
        connect(r->ts, &TransferSession::accepted, r, [this, pr_] {
            Recv *r = pr_.data();
            if (!r || r->accepted)
                return;
            r->accepted = true;
            r->acceptTimer.stop();
            PrepareUploadResponse resp;
            resp.sessionId = r->id;
            for (const FileItem &f : r->ts->files()) {
                r->tokens.insert(f.id, randomToken());
                resp.tokens.insert(f.id, r->tokens.value(f.id));
            }
            r->ts->setState(TransferSession::Transferring);
            touch(r);
            if (r->pending)
                r->pending->respond(200, "application/json", resp.toBytes());
            r->pending = nullptr;
        });
        connect(r->ts, &TransferSession::stateChanged, r, [this, pr_](TransferSession::State s) {
            Recv *r = pr_.data();
            if (!r)
                return;
            if (s == TransferSession::Rejected || s == TransferSession::Cancelled
                || s == TransferSession::Failed) {
                if (!r->accepted && r->pending)
                    respondError(r->pending, 403, QStringLiteral("rejected"));
                endSession(r);
            } else if (s == TransferSession::Done) {
                endSession(r);
            }
        });
        connect(conn, &HttpConnection::closed, r, [pr_] {
            Recv *r = pr_.data();
            if (!r)
                return;
            r->pending = nullptr;
            if (!r->accepted)
                r->ts->cancel();        // the sender gave up while the user was deciding
        });
        r->acceptTimer.setInterval(m_cfg.acceptTimeoutMs);
        connect(&r->acceptTimer, &QTimer::timeout, r, [pr_] {
            if (Recv *r = pr_.data())    // the sender gets 403, the session a reason
                r->ts->setState(TransferSession::Failed, QStringLiteral("Not answered in time"));
        });
        connect(&r->idle, &QTimer::timeout, r, [pr_] {
            if (Recv *r = pr_.data())
                r->ts->setState(TransferSession::Failed, QStringLiteral("timed out"));
        });
        r->acceptTimer.start();
        emit incomingRequest(r->ts);
    });
}

namespace {
// An upload that failed on our side ends the whole session at once, with the reason: the
// sender does not retry a file, and a session left in Transferring would block the next
// transfer (maxSessions) until the idle timeout.
void failSession(TransferSession *ts, const QString &why)
{
    if (ts && !ts->isFinished())
        ts->setState(TransferSession::Failed, why);
}

struct UploadState
{
    UploadState(const QString &dir, const QString &name) : sink(dir, name) {}
    FileSink sink;
    bool finished = false;
};
} // namespace

void ReceiveServer::handleUpload(HttpConnection *conn, const HttpRequest &req)
{
    const QString sid = req.query.queryItemValue(QStringLiteral("sessionId"), QUrl::FullyDecoded);
    const QString fileId = req.query.queryItemValue(QStringLiteral("fileId"), QUrl::FullyDecoded);
    const QString token = req.query.queryItemValue(QStringLiteral("token"), QUrl::FullyDecoded);
    if (sid.isEmpty() || fileId.isEmpty() || token.isEmpty())
        return respondError(conn, 400, QStringLiteral("missing parameters"));
    Recv *r = m_recv.value(sid);
    if (!r)
        return respondError(conn, 404, QStringLiteral("unknown session"));
    if (!r->accepted || r->ip != req.peer || r->tokens.value(fileId) != token)
        return respondError(conn, 403, QStringLiteral("invalid token or address"));
    if (r->done.contains(fileId) || r->active.contains(fileId))
        return respondError(conn, 409, QStringLiteral("file already received or in progress"));
    // The official Android app uploads chunked (no Content-Length). Then the announced size
    // is the limit while streaming and is checked exactly at the end.
    if (req.contentLength < 0 && !req.chunked)
        return respondError(conn, 411, QStringLiteral("Content-Length required"));
    const FileMeta meta = r->meta.value(fileId);
    if (!req.chunked && req.contentLength != meta.size)
        return respondError(conn, 400, QStringLiteral("size differs from the announced size"));

    auto st = QSharedPointer<UploadState>::create(m_cfg.saveDir, meta.fileName);
    QString err;
    if (!st->sink.open(&err))
        return respondError(conn, 500, QStringLiteral("cannot write file"));
    const int idx = r->index.value(fileId);
    r->active.insert(fileId);
    r->uploads.insert(conn);
    touch(r);
    conn->sendContinue();

    QPointer<Recv> pr(r);
    connect(conn, &HttpConnection::closed, conn, [pr, st, conn, fileId] {
        if (!st->finished)
            st->sink.abort();           // dropped mid-upload: remove the .part file
        if (Recv *r = pr.data()) {
            r->uploads.remove(conn);
            if (!st->finished) {
                r->active.remove(fileId);
                // The sender went away, or we refused the body (too large, malformed).
                failSession(r->ts, QStringLiteral("upload of %1 interrupted").arg(r->meta.value(fileId).fileName));
            }
        }
    });
    conn->streamBody(
        [this, pr, st, conn, fileId, idx](const QByteArray &chunk) {
            Recv *r = pr.data();
            if (!r) {
                conn->abort();
                return false;
            }
            if (!st->sink.write(chunk)) {
                st->sink.abort();
                st->finished = true;
                r->active.remove(fileId);
                r->uploads.remove(conn);    // endSession below must not abort this reply
                respondError(conn, 500, QStringLiteral("write failed"));
                failSession(r->ts, QStringLiteral("cannot write the file (disk full?)"));
                return false;
            }
            r->ts->addProgress(idx, st->sink.bytesWritten());
            touch(r);
            return true;
        },
        [this, pr, st, conn, fileId, idx] {
            Recv *r = pr.data();
            if (!r)
                return conn->abort();
            const FileMeta &meta = r->meta[fileId];
            QString err;
            r->active.remove(fileId);
            r->uploads.remove(conn);    // the session may end below; keep this reply alive
            if (st->sink.bytesWritten() != meta.size) {     // a chunked body that came up short
                st->sink.abort();
                st->finished = true;
                respondError(conn, 400, QStringLiteral("size differs from the announced size"));
                failSession(r->ts, QStringLiteral("%1 arrived incomplete").arg(meta.fileName));
                return;
            }
            if (!st->sink.finish(meta.sha256, &err)) {
                st->finished = true;
                respondError(conn, err.contains(QLatin1String("sha256")) ? 422 : 500, err);
                failSession(r->ts, QStringLiteral("%1: %2").arg(meta.fileName, err));
                return;
            }
            st->finished = true;
            r->done.insert(fileId);
            r->ts->addProgress(idx, meta.size);
            touch(r);
            r->ts->setFilePath(idx, st->sink.finalPath());
            emit fileReceived(r->ts, idx, st->sink.finalPath());
            conn->respond(200, "application/json", "{}");
            if (r->done.size() == r->tokens.size())
                r->ts->setState(TransferSession::Done);
        },
        meta.size);                     // 413 beyond the announced size (chunked bodies)
}

void ReceiveServer::handleCancel(HttpConnection *conn, const HttpRequest &req)
{
    const QString sid = req.query.queryItemValue(QStringLiteral("sessionId"), QUrl::FullyDecoded);
    const QHostAddress from = req.peer;
    conn->bufferBody(m_cfg.maxJsonBytes, [this, conn, sid, from](const QByteArray &) {
        Recv *r = m_recv.value(sid);
        if (!r)
            return respondError(conn, 404, QStringLiteral("unknown session"));
        if (r->ip != from)
            return respondError(conn, 403, QStringLiteral("invalid address"));
        r->ts->cancel();
        conn->respond(200, "application/json", "{}");
    });
}

void ReceiveServer::handlePrepareDownload(HttpConnection *conn, const HttpRequest &req)
{
    conn->bufferBody(m_cfg.maxJsonBytes, [this, conn, req](const QByteArray &) {
        if (m_shared.isEmpty())
            return respondError(conn, 404, QStringLiteral("nothing is shared"));
        if (!checkPin(conn, req))
            return;
        if (m_downloads.size() >= 64)
            return respondError(conn, 429, QStringLiteral("too many sessions"));
        const QString id = randomToken();
        auto *t = new QTimer(this);
        t->setSingleShot(true);
        connect(t, &QTimer::timeout, this, [this, id] {
            auto it = m_downloads.find(id);
            if (it != m_downloads.end()) {
                it->expiry->deleteLater();
                m_downloads.erase(it);
            }
        });
        t->start(m_cfg.sessionIdleMs);
        m_downloads.insert(id, Download{ req.peer, t });
        QJsonObject files;
        for (const FileItem &f : m_shared) {
            QJsonObject o;
            o[QStringLiteral("id")] = f.id;
            o[QStringLiteral("fileName")] = f.name;
            o[QStringLiteral("size")] = double(f.size);
            o[QStringLiteral("fileType")] = f.mimeType.isEmpty() ? QStringLiteral("application/octet-stream") : f.mimeType;
            if (!f.sha256.isEmpty())
                o[QStringLiteral("sha256")] = f.sha256;
            files[f.id] = o;
        }
        QJsonObject root;
        root[QStringLiteral("info")] = infoJson();
        root[QStringLiteral("sessionId")] = id;
        root[QStringLiteral("files")] = files;
        respondJson(conn, 200, root);
    });
}

static QByteArray asciiName(const QString &name)
{
    QByteArray out;
    for (QChar c : name) {
        const ushort u = c.unicode();
        out += (u < 0x20 || u > 0x7e || u == '"' || u == '\\' || u == '%') ? '_' : char(u);
    }
    return out;
}

static void serveSharedFile(HttpConnection *conn, const FileItem &file, std::function<void(bool)> done)
{
    auto *src = new FileSource(file.path);
    if (!src->open()) {
        delete src;
        conn->respond(404, "text/plain", "file unavailable\n");
        if (done) done(false);
        return;
    }
    const QString name = sanitizeFileName(file.name);
    const HttpHeaders extra = {
        { "Content-Disposition",
          "attachment; filename=\"" + asciiName(name) + "\"; filename*=UTF-8''"
              + QUrl::toPercentEncoding(name) },
    };
    const QByteArray type = file.mimeType.isEmpty() ? QByteArray("application/octet-stream")
                                                    : file.mimeType.toUtf8();
    conn->respondDevice(src, src->size(), type, extra, done);
}

void ReceiveServer::handleDownload(HttpConnection *conn, const HttpRequest &req)
{
    if (req.contentLength > 0)
        return respondError(conn, 400, QStringLiteral("unexpected body"));
    const QString sid = req.query.queryItemValue(QStringLiteral("sessionId"), QUrl::FullyDecoded);
    const QString fileId = req.query.queryItemValue(QStringLiteral("fileId"), QUrl::FullyDecoded);
    if (sid.isEmpty() || fileId.isEmpty())
        return respondError(conn, 400, QStringLiteral("missing parameters"));
    const auto it = m_downloads.constFind(sid);
    if (it == m_downloads.constEnd())
        return respondError(conn, 404, QStringLiteral("unknown session"));
    if (it->ip != req.peer)
        return respondError(conn, 403, QStringLiteral("invalid address"));
    it->expiry->start(m_cfg.sessionIdleMs);
    for (const FileItem &f : m_shared) {
        if (f.id == fileId) {
            const QString peer = req.peer.toString();
            serveSharedFile(conn, f, [this, fileId, peer](bool ok) { emit downloadFinished(fileId, peer, ok); });
            return;
        }
    }
    respondError(conn, 404, QStringLiteral("unknown file"));
}

} // namespace LocalSend
} // namespace MediaShare
