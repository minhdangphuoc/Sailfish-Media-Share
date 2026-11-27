#pragma once

#include "httpserver.h"
#include "pinguard.h"
#include "types.h"

#include <QObject>

#include <functional>

namespace MediaShare {
namespace LocalSend {

// Streams one shared file as a download. Content-Length is the size at open time.
// Responds 404 when the file cannot be opened.
void serveSharedFile(HttpConnection *conn, const FileItem &file,
                     std::function<void(bool ok)> done = nullptr);

// "Web share": a plain HTTP server (browsers refuse the self-signed certificate of the
// LocalSend port) that lists the files the user chose and lets a browser download them.
// Only GET and HEAD, only the page and /download?fileId=; no directory listing.
class WebShare : public QObject
{
    Q_OBJECT
public:
    explicit WebShare(QObject *parent = nullptr);
    ~WebShare() override;

    void setOptions(const HttpOptions &o) { m_opt = o; }
    void setFiles(const QList<FileItem> &files) { m_files = files; }
    void setPin(const QString &pin) { m_guard.setPin(pin); }
    void setTitle(const QString &title) { m_title = title; }

    bool listen(quint16 port = 0);      // 0: any free port
    void close();
    bool isListening() const { return m_server && m_server->isListening(); }
    quint16 port() const { return m_server ? m_server->serverPort() : 0; }

signals:
    void downloadFinished(const QString &fileId, const QString &peerAddress, bool ok);

private:
    void handle(HttpConnection *conn, const HttpRequest &req);
    QByteArray page(const QString &pin) const;

    HttpOptions m_opt;
    HttpServer *m_server = nullptr;
    QList<FileItem> m_files;
    PinGuard m_guard;
    QString m_title = QStringLiteral("Shared files");
};

} // namespace LocalSend
} // namespace MediaShare
