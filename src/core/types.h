#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

namespace MediaShare {

struct Availability {
    enum State { Available, Degraded, Unavailable };
    State state = Unavailable;
    QString reasonCode;
    QString reasonText;

    static Availability available() { return { Available, QString(), QString() }; }
    static Availability degraded(const QString &code, const QString &text) { return { Degraded, code, text }; }
    static Availability unavailable(const QString &code, const QString &text) { return { Unavailable, code, text }; }
    bool operator==(const Availability &o) const
    { return state == o.state && reasonCode == o.reasonCode && reasonText == o.reasonText; }
    bool operator!=(const Availability &o) const { return !(*this == o); }
};

struct Capabilities {
    bool send = false;
    bool receive = false;
    bool pin = false;
    bool text = false;
};

struct PortRule {
    QString protocol;   // "tcp" or "udp"
    quint16 port = 0;
    QString iface;      // interface to scope the rule to, e.g. "awdl0"; empty = the Wi-Fi default
};

struct FileItem {
    QString id;         // unique within one transfer
    QString name;       // display name as the peer sees it
    qint64 size = 0;
    QString mimeType;
    QString path;       // source path when sending, destination path when received
    QString sha256;     // lowercase hex, optional
};

struct Peer {
    QString id;             // unique within one transport
    QString transportId;
    QString name;
    QString deviceType;     // mobile, desktop, web, headless, server
    QStringList addresses;
    quint16 port = 0;
    QString fingerprint;    // stable identity, empty when unknown
    bool secure = true;     // transport uses TLS to this peer
    QDateTime lastSeen;
};

} // namespace MediaShare
