#pragma once

// Small embedded mDNS responder and browser (RFC 6762 subset) for one service type,
// IPv4 only. No dependency on Avahi. The DNS packet codec is separate from the sockets
// so it can be tested on its own.

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QHostAddress>
#include <QList>
#include <QMap>
#include <QNetworkInterface>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUdpSocket>

namespace MediaShare {
namespace QuickShare {

enum DnsType { DnsA = 1, DnsPtr = 12, DnsTxt = 16, DnsSrv = 33, DnsAny = 255 };

struct DnsQuestion {
    QString name;
    quint16 type = 0;
    quint16 cls = 1;
};

struct DnsRecord {
    QString name;
    quint16 type = 0;
    quint16 cls = 1;
    quint32 ttl = 0;
    QString target;            // PTR target, SRV target
    quint16 port = 0;          // SRV
    QList<QByteArray> txt;     // TXT strings
    QHostAddress address;      // A
};

struct DnsMessage {
    quint16 id = 0;
    quint16 flags = 0;
    QList<DnsQuestion> questions;
    QList<DnsRecord> answers;
    QList<DnsRecord> authorities;
    QList<DnsRecord> additionals;
    bool isResponse() const { return flags & 0x8000; }
};

QByteArray encodeDnsMessage(const DnsMessage &m);
// Handles name compression. Returns false on truncated or malformed input.
bool decodeDnsMessage(const QByteArray &data, DnsMessage *out);

class Mdns : public QObject
{
    Q_OBJECT
public:
    struct Service {
        QString instance;          // first label, e.g. the base64 name
        QString type;              // e.g. "_FC9F5ED42C8A._tcp"
        QString host;              // host label without ".local"
        quint16 port = 0;
        QList<QByteArray> txt;     // "key=value" strings
    };
    struct Found {
        QString instance;
        QString host;
        quint16 port = 0;
        QList<QHostAddress> addresses;
        QMap<QString, QByteArray> txt;
    };

    explicit Mdns(QObject *parent = nullptr);
    ~Mdns() override;

    // Binds UDP 5353 and joins the group on every usable interface.
    bool start();
    void stop();                                       // sends goodbyes, closes the socket
    bool isRunning() const { return m_running; }

    void advertise(const Service &service);
    void stopAdvertising();
    void browse(const QString &type);
    // Network changed: re-join groups, re-announce and re-query.
    void refresh();
    // Send a single PTR browse query without re-joining groups or re-announcing.
    void queryOnce();

    static QList<QNetworkInterface> usableInterfaces();
    static QList<QHostAddress> ipv4Addresses(const QNetworkInterface &iface);

    // Packet builders, public for tests.
    static DnsMessage buildQuery(const QString &type);
    static DnsMessage buildAnnouncement(const Service &s, const QList<QHostAddress> &addrs, bool goodbye);

signals:
    void serviceFound(const MediaShare::QuickShare::Mdns::Found &found);
    void serviceLost(const QString &instance);

private:
    struct Entry {
        QString host;
        quint16 port = 0;
        bool haveSrv = false;
        bool haveTxt = false;
        QMap<QString, QByteArray> txt;
        QDateTime expiry;
        QDateTime lastResolve;
        QString emittedKey;                           // what was last announced to listeners
    };

    void onReadyRead();
    void handle(const DnsMessage &m);
    void respondTo(const DnsMessage &query);
    void ingest(const DnsRecord &r, QList<QString> *touched);
    void maybeEmit(const QString &instance);
    void sendQuery(const DnsMessage &q);
    void sendAnnouncement(bool goodbye);
    void sendOn(const QNetworkInterface &iface, const DnsMessage &m);
    void joinGroups();
    void onQueryTimer();
    void sweep();
    QString typeLocal() const { return m_browseType + QLatin1String(".local"); }

    QUdpSocket m_socket;
    bool m_running = false;
    QList<QNetworkInterface> m_ifaces;

    bool m_advertising = false;
    Service m_service;
    int m_announcesLeft = 0;
    QTimer m_announceTimer;

    QString m_browseType;
    QTimer m_queryTimer;
    int m_queryIntervalMs = 1000;
    QTimer m_sweepTimer;
    QHash<QString, Entry> m_entries;                    // instance label -> entry
    QHash<QString, QList<QHostAddress>> m_hostAddrs;    // host name (lowercase, with .local) -> addresses
};

} // namespace QuickShare
} // namespace MediaShare

Q_DECLARE_METATYPE(MediaShare::QuickShare::Mdns::Found)
