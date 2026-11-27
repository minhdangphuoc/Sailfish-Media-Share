#include "webshare.h"

#include "filetransfer.h"

#include <QFileInfo>
#include <QUrl>

namespace MediaShare {
namespace LocalSend {

static QByteArray asciiName(const QString &name)
{
    QByteArray out;
    for (QChar c : name) {
        const ushort u = c.unicode();
        out += (u < 0x20 || u > 0x7e || u == '"' || u == '\\' || u == '%') ? '_' : char(u);
    }
    return out;
}

void serveSharedFile(HttpConnection *conn, const FileItem &file, std::function<void(bool)> done)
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

WebShare::WebShare(QObject *parent) : QObject(parent) {}

WebShare::~WebShare() { close(); }

bool WebShare::listen(quint16 port)
{
    close();
    m_server = new HttpServer(m_opt, [this](HttpConnection *c, const HttpRequest &r) { handle(c, r); }, this);
    if (!m_server->listen(QHostAddress::AnyIPv4, port)) {
        delete m_server;
        m_server = nullptr;
        return false;
    }
    return true;
}

void WebShare::close()
{
    if (!m_server)
        return;
    m_server->shutdown();
    m_server->deleteLater();
    m_server = nullptr;
}

QByteArray WebShare::page(const QString &pin) const
{
    const QString q = pin.isEmpty() ? QString() : QStringLiteral("&pin=") + QString::fromLatin1(QUrl::toPercentEncoding(pin));
    QString html = QStringLiteral("<!doctype html><html><head><meta charset=\"utf-8\">"
                                  "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
                                  "<title>%1</title></head><body><h1>%1</h1>").arg(m_title.toHtmlEscaped());
    if (m_files.isEmpty()) {
        html += QStringLiteral("<p>Nothing is shared right now.</p>");
    } else {
        html += QStringLiteral("<ul>");
        for (const FileItem &f : m_files)
            html += QStringLiteral("<li><a href=\"/download?fileId=%1%2\">%3</a> (%4 KiB)</li>")
                        .arg(QString::fromLatin1(QUrl::toPercentEncoding(f.id)), q,
                             f.name.toHtmlEscaped(), QString::number((f.size + 1023) / 1024));
        html += QStringLiteral("</ul>");
    }
    html += QStringLiteral("</body></html>");
    return html.toUtf8();
}

void WebShare::handle(HttpConnection *conn, const HttpRequest &req)
{
    static const HttpHeaders csp = { { "Content-Security-Policy", "default-src 'none'; style-src 'unsafe-inline'" } };
    if (req.method != "GET" && req.method != "HEAD") {
        conn->respond(405, "text/plain", "method not allowed\n", { { "Allow", "GET, HEAD" } });
        return;
    }
    if (req.contentLength > 0) {
        conn->respond(400, "text/plain", "unexpected body\n");
        return;
    }
    const bool isPage = req.path == QLatin1String("/");
    const bool isDownload = req.path == QLatin1String("/download");
    if (!isPage && !isDownload) {
        conn->respond(404, "text/plain", "not found\n");
        return;
    }
    const QString pin = req.query.queryItemValue(QStringLiteral("pin"), QUrl::FullyDecoded);
    switch (m_guard.check(req.peer, pin)) {
    case PinGuard::Limited:
        conn->respond(429, "text/plain", "too many attempts\n");
        return;
    case PinGuard::Wrong:
        conn->respond(401, "text/html; charset=utf-8",
                      "<!doctype html><meta charset=\"utf-8\"><title>PIN</title>"
                      "<form method=\"get\" action=\"/\">PIN: <input name=\"pin\" type=\"password\">"
                      "<button>Open</button></form>", csp);
        return;
    case PinGuard::Ok:
        break;
    }
    if (isPage) {
        conn->respond(200, "text/html; charset=utf-8", page(pin), csp);
        return;
    }
    const QString fileId = req.query.queryItemValue(QStringLiteral("fileId"), QUrl::FullyDecoded);
    for (const FileItem &f : m_files) {
        if (f.id == fileId) {
            const QString peer = req.peer.toString();
            serveSharedFile(conn, f, [this, fileId, peer](bool ok) { emit downloadFinished(fileId, peer, ok); });
            return;
        }
    }
    conn->respond(404, "text/plain", "no such file\n");
}

} // namespace LocalSend
} // namespace MediaShare
