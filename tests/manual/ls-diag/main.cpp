// LocalSend discovery diagnostic for the device. Not part of the product.
//
//   ls-diag listen <seconds> <iface>[,<iface>...]   bind UDP 53317 like Discovery (SO_REUSEADDR),
//                                                   join 224.0.0.167 on the given interfaces and
//                                                   print every datagram (source, arrival ifindex)
//   ls-diag send <iface|qt|none> [count]            send our announce to 224.0.0.167:53317 and show
//                                                   the multicast options and per-interface TX deltas
//   ls-diag scan <a.b.c> [timeoutMs] [port]         TCP connect to a.b.c.1-254, then GET
//                                                   /api/localsend/v2/info over HTTPS on the hosts
//                                                   that accept; prints the ARP table at the end
#include <QCoreApplication>
#include <QFile>
#include <functional>
#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QNetworkInterface>
#include <QNetworkReply>
#include <QSslError>
#include <QTimer>
#include <QUdpSocket>

#include <arpa/inet.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <vector>

static const char *Group = "224.0.0.167";
static const int Port = 53317;

static double now()
{
    timeval tv;
    gettimeofday(&tv, nullptr);
    return tv.tv_sec + tv.tv_usec / 1e6;
}

static void printFile(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    char line[512];
    while (fgets(line, sizeof line, f))
        fputs(line, stdout);
    fclose(f);
}

static long long txPackets(const char *iface)
{
    char path[128];
    snprintf(path, sizeof path, "/sys/class/net/%s/statistics/tx_packets", iface);
    FILE *f = fopen(path, "r");
    long long v = -1;
    if (f) {
        if (fscanf(f, "%lld", &v) != 1)
            v = -1;
        fclose(f);
    }
    return v;
}

static void printInterfaces()
{
    for (const QNetworkInterface &i : QNetworkInterface::allInterfaces()) {
        const auto f = i.flags();
        QStringList a;
        for (const QNetworkAddressEntry &e : i.addressEntries())
            a << e.ip().toString();
        printf("qt-iface %-8s index=%d up=%d running=%d loop=%d canMulticast=%d addrs=%s\n",
               qPrintable(i.name()), i.index(), bool(f & QNetworkInterface::IsUp),
               bool(f & QNetworkInterface::IsRunning), bool(f & QNetworkInterface::IsLoopBack),
               bool(f & QNetworkInterface::CanMulticast), qPrintable(a.join(',')));
    }
}

static int listenMode(int seconds, const QStringList &ifaces)
{
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);   // what QUdpSocket::ShareAddress sets
    setsockopt(fd, IPPROTO_IP, IP_PKTINFO, &one, sizeof one);
    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(Port);
    sa.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (sockaddr *)&sa, sizeof sa) < 0) {
        printf("bind 0.0.0.0:%d failed: %s\n", Port, strerror(errno));
        return 1;
    }
    for (const QString &name : ifaces) {
        ip_mreqn m{};
        inet_pton(AF_INET, Group, &m.imr_multiaddr);
        m.imr_ifindex = int(if_nametoindex(name.toLatin1().constData()));
        const int r = setsockopt(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof m);
        printf("join %s on %s (ifindex %d): %s\n", Group, qPrintable(name), m.imr_ifindex,
               r == 0 ? "ok" : strerror(errno));
    }
    fflush(stdout);
    const double end = now() + seconds;
    int count = 0;
    while (now() < end) {
        pollfd p{ fd, POLLIN, 0 };
        if (poll(&p, 1, 500) <= 0)
            continue;
        char buf[9000];
        char ctl[256];
        sockaddr_in from{};
        iovec iov{ buf, sizeof buf - 1 };
        msghdr msg{};
        msg.msg_name = &from;
        msg.msg_namelen = sizeof from;
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        msg.msg_control = ctl;
        msg.msg_controllen = sizeof ctl;
        const ssize_t n = recvmsg(fd, &msg, 0);
        if (n < 0)
            continue;
        buf[n] = 0;
        int ifindex = -1;
        char dst[32] = "?";
        for (cmsghdr *c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c)) {
            if (c->cmsg_level == IPPROTO_IP && c->cmsg_type == IP_PKTINFO) {
                const in_pktinfo *pi = (const in_pktinfo *)CMSG_DATA(c);
                ifindex = pi->ipi_ifindex;
                inet_ntop(AF_INET, &pi->ipi_addr, dst, sizeof dst);
            }
        }
        char src[32];
        inet_ntop(AF_INET, &from.sin_addr, src, sizeof src);
        char ifn[IF_NAMESIZE] = "?";
        if (ifindex > 0)
            if_indextoname(unsigned(ifindex), ifn);
        printf("[%.1f] from %s:%d to %s via %s(%d) %zd bytes: %s\n", seconds - (end - now()), src,
               ntohs(from.sin_port), dst, ifn, ifindex, n, buf);
        fflush(stdout);
        ++count;
    }
    printf("listen done: %d datagrams in %d s\n", count, seconds);
    close(fd);
    return 0;
}

static QByteArray announceJson()
{
    return QByteArray("{\"alias\":\"ls-diag\",\"version\":\"2.1\",\"deviceModel\":\"Jolla\","
                      "\"deviceType\":\"mobile\",\"fingerprint\":\"lsdiag0123456789\",\"port\":53317,"
                      "\"protocol\":\"https\",\"download\":false,\"announce\":true}");
}

static int sendMode(const QString &how, int count)
{
    const char *ifs[] = { "wlan0", "usb0" };
    long long before[2];
    for (int i = 0; i < 2; ++i)
        before[i] = txPackets(ifs[i]);
    const QByteArray d = announceJson();
    if (how == QLatin1String("qt")) {
        // Exactly what Discovery does: QUdpSocket bound like the daemon, then for each joined
        // interface setMulticastInterface + writeDatagram.
        QUdpSocket s;
        printf("qt bind (port 0, ShareAddress|ReuseAddressHint): %d\n",
               s.bind(QHostAddress::AnyIPv4, 0, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint));
        const int fd = int(s.socketDescriptor());
        for (const QNetworkInterface &i : QNetworkInterface::allInterfaces()) {
            if (i.name() != QLatin1String("wlan0") && i.name() != QLatin1String("usb0"))
                continue;
            s.setMulticastInterface(i);
            in_addr cur{};
            socklen_t l = sizeof cur;
            getsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF, &cur, &l);
            char a[32];
            inet_ntop(AF_INET, &cur, a, sizeof a);
            const long long b = txPackets(qPrintable(i.name()));
            qint64 w = 0;
            for (int k = 0; k < count; ++k)
                w = s.writeDatagram(d, QHostAddress(QString::fromLatin1(Group)), Port);
            usleep(200000);
            printf("qt setMulticastInterface(%s) -> IP_MULTICAST_IF=%s, writeDatagram=%lld (%s), tx delta on %s: %lld\n",
                   qPrintable(i.name()), a, w, qPrintable(s.errorString()), qPrintable(i.name()),
                   txPackets(qPrintable(i.name())) - b);
        }
    } else {
        const int fd = socket(AF_INET, SOCK_DGRAM, 0);
        int ttl = -1, loop = -1;
        socklen_t l = sizeof ttl;
        getsockopt(fd, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, &l);
        l = sizeof loop;
        getsockopt(fd, IPPROTO_IP, IP_MULTICAST_LOOP, &loop, &l);
        in_addr cur{};
        l = sizeof cur;
        getsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF, &cur, &l);
        char a[32];
        inet_ntop(AF_INET, &cur, a, sizeof a);
        printf("defaults: IP_MULTICAST_TTL=%d IP_MULTICAST_LOOP=%d IP_MULTICAST_IF=%s\n", ttl, loop, a);
        if (how != QLatin1String("none")) {
            ip_mreqn m{};
            m.imr_ifindex = int(if_nametoindex(how.toLatin1().constData()));
            printf("IP_MULTICAST_IF %s(%d): %s\n", qPrintable(how), m.imr_ifindex,
                   setsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF, &m, sizeof m) == 0 ? "ok" : strerror(errno));
        }
        sockaddr_in to{};
        to.sin_family = AF_INET;
        to.sin_port = htons(Port);
        inet_pton(AF_INET, Group, &to.sin_addr);
        for (int k = 0; k < count; ++k) {
            const ssize_t r = sendto(fd, d.constData(), size_t(d.size()), 0, (sockaddr *)&to, sizeof to);
            if (r < 0)
                printf("sendto: %s\n", strerror(errno));
        }
        close(fd);
        usleep(200000);
    }
    for (int i = 0; i < 2; ++i)
        printf("tx_packets %s: +%lld\n", ifs[i], txPackets(ifs[i]) - before[i]);
    return 0;
}

static int scanMode(const QString &prefix, int timeoutMs, int port, QCoreApplication &app)
{
    struct Probe { int fd; int host; };
    std::vector<Probe> probes;
    QStringList open;
    const double t0 = now();
    for (int h = 1; h < 255; ++h) {
        const int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
        sockaddr_in sa{};
        sa.sin_family = AF_INET;
        sa.sin_port = htons(quint16(port));
        inet_pton(AF_INET, qPrintable(QStringLiteral("%1.%2").arg(prefix).arg(h)), &sa.sin_addr);
        if (connect(fd, (sockaddr *)&sa, sizeof sa) == 0) {
            open << QStringLiteral("%1.%2").arg(prefix).arg(h);
            close(fd);
            continue;
        }
        if (errno != EINPROGRESS) {
            close(fd);
            continue;
        }
        probes.push_back({ fd, h });
    }
    while (!probes.empty() && (now() - t0) * 1000 < timeoutMs) {
        std::vector<pollfd> p;
        for (const Probe &pr : probes)
            p.push_back({ pr.fd, POLLOUT, 0 });
        poll(p.data(), p.size(), 100);
        std::vector<Probe> rest;
        for (size_t i = 0; i < probes.size(); ++i) {
            if (p[i].revents) {
                int err = 0;
                socklen_t l = sizeof err;
                getsockopt(probes[i].fd, SOL_SOCKET, SO_ERROR, &err, &l);
                const QString ip = QStringLiteral("%1.%2").arg(prefix).arg(probes[i].host);
                if (err == 0) {
                    open << ip;
                    printf("[%4.0f ms] %s:%d accepts\n", (now() - t0) * 1000, qPrintable(ip), port);
                } else if (err != EHOSTUNREACH && err != ETIMEDOUT) {
                    printf("[%4.0f ms] %s:%d %s\n", (now() - t0) * 1000, qPrintable(ip), port, strerror(err));
                }
                close(probes[i].fd);
            } else {
                rest.push_back(probes[i]);
            }
        }
        probes.swap(rest);
    }
    for (const Probe &pr : probes)
        close(pr.fd);
    printf("scan done in %.0f ms: %d open, %zu still pending at the timeout\n", (now() - t0) * 1000,
           open.size(), probes.size());
    fflush(stdout);

    QNetworkAccessManager nam;
    int left = open.size();
    for (const QString &ip : open) {
        QNetworkRequest req(QUrl(QStringLiteral("https://%1:%2/api/localsend/v2/info").arg(ip).arg(port)));
        QNetworkReply *r = nam.get(req);
        QObject::connect(r, &QNetworkReply::sslErrors, r, [r](const QList<QSslError> &) { r->ignoreSslErrors(); });
        QObject::connect(r, &QNetworkReply::finished, &app, [r, ip, &left, &app] {
            printf("https %s info: err=%d status=%d body=%s\n", qPrintable(ip), int(r->error()),
                   r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), r->readAll().constData());
            fflush(stdout);
            if (--left == 0)
                app.quit();
        });
    }
    if (left > 0) {
        QTimer::singleShot(8000, &app, &QCoreApplication::quit);
        app.exec();
    }
    printf("--- /proc/net/arp\n");
    printFile("/proc/net/arp");
    return 0;
}

// Deadlock check: a TLS server in the main thread (like ReceiveServer) on 127.0.0.1, and
// QNetworkAccessManager HTTPS requests (handshakes in QNAM's HTTP thread) to it in a loop.
// A watchdog thread reports when the main thread stops ticking for 3 s.
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>
#include <QSslSocket>
#include <QTcpServer>
#include <atomic>
#include <thread>

static std::atomic<long long> g_tick{0};

class TlsServer : public QTcpServer
{
public:
    QSslCertificate cert;
    QSslKey key;
protected:
    void incomingConnection(qintptr fd) override
    {
        auto *s = new QSslSocket(this);
        s->setSocketDescriptor(fd);
        QSslConfiguration c = QSslConfiguration::defaultConfiguration();
        c.setLocalCertificate(cert);
        c.setPrivateKey(key);
        c.setPeerVerifyMode(QSslSocket::VerifyNone);
        s->setSslConfiguration(c);
        connect(s, &QSslSocket::readyRead, s, [s] {
            s->readAll();
            s->write("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\n{}");
            s->disconnectFromHost();
        });
        connect(s, &QSslSocket::disconnected, s, &QObject::deleteLater);
        s->startServerEncryption();
    }
};

static int deadlockMode(const QString &dir, bool tls12, int seconds, QCoreApplication &app)
{
    QFile cf(dir + "/cert.pem"), kf(dir + "/key.pem");
    if (!cf.open(QIODevice::ReadOnly) || !kf.open(QIODevice::ReadOnly)) {
        printf("cannot read %s/cert.pem and key.pem\n", qPrintable(dir));
        return 1;
    }
    TlsServer server;
    server.cert = QSslCertificate(cf.readAll());
    const QByteArray kp = kf.readAll();
    server.key = QSslKey(kp, QSsl::Ec);
    if (server.key.isNull())
        server.key = QSslKey(kp, QSsl::Rsa);
    if (!server.listen(QHostAddress::LocalHost, 0)) {
        printf("listen failed\n");
        return 1;
    }
    const quint16 port = server.serverPort();
    std::thread watchdog([seconds] {
        long long last = -1;
        double since = now();
        const double end = now() + seconds + 5;
        while (now() < end) {
            usleep(200000);
            const long long t = g_tick.load();
            if (t != last) { last = t; since = now(); }
            else if (now() - since > 3) {
                printf("DEADLOCK: main thread stuck for %.0f s (requests done so far: %lld)\n", now() - since, t);
                fflush(stdout);
                _exit(3);
            }
        }
    });
    watchdog.detach();
    QNetworkAccessManager nam;
    long long done = 0, failed = 0;
    std::function<void()> fire = [&] {
        QNetworkRequest req(QUrl(QStringLiteral("https://127.0.0.1:%1/x").arg(port)));
        QSslConfiguration c = QSslConfiguration::defaultConfiguration();
        if (tls12)
            c.setProtocol(QSsl::TlsV1_2);
        req.setSslConfiguration(c);
        req.setRawHeader("Connection", "close");
        QNetworkReply *r = nam.get(req);
        QObject::connect(r, &QNetworkReply::sslErrors, r, [r](const QList<QSslError> &) { r->ignoreSslErrors(); });
        QObject::connect(r, &QNetworkReply::finished, &app, [&, r] {
            r->error() == QNetworkReply::NoError ? ++done : ++failed;
            ++g_tick;
            r->deleteLater();
            fire();
        });
    };
    for (int i = 0; i < 6; ++i)
        fire();
    // A second source of main-thread server handshakes, like a peer connecting to us.
    QTimer extra;
    QObject::connect(&extra, &QTimer::timeout, [&] {
        auto *s = new QSslSocket;
        QObject::connect(s, &QSslSocket::encrypted, s, &QObject::deleteLater);
        QObject::connect(s, static_cast<void (QSslSocket::*)(const QList<QSslError> &)>(&QSslSocket::sslErrors),
                         s, [s](const QList<QSslError> &) { s->ignoreSslErrors(); });
        s->connectToHostEncrypted(QStringLiteral("127.0.0.1"), port);
        QTimer::singleShot(2000, s, &QObject::deleteLater);
    });
    extra.start(5);
    QTimer tick;
    QObject::connect(&tick, &QTimer::timeout, [] { ++g_tick; });
    tick.start(50);
    QTimer::singleShot(seconds * 1000, &app, &QCoreApplication::quit);
    app.exec();
    printf("no deadlock in %d s (%s client): %lld requests ok, %lld failed\n", seconds,
           tls12 ? "TLS 1.2" : "default (TLS 1.3)", done, failed);
    fflush(stdout);
    _exit(0);
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const QStringList a = app.arguments();
    if (a.size() < 2) {
        printf("usage: ls-diag listen <s> <ifaces> | send <iface|qt|none> [n] | scan <a.b.c> [ms] [port] | ifaces\n");
        return 2;
    }
    if (a[1] == QLatin1String("ifaces")) {
        printInterfaces();
        return 0;
    }
    if (a[1] == QLatin1String("listen"))
        return listenMode(a.value(2, "30").toInt(), a.value(3, "wlan0").split(','));
    if (a[1] == QLatin1String("send"))
        return sendMode(a.value(2, "qt"), a.value(3, "3").toInt());
    if (a[1] == QLatin1String("deadlock"))
        return deadlockMode(a.value(2), a.value(3) == QLatin1String("tls12"), a.value(4, "30").toInt(), app);
    if (a[1] == QLatin1String("scan"))
        return scanMode(a.value(2, "10.201.201"), a.value(3, "5000").toInt(), a.value(4, "53317").toInt(), app);
    return 2;
}
