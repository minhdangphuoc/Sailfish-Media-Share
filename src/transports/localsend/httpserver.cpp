#include "httpserver.h"

#include "filetransfer.h"

#include <QIODevice>
#include <cstdio>
#include <QSslConfiguration>
#include <QSslSocket>
#include <QUrl>

namespace MediaShare {
namespace LocalSend {

static const qint64 SocketReadBuffer = 4 * ChunkSize;

// MEDIASHARE_HTTP_DEBUG=1: one line per request head and per response status on stderr.
static bool httpDebug()
{
    static const bool on = qEnvironmentVariableIsSet("MEDIASHARE_HTTP_DEBUG");
    return on;
}

QByteArray HttpConnection::reason(int status)
{
    switch (status) {
    case 100: return "Continue";
    case 200: return "OK";
    case 204: return "No Content";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 408: return "Request Timeout";
    case 409: return "Conflict";
    case 411: return "Length Required";
    case 413: return "Payload Too Large";
    case 414: return "URI Too Long";
    case 422: return "Unprocessable Entity";
    case 429: return "Too Many Requests";
    case 431: return "Request Header Fields Too Large";
    case 500: return "Internal Server Error";
    case 501: return "Not Implemented";
    case 505: return "HTTP Version Not Supported";
    default:  return "Status";
    }
}

HttpConnection::HttpConnection(QTcpSocket *socket, const HttpOptions &options,
                               RequestHandler handler, QObject *parent)
    : QObject(parent), m_socket(socket), m_opt(options), m_handler(std::move(handler)),
      m_peer(socket->peerAddress())
{
    // An IPv4-mapped IPv6 address is the IPv4 address.
    bool ok = false;
    const quint32 v4 = m_peer.toIPv4Address(&ok);
    if (ok)
        m_peer = QHostAddress(v4);
    m_socket->setParent(this);
    m_socket->setReadBufferSize(SocketReadBuffer);   // backpressure: never buffer more than this
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &HttpConnection::onTimeout);
    connect(m_socket, &QTcpSocket::readyRead, this, &HttpConnection::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, &HttpConnection::onDisconnected);
    connect(m_socket, &QTcpSocket::bytesWritten, this, [this] {
        if (m_state != Writing)
            return;
        arm(m_opt.writeIdleMs);
        if (m_device)
            pumpDevice();
        else if (m_socket->bytesToWrite() == 0)
            finishResponse(true);
    });
    arm(m_opt.keepAliveMs);
    if (m_socket->bytesAvailable() > 0)
        QMetaObject::invokeMethod(this, "onReadyRead", Qt::QueuedConnection);
}

void HttpConnection::arm(int ms)
{
    if (ms > 0)
        m_timer.start(ms);
    else
        m_timer.stop();
}

void HttpConnection::abort()
{
    if (m_closed)
        return;
    m_socket->abort();      // emits disconnected -> onDisconnected, or we do it here
    onDisconnected();
}

void HttpConnection::onDisconnected()
{
    if (m_closed)
        return;
    m_closed = true;
    m_timer.stop();
    if (m_device) {
        auto done = std::move(m_deviceDone);
        delete m_device;
        m_device = nullptr;
        if (done)
            done(false);
    }
    emit closed();
    deleteLater();
}

void HttpConnection::onTimeout()
{
    if (m_closed)
        return;
    switch (m_state) {
    case Idle:
        abort();
        break;
    case Headers:
    case Body:
        fail(408, "timeout");
        break;
    default:
        abort();
    }
}

void HttpConnection::onReadyRead()
{
    if (m_closed || m_closing)
        return;
    if (m_state == Idle || m_state == Headers) {
        if (m_state == Idle) {
            if (m_buf.isEmpty() && m_socket->bytesAvailable() == 0)
                return;
            m_state = Headers;
            arm(m_opt.headerTimeoutMs);
        }
        // Never read more than the header limit while waiting for the end of the head.
        const qint64 room = qint64(m_opt.maxHeaderBytes) + 4 - m_buf.size();
        if (room > 0)
            m_buf += m_socket->read(qMin<qint64>(room, m_socket->bytesAvailable()));
        process();
    } else if (m_state == Body) {
        pumpBody();
    }
    // Handling and Writing: leave the data in the socket; the read buffer cap holds it.
}

void HttpConnection::fail(int status, const char *why)
{
    m_keepAlive = false;
    const QByteArray body = QByteArray(why) + "\n";
    respond(status, "text/plain", body);
}

void HttpConnection::process()
{
    // Tolerate empty lines before the request line.
    while (m_buf.startsWith("\r\n"))
        m_buf.remove(0, 2);
    if (m_buf.isEmpty())
        return;
    const int lineEnd = m_buf.indexOf("\r\n");
    if ((lineEnd < 0 && m_buf.size() > m_opt.maxRequestLine) || lineEnd > m_opt.maxRequestLine)
        return fail(414, "request line too long");
    const int headEnd = m_buf.indexOf("\r\n\r\n");
    if (headEnd < 0) {
        if (m_buf.size() >= m_opt.maxHeaderBytes)
            fail(431, "headers too large");
        return;
    }
    if (headEnd > m_opt.maxHeaderBytes)
        return fail(431, "headers too large");
    const QByteArray head = m_buf.left(headEnd);
    m_buf.remove(0, headEnd + 4);
    if (httpDebug())
        fprintf(stderr, "http %s: %s\n", qPrintable(m_peer.toString()),
                head.left(head.indexOf("\r\n")).constData());
    if (!parseHead(head))
        return;                         // parseHead already responded
    if (httpDebug()) {
        for (auto it = m_req.headers.constBegin(); it != m_req.headers.constEnd(); ++it)
            fprintf(stderr, "  %s: %s\n", it.key().constData(), it.value().left(120).constData());
    }
    m_state = Handling;
    m_timer.stop();
    m_handler(this, m_req);
}

bool HttpConnection::parseHead(const QByteArray &head)
{
    // Strictly CRLF line endings; a bare LF, CR or NUL inside the head is malformed.
    for (int i = 0; i < head.size(); ++i) {
        const char c = head[i];
        if (c == '\0' || (c == '\n' && (i == 0 || head[i - 1] != '\r'))
            || (c == '\r' && (i + 1 >= head.size() || head[i + 1] != '\n'))) {
            fail(400, "bad line ending");
            return false;
        }
    }
    QList<QByteArray> lines;
    for (QByteArray l : head.split('\n')) {
        if (l.endsWith('\r'))
            l.chop(1);
        lines << l;
    }
    const QList<QByteArray> parts = lines.first().split(' ');
    if (parts.size() != 3) { fail(400, "bad request line"); return false; }
    const QByteArray method = parts[0], target = parts[1], version = parts[2];
    if (version != "HTTP/1.1" && version != "HTTP/1.0") { fail(505, "version"); return false; }
    if (method.isEmpty() || method.size() > 16) { fail(400, "bad method"); return false; }
    for (char c : method)
        if (c < 'A' || c > 'Z') { fail(400, "bad method"); return false; }
    if (!target.startsWith('/') || target.startsWith("//")) { fail(400, "bad target"); return false; }

    HttpRequest req;
    req.method = method;
    req.peer = m_peer;
    const QUrl url = QUrl::fromEncoded(target, QUrl::StrictMode);
    if (!url.isValid() || url.path().contains(QChar(0)) || url.path().contains(QLatin1String("/../"))
        || url.path().endsWith(QLatin1String("/.."))) {
        fail(400, "bad target");
        return false;
    }
    req.path = url.path();
    req.query = QUrlQuery(url);

    if (lines.size() - 1 > m_opt.maxHeaders) { fail(431, "too many headers"); return false; }
    for (int i = 1; i < lines.size(); ++i) {
        const QByteArray &l = lines[i];
        const int colon = l.indexOf(':');
        if (colon <= 0 || l[0] == ' ' || l[0] == '\t' || l[colon - 1] == ' ') {
            fail(400, "bad header");
            return false;
        }
        const QByteArray name = l.left(colon).toLower();
        const QByteArray value = l.mid(colon + 1).trimmed();
        if (req.headers.contains(name)) {
            // Transfer-Encoding is list-valued, so overwriting a duplicate can hide an
            // unsupported coding or produce different framing in an upstream parser.
            if (name == "transfer-encoding"
                || ((name == "content-length" || name == "host")
                    && req.headers.value(name) != value)) {
                fail(400, "duplicate header");
                return false;
            }
        }
        req.headers.insert(name, value);
    }
    if (req.headers.contains("transfer-encoding")) {
        // Only plain "chunked" (the official Android app uploads that way). Together with a
        // Content-Length the framing is ambiguous (request smuggling): reject.
        if (req.headers.value("transfer-encoding").toLower() != "chunked") {
            fail(501, "transfer coding unsupported");
            return false;
        }
        if (req.headers.contains("content-length")) {
            fail(400, "content-length with transfer-encoding");
            return false;
        }
        req.chunked = true;
    }
    const QByteArray cl = req.headers.value("content-length");
    if (!cl.isEmpty()) {
        bool ok = false;
        const qint64 n = cl.size() <= 18 ? cl.toLongLong(&ok) : -1;
        if (!ok || n < 0 || cl.startsWith('+') || cl.startsWith('-')) { fail(400, "bad content-length"); return false; }
        req.contentLength = n;
    }
    const QByteArray conn = req.headers.value("connection").toLower();
    m_keepAlive = version == "HTTP/1.1" ? conn != "close" : conn == "keep-alive";
    m_expectContinue = req.headers.value("expect").toLower() == "100-continue";
    m_bodyLeft = qMax<qint64>(0, req.contentLength);
    m_chunkPhase = req.chunked ? ChunkSizeLine : ChunkDone;
    m_chunkLeft = 0;
    m_bodyRead = 0;
    m_bodyLimit = -1;
    m_trailerBytes = 0;
    m_head = method == "HEAD";
    m_req = req;
    return true;
}

void HttpConnection::sendContinue()
{
    if (m_expectContinue && !m_closed && m_state == Handling) {
        m_expectContinue = false;
        m_socket->write("HTTP/1.1 100 Continue\r\n\r\n");
    }
}

void HttpConnection::bufferBody(qint64 maxBytes, BodyHandler done)
{
    if (m_closed)
        return;
    if (m_req.contentLength > maxBytes) {
        fail(413, "body too large");
        return;
    }
    sendContinue();
    m_bodyLimit = maxBytes;                  // checked while decoding a chunked body
    m_buffering = true;
    m_bodyAcc.clear();
    m_bodyMax = maxBytes;
    m_onBody = std::move(done);
    m_onChunk = [this](const QByteArray &c) { m_bodyAcc += c; return true; };
    m_onStreamDone = [this] { auto cb = std::move(m_onBody); m_buffering = false; if (cb) cb(m_bodyAcc); };
    m_state = Body;
    arm(m_opt.bodyIdleMs);
    pumpBody();
}

void HttpConnection::streamBody(ChunkHandler chunk, std::function<void()> done, qint64 maxBytes)
{
    if (m_closed)
        return;
    if (maxBytes >= 0 && m_req.contentLength > maxBytes) {
        fail(413, "body too large");
        return;
    }
    sendContinue();
    m_bodyLimit = maxBytes;
    m_buffering = false;
    m_onChunk = std::move(chunk);
    m_onStreamDone = std::move(done);
    m_state = Body;
    arm(m_opt.bodyIdleMs);
    pumpBody();
}

// Every decoded piece of a request body goes through here: idle timer, size limit, handler.
bool HttpConnection::deliver(const QByteArray &chunk)
{
    m_bodyRead += chunk.size();
    arm(m_opt.bodyIdleMs);
    if (m_bodyLimit >= 0 && m_bodyRead > m_bodyLimit) {
        fail(413, "body too large");
        return false;
    }
    return m_onChunk(chunk);
}

// "Transfer-Encoding: chunked" (RFC 9112 7.1): size line in hex with optional extensions,
// data, CRLF; a 0-size chunk, then trailer fields (ignored) up to an empty line. Decoded
// data is passed on in pieces of at most ChunkSize; at most ChunkSize bytes are buffered.
void HttpConnection::pumpChunked()
{
    static const int MaxLine = 1024;        // size line or trailer line
    while (!m_closed && m_state == Body) {
        if (m_buf.size() < ChunkSize && m_socket->bytesAvailable() > 0)
            m_buf += m_socket->read(ChunkSize - m_buf.size());
        switch (m_chunkPhase) {
        case ChunkSizeLine: {
            const int eol = m_buf.indexOf("\r\n");
            if (eol < 0 || eol > MaxLine) {
                if (eol > MaxLine || m_buf.size() > MaxLine)
                    return fail(400, "bad chunk size");
                return;                     // wait for the rest of the line
            }
            QByteArray line = m_buf.left(eol);
            m_buf.remove(0, eol + 2);
            const int semi = line.indexOf(';');
            if (semi >= 0)
                line.truncate(semi);        // chunk extensions are ignored
            line = line.trimmed();
            // 1 to 15 hex digits: no sign, no "0x", and no overflow (at most 2^60 - 1).
            bool ok = !line.isEmpty() && line.size() <= 15;
            for (char c : line)
                ok = ok && ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'));
            const qint64 n = ok ? line.toLongLong(&ok, 16) : -1;
            if (!ok || n < 0)
                return fail(400, "bad chunk size");
            arm(m_opt.bodyIdleMs);
            if (n == 0) {
                m_chunkPhase = ChunkTrailer;
            } else {
                m_chunkLeft = n;
                m_chunkPhase = ChunkData;
            }
            break;
        }
        case ChunkData: {
            if (m_buf.isEmpty())
                return;                     // wait for data
            const int n = int(qMin<qint64>(m_chunkLeft, m_buf.size()));
            const QByteArray piece = m_buf.left(n);
            m_buf.remove(0, n);
            m_chunkLeft -= n;
            if (m_chunkLeft == 0)
                m_chunkPhase = ChunkDataEnd;
            if (!deliver(piece))
                return;                     // handler responded or aborted
            break;
        }
        case ChunkDataEnd:
            if (m_buf.size() < 2)
                return;
            if (!m_buf.startsWith("\r\n"))
                return fail(400, "bad chunk");
            m_buf.remove(0, 2);
            m_chunkPhase = ChunkSizeLine;
            break;
        case ChunkTrailer: {
            const int eol = m_buf.indexOf("\r\n");
            if (eol < 0 || eol > MaxLine) {
                if (eol > MaxLine || m_buf.size() > MaxLine)
                    return fail(431, "trailer too large");
                return;
            }
            m_trailerBytes += eol + 2;
            if (m_trailerBytes > m_opt.maxHeaderBytes)
                return fail(431, "trailer too large");
            m_buf.remove(0, eol + 2);
            if (eol == 0) {                 // empty line: end of the body
                m_chunkPhase = ChunkDone;
                bodyDone();
                return;
            }
            break;                          // trailer fields are ignored
        }
        case ChunkDone:
            return;
        }
    }
}

void HttpConnection::pumpBody()
{
    if (m_req.chunked)
        return pumpChunked();
    while (!m_closed && m_state == Body && m_bodyLeft > 0) {
        QByteArray chunk;
        if (!m_buf.isEmpty()) {
            chunk = m_buf.left(int(qMin<qint64>(m_bodyLeft, ChunkSize)));
            m_buf.remove(0, chunk.size());
        } else {
            const qint64 avail = m_socket->bytesAvailable();
            if (avail <= 0)
                return;
            chunk = m_socket->read(qMin<qint64>(qMin<qint64>(m_bodyLeft, ChunkSize), avail));
            if (chunk.isEmpty())
                return;
        }
        m_bodyLeft -= chunk.size();
        if (!deliver(chunk))
            return;                         // handler responded or aborted
    }
    if (!m_closed && m_state == Body && m_bodyLeft == 0)
        bodyDone();
}

void HttpConnection::bodyDone()
{
    m_state = Handling;
    m_timer.stop();
    auto cb = std::move(m_onStreamDone);
    m_onChunk = nullptr;
    if (cb)
        cb();
}

void HttpConnection::respond(int status, const QByteArray &contentType, const QByteArray &body,
                             const HttpHeaders &extra)
{
    if (m_closed || m_state == Writing)
        return;
    startResponse(status, contentType, body.size(), extra);
    if (httpDebug() && status >= 400)
        fprintf(stderr, "  body: %s\n", body.left(200).constData());
    if (!m_head && !body.isEmpty())
        m_socket->write(body);
    if (m_socket->bytesToWrite() == 0)
        finishResponse(true);
}

void HttpConnection::startResponse(int status, const QByteArray &contentType, qint64 length,
                                   const HttpHeaders &extra)
{
    // A request body we did not read cannot be skipped cheaply: close instead.
    if (m_bodyLeft > 0 || (m_req.chunked && m_chunkPhase != ChunkDone))
        m_keepAlive = false;
    m_state = Writing;
    m_onChunk = nullptr;
    m_onStreamDone = nullptr;
    m_onBody = nullptr;
    if (httpDebug())
        fprintf(stderr, "http %s: -> %d %s (%s %s)\n", qPrintable(m_peer.toString()), status,
                reason(status).constData(), m_req.method.constData(), qPrintable(m_req.path));
    QByteArray h = "HTTP/1.1 " + QByteArray::number(status) + ' ' + reason(status) + "\r\n";
    if (status != 204) {
        if (!contentType.isEmpty())
            h += "Content-Type: " + contentType + "\r\n";
        h += "Content-Length: " + QByteArray::number(length) + "\r\n";
    }
    for (const auto &e : extra)
        h += e.first + ": " + e.second + "\r\n";
    h += "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n";
    h += m_keepAlive ? "Connection: keep-alive\r\n\r\n" : "Connection: close\r\n\r\n";
    m_socket->write(h);
    arm(m_opt.writeIdleMs);
}

void HttpConnection::respondDevice(QIODevice *device, qint64 size, const QByteArray &contentType,
                                   const HttpHeaders &extra, std::function<void(bool)> done)
{
    if (m_closed || m_state == Writing) {
        delete device;
        if (done) done(false);
        return;
    }
    device->setParent(this);
    startResponse(200, contentType, size, extra);
    if (m_head) {
        delete device;
        if (done) done(true);
        if (m_socket->bytesToWrite() == 0)
            finishResponse(true);
        return;
    }
    m_device = device;
    m_deviceLeft = size;
    m_deviceDone = std::move(done);
    pumpDevice();
}

void HttpConnection::pumpDevice()
{
    while (m_device && !m_closed && m_deviceLeft > 0 && m_socket->bytesToWrite() < SocketReadBuffer) {
        const QByteArray chunk = m_device->read(qMin<qint64>(ChunkSize, m_deviceLeft));
        if (chunk.isEmpty()) {          // file shrank or read error
            abort();
            return;
        }
        m_deviceLeft -= chunk.size();
        m_socket->write(chunk);
    }
    if (m_device && !m_closed && m_deviceLeft == 0 && m_socket->bytesToWrite() == 0) {
        auto done = std::move(m_deviceDone);
        delete m_device;
        m_device = nullptr;
        finishResponse(true);
        if (done)
            done(true);
    }
}

void HttpConnection::finishResponse(bool)
{
    if (m_closed)
        return;
    m_timer.stop();
    if (!m_keepAlive) {
        m_state = Idle;
        m_closing = true;
        m_socket->disconnectFromHost();     // flushes first
        arm(m_opt.writeIdleMs);             // do not hang around if the peer never reads
        return;
    }
    m_state = Idle;
    m_req = HttpRequest();
    m_bodyLeft = 0;
    m_expectContinue = false;
    arm(m_opt.keepAliveMs);
    if (!m_buf.isEmpty() || m_socket->bytesAvailable() > 0)
        QMetaObject::invokeMethod(this, "onReadyRead", Qt::QueuedConnection);
}

// ---------------------------------------------------------------------------------------------

HttpServer::HttpServer(const HttpOptions &options, HttpConnection::RequestHandler handler,
                       QObject *parent)
    : QTcpServer(parent), m_opt(options), m_handler(std::move(handler))
{
    // QTcpServer pauses accepting for good on a non-temporary accept() error such as EMFILE
    // (fd limit). Retry after a moment instead of leaving a listener that never accepts.
    connect(this, &QTcpServer::acceptError, this, [this](QAbstractSocket::SocketError) {
        QTimer::singleShot(1000, this, [this] {
            if (isListening())
                resumeAccepting();
        });
    });
}

void HttpServer::shutdown()
{
    close();
    const auto conns = findChildren<HttpConnection *>(QString(), Qt::FindDirectChildrenOnly);
    for (HttpConnection *c : conns)
        c->abort();
    const auto socks = findChildren<QTcpSocket *>(QString(), Qt::FindDirectChildrenOnly);
    for (QTcpSocket *s : socks)
        s->abort();
}

void HttpServer::incomingConnection(qintptr descriptor)
{
    QTcpSocket *socket = m_tls ? new QSslSocket(this) : new QTcpSocket(this);
    if (!socket->setSocketDescriptor(descriptor) || m_open >= m_opt.maxConnections) {
        socket->abort();
        delete socket;
        return;
    }
    ++m_open;
    connect(socket, &QObject::destroyed, this, [this] { --m_open; });
    if (!m_tls) {
        adopt(socket);
        return;
    }
    auto *ssl = static_cast<QSslSocket *>(socket);
    QSslConfiguration cfg = QSslConfiguration::defaultConfiguration();
    cfg.setLocalCertificate(m_cert);
    cfg.setPrivateKey(m_key);
    cfg.setProtocol(QSsl::SecureProtocols);
    cfg.setPeerVerifyMode(QSslSocket::VerifyNone);
    ssl->setSslConfiguration(cfg);
    auto *timer = new QTimer(ssl);
    timer->setSingleShot(true);
    connect(timer, &QTimer::timeout, ssl, [ssl] { ssl->abort(); ssl->deleteLater(); });
    connect(ssl, &QSslSocket::encrypted, this, [this, ssl, timer] {
        timer->stop();
        timer->deleteLater();
        adopt(ssl);
    });
    connect(ssl, static_cast<void (QSslSocket::*)(const QList<QSslError> &)>(&QSslSocket::sslErrors),
            ssl, [ssl](const QList<QSslError> &) { ssl->ignoreSslErrors(); });
    // Before adoption a failed handshake just discards the socket.
    connect(ssl, &QSslSocket::disconnected, ssl, [ssl] {
        if (!qobject_cast<HttpConnection *>(ssl->parent())) {
            if (httpDebug())
                fprintf(stderr, "http %s: closed before TLS was up: %s\n",
                        qPrintable(ssl->peerAddress().toString()), qPrintable(ssl->errorString()));
            ssl->deleteLater();
        }
    });
    timer->start(m_opt.handshakeMs);
    ssl->startServerEncryption();
}

void HttpServer::adopt(QTcpSocket *socket)
{
    new HttpConnection(socket, m_opt, m_handler, this);
}

} // namespace LocalSend
} // namespace MediaShare
