#pragma once

// Small HTTP/1.1 server over QTcpServer (plain or TLS through QSslSocket). Hand-written,
// with hard limits: request line, header bytes and count, header and idle timeouts, body size.
// Request bodies with Content-Length or "Transfer-Encoding: chunked" (decoded while streaming).
// No pipelined parallelism, no directory or static serving.

#include <QByteArray>
#include <QHash>
#include <QHostAddress>
#include <QList>
#include <QPair>
#include <QSslCertificate>
#include <QSslKey>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrlQuery>

#include <functional>

class QIODevice;

namespace MediaShare {
namespace LocalSend {

struct HttpOptions {
    int maxRequestLine = 2048;
    int maxHeaderBytes = 16 * 1024;
    int maxHeaders = 64;
    int headerTimeoutMs = 10000;    // first byte of a request to end of headers
    int keepAliveMs = 5000;         // idle time between two requests on one connection
    int bodyIdleMs = 15000;         // no body bytes for this long
    int writeIdleMs = 15000;        // no response bytes accepted by the peer for this long
    int handshakeMs = 10000;        // TLS handshake
    int maxConnections = 32;
};

struct HttpRequest {
    QByteArray method;                      // upper case
    QString path;                           // percent-decoded, always starts with '/'
    QUrlQuery query;
    QHash<QByteArray, QByteArray> headers;  // lower-case names
    qint64 contentLength = -1;              // -1 when the header is absent (the body is then empty,
                                            // unless `chunked`)
    bool chunked = false;                   // Transfer-Encoding: chunked; the size is unknown
    QHostAddress peer;
    QByteArray header(const char *name) const { return headers.value(QByteArray(name)); }
};

using HttpHeaders = QList<QPair<QByteArray, QByteArray>>;

class HttpConnection : public QObject
{
    Q_OBJECT
public:
    using RequestHandler = std::function<void(HttpConnection *, const HttpRequest &)>;
    using BodyHandler = std::function<void(const QByteArray &)>;
    using ChunkHandler = std::function<bool(const QByteArray &)>;   // false: stop, handler responded

    HttpConnection(QTcpSocket *socket, const HttpOptions &options, RequestHandler handler,
                   QObject *parent = nullptr);

    QHostAddress peerAddress() const { return m_peer; }
    bool isOpen() const { return !m_closed; }

    // Exactly one of these must be called for each request, now or later (a handler may wait
    // for the user; no timer runs then, and closed() tells it the peer went away).
    void bufferBody(qint64 maxBytes, BodyHandler done);             // 413 if larger
    // Chunks of at most 64 KiB. A body larger than `maxBytes` (if >= 0) gets 413; this is
    // the only size check for a chunked body. Both send "100 Continue" when asked for.
    void streamBody(ChunkHandler chunk, std::function<void()> done, qint64 maxBytes = -1);
    void respond(int status, const QByteArray &contentType = QByteArray(),
                 const QByteArray &body = QByteArray(), const HttpHeaders &extra = HttpHeaders());
    // Streams `device` (opened, readable; `size` bytes; reparented to the connection).
    void respondDevice(QIODevice *device, qint64 size, const QByteArray &contentType,
                       const HttpHeaders &extra, std::function<void(bool ok)> done = nullptr);
    void sendContinue();                                            // "100 Continue" if requested
    bool expectsContinue() const { return m_expectContinue; }
    void abort();                                                   // drop the connection now

    static QByteArray reason(int status);

signals:
    void closed();      // emitted once, when the connection ends for any reason

private slots:
    void onReadyRead();

private:
    enum State { Idle, Headers, Body, Handling, Writing };
    void process();
    bool parseHead(const QByteArray &head);
    void fail(int status, const char *why);
    void pumpBody();
    void pumpChunked();
    bool deliver(const QByteArray &chunk);   // to m_onChunk, with the size limit; false: stop
    void bodyDone();
    void startResponse(int status, const QByteArray &contentType, qint64 length, const HttpHeaders &extra);
    void pumpDevice();
    void finishResponse(bool ok);
    void onTimeout();
    void arm(int ms);
    void onDisconnected();

    QTcpSocket *m_socket;
    HttpOptions m_opt;
    RequestHandler m_handler;
    QHostAddress m_peer;
    QTimer m_timer;
    State m_state = Idle;
    QByteArray m_buf;
    HttpRequest m_req;
    qint64 m_bodyLeft = 0;
    // Chunked request body: decoder phase, bytes left in the current chunk, decoded total.
    enum ChunkPhase { ChunkSizeLine, ChunkData, ChunkDataEnd, ChunkTrailer, ChunkDone };
    ChunkPhase m_chunkPhase = ChunkDone;
    qint64 m_chunkLeft = 0;
    qint64 m_bodyRead = 0;
    qint64 m_bodyLimit = -1;                 // -1: no limit
    int m_trailerBytes = 0;
    bool m_keepAlive = true;
    bool m_expectContinue = false;
    bool m_closed = false;
    bool m_closing = false;
    bool m_head = false;
    ChunkHandler m_onChunk;
    BodyHandler m_onBody;
    std::function<void()> m_onStreamDone;
    QByteArray m_bodyAcc;
    qint64 m_bodyMax = 0;
    bool m_buffering = false;
    QIODevice *m_device = nullptr;
    qint64 m_deviceLeft = 0;
    std::function<void(bool)> m_deviceDone;
};

// Listens and hands out connections. With a certificate and key the sockets are TLS.
class HttpServer : public QTcpServer
{
    Q_OBJECT
public:
    HttpServer(const HttpOptions &options, HttpConnection::RequestHandler handler,
               QObject *parent = nullptr);
    void setIdentity(const QSslCertificate &cert, const QSslKey &key) { m_cert = cert; m_key = key; m_tls = true; }
    int connectionCount() const { return m_open; }
    // Close the listener and every open connection.
    void shutdown();

protected:
    void incomingConnection(qintptr descriptor) override;

private:
    void adopt(QTcpSocket *socket);

    HttpOptions m_opt;
    HttpConnection::RequestHandler m_handler;
    QSslCertificate m_cert;
    QSslKey m_key;
    bool m_tls = false;
    int m_open = 0;
};

} // namespace LocalSend
} // namespace MediaShare
